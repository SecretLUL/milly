// K9 Unit killstreak (12 kills): deploys 3 friendly tactical K9 dogs for 30 s.
// Autonomous navmesh hunting AI, lethal melee bite (KillSource::Killstreak so kills never build streak),
// can be damaged/killed by enemies, and syncs compactly over Co-op PacketFieldKsWorld bit 4.
#include "core/game.h"

#include "core/figures.h"
#include "core/game_helpers.h"
#include "core/net_bytes.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

namespace milly {

using namespace net_bytes;
using namespace game_helpers;

namespace {

constexpr Vec3 UP{0.0f, 1.0f, 0.0f};
constexpr float K9_CENTER_Y = 0.48f;
constexpr float K9_TURN_SPEED_RAD = 11.0f; // agile canine turning (~630 deg/s)
constexpr float K9_JUMP_GRAVITY = 22.0f;   // deterministic drop-down arc gravity (m/s^2)
constexpr float K9_JUMP_UP_VEL = 4.2f;     // athletic upward hop clearing roof edges (m/s)
constexpr float K9_PERMANENT_REMAINING = 9999.0f;
constexpr float K9_PERMANENT_THRESHOLD = 9000.0f;

Vec3 k9Center(const FriendlyK9& dog) {
    return dog.pos + Vec3{0.0f, K9_CENTER_Y, 0.0f};
}

Vec3 lateralVec(Vec3 dir) {
    Vec3 s = cross(dir, UP);
    if (length(s) < 1.0e-4f) s = Vec3{1.0f, 0.0f, 0.0f};
    return normalized(s);
}

float wrapAngle2Pi(float a) {
    constexpr float TWO_PI = 2.0f * PI;
    a = std::fmod(a, TWO_PI);
    if (a < 0.0f) a += TWO_PI;
    return a;
}

} // namespace

struct KsK9Logic {
    static PlayerState* playerOf(Game& g, int slot) {
        if (!g.coopActive_) return slot == 0 ? &g.s_.player : nullptr;
        if (slot < 0 || slot >= MAX_COOP_PLAYERS) return nullptr;
        if (slot == g.activePlayer_) return &g.s_.player;
        Game::PlayerSlot& sl = g.slots_[static_cast<std::size_t>(slot)];
        return sl.occupied ? &sl.player : nullptr;
    }

    static void ownerPerkAndLoadout(const Game& g, int slot, const PerkEffect*& pkOut, const Loadout*& loOut) {
        if (!g.coopActive_ || slot < 0 || slot >= MAX_COOP_PLAYERS || slot == g.activePlayer_) {
            pkOut = &g.perk_;
            loOut = &g.loadout_;
            return;
        }
        const Game::PlayerSlot& sl = g.slots_[static_cast<std::size_t>(slot)];
        pkOut = sl.occupied ? &sl.perk : &g.perk_;
        loOut = sl.occupied ? &sl.loadout : &g.loadout_;
    }

    static void syncPermanentPack(Game& g, int ownerSlot, bool respawnOnlyMissing) {
        if (!g.map_.waves || g.pvpActive_) return;
        const PlayerState* owner = playerOf(g, ownerSlot);
        if (!owner) return;
        const int packLevel = std::clamp<int>(owner->fortress.k9PackLevel, 0, FORTRESS_K9_PACK_MAX);
        if (packLevel <= 0) return;

        const FortressValues& fv = g.values_->fortress;
        const PerkEffect* pk = nullptr;
        const Loadout* lo = nullptr;
        ownerPerkAndLoadout(g, ownerSlot, pk, lo);
        const float hpFactor = g.fortressK9HpFactor(*pk, *lo);
        const float targetHp = fv.k9HpForLevel(packLevel) * hpFactor;
        const int desiredCount = std::clamp(fv.k9CountForLevel(packLevel), 1, static_cast<int>(MAX_FRIENDLY_K9));

        KsK9World& world = g.s_.fieldKs.k9;
        int ownedCount = 0;
        for (FriendlyK9& dog : world.dogs) {
            if (dog.owner != ownerSlot || dog.remaining < K9_PERMANENT_THRESHOLD) continue;
            ++ownedCount;
            dog.healthMax = targetHp;
            dog.health = targetHp;
            dog.remaining = K9_PERMANENT_REMAINING;
        }

        const int toSpawn = std::max(0, desiredCount - ownedCount);
        if (toSpawn <= 0) return;

        // Enforce hard cap: evict temporary dogs before permanent dogs.
        while (world.dogs.size() + static_cast<std::size_t>(toSpawn) > MAX_FRIENDLY_K9 && !world.dogs.empty()) {
            auto tempIt = std::find_if(world.dogs.begin(), world.dogs.end(),
                                       [](const FriendlyK9& d) { return d.remaining < K9_PERMANENT_THRESHOLD; });
            auto victimIt = (tempIt != world.dogs.end()) ? tempIt : world.dogs.begin();
            forgetDog(g, victimIt->id);
            world.dogs.erase(victimIt);
        }

        for (int i = 0; i < toSpawn; ++i) {
            FriendlyK9 dog;
            dog.id = nextId(g);
            dog.owner = static_cast<std::int8_t>(ownerSlot);
            dog.pos = findSpawnSpot(g, *owner, ownedCount + i, desiredCount);
            dog.yaw = owner->yaw + (static_cast<float>(ownedCount + i) - 0.5f * static_cast<float>(desiredCount - 1)) * 0.35f;
            dog.walkPhase = static_cast<float>(ownedCount + i) * 2.1f;
            dog.stride = 0.0f;
            dog.biteRatio = 0.0f;
            dog.hitFlash = 0.0f;
            dog.health = targetHp;
            dog.healthMax = targetHp;
            dog.remaining = K9_PERMANENT_REMAINING;
            dog.targetEnemy = -1;
            world.dogs.push_back(dog);

            KsK9Internal& di = dogInternal(g, dog.id);
            di.guardAngle = (static_cast<float>(ownedCount + i) - 0.5f * static_cast<float>(desiredCount - 1)) * 1.15f;
            di.barkTimer = g.rng_.range(1.2f, 2.8f);
            di.targetTimer = 0.0f;
            di.pathTimer = 0.0f;
            di.pathUsesClimb = false;
            di.stuckPos = dog.pos;
            di.stuckTimer = 0.0f;
            di.jumping = false;
            di.jumpVel = {};
            di.seekingDrop = false;
            di.dropLaunch = {};
            di.dropLand = {};
            di.biteCooldown = 0.25f;
        }

        if (!respawnOnlyMissing || toSpawn > 0) {
            g.emit(EventKind::K9Bark, owner->pos + Vec3{0.0f, 1.3f, 0.0f}, 1.0f);
            g.events_.back().value = 1;
            g.events_.back().player = static_cast<std::int8_t>(ownerSlot);
        }
    }

    static std::uint16_t nextId(Game& g) {
        std::uint16_t id = g.ksK9World_.nextId++;
        if (g.ksK9World_.nextId == 0) g.ksK9World_.nextId = 1;
        return id == 0 ? nextId(g) : id;
    }

    static KsK9Internal& dogInternal(Game& g, std::uint16_t id) {
        for (KsK9Internal& di : g.ksK9World_.dogs) {
            if (di.id == id) return di;
        }
        g.ksK9World_.dogs.push_back({});
        g.ksK9World_.dogs.back().id = id;
        return g.ksK9World_.dogs.back();
    }

    static void forgetDog(Game& g, std::uint16_t id) {
        std::erase_if(g.ksK9World_.dogs, [id](const KsK9Internal& di) { return di.id == id; });
    }

    static bool clearSight(const Game& g, Vec3 a, Vec3 b) {
        const Vec3 d = b - a;
        const float l = length(d);
        if (l < 0.05f) return true;
        const RayHit t = g.physics_.raycast(a, d * (1.0f / l), l, false);
        return !t.hit || t.distance >= l - 0.15f;
    }

    static std::optional<Vec3> probeFloor(const Game& g, Vec3 p, float upPad, float maxDrop) {
        const RayHit hit = g.physics_.raycast(p + Vec3{0.0f, upPad, 0.0f}, Vec3{0.0f, -1.0f, 0.0f}, upPad + maxDrop, true);
        if (!hit.hit || hit.normal.y < 0.72f) return std::nullopt;
        return hit.pos;
    }

    static bool segmentClearWithRailings(const Game& g, Vec3 a, Vec3 b) {
        const Vec3 d = b - a;
        const float l = length(d);
        if (l < 0.03f) return true;
        const RayHit hit = g.physics_.raycast(a, d * (1.0f / l), l, true);
        return !hit.hit || hit.distance >= l - 0.08f;
    }

    static Vec3 findSpawnSpot(Game& g, const PlayerState& owner, int idx, int count) {
        const float baseAngle = owner.yaw + (static_cast<float>(idx) - 0.5f * static_cast<float>(count - 1)) * 0.85f;
        const std::array<float, 3> radii = {2.1f, 3.0f, 1.3f};
        if (!g.nav_.ready()) {
            return owner.pos + Vec3{std::sin(baseAngle) * radii[0], 0.0f, std::cos(baseAngle) * radii[0]};
        }
        // Prefer a walkable spot on the same floor with clear navmesh line from owner.
        for (bool requireClear : {true, false}) {
            for (float r : radii) {
                const Vec3 wish = owner.pos + Vec3{std::sin(baseAngle) * r, 0.0f, std::cos(baseAngle) * r};
                if (const auto pt = g.nav_.nearestPoint(wish, 3.0f, false)) {
                    if (horizontalDistance(*pt, owner.pos) <= 5.5f && std::fabs(pt->y - owner.pos.y) < 1.5f &&
                        (!requireClear || g.nav_.isLineClear(owner.pos, *pt))) {
                        return *pt;
                    }
                }
            }
        }
        if (const auto pt = g.nav_.nearestPoint(owner.pos, 4.0f, false)) {
            if (std::fabs(pt->y - owner.pos.y) < 1.5f) return *pt;
        }
        if (const auto pt = g.nav_.nearestPoint(owner.pos, 4.0f, true)) {
            if (std::fabs(pt->y - owner.pos.y) < 1.5f) return *pt;
        }
        // Off-navmesh elevated perch (e.g. warehouse 9 m roof wall, truss, shelf, or 2-high container):
        // stagger dogs onto verified solid footing near the owner instead of spawning in mid-air.
        const std::array<float, 5> angles = {
            baseAngle,
            static_cast<float>(idx) * (0.5f * PI),
            static_cast<float>(idx) * (0.5f * PI) + PI,
            static_cast<float>(idx) * (0.5f * PI) + 0.5f * PI,
            static_cast<float>(idx) * (0.5f * PI) - 0.5f * PI,
        };
        for (float r : {0.75f, 1.35f, 0.40f}) {
            for (float a : angles) {
                const Vec3 wish = owner.pos + Vec3{std::sin(a) * r, 0.0f, std::cos(a) * r};
                if (const auto floor = probeFloor(g, wish, 0.45f, 0.55f)) {
                    if (std::fabs(floor->y - owner.pos.y) < 0.45f &&
                        segmentClearWithRailings(g, owner.pos + Vec3{0.0f, 0.45f, 0.0f},
                                                 *floor + Vec3{0.0f, 0.45f, 0.0f})) {
                        return *floor;
                    }
                }
            }
        }
        return owner.pos;
    }

    static bool activate(Game& g) {
        if (!g.map_.waves) return false;
        const int ownerSlot = g.coopActive_ ? g.activePlayer_ : 0;
        const PlayerState* owner = playerOf(g, ownerSlot);
        if (!owner || owner->dead || owner->bledOut) return false;

        const K9KillstreakValues& cfg = g.values_->killstreaks.k9;
        const int count = std::clamp(cfg.count, 1, static_cast<int>(MAX_FRIENDLY_K9));
        KsK9World& world = g.s_.fieldKs.k9;

        // Enforce hard cap by evicting oldest dogs first so activation always succeeds.
        while (world.dogs.size() + static_cast<std::size_t>(count) > MAX_FRIENDLY_K9 && !world.dogs.empty()) {
            forgetDog(g, world.dogs.front().id);
            world.dogs.erase(world.dogs.begin());
        }

        for (int i = 0; i < count; ++i) {
            FriendlyK9 dog;
            dog.id = nextId(g);
            dog.owner = static_cast<std::int8_t>(ownerSlot);
            dog.pos = findSpawnSpot(g, *owner, i, count);
            dog.yaw = owner->yaw + (static_cast<float>(i) - 0.5f * static_cast<float>(count - 1)) * 0.35f;
            dog.walkPhase = static_cast<float>(i) * 2.1f;
            dog.stride = 0.0f;
            dog.biteRatio = 0.0f;
            dog.hitFlash = 0.0f;
            dog.health = cfg.hp;
            dog.healthMax = cfg.hp;
            dog.remaining = cfg.duration;
            dog.targetEnemy = -1;
            world.dogs.push_back(dog);

            KsK9Internal& di = dogInternal(g, dog.id);
            di.guardAngle = (static_cast<float>(i) - 0.5f * static_cast<float>(count - 1)) * 1.15f;
            di.barkTimer = g.rng_.range(1.2f, 2.8f);
            di.targetTimer = 0.0f;
            di.pathTimer = 0.0f;
            di.pathUsesClimb = false;
            di.stuckPos = dog.pos;
            di.stuckTimer = 0.0f;
            di.jumping = false;
            di.jumpVel = {};
            di.seekingDrop = false;
            di.dropLaunch = {};
            di.dropLand = {};
            di.biteCooldown = 0.25f;
        }

        // Whistle + pack deployment bark (also triggers Co-op team killstreak notification).
        // Strictly grants 0 XP on activation.
        g.emit(EventKind::K9Bark, owner->pos + Vec3{0.0f, 1.3f, 0.0f}, 1.0f);
        g.events_.back().value = 1; // deploy whistle + friendly pack bark
        g.events_.back().player = static_cast<std::int8_t>(ownerSlot);
        return true;
    }

    static int pickTarget(Game& g, const FriendlyK9& dog, const PlayerState* owner) {
        const K9KillstreakValues& cfg = g.values_->killstreaks.k9;
        const float maxDist = std::max(cfg.searchRadius, 10.0f);

        // Count how many other friendly dogs already chase each enemy so the pack spreads out naturally.
        std::vector<int> claimed(g.s_.soldiers.size(), 0);
        for (const FriendlyK9& other : g.s_.fieldKs.k9.dogs) {
            if (other.id == dog.id || other.health <= 0.0f) continue;
            if (other.targetEnemy >= 0 && static_cast<std::size_t>(other.targetEnemy) < claimed.size()) {
                ++claimed[static_cast<std::size_t>(other.targetEnemy)];
            }
        }

        int bestIdx = -1;
        float bestScore = 1.0e9f;
        for (std::size_t i = 0; i < g.s_.soldiers.size(); ++i) {
            const SoldierState& e = g.s_.soldiers[i];
            if (!e.alive || e.dummy) continue;
            if (e.type == EnemyType::CommanderVex && g.s_.vex.active && g.s_.vex.landingActive) continue;

            const float dDog = length(e.figure.pos - dog.pos);
            if (dDog > maxDist) continue;
            if (g.nav_.ready() && !g.nav_.nearestPoint(e.figure.pos, 3.0f, true)) continue;
            const float dOwner = owner ? length(e.figure.pos - owner->pos) : dDog;

            // Lower score = higher priority: prioritize threats near the owner and close to the dog.
            float score = dDog * 0.65f + dOwner * 0.45f;
            if (dOwner < 12.0f) score -= 5.0f; // immediate threat to owner
            if (e.type == EnemyType::K9 || e.type == EnemyType::Bomber || e.type == EnemyType::Infiltrator) {
                score -= 3.0f; // intercept fast close-range threats first
            }
            if (static_cast<int>(i) == dog.targetEnemy) score -= 3.5f; // target stickiness
            // Spread pack across distinct regular enemies; allow gang-up on tough bosses.
            if (!isBossEnemy(e.type) && claimed[i] > 0) {
                score += static_cast<float>(claimed[i]) * 7.5f;
            }
            if (score < bestScore) {
                bestScore = score;
                bestIdx = static_cast<int>(i);
            }
        }
        return bestIdx;
    }

    // Scans outward from an elevated off-navmesh perch (e.g. warehouse 9 m roof walls/trusses,
    // shelves, 2-high containers, trailers) to find a safe drop-off edge and lower landing point.
    static bool findDropOff(const Game& g, Vec3 startPos, Vec3 dest, Vec3& outLaunch, Vec3& outLand) {
        std::array<Vec3, 17> dirs{};
        std::size_t dirCount = 0;
        const Vec3 toDest = horizontal(dest - startPos);
        if (length(toDest) > 0.2f) {
            dirs[dirCount++] = normalized(toDest);
        }
        for (int k = 0; k < 16; ++k) {
            const float a = static_cast<float>(k) * (2.0f * PI / 16.0f);
            dirs[dirCount++] = {std::sin(a), 0.0f, std::cos(a)};
        }

        bool found = false;
        float bestScore = 1.0e9f;
        Vec3 bestLaunch{};
        Vec3 bestLand{};

        constexpr float STEP = 0.45f;
        constexpr int MAX_STEPS = 14; // up to 6.3 m across wider container/trailer/tank roofs
        constexpr float MAX_DROP = 16.0f;

        for (std::size_t di = 0; di < dirCount; ++di) {
            const Vec3 dir = dirs[di];
            Vec3 lastRoof = startPos;
            for (int s = 1; s <= MAX_STEPS; ++s) {
                const Vec3 probeXZ = startPos + dir * (STEP * static_cast<float>(s));
                const Vec3 fromLow = lastRoof + Vec3{0.0f, 0.45f, 0.0f};
                const Vec3 toLow{probeXZ.x, lastRoof.y + 0.45f, probeXZ.z};
                const Vec3 fromHi = lastRoof + Vec3{0.0f, 0.85f, 0.0f};
                const Vec3 toHi{probeXZ.x, lastRoof.y + 0.85f, probeXZ.z};
                if (!segmentClearWithRailings(g, fromLow, toLow) || !segmentClearWithRailings(g, fromHi, toHi)) {
                    break;
                }

                const auto floor = probeFloor(g, Vec3{probeXZ.x, lastRoof.y, probeXZ.z}, 0.35f, MAX_DROP);
                if (!floor) break;

                // Still on the same roof surface: keep walking toward the edge.
                if (std::fabs(floor->y - lastRoof.y) <= 0.45f) {
                    lastRoof = *floor;
                    continue;
                }

                // Found a drop-off edge! Verify a clear landing spot past the edge.
                if (floor->y <= lastRoof.y - 0.75f) {
                    for (float pastEdge : {0.70f, 1.15f, 1.60f}) {
                        const Vec3 landXZ = lastRoof + dir * pastEdge;
                        const Vec3 edgeLow{landXZ.x, lastRoof.y + 0.45f, landXZ.z};
                        const Vec3 edgeHi{landXZ.x, lastRoof.y + 0.85f, landXZ.z};
                        if (!segmentClearWithRailings(g, fromLow, edgeLow) ||
                            !segmentClearWithRailings(g, fromHi, edgeHi)) {
                            break;
                        }
                        const auto landFloor = probeFloor(g, Vec3{landXZ.x, lastRoof.y, landXZ.z}, 0.35f, MAX_DROP);
                        if (!landFloor || landFloor->y > lastRoof.y - 0.75f) continue;

                        // Ensure the vertical drop shaft is clear down to the landing surface.
                        const Vec3 shaftTop{landFloor->x, lastRoof.y + 0.45f, landFloor->z};
                        const Vec3 shaftBot{landFloor->x, landFloor->y + 0.15f, landFloor->z};
                        if (!segmentClearWithRailings(g, shaftTop, shaftBot)) continue;

                        if (!g.physics_.characterFits(*landFloor + Vec3{0.0f, 0.05f, 0.0f}, true)) continue;

                        Vec3 candidateLand = *landFloor;
                        bool onWalkNav = false;
                        bool onAnyNav = false;
                        if (g.nav_.ready()) {
                            if (const auto navWalk = g.nav_.nearestPoint(candidateLand, 1.5f, false)) {
                                if (horizontalDistance(*navWalk, candidateLand) < 1.2f &&
                                    std::fabs(navWalk->y - candidateLand.y) < 0.65f) {
                                    onWalkNav = true;
                                    onAnyNav = true;
                                }
                            }
                            if (!onAnyNav) {
                                if (const auto navClimb = g.nav_.nearestPoint(candidateLand, 1.5f, true)) {
                                    if (horizontalDistance(*navClimb, candidateLand) < 1.2f &&
                                        std::fabs(navClimb->y - candidateLand.y) < 0.65f) {
                                        onAnyNav = true;
                                    }
                                }
                            }
                        } else {
                            onWalkNav = true;
                            onAnyNav = true;
                        }

                        float score = horizontalDistance(startPos, lastRoof) * 1.4f +
                                      horizontalDistance(candidateLand, dest) * 0.45f;
                        if (!onWalkNav) score += 25.0f;
                        if (!onAnyNav) score += 25.0f;

                        if (score < bestScore) {
                            bestScore = score;
                            bestLaunch = lastRoof;
                            bestLand = candidateLand;
                            found = true;
                        }
                        if (onWalkNav) break;
                    }
                }
                break;
            }
        }

        if (!found) return false;
        outLaunch = bestLaunch;
        outLand = bestLand;
        return true;
    }

    static void startJump(FriendlyK9& dog, KsK9Internal& di, Vec3 landPos) {
        const Vec3 flat = horizontal(landPos - dog.pos);
        const float flatDist = length(flat);
        const Vec3 dir = flatDist > 1.0e-4f ? (flat * (1.0f / flatDist))
                                            : Vec3{std::sin(dog.yaw), 0.0f, std::cos(dog.yaw)};
        const float dropH = std::max(dog.pos.y - landPos.y, 0.25f);
        const float vy = K9_JUMP_UP_VEL;
        const float flightTime = (vy + std::sqrt(vy * vy + 2.0f * K9_JUMP_GRAVITY * dropH)) / K9_JUMP_GRAVITY;
        const float horizSpeed = std::clamp(flatDist / std::max(flightTime, 0.15f), 1.4f, 7.5f);

        di.jumping = true;
        di.seekingDrop = false;
        di.dropLand = landPos;
        di.jumpVel = {dir.x * horizSpeed, vy, dir.z * horizSpeed};
        di.path.clear();
        di.pathStep = 0;
        di.pathUsesClimb = false;
        di.stuckTimer = 0.0f;
        di.stuckPos = dog.pos;
        dog.yaw = std::atan2(dir.x, dir.z);
    }

    static void stepJump(Game& g, FriendlyK9& dog, KsK9Internal& di) {
        const Vec3 prev = dog.pos;
        di.jumpVel.y = std::max(di.jumpVel.y - K9_JUMP_GRAVITY * DT, -28.0f);
        Vec3 next = prev + di.jumpVel * DT;

        // Prevent horizontal clipping into walls/railings while airborne.
        const Vec3 horizStep = horizontal(next - prev);
        const float horizLen = length(horizStep);
        if (horizLen > 1.0e-4f) {
            const Vec3 hDir = horizStep * (1.0f / horizLen);
            const RayHit wall = g.physics_.raycast(prev + Vec3{0.0f, 0.35f, 0.0f}, hDir, horizLen + 0.32f, true);
            if (wall.hit && std::fabs(wall.normal.y) < 0.5f) {
                const float safeDist = std::max(wall.distance - 0.32f, 0.0f);
                next.x = prev.x + hDir.x * safeDist;
                next.z = prev.z + hDir.z * safeDist;
                di.jumpVel.x = 0.0f;
                di.jumpVel.z = 0.0f;
            }
        }

        // Prevent clipping through ceilings on the upward hop.
        if (di.jumpVel.y > 0.0f) {
            const float upLen = next.y - prev.y;
            if (upLen > 1.0e-4f) {
                const RayHit ceil = g.physics_.raycast(prev + Vec3{0.0f, 0.75f, 0.0f}, UP, upLen + 0.10f, true);
                if (ceil.hit) {
                    next.y = prev.y + std::max(ceil.distance - 0.10f, 0.0f);
                    di.jumpVel.y = 0.0f;
                }
            }
        }

        // Detect landing on solid walkable ground when descending.
        bool landed = false;
        if (di.jumpVel.y <= 0.0f) {
            const float probeTopY = std::max(prev.y, next.y) + 0.30f;
            const float probeDist = std::max(probeTopY - next.y + 0.08f, 0.38f);
            const RayHit floor = g.physics_.raycast(Vec3{next.x, probeTopY, next.z}, Vec3{0.0f, -1.0f, 0.0f},
                                                    probeDist, true);
            if (floor.hit && floor.normal.y >= 0.65f && floor.pos.y >= next.y - 0.06f) {
                next = floor.pos;
                landed = true;
            }
        }

        if (!landed && next.y < -2.0f) {
            next = di.dropLand;
            landed = true;
        }

        dog.pos = next;
        const Vec3 flatV = horizontal(di.jumpVel);
        if (length(flatV) > 0.2f) {
            const float targetYaw = std::atan2(flatV.x, flatV.z);
            dog.yaw += std::clamp(angleDiff(dog.yaw, targetYaw), -K9_TURN_SPEED_RAD * DT, K9_TURN_SPEED_RAD * DT);
        }

        if (landed) {
            if (g.nav_.ready()) {
                if (const auto snapped = g.nav_.nearestPoint(dog.pos, 0.9f, false)) {
                    if (horizontalDistance(*snapped, dog.pos) < 0.65f && std::fabs(snapped->y - dog.pos.y) < 0.55f) {
                        dog.pos = *snapped;
                    }
                } else if (const auto snappedClimb = g.nav_.nearestPoint(dog.pos, 0.9f, true)) {
                    if (horizontalDistance(*snappedClimb, dog.pos) < 0.65f &&
                        std::fabs(snappedClimb->y - dog.pos.y) < 0.55f) {
                        dog.pos = *snappedClimb;
                    }
                }
            }
            di.jumping = false;
            di.seekingDrop = false;
            di.jumpVel = {};
            di.path.clear();
            di.pathStep = 0;
            di.pathTimer = 0.0f;
            di.stuckPos = dog.pos;
            di.stuckTimer = 0.0f;
            dog.stride = 0.6f;
        } else {
            dog.stride = approach(dog.stride, 1.0f, 12.0f * DT);
            dog.walkPhase = wrapAngle2Pi(dog.walkPhase + 4.5f * DT);
        }
    }

    static void stepSeekDrop(Game& g, FriendlyK9& dog, KsK9Internal& di, float moveSpeed) {
        const Vec3 flat = horizontal(di.dropLaunch - dog.pos);
        const float flatL = length(flat);
        if (flatL <= 0.32f) {
            startJump(dog, di, di.dropLand);
            stepJump(g, dog, di);
            return;
        }
        const Vec3 dir = flat * (1.0f / flatL);
        const float step = std::min(moveSpeed * DT, flatL);
        Vec3 next = dog.pos + dir * step;

        const RayHit wall = g.physics_.raycast(dog.pos + Vec3{0.0f, 0.45f, 0.0f}, dir, step + 0.25f, true);
        if (wall.hit && std::fabs(wall.normal.y) < 0.5f) {
            di.seekingDrop = false;
            dog.stride = approach(dog.stride, 0.0f, 8.0f * DT);
            return;
        }

        const auto floor = probeFloor(g, next, 0.45f, 0.65f);
        if (!floor || floor->y < dog.pos.y - 0.55f) {
            startJump(dog, di, di.dropLand);
            stepJump(g, dog, di);
            return;
        }
        next.y = floor->y;
        const float moved = horizontalDistance(dog.pos, next);
        dog.pos = next;
        const float targetYaw = std::atan2(dir.x, dir.z);
        dog.yaw += std::clamp(angleDiff(dog.yaw, targetYaw), -K9_TURN_SPEED_RAD * DT, K9_TURN_SPEED_RAD * DT);
        dog.stride = approach(dog.stride, std::clamp(moved / std::max(moveSpeed * DT, 0.01f), 0.0f, 1.0f), 10.0f * DT);
        dog.walkPhase = wrapAngle2Pi(dog.walkPhase + moved * 3.4f);
    }

    static void computePath(Game& g, const FriendlyK9& dog, KsK9Internal& di, Vec3 dest) {
        di.path.clear();
        di.pathStep = 0;
        di.pathTarget = dest;
        di.pathTimer = 0.32f;
        di.pathUsesClimb = false;

        // First plan an on-foot path (avoidBuildings=false, withClimbing=false) so dogs freely
        // navigate inside buildings and use stairs up/down without stalling on off-mesh links.
        const auto fromWalk = g.nav_.nearestPoint(dog.pos, 3.0f, false);
        const auto toWalk = g.nav_.nearestPoint(dest, 3.0f, false);
        if (fromWalk && toWalk) {
            di.path = g.nav_.findPath(*fromWalk, *toWalk, false, false);
        }
        // Fallback: if either endpoint is on a climb-only perch (e.g. single container roof),
        // allow off-mesh climb links while still permitting building interiors.
        if (di.path.empty()) {
            const auto fromClimb = fromWalk ? fromWalk : g.nav_.nearestPoint(dog.pos, 3.0f, true);
            const auto toClimb = toWalk ? toWalk : g.nav_.nearestPoint(dest, 3.0f, true);
            if (fromClimb && toClimb) {
                di.path = g.nav_.findPath(*fromClimb, *toClimb, false, true);
                di.pathUsesClimb = !di.path.empty();
            }
        }

        // Advance past start waypoint(s) already at the dog's current position and elevation.
        while (di.pathStep + 1 < di.path.size() &&
               horizontalDistance(dog.pos, di.path[di.pathStep]) < 0.28f &&
               std::fabs(dog.pos.y - di.path[di.pathStep].y) < 0.85f) {
            ++di.pathStep;
        }
    }

    static void moveDogAlongPath(Game& g, FriendlyK9& dog, KsK9Internal& di, Vec3 dest, float moveSpeed) {
        const float flatDist = horizontalDistance(dog.pos, dest);
        if (flatDist < 0.35f && std::fabs(dog.pos.y - dest.y) < 1.0f) {
            dog.stride = approach(dog.stride, 0.0f, 8.0f * DT);
            di.stuckTimer = 0.0f;
            di.stuckPos = dog.pos;
            return;
        }

        const bool directClear =
            flatDist < 6.0f && std::fabs(dog.pos.y - dest.y) < 0.85f &&
            (!g.nav_.ready() || g.nav_.isLineClear(dog.pos, dest));

        Vec3 nextWaypoint = dest;
        if (!directClear && g.nav_.ready()) {
            di.pathTimer -= DT;
            const bool needRecompute =
                di.path.empty() || di.pathStep >= di.path.size() || di.pathTimer <= 0.0f ||
                horizontalDistance(di.pathTarget, dest) > 1.8f ||
                std::fabs(di.pathTarget.y - dest.y) > 0.85f;
            if (needRecompute) {
                computePath(g, dog, di, dest);
            }
            // Tight arrival radius + elevation check prevents cutting corners on narrow doorways
            // and stairwells, and prevents skipping waypoints on another floor.
            while (di.pathStep + 1 < di.path.size() &&
                   horizontalDistance(dog.pos, di.path[di.pathStep]) < 0.28f &&
                   std::fabs(dog.pos.y - di.path[di.pathStep].y) < 0.85f) {
                ++di.pathStep;
            }
            if (di.pathStep < di.path.size()) {
                di.seekingDrop = false;
                nextWaypoint = di.path[di.pathStep];
            } else {
                // No walkable navmesh path (e.g. stranded on warehouse 9 m roof/truss, shelf, or 2-high container):
                // find a safe roof/ledge drop-off and jump down instead of freezing or running into walls.
                const bool offNavHigh = dog.pos.y > 0.65f && !g.nav_.nearestPoint(dog.pos, 1.2f, true);
                const bool aboveDest = dog.pos.y > dest.y + 0.65f;
                if (offNavHigh || aboveDest) {
                    const bool dropValid = di.seekingDrop && std::fabs(di.dropLaunch.y - dog.pos.y) < 1.0f &&
                                           di.dropLand.y < dog.pos.y - 0.5f;
                    if (dropValid || findDropOff(g, dog.pos, dest, di.dropLaunch, di.dropLand)) {
                        di.seekingDrop = true;
                        stepSeekDrop(g, dog, di, moveSpeed);
                        return;
                    }
                }
                di.seekingDrop = false;
                dog.stride = approach(dog.stride, 0.0f, 8.0f * DT);
                di.stuckTimer = 0.0f;
                di.stuckPos = dog.pos;
                return;
            }
        } else {
            di.path.clear();
            di.pathStep = 0;
            di.pathUsesClimb = false;
            di.seekingDrop = false;
        }

        const Vec3 delta = nextWaypoint - dog.pos;
        const Vec3 flat{delta.x, 0.0f, delta.z};
        const float flatL = length(flat);
        if (flatL < 1.0e-4f) {
            if (std::fabs(delta.y) > 0.05f) {
                dog.pos.y = approach(dog.pos.y, nextWaypoint.y, moveSpeed * DT);
            }
            dog.stride = approach(dog.stride, 0.0f, 8.0f * DT);
            return;
        }

        const float step = std::min(moveSpeed * DT, flatL);
        const Vec3 dir = flat * (1.0f / flatL);
        Vec3 newPos = dog.pos + dir * step;

        // Vertical tracking along slopes/ramps/stairs and gentle snap to walkable surface.
        if (std::fabs(delta.y) > 0.02f) {
            const float yFrac = std::clamp(step / std::max(flatL, 0.01f), 0.0f, 1.0f);
            newPos.y = dog.pos.y + delta.y * yFrac;
        }
        if (g.nav_.ready()) {
            const float snapRange = di.pathUsesClimb ? 0.65f : 0.95f;
            if (const auto snapped = g.nav_.nearestPoint(newPos, snapRange, di.pathUsesClimb)) {
                const bool heightOk = std::fabs(snapped->y - newPos.y) < 0.85f;
                const bool flatOk = horizontalDistance(*snapped, newPos) < 0.65f;
                // On off-mesh climb segments, do not let nearestPoint pull the dog backward.
                const bool climbBacktrack =
                    di.pathUsesClimb &&
                    horizontalDistance(*snapped, nextWaypoint) >= horizontalDistance(dog.pos, nextWaypoint) - 0.01f;
                if (heightOk && flatOk && !climbBacktrack) {
                    newPos = *snapped;
                }
            }
        } else {
            const RayHit floor = g.physics_.raycast(newPos + Vec3{0.0f, 0.9f, 0.0f}, Vec3{0.0f, -1.0f, 0.0f}, 2.2f);
            if (floor.hit && floor.normal.y >= 0.7f) newPos.y = floor.pos.y;
        }

        // Light separation between friendly dogs on the same floor, kept on the navmesh so dogs
        // never push each other off narrow stairs or through walls.
        Vec3 sepOffset{};
        for (const FriendlyK9& other : g.s_.fieldKs.k9.dogs) {
            if (other.id == dog.id || other.health <= 0.0f) continue;
            if (std::fabs(newPos.y - other.pos.y) > 1.5f) continue;
            const Vec3 sep = horizontal(newPos - other.pos);
            const float d = length(sep);
            if (d > 1.0e-4f && d < 0.75f) {
                sepOffset = sepOffset + sep * ((0.75f - d) * 0.35f / d);
            }
        }
        if (length(sepOffset) > 1.0e-4f) {
            const Vec3 candidate = newPos + sepOffset;
            if (!g.nav_.ready()) {
                newPos = candidate;
            } else if (!di.pathUsesClimb) {
                if (const auto snappedSep = g.nav_.nearestPoint(candidate, 0.45f, false)) {
                    if (horizontalDistance(*snappedSep, candidate) < 0.25f &&
                        std::fabs(snappedSep->y - newPos.y) < 0.55f) {
                        newPos = *snappedSep;
                    }
                }
            }
        }

        const float moved = horizontalDistance(dog.pos, newPos);
        dog.pos = newPos;

        // Stuck recovery: if the dog fails to make progress while pathing, snap back onto the
        // navmesh and trigger an immediate repath.
        if (length(dog.pos - di.stuckPos) > 0.45f) {
            di.stuckPos = dog.pos;
            di.stuckTimer = 0.0f;
        } else {
            di.stuckTimer += DT;
            if (di.stuckTimer > 0.6f && g.nav_.ready()) {
                if (const auto safe = g.nav_.nearestPoint(dog.pos, 2.0f, false)) {
                    if (std::fabs(safe->y - dog.pos.y) < 1.2f) dog.pos = *safe;
                }
                di.path.clear();
                di.pathStep = 0;
                di.pathTimer = 0.0f;
                di.stuckPos = dog.pos;
                di.stuckTimer = 0.0f;
            }
        }

        const float targetYaw = std::atan2(dir.x, dir.z);
        dog.yaw += std::clamp(angleDiff(dog.yaw, targetYaw), -K9_TURN_SPEED_RAD * DT, K9_TURN_SPEED_RAD * DT);
        dog.stride = approach(dog.stride, std::clamp(moved / std::max(moveSpeed * DT, 0.01f), 0.0f, 1.0f), 10.0f * DT);
        dog.walkPhase = wrapAngle2Pi(dog.walkPhase + moved * 3.4f);
    }

    static void biteEnemy(Game& g, FriendlyK9& dog, KsK9Internal& di, std::size_t enemyIdx) {
        const K9KillstreakValues& cfg = g.values_->killstreaks.k9;
        const SoldierState& e = g.s_.soldiers[enemyIdx];
        if (!e.alive || e.dummy) return;

        di.biteCooldown = cfg.biteCooldown;
        dog.biteRatio = 1.0f;
        const Vec3 hitPos = e.figure.pos + Vec3{0.0f, e.figure.quadruped ? 0.50f : 0.95f, 0.0f};
        const Vec3 dir = normalized(hitPos - k9Center(dog));

        // Emit friendly bite audio & VFX.
        g.emit(EventKind::K9Bite, hitPos, 1.0f);
        g.events_.back().value = 1; // friendly bite
        g.events_.back().player = dog.owner;

        // Strictly use KillSource::Killstreak + HitKind::Bullet so K9 kills NEVER build player killstreak progress
        // and display the K9 killstreak icon (not Knife) in the killfeed & XP chain.
        const Game::PlayerContextScope ctx(g, dog.owner);
        const Game::SourceScope src(g.source_, {KillSource::Killstreak, static_cast<int>(KillstreakKind::K9Unit)});
        const PlayerState* owner = playerOf(g, dog.owner);
        const int packLv = owner ? std::clamp<int>(owner->fortress.k9PackLevel, 0, FORTRESS_K9_PACK_MAX) : 0;
        const float baseDmg = (dog.remaining >= K9_PERMANENT_THRESHOLD && packLv > 0)
                                  ? g.values_->fortress.k9DmgForLevel(packLv)
                                  : cfg.biteDamage;
        const PerkEffect* pk = nullptr;
        const Loadout* lo = nullptr;
        ownerPerkAndLoadout(g, dog.owner, pk, lo);
        const float biteDmg = baseDmg * g.fortressK9DamageFactor(*pk, *lo);
        g.damageSoldier(enemyIdx, biteDmg, static_cast<int>(BodyPartKind::Chest), hitPos,
                        dir * 160.0f, Game::HitKind::Bullet, false);
        g.showHit(enemyIdx, static_cast<int>(BodyPartKind::Chest), hitPos, dir * 160.0f, false, false);
        // Alert the bitten enemy if still alive.
        if (enemyIdx < g.s_.soldiers.size() && g.s_.soldiers[enemyIdx].alive) {
            g.soldiers_[enemyIdx].alert = std::max(g.soldiers_[enemyIdx].alert, 4.0f);
            if (g.s_.soldiers[enemyIdx].type == EnemyType::Shieldbearer) {
                g.soldiers_[enemyIdx].staggerTimer = std::max(g.soldiers_[enemyIdx].staggerTimer, 0.6f);
            }
        }
    }

    static void damageDog(Game& g, std::size_t dogIdx, float damage) {
        KsK9World& world = g.s_.fieldKs.k9;
        if (dogIdx >= world.dogs.size() || damage <= 0.0f) return;
        FriendlyK9& dog = world.dogs[dogIdx];
        if (dog.health <= 0.0f) return;
        dog.health = std::max(dog.health - damage, 0.0f);
        dog.hitFlash = 1.0f;
        if (dog.health <= 0.0f) {
            g.emit(EventKind::K9Whine, k9Center(dog), 1.0f);
            g.events_.back().value = 1; // friendly dog downed
            g.events_.back().player = dog.owner;
        }
    }

    static void worldTick(Game& g) {
        KsK9World& world = g.s_.fieldKs.k9;
        if (world.dogs.empty()) return;

        const K9KillstreakValues& cfg = g.values_->killstreaks.k9;
        const bool roundEnded = g.s_.waves.phase == WavePhase::End;

        for (std::size_t i = 0; i < world.dogs.size();) {
            FriendlyK9& dog = world.dogs[i];
            const PlayerState* owner = playerOf(g, dog.owner);
            // Permanent Fortress shop K9 pack dogs never expire on timer (respawn at wave end when killed).
            if (dog.remaining < K9_PERMANENT_THRESHOLD) {
                dog.remaining -= DT;
            }
            dog.biteRatio = approach(dog.biteRatio, 0.0f, 3.8f * DT);
            dog.hitFlash = approach(dog.hitFlash, 0.0f, 5.0f * DT);

            if (roundEnded || !owner || dog.health <= 0.0f || dog.remaining <= 0.0f) {
                forgetDog(g, dog.id);
                world.dogs.erase(world.dogs.begin() + static_cast<std::ptrdiff_t>(i));
                continue;
            }

            const PerkEffect* pk = nullptr;
            const Loadout* lo = nullptr;
            ownerPerkAndLoadout(g, dog.owner, pk, lo);
            const float spdFactor = g.fortressK9SpeedFactor(*pk, *lo);
            const float dogRunSpeed = cfg.speed * spdFactor;
            const float dogLungeSpeed = cfg.lungeSpeed * spdFactor;

            KsK9Internal& di = dogInternal(g, dog.id);
            di.biteCooldown = std::max(di.biteCooldown - DT, 0.0f);
            di.targetTimer = std::max(di.targetTimer - DT, 0.0f);
            di.barkTimer = std::max(di.barkTimer - DT, 0.0f);

            // Finish any active jump-down arc before normal ground combat/navigation.
            if (di.jumping) {
                stepJump(g, dog, di);
                ++i;
                continue;
            }

            // Gravity guard: if a dog is ever suspended off-navmesh with no solid footing underneath,
            // fall cleanly to the surface below instead of hovering in mid-air.
            if (dog.pos.y > 0.65f && g.nav_.ready() && !g.nav_.nearestPoint(dog.pos, 0.9f, true) &&
                !probeFloor(g, dog.pos, 0.35f, 0.65f)) {
                di.jumping = true;
                di.seekingDrop = false;
                di.jumpVel = {0.0f, 0.0f, 0.0f};
                di.dropLand = {dog.pos.x, 0.0f, dog.pos.z};
                stepJump(g, dog, di);
                ++i;
                continue;
            }

            // Validate current target or acquire best threat.
            bool targetValid = dog.targetEnemy >= 0 &&
                               static_cast<std::size_t>(dog.targetEnemy) < g.s_.soldiers.size() &&
                               g.s_.soldiers[static_cast<std::size_t>(dog.targetEnemy)].alive &&
                               !g.s_.soldiers[static_cast<std::size_t>(dog.targetEnemy)].dummy;
            if (!targetValid || di.targetTimer <= 0.0f) {
                dog.targetEnemy = static_cast<std::int16_t>(pickTarget(g, dog, owner));
                di.targetTimer = 0.45f;
                targetValid = dog.targetEnemy >= 0;
            }

            if (targetValid) {
                const std::size_t eIdx = static_cast<std::size_t>(dog.targetEnemy);
                const SoldierState& target = g.s_.soldiers[eIdx];
                const float dist = length(target.figure.pos - dog.pos);
                const float flatDist = horizontalDistance(target.figure.pos, dog.pos);
                const bool sameHeight = std::fabs(target.figure.pos.y - dog.pos.y) < 1.85f;
                const bool lunging = flatDist <= cfg.lungeRange && sameHeight &&
                                     clearSight(g, k9Center(dog), target.figure.pos + Vec3{0.0f, 0.7f, 0.0f});
                const float spd = lunging ? dogLungeSpeed : dogRunSpeed;

                // Occasional alert bark when locking onto or closing in on a hostile.
                if (di.barkTimer <= 0.0f && dist < 24.0f) {
                    di.barkTimer = g.rng_.range(3.2f, 5.5f);
                    g.emit(EventKind::K9Bark, k9Center(dog), 0.75f);
                    g.events_.back().value = 2; // friendly tactical bark
                    g.events_.back().player = dog.owner;
                }

                // Giant bosses (VEX) have a wider body radius.
                const float extraReach = target.type == EnemyType::CommanderVex ? 1.5f : 0.0f;
                if (sameHeight && dist <= cfg.biteRange + extraReach) {
                    const float targetYaw = yawTo(dog.pos, target.figure.pos);
                    dog.yaw += std::clamp(angleDiff(dog.yaw, targetYaw), -K9_TURN_SPEED_RAD * DT, K9_TURN_SPEED_RAD * DT);
                    dog.stride = approach(dog.stride, 0.25f, 8.0f * DT);
                    di.stuckTimer = 0.0f;
                    di.stuckPos = dog.pos;
                    if (di.biteCooldown <= 0.0f) {
                        biteEnemy(g, dog, di, eIdx);
                    }
                } else {
                    moveDogAlongPath(g, dog, di, target.figure.pos, spd);
                }
            } else {
                // No living enemies: escort owner in a loose tactical guard formation.
                const float ang = owner->yaw + di.guardAngle;
                Vec3 guardPos = owner->pos + Vec3{std::sin(ang) * 2.8f, 0.0f, std::cos(ang) * 2.8f};
                if (g.nav_.ready()) {
                    const auto snappedGuard = g.nav_.nearestPoint(guardPos, 2.5f, false);
                    if (snappedGuard && std::fabs(snappedGuard->y - owner->pos.y) < 1.5f) {
                        guardPos = *snappedGuard;
                    } else {
                        guardPos = owner->pos;
                    }
                }
                const float dGuard = horizontalDistance(dog.pos, guardPos);
                const float dyGuard = std::fabs(dog.pos.y - guardPos.y);
                if (dGuard > 1.2f || dyGuard > 1.0f) {
                    const float trotSpeed = (dGuard > 7.0f || dyGuard > 1.5f) ? dogRunSpeed : dogRunSpeed * 0.62f;
                    moveDogAlongPath(g, dog, di, guardPos, trotSpeed);
                } else {
                    dog.stride = approach(dog.stride, 0.0f, 8.0f * DT);
                    dog.yaw += std::clamp(angleDiff(dog.yaw, owner->yaw), -5.0f * DT, 5.0f * DT);
                    di.stuckTimer = 0.0f;
                    di.stuckPos = dog.pos;
                }
            }

            ++i;
        }
    }

    static int chooseDogTargetForEnemy(Game& g, std::size_t enemyId, bool seesPlayer, float playerDist,
                                       float& outDist) {
        outDist = 1.0e9f;
        const KsK9World& world = g.s_.fieldKs.k9;
        if (world.dogs.empty() || enemyId >= g.s_.soldiers.size()) return -1;
        const SoldierState& e = g.s_.soldiers[enemyId];
        if (!e.alive || e.dummy || e.type == EnemyType::CommanderVex || g.enemyBlinded(enemyId)) return -1;

        const K9KillstreakValues& cfg = g.values_->killstreaks.k9;
        const float maxRange = std::max(cfg.enemyRange, 10.0f);
        const Vec3 eEye = g.enemyEye(enemyId);

        int bestIdx = -1;
        float bestDist = 1.0e9f;
        for (std::size_t i = 0; i < world.dogs.size(); ++i) {
            const FriendlyK9& dog = world.dogs[i];
            if (dog.health <= 0.0f) continue;
            const Vec3 c = k9Center(dog);
            const float d = length(c - eEye);
            if (d > maxRange) continue;
            // Prioritize a dog actively attacking this enemy or right on top of it.
            const bool dogAttackingMe = dog.targetEnemy == static_cast<int>(enemyId) && d < 9.0f;
            if (!dogAttackingMe && seesPlayer && playerDist <= d * 1.1f) continue;
            if (!g.lineOfSightClear(eEye, c)) continue;
            if (d < bestDist) {
                bestDist = d;
                bestIdx = static_cast<int>(i);
            }
        }
        if (bestIdx < 0) return -1;
        outDist = bestDist;
        return bestIdx;
    }

    static bool enemyStep(Game& g, std::size_t enemyId, bool seesPlayer, float playerDist) {
        float dogDist = 1.0e9f;
        const int dogIdx = chooseDogTargetForEnemy(g, enemyId, seesPlayer, playerDist, dogDist);
        if (dogIdx < 0) return false;

        SoldierState& e = g.s_.soldiers[enemyId];
        Game::SoldierInternal& intern = g.soldiers_[enemyId];
        FriendlyK9& dog = g.s_.fieldKs.k9.dogs[static_cast<std::size_t>(dogIdx)];
        Figure& f = e.figure;
        const Values& wv = *g.values_;
        const K9KillstreakValues& cfg = wv.killstreaks.k9;
        const float hcFactor = g.s_.waves.hardcore ? wv.hardcore.enemyDamageFactor : 1.0f;

        // Keep moving or hold ground depending on enemy role.
        intern.aiTimer -= DT;
        if (intern.aiTimer <= 0.0f) {
            if (e.type == EnemyType::K9 || e.type == EnemyType::Infiltrator || e.type == EnemyType::Bomber) {
                if (dogDist > 1.8f) g.setMoveTarget(enemyId, dog.pos, true);
                else g.stopEnemy(enemyId);
            } else if (dogDist > 12.0f) {
                g.setMoveTarget(enemyId, dog.pos, false);
            } else {
                g.stopEnemy(enemyId);
            }
            intern.aiTimer = 0.35f;
        }

        if (intern.staggerTimer > 0.0f || g.enemyBlinded(enemyId)) return true;

        intern.pause = std::max(intern.pause - DT, 0.0f);
        intern.knifeCooldown = std::max(intern.knifeCooldown - DT, 0.0f);
        f.aim = approach(f.aim, 1.0f, 5.0f * DT);
        g.turnEnemyToward(enemyId, dog.pos, e.type == EnemyType::K9 ? wv.k9.turnSpeed : wv.soldier.turnSpeed);

        // Enemy K9 dogfight! Enemy K9 bites friendly K9 in melee.
        if (e.type == EnemyType::K9) {
            if (dogDist <= wv.k9.biteRange + 0.45f && intern.knifeCooldown <= 0.0f) {
                intern.knifeCooldown = wv.k9.biteCooldown;
                e.throwRatio = 1.0f;
                g.emit(EventKind::K9Bite, k9Center(dog), 0.9f);
                g.events_.back().value = 0;
                g.events_.back().player = -1;
                damageDog(g, static_cast<std::size_t>(dogIdx), wv.k9.biteDamage * hcFactor);
            }
            return true;
        }

        // Infiltrator / Phantom melee defense against dog at point-blank range.
        if ((e.type == EnemyType::Infiltrator || e.type == EnemyType::Phantom) && dogDist <= 2.4f &&
            intern.knifeCooldown <= 0.0f) {
            intern.knifeCooldown = 1.1f;
            e.throwRatio = 1.0f;
            const float meleeDmg = (e.type == EnemyType::Phantom ? wv.phantom.katanaDamage : wv.infiltrator.knifeDamage) * 0.7f;
            damageDog(g, static_cast<std::size_t>(dogIdx), meleeDmg * hcFactor);
            return true;
        }

        // Ranged enemies fire bursts at the friendly K9.
        if (intern.pause > 0.0f) return true;
        intern.shotTimer -= DT;
        if (intern.shotTimer > 0.0f) return true;

        const float fireRate = (e.type == EnemyType::Armored) ? wv.armored.fireRate
                               : (e.type == EnemyType::Juggernaut) ? wv.juggernaut.fireRate
                                                                   : wv.soldier.fireRate;
        intern.shotTimer = 60.0f / std::max(fireRate, 60.0f);

        const FigurePose pose = computePose(f);
        const Vec3 muzzle = transformPoint(pose[static_cast<std::size_t>(BodyPartKind::Weapon)].world, {0.0f, 0.0f, 0.5f});
        const Vec3 targetCenter = k9Center(dog);
        const Vec3 dir = normalized(targetCenter - muzzle);

        float dmg = wv.soldier.damage;
        EventKind sound = EventKind::EnemyShot;
        if (e.type == EnemyType::Rusher) {
            dmg = wv.rusher.damage * 2.5f;
            sound = EventKind::EnemyShotgun;
        } else if (e.type == EnemyType::Armored) {
            dmg = wv.armored.damage;
            sound = EventKind::EnemyMg;
        } else if (e.type == EnemyType::Juggernaut) {
            dmg = wv.juggernaut.damage;
            sound = EventKind::EnemyLmg;
        } else if (e.type == EnemyType::Sniper) {
            dmg = wv.sniperEnemy.damage;
            sound = EventKind::EnemySniper;
        } else if (e.type == EnemyType::Infiltrator) {
            dmg = wv.infiltrator.damage;
            sound = EventKind::EnemySmg;
        }
        dmg *= hcFactor;

        const float tRange = std::clamp((dogDist - 6.0f) / std::max(cfg.enemyRange - 6.0f, 1.0f), 0.0f, 1.0f);
        const float chance = lerp(cfg.enemyHitClose, cfg.enemyHitDistant, tRange) * g.ksJamPulseHitFactor(enemyId);
        Vec3 end = targetCenter;
        if (g.rng_.unit() < chance) {
            damageDog(g, static_cast<std::size_t>(dogIdx), dmg);
        } else {
            const Vec3 side = lateralVec(dir);
            const float off = g.rng_.range(0.35f, 0.9f) * (g.rng_.nextInt(2) == 0 ? 1.0f : -1.0f);
            const Vec3 missDir = normalized(targetCenter + side * off - muzzle);
            const RayHit wall = g.physics_.raycast(muzzle, missDir, 120.0f);
            end = wall.hit ? wall.pos : muzzle + missDir * 120.0f;
            if (wall.hit) g.emitImpact(EventKind::Impact, end, wall.normal, missDir, 0.5f, 0.0f);
        }
        g.s_.tracers.push_back({muzzle, end, 0.0f, false});
        g.emit(sound, muzzle, 0.9f);
        g.events_.back().player = -1;

        if (++intern.inBurst >= std::max(wv.soldier.burstCount, 2)) {
            intern.inBurst = 0;
            intern.pause = wv.soldier.burstPause * g.rng_.range(0.75f, 1.15f);
        }
        return true;
    }

    static void damageInExplosion(Game& g, Vec3 pos, float radius, float damage) {
        KsK9World& world = g.s_.fieldKs.k9;
        if (world.dogs.empty() || radius <= 0.0f || damage <= 0.0f) return;
        for (std::size_t i = 0; i < world.dogs.size(); ++i) {
            if (world.dogs[i].health <= 0.0f) continue;
            const Vec3 c = k9Center(world.dogs[i]);
            const float d = length(c - pos);
            if (d >= radius) continue;
            if (d > 0.35f) {
                const RayHit wall = g.physics_.raycast(pos, normalized(c - pos), d);
                if (wall.hit && wall.distance < d - 0.3f) continue;
            }
            const float frac = 1.0f - d / radius;
            damageDog(g, i, damage * frac * 0.65f);
        }
    }
};

// --- Game hooks -------------------------------------------------------------

bool Game::ksK9Activate(KillstreakKind kind, int /*slot*/) {
    if (kind != KillstreakKind::K9Unit) return false;
    return KsK9Logic::activate(*this);
}

bool Game::testActivateK9Pack() {
    return KsK9Logic::activate(*this);
}

void Game::ksK9WorldTick() {
    KsK9Logic::worldTick(*this);
}

bool Game::ksK9EnemyStep(std::size_t enemy, bool seesPlayer, float playerDist) {
    return KsK9Logic::enemyStep(*this, enemy, seesPlayer, playerDist);
}

void Game::ksK9DamageInExplosion(Vec3 pos, float radius, float damage) {
    KsK9Logic::damageInExplosion(*this, pos, radius, damage);
}

void Game::ksK9SyncPermanentPack(int ownerSlot, bool respawnOnlyMissing) {
    KsK9Logic::syncPermanentPack(*this, ownerSlot, respawnOnlyMissing);
}

// --- Network serialization (PacketFieldKsWorld bit 4) -----------------------

bool hasKsK9World(const KsK9World& w) {
    return !w.dogs.empty();
}

void writeKsK9World(Writer& w, const KsK9World& world) {
    const std::size_t n = std::min(world.dogs.size(), MAX_FRIENDLY_K9);
    w.u8(static_cast<std::uint8_t>(n));
    for (std::size_t i = 0; i < n; ++i) {
        const FriendlyK9& d = world.dogs[i];
        w.u16(d.id);
        w.i8(d.owner);
        w.pos16(d.pos);
        w.i16(packAngle16(d.yaw));
        const float phaseNorm = wrapAngle2Pi(d.walkPhase) / (2.0f * PI);
        w.u8(static_cast<std::uint8_t>(std::clamp(std::lround(phaseNorm * 255.0f), 0l, 255l)));
        const std::uint8_t stride4 = static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(d.stride, 0.0f, 1.0f) * 15.0f), 0l, 15l));
        const std::uint8_t bite3 = static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(d.biteRatio, 0.0f, 1.0f) * 7.0f), 0l, 7l));
        const std::uint8_t flash1 = d.hitFlash > 0.15f ? 1u : 0u;
        w.u8(static_cast<std::uint8_t>((stride4 & 0x0Fu) | ((bite3 & 0x07u) << 4) | (flash1 << 7)));
        w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(d.health, 0.0f, 6500.0f) * 10.0f), 0l, 65000l)));
        w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(d.healthMax, 0.0f, 6500.0f) * 10.0f), 0l, 65000l)));
        w.u8(static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(d.remaining, 0.0f, 63.75f) * 4.0f), 0l, 255l)));
        const int tClamped = (d.targetEnemy >= 0 && d.targetEnemy <= 127) ? d.targetEnemy : -1;
        w.i8(static_cast<std::int8_t>(tClamped));
    }
}

bool readKsK9World(Reader& r, KsK9World& world) {
    world = KsK9World{};
    std::uint8_t n = 0;
    if (!r.u8(n) || n > MAX_FRIENDLY_K9) return false;
    world.dogs.resize(n);
    for (FriendlyK9& d : world.dogs) {
        std::int16_t yaw16 = 0;
        std::uint8_t phase8 = 0, animBits = 0, rem8 = 0;
        std::uint16_t hp10 = 0, hpMax10 = 0;
        std::int8_t target8 = -1;
        if (!r.u16(d.id) || !r.i8(d.owner) || !r.pos16(d.pos) || !r.i16(yaw16) || !r.u8(phase8) ||
            !r.u8(animBits) || !r.u16(hp10) || !r.u16(hpMax10) || !r.u8(rem8) || !r.i8(target8)) {
            return false;
        }
        d.yaw = unpackAngle16(yaw16);
        d.walkPhase = (static_cast<float>(phase8) / 255.0f) * (2.0f * PI);
        d.stride = static_cast<float>(animBits & 0x0Fu) / 15.0f;
        d.biteRatio = static_cast<float>((animBits >> 4) & 0x07u) / 7.0f;
        d.hitFlash = ((animBits >> 7) & 1u) ? 0.8f : 0.0f;
        d.health = static_cast<float>(hp10) * 0.1f;
        d.healthMax = static_cast<float>(hpMax10) * 0.1f;
        d.remaining = static_cast<float>(rem8) * 0.25f;
        d.targetEnemy = static_cast<std::int16_t>(target8);
    }
    return true;
}

} // namespace milly
