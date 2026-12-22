#include "core/navigation.h"
#include "core/checksum.h"

#include <DetourCommon.h>
#include <DetourCrowd.h>
#include <DetourNavMesh.h>
#include <DetourNavMeshBuilder.h>
#include <DetourNavMeshQuery.h>
#include <Recast.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace milly {

namespace {

constexpr int MAX_AGENTS = 128;
constexpr int MAX_PATH = 512;
constexpr float SEARCH_HEIGHT = 2.0f;
constexpr unsigned short FLAG_WALKABLE = 1;
// Polygons inside a building footprint (Map::buildings). Agents that avoid buildings (Sniper)
// cannot enter them; for all others nothing changes.
constexpr unsigned short FLAG_BUILDING = 2;
// Climb connections (off-mesh links) and elevated surfaces (e.g. container roofs) reachable only
// by mantling. Only mantling-capable enemies (Rusher, Soldier, Infiltrator, Bomber) use this flag.
constexpr unsigned short FLAG_CLIMB = 4;
// Outer sector polygon flags (Operation Fortress, v4.0): locked by default via query/crowd excludeFlags.
constexpr unsigned short FLAG_SECTOR_0 = Navigation::FLAG_SECTOR_0;
constexpr unsigned short FLAG_SECTOR_1 = Navigation::FLAG_SECTOR_1;
constexpr unsigned short FLAG_SECTOR_2 = Navigation::FLAG_SECTOR_2;
constexpr unsigned short FLAG_SECTOR_3 = Navigation::FLAG_SECTOR_3;
constexpr unsigned short FLAG_ALL_SECTORS = FLAG_SECTOR_0 | FLAG_SECTOR_1 | FLAG_SECTOR_2 | FLAG_SECTOR_3;
// Area types for stairways that have a twin (Map::stairways): side 1 and side 2.
constexpr unsigned char AREA_SIDE_1 = 1;
constexpr unsigned char AREA_SIDE_2 = 2;
// Area types for climb connections (off-mesh links).
constexpr unsigned char AREA_CLIMB = 3;
constexpr unsigned char AREA_VAULT = 4;
// Cost multiplier for a stairway on the avoided side. An office stair is ~5 m long, so an agent
// will take up to ~25 m detour to use "its" stairway.
constexpr float COST_AVOIDED = 6.0f;
// Climb costs: slightly higher than normal ground so enemies don't climb over small props unnecessarily
// when a short detour is clear, but immediately climb barriers/ledges/containers when worthwhile.
constexpr float COST_CLIMB = 3.2f;
constexpr float COST_VAULT = 2.6f;
// Separation weight (m/s): must be clearly below the slowest enemy's speed (Armored: 1.8 m/s).
constexpr float SEPARATION_WEIGHT = 0.5f;
// Tight passage width threshold: walkable surface narrower than this (actual opening is 0.8 m wider
// due to agent radius erosion). Matches stairs (1.2 m), doors (0.6 m), and narrow corridors.
constexpr float TIGHT_WIDTH = 1.9f;
// Jam radius: agent has a target but doesn't leave a circle of this radius (meters).
constexpr float JAM_RADIUS = 0.8f;

// RNG hook for findRandomPointAroundCircle (Detour expects a stateless function pointer).
thread_local Random* currentRandom = nullptr;
float rngUnit() { return currentRandom ? currentRandom->unit() : 0.5f; }

struct NavMeshDeleter {
    void operator()(dtNavMesh* n) const { dtFreeNavMesh(n); }
};
struct QueryDeleter {
    void operator()(dtNavMeshQuery* q) const { dtFreeNavMeshQuery(q); }
};
struct CrowdDeleter {
    void operator()(dtCrowd* c) const { dtFreeCrowd(c); }
};

void toArray(Vec3 v, float* f) {
    f[0] = v.x;
    f[1] = v.y;
    f[2] = v.z;
}
Vec3 toVec(const float* f) { return {f[0], f[1], f[2]}; }

// Silent Recast context without logging or timing.
class SilentContext : public rcContext {
public:
    SilentContext() : rcContext(false) {}
};

// Metadata of an off-mesh climb connection (linked via userId in the navmesh).
struct NavClimbLink {
    Vec3 a;
    Vec3 b;
    Vec3 wall;               // point right at the climb wall (~0.30 m in front of surface)
    float edgeHeight = 0.0f; // top edge of the obstacle / container
    bool vault = false;      // true = vault over low barrier/crate, false = climb onto/off ledge/container
};

// Active climb state of a single agent (deterministic, no wall clock).
struct ClimbState {
    bool active = false;
    Vec3 from;
    Vec3 wall;
    Vec3 to;
    Vec3 target;
    bool hadTarget = false;
    dtPolyRef endRef = 0;
    float time = 0.0f;
    float duration = 0.6f;
    float direction = 0.0f;
    float edgeHeight = 0.0f;
    bool up = true;
    bool vault = false;
};

// Searches the eroded Recast compact heightfield at (desired.x, desired.z) for a walkable cell
// in [minY, maxY] belonging to a real navmesh region (reg != 0). Returns the cell center.
bool findWalkHeight(const rcCompactHeightfield& chf, Vec3 desired, float minY, float maxY, float targetY, Vec3* out) {
    const int gx0 = static_cast<int>(std::floor((desired.x - chf.bmin[0]) / chf.cs));
    const int gz0 = static_cast<int>(std::floor((desired.z - chf.bmin[2]) / chf.cs));
    static constexpr int OFFSET[5][2] = {{0, 0}, {1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    bool found = false;
    float bestDist = 1.0e9f;
    Vec3 bestPos{};
    for (int v = 0; v < 5; ++v) {
        const int gx = gx0 + OFFSET[v][0];
        const int gz = gz0 + OFFSET[v][1];
        if (gx < 0 || gz < 0 || gx >= chf.width || gz >= chf.height) continue;
        const rcCompactCell& cell = chf.cells[static_cast<std::size_t>(gx + gz * chf.width)];
        for (int s = static_cast<int>(cell.index), end = static_cast<int>(cell.index + cell.count); s < end; ++s) {
            if (chf.areas[s] == RC_NULL_AREA || chf.spans[s].reg == 0) continue;
            const float y = chf.bmin[1] + static_cast<float>(chf.spans[s].y) * chf.ch;
            if (y < minY || y > maxY) continue;
            const float dy = std::fabs(y - targetY) + (v == 0 ? 0.0f : 0.05f);
            if (dy < bestDist) {
                bestDist = dy;
                bestPos = {chf.bmin[0] + (static_cast<float>(gx) + 0.5f) * chf.cs, y,
                           chf.bmin[2] + (static_cast<float>(gz) + 0.5f) * chf.cs};
                found = true;
            }
        }
        if (v == 0 && found) break;
    }
    if (found && out) *out = bestPos;
    return found;
}

// Checks whether the segment from a to b is clear of solid boxes (including railings).
bool segmentClearOfBlocks(Vec3 a, Vec3 b, const std::vector<Block>& blocks, const std::vector<Mat4>& poses) {
    const Vec3 d = b - a;
    const float l = length(d);
    if (l < 1.0e-4f) return true;
    const Vec3 dir = d * (1.0f / l);
    for (std::size_t idx = 0; idx < blocks.size(); ++idx) {
        if (blocks[idx].kind == BlockKind::Marker) continue;
        const float t = rayHitsBox(a, dir, poses[idx]);
        if (t >= 0.0f && t <= l) return false;
    }
    return true;
}

// Generates deterministic off-mesh climb links (onto containers/platforms/ramps and over waist-high barriers).
void generateClimbLinks(const std::vector<Block>& blocks, const rcCompactHeightfield& chf, const NavParams& params,
                        std::vector<NavClimbLink>& links) {
    links.clear();
    if (!params.climbEnabled) return;
    std::vector<Mat4> poses;
    poses.reserve(blocks.size());
    for (const Block& b : blocks) poses.push_back(b.modelMatrix());

    auto duplicate = [&](Vec3 a, Vec3 b) {
        for (const NavClimbLink& e : links) {
            const bool same = (length(e.a - a) < 1.15f && length(e.b - b) < 1.15f) ||
                              (length(e.a - b) < 1.15f && length(e.b - a) < 1.15f);
            if (same) return true;
        }
        return false;
    };

    const Vec3 normals[4] = {{1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}};
    constexpr float GRID = 2.0f;
    constexpr float CORNER_MARGIN = 0.55f;
    constexpr float OUTER_OFFSET = 0.55f;
    constexpr float INNER_OFFSET = 0.55f;

    for (const Block& block : blocks) {
        if (block.kind == BlockKind::Floor || block.kind == BlockKind::Railing || block.kind == BlockKind::Marker ||
            block.kind == BlockKind::Ramp) {
            continue;
        }
        if (std::fabs(block.pitch) > 1.0e-3f) continue;
        if (block.size.y < params.climbMinHeight) continue;

        const Mat4 pose = block.transform();
        const float bottom = block.center.y - 0.5f * block.size.y;
        const float top = block.center.y + 0.5f * block.size.y;

        for (int ni = 0; ni < 4; ++ni) {
            const Vec3 nl = normals[ni];
            const float halfNormal = nl.x != 0.0f ? 0.5f * block.size.x : 0.5f * block.size.z;
            const float halfLength = nl.x != 0.0f ? 0.5f * block.size.z : 0.5f * block.size.x;
            if (halfLength < 0.35f) continue;
            const Vec3 alongLocal = nl.x != 0.0f ? Vec3{0, 0, 1} : Vec3{1, 0, 0};
            const Vec3 outer = normalized(transformDirection(pose, nl));

            const float span = std::max(0.0f, 2.0f * halfLength - 2.0f * CORNER_MARGIN);
            const int count = span > 0.1f ? std::max(1, static_cast<int>(std::floor(span / GRID)) + 1) : 1;

            for (int k = 0; k < count; ++k) {
                const float t = count == 1 ? 0.0f
                                           : -0.5f * span + span * static_cast<float>(k) /
                                                                static_cast<float>(count - 1);
                const Vec3 facePoint = transformPoint(pose, nl * halfNormal + alongLocal * t);

                // --- Type A: Climb onto top of block (container, platform, ramp, dumpster, generator, kiosk) ---
                if (halfNormal >= 0.50f) {
                    const Vec3 wantBottom{facePoint.x + outer.x * OUTER_OFFSET, bottom,
                                          facePoint.z + outer.z * OUTER_OFFSET};
                    const Vec3 wantTop{facePoint.x - outer.x * INNER_OFFSET, top,
                                       facePoint.z - outer.z * INNER_OFFSET};
                    Vec3 pBottom{}, pTop{};
                    if (findWalkHeight(chf, wantTop, top - 0.30f, top + 0.30f, top, &pTop) &&
                        findWalkHeight(chf, wantBottom, pTop.y - params.climbMaxHeight,
                                       pTop.y - params.climbMinHeight, bottom, &pBottom)) {
                        const float dy = pTop.y - pBottom.y;
                        const float flat = std::hypot(pTop.x - pBottom.x, pTop.z - pBottom.z);
                        if (dy >= params.climbMinHeight && dy <= params.climbMaxHeight && flat <= 1.8f) {
                            const bool upClear = segmentClearOfBlocks(
                                {pBottom.x, pBottom.y + 0.35f, pBottom.z}, {pBottom.x, pTop.y + 1.60f, pBottom.z},
                                blocks, poses);
                            const bool overEdgeLow = segmentClearOfBlocks(
                                {pBottom.x, pTop.y + 0.35f, pBottom.z}, {pTop.x, pTop.y + 0.35f, pTop.z},
                                blocks, poses);
                            const bool overEdgeHigh = segmentClearOfBlocks(
                                {pBottom.x, pTop.y + 1.55f, pBottom.z}, {pTop.x, pTop.y + 1.55f, pTop.z},
                                blocks, poses);
                            if (upClear && overEdgeLow && overEdgeHigh && !duplicate(pBottom, pTop)) {
                                const Vec3 wallPoint{facePoint.x + outer.x * 0.30f, pBottom.y,
                                                     facePoint.z + outer.z * 0.30f};
                                links.push_back({pBottom, pTop, wallPoint, pTop.y, false});
                            }
                        }
                    }
                }

                // --- Type B: Vault over waist-high obstacle (concrete barrier, low crate/wall) in one motion ---
                if ((ni == 0 || ni == 2) && block.size.y >= params.climbMinHeight && block.size.y <= 1.35f &&
                    2.0f * halfNormal >= 0.15f && 2.0f * halfNormal <= 1.50f) {
                    const Vec3 oppPoint = transformPoint(pose, nl * (-halfNormal) + alongLocal * t);
                    const Vec3 wantA{facePoint.x + outer.x * OUTER_OFFSET, bottom,
                                     facePoint.z + outer.z * OUTER_OFFSET};
                    const Vec3 wantB{oppPoint.x - outer.x * OUTER_OFFSET, bottom,
                                     oppPoint.z - outer.z * OUTER_OFFSET};
                    Vec3 pA{}, pB{};
                    if (findWalkHeight(chf, wantA, top - 1.45f, top - 0.40f, bottom, &pA) &&
                        findWalkHeight(chf, wantB, top - 1.45f, top - 0.40f, bottom, &pB)) {
                        const float maxDy = top - std::min(pA.y, pB.y);
                        const float minDy = top - std::max(pA.y, pB.y);
                        const float flat = std::hypot(pB.x - pA.x, pB.z - pA.z);
                        if (maxDy >= params.climbMinHeight && maxDy <= 1.45f && minDy >= 0.40f && flat <= 2.85f) {
                            const bool clearA = segmentClearOfBlocks(
                                {pA.x, pA.y + 0.35f, pA.z}, {pA.x, top + 1.60f, pA.z}, blocks, poses);
                            const bool clearB = segmentClearOfBlocks(
                                {pB.x, pB.y + 0.35f, pB.z}, {pB.x, top + 1.60f, pB.z}, blocks, poses);
                            const bool clearOverLow = segmentClearOfBlocks(
                                {pA.x, top + 0.25f, pA.z}, {pB.x, top + 0.25f, pB.z}, blocks, poses);
                            const bool clearOverHigh = segmentClearOfBlocks(
                                {pA.x, top + 1.55f, pA.z}, {pB.x, top + 1.55f, pB.z}, blocks, poses);
                            if (clearA && clearB && clearOverLow && clearOverHigh && !duplicate(pA, pB)) {
                                links.push_back({pA, pB, lerp(pA, pB, 0.5f), top, true});
                            }
                        }
                    }
                }
            }
        }
    }
}

} // namespace

struct Navigation::Impl {
    std::unique_ptr<dtNavMesh, NavMeshDeleter> mesh;
    std::unique_ptr<dtNavMeshQuery, QueryDeleter> query;
    std::unique_ptr<dtCrowd, CrowdDeleter> crowd;
    dtQueryFilter filter;
    dtQueryFilter filterOutdoors;      // like filter, but excludes building interiors
    dtQueryFilter filterClimb;         // like filter, also allows FLAG_CLIMB
    dtQueryFilter filterClimbOutdoors; // outdoors + FLAG_CLIMB
    NavParams params;
    int polys = 0;
    std::vector<NavClimbLink> climbLinks;
    static constexpr int MAX_OBSTACLES = 10;
    int obstacles[MAX_OBSTACLES] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1}; // agents representing players
    bool active[MAX_AGENTS] = {};
    float jam[MAX_AGENTS] = {};           // seconds agent has been stuck despite having a target
    float jamPos[MAX_AGENTS][3] = {};     // center of circle the agent hasn't left
    float planTarget[MAX_AGENTS][3] = {}; // target at last full path search
    ClimbState climbs[MAX_AGENTS] = {};
    int nextSide = 0;                     // alternates when both sides are avoided equally
    std::uint8_t unlockedSectorMask = 0;  // bit 0..3: unlocked Operation Fortress outer sectors

    unsigned short lockedSectorFlags() const {
        unsigned short flags = 0;
        for (int s = 0; s < 4; ++s) {
            if ((unlockedSectorMask & static_cast<std::uint8_t>(1u << s)) == 0u) {
                flags = static_cast<unsigned short>(flags | static_cast<unsigned short>(FLAG_SECTOR_0 << s));
            }
        }
        return flags;
    }

    void applySectorFilters() {
        const unsigned short locked = lockedSectorFlags();
        filter.setIncludeFlags(FLAG_WALKABLE);
        filter.setExcludeFlags(static_cast<unsigned short>(FLAG_CLIMB | locked));
        filterOutdoors.setIncludeFlags(FLAG_WALKABLE);
        filterOutdoors.setExcludeFlags(static_cast<unsigned short>(FLAG_BUILDING | FLAG_CLIMB | locked));
        filterClimb.setIncludeFlags(FLAG_WALKABLE | FLAG_CLIMB);
        filterClimb.setExcludeFlags(locked);
        filterClimbOutdoors.setIncludeFlags(FLAG_WALKABLE | FLAG_CLIMB);
        filterClimbOutdoors.setExcludeFlags(static_cast<unsigned short>(FLAG_BUILDING | locked));
        if (crowd) {
            for (int kind = 0; kind < 6; ++kind) {
                dtQueryFilter* f = crowd->getEditableFilter(kind);
                const bool climber = kind >= 4;
                const bool outdoors = kind == 2 || kind == 3;
                f->setIncludeFlags(climber ? (FLAG_WALKABLE | FLAG_CLIMB) : FLAG_WALKABLE);
                f->setExcludeFlags(static_cast<unsigned short>(
                    (outdoors ? FLAG_BUILDING : 0u) | (climber ? 0u : FLAG_CLIMB) | locked));
            }
        }
    }

    bool isObstacle(int id) const {
        for (int o : obstacles) {
            if (o == id) return true;
        }
        return false;
    }

    // Is the walkable surface narrow here (walls on two opposite sides)?
    bool tightAt(dtPolyRef ref, const float* pos) const {
        if (!query || ref == 0) return false;
        float dist = 0.0f, wallPos[3] = {pos[0], pos[1], pos[2]}, normal[3] = {0.0f, 0.0f, 0.0f};
        if (dtStatusFailed(query->findDistanceToWall(ref, pos, TIGHT_WIDTH, &filter, &dist, wallPos, normal))) {
            return false;
        }
        if (dist >= TIGHT_WIDTH - 0.01f) return false; // no wall nearby
        if (dist < 0.01f) return true;                 // right at the edge: treat as tight
        const float reach = TIGHT_WIDTH - dist;
        const float end[3] = {pos[0] + normal[0] * reach, pos[1], pos[2] + normal[2] * reach};
        float t = 0.0f, n[3];
        dtPolyRef rayPolys[16];
        int count = 0;
        if (dtStatusFailed(query->raycast(ref, pos, end, &filter, &t, n, rayPolys, &count, 16))) return false;
        return t < 1.0f;
    }

    dtPolyRef findWithFilter(Vec3 pos, float range, float* point, const dtQueryFilter* f) const {
        if (!query || !f) return 0;
        const float half[3] = {range, SEARCH_HEIGHT, range};
        float center[3];
        toArray(pos, center);
        dtPolyRef ref = 0;
        if (dtStatusFailed(query->findNearestPoly(center, half, f, &ref, point)) || ref == 0) return 0;
        return ref;
    }

    dtPolyRef find(Vec3 pos, float range, float* point, bool outdoors = false, bool withClimbing = false) const {
        const dtQueryFilter* f = withClimbing ? (outdoors ? &filterClimbOutdoors : &filterClimb)
                                              : (outdoors ? &filterOutdoors : &filter);
        return findWithFilter(pos, range, point, f);
    }

    // Starts a smooth climb over off-mesh connection `offMeshRef` for agent `n`.
    bool startClimb(int n, dtCrowdAgent* a, dtPolyRef offMeshRef) {
        dtPolyRef refs[2] = {};
        float startPos[3] = {}, endPos[3] = {};
        if (!a->corridor.moveOverOffmeshConnection(offMeshRef, refs, startPos, endPos, query.get())) return false;
        ClimbState& cl = climbs[n];
        cl.active = true;
        cl.from = toVec(a->npos);
        cl.to = toVec(endPos);
        const dtPolyRef targetPoly = a->corridor.getFirstPoly();
        cl.endRef = (targetPoly != 0 && mesh->getOffMeshConnectionByRef(targetPoly) == nullptr) ? targetPoly : 0;
        cl.hadTarget = a->targetState == DT_CROWDAGENT_TARGET_VALID ||
                       a->targetState == DT_CROWDAGENT_TARGET_REQUESTING ||
                       a->targetState == DT_CROWDAGENT_TARGET_WAITING_FOR_QUEUE ||
                       a->targetState == DT_CROWDAGENT_TARGET_WAITING_FOR_PATH;
        if (cl.hadTarget) cl.target = toVec(a->targetPos);
        cl.time = 0.0f;
        cl.vault = false;
        cl.edgeHeight = std::max(cl.from.y, cl.to.y);
        cl.wall = lerp(cl.from, cl.to, 0.45f);
        if (const dtOffMeshConnection* con = mesh->getOffMeshConnectionByRef(offMeshRef)) {
            if (con->userId < climbLinks.size()) {
                const NavClimbLink& link = climbLinks[con->userId];
                cl.vault = link.vault;
                cl.edgeHeight = link.edgeHeight;
                cl.wall = link.wall;
            }
        }
        const float dy = cl.to.y - cl.from.y;
        cl.up = cl.vault || dy > 0.15f;
        const float flat = std::hypot(cl.to.x - cl.from.x, cl.to.z - cl.from.z);
        if (cl.vault) {
            const float lift = std::max(cl.edgeHeight - std::min(cl.from.y, cl.to.y), 0.5f);
            cl.duration = std::clamp(0.42f + 0.18f * lift + 0.10f * flat, 0.50f, 0.95f);
        } else if (cl.up) {
            cl.duration = std::clamp(0.32f + 0.28f * dy + 0.08f * flat, 0.50f, 1.35f);
        } else {
            cl.duration = std::clamp(0.28f + 0.11f * std::fabs(dy) + 0.08f * flat, 0.35f, 0.72f);
        }
        const float dxWall = cl.to.x - cl.wall.x;
        const float dzWall = cl.to.z - cl.wall.z;
        if (!cl.vault && cl.up && std::hypot(dxWall, dzWall) > 0.05f) {
            cl.direction = std::atan2(dxWall, dzWall);
        } else if (flat > 1.0e-3f) {
            cl.direction = std::atan2(cl.to.x - cl.from.x, cl.to.z - cl.from.z);
        }
        // Pause crowd agent during climb (avoid Detour's default teleport animation).
        a->state = DT_CROWDAGENT_STATE_INVALID;
        a->ncorners = 0;
        a->nneis = 0;
        dtVset(a->vel, 0.0f, 0.0f, 0.0f);
        dtVset(a->dvel, 0.0f, 0.0f, 0.0f);
        dtVset(a->nvel, 0.0f, 0.0f, 0.0f);
        jam[n] = 0.0f;
        return true;
    }

    // Computes agent position during a climb (up close to the wall, then over the edge).
    Vec3 computeClimbPos(const ClimbState& cl, float t) const {
        t = std::clamp(t, 0.0f, 1.0f);
        if (cl.vault) {
            const Vec3 mid = lerp(cl.from, cl.to, 0.5f);
            const float peakY = cl.edgeHeight + 0.05f;
            if (t < 0.5f) {
                const float u = t / 0.5f;
                const float up = smoothstep(u / 0.85f);
                const float across = smoothstep(u);
                return {lerp(cl.from.x, mid.x, across), lerp(cl.from.y, peakY, up), lerp(cl.from.z, mid.z, across)};
            }
            const float u = (t - 0.5f) / 0.5f;
            const float across = smoothstep(u);
            const float down = smoothstep(std::max(0.0f, (u - 0.15f) / 0.85f));
            return {lerp(mid.x, cl.to.x, across), lerp(peakY, cl.to.y, down), lerp(mid.z, cl.to.z, across)};
        }
        if (cl.up) {
            const float toWall = smoothstep(t / 0.24f);
            const float overEdge = smoothstep((t - 0.72f) / 0.28f);
            const float x = lerp(lerp(cl.from.x, cl.wall.x, toWall), cl.to.x, overEdge);
            const float z = lerp(lerp(cl.from.z, cl.wall.z, toWall), cl.to.z, overEdge);
            const float upWall = smoothstep((t - 0.08f) / 0.70f);
            const float upEnd = smoothstep((t - 0.72f) / 0.28f);
            const float yWall = std::max(cl.from.y, cl.to.y - 0.18f);
            const float y = lerp(lerp(cl.from.y, yWall, upWall), cl.to.y, upEnd);
            return {x, y, z};
        }
        const float toEdge = smoothstep(t / 0.38f);
        const float off = smoothstep((t - 0.38f) / 0.62f);
        const float down = smoothstep((t - 0.30f) / 0.70f);
        return {lerp(lerp(cl.from.x, cl.wall.x, toEdge), cl.to.x, off),
                lerp(cl.from.y, cl.to.y, down),
                lerp(lerp(cl.from.z, cl.wall.z, toEdge), cl.to.z, off)};
    }
};

Navigation::Navigation() : impl_(std::make_unique<Impl>()) {
    impl_->filterClimb.setAreaCost(AREA_CLIMB, COST_CLIMB);
    impl_->filterClimb.setAreaCost(AREA_VAULT, COST_VAULT);
    impl_->filterClimbOutdoors.setAreaCost(AREA_CLIMB, COST_CLIMB);
    impl_->filterClimbOutdoors.setAreaCost(AREA_VAULT, COST_VAULT);
    impl_->applySectorFilters();
}

Navigation::~Navigation() = default;

bool Navigation::ready() const {
    return impl_->mesh != nullptr;
}

void Navigation::setUnlockedSectors(std::uint8_t unlockedMask) {
    impl_->unlockedSectorMask = static_cast<std::uint8_t>(unlockedMask & 0x0Fu);
    impl_->applySectorFilters();
}

std::uint8_t Navigation::unlockedSectors() const {
    return impl_->unlockedSectorMask;
}

int Navigation::polyCount() const {
    return impl_->polys;
}

int Navigation::climbLinkCount() const {
    return static_cast<int>(impl_->climbLinks.size());
}

bool Navigation::build(const Map& map, const NavParams& params, std::string* error) {
    return build(map.blocks, params, error, map.climbLinks, map.buildings, map.sectors);
}

bool Navigation::build(const std::vector<Block>& blocks, const NavParams& params, std::string* error,
                       const std::vector<ClimbLink>& stairways, const std::vector<Building>& buildings,
                       const std::vector<SectorDef>& sectors) {
    Impl& i = *impl_;
    i.crowd.reset();
    i.query.reset();
    i.mesh.reset();
    i.polys = 0;
    i.climbLinks.clear();
    for (int& o : i.obstacles) o = -1;
    std::fill(std::begin(i.active), std::end(i.active), false);
    std::fill(std::begin(i.jam), std::end(i.jam), 0.0f);
    for (ClimbState& cl : i.climbs) cl = ClimbState{};
    i.nextSide = 0;
    i.unlockedSectorMask = 0;
    i.params = params;
    auto fail = [&](const char* text) {
        if (error) *error = text;
        i.crowd.reset();
        i.query.reset();
        i.mesh.reset();
        return false;
    };

    // --- Triangles from all boxes (every face points outward) ---
    std::vector<float> verts;
    std::vector<int> tris;
    verts.reserve(blocks.size() * 24);
    tris.reserve(blocks.size() * 36);
    const Vec3 corners[8] = {{-0.5f, -0.5f, -0.5f}, {0.5f, -0.5f, -0.5f}, {0.5f, 0.5f, -0.5f}, {-0.5f, 0.5f, -0.5f},
                             {-0.5f, -0.5f, 0.5f},  {0.5f, -0.5f, 0.5f},  {0.5f, 0.5f, 0.5f},  {-0.5f, 0.5f, 0.5f}};
    const int faces[6][4] = {{0, 1, 2, 3}, {5, 4, 7, 6}, {4, 0, 3, 7}, {1, 5, 6, 2}, {3, 2, 6, 7}, {4, 5, 1, 0}};
    for (const Block& block : blocks) {
        const Mat4 pose = block.modelMatrix();
        const Vec3 center = transformPoint(pose, {0.0f, 0.0f, 0.0f});
        const int base = static_cast<int>(verts.size() / 3);
        Vec3 world[8];
        for (int e = 0; e < 8; ++e) {
            world[e] = transformPoint(pose, corners[e]);
            verts.push_back(world[e].x);
            verts.push_back(world[e].y);
            verts.push_back(world[e].z);
        }
        for (const auto& face : faces) {
            const Vec3 a = world[face[0]], b = world[face[1]], c = world[face[2]], d = world[face[3]];
            const Vec3 outward = (a + b + c + d) * 0.25f - center;
            const bool flip = dot(cross(b - a, c - a), outward) < 0.0f;
            const int q[4] = {face[0], face[1], face[2], face[3]};
            const int t[2][3] = {{q[0], q[1], q[2]}, {q[0], q[2], q[3]}};
            for (const auto& tri : t) {
                tris.push_back(base + tri[0]);
                tris.push_back(base + (flip ? tri[2] : tri[1]));
                tris.push_back(base + (flip ? tri[1] : tri[2]));
            }
        }
    }
    const int vertCount = static_cast<int>(verts.size() / 3);
    const int triCount = static_cast<int>(tris.size() / 3);
    if (triCount == 0) return fail("The map has no blocks.");

    // --- Recast: build walkable surface ---
    rcConfig cfg{};
    cfg.cs = params.radius >= 1.2f ? 0.25f : 0.2f;
    cfg.ch = params.radius >= 1.2f ? 0.2f : 0.1f;
    cfg.walkableSlopeAngle = params.maxSlopeDeg;
    cfg.walkableHeight = static_cast<int>(std::ceil(params.height / cfg.ch));
    cfg.walkableClimb = static_cast<int>(std::floor(params.stepHeight / cfg.ch));
    cfg.walkableRadius = static_cast<int>(std::ceil(params.radius / cfg.cs));
    cfg.maxEdgeLen = static_cast<int>(12.0f / cfg.cs);
    cfg.maxSimplificationError = 1.3f;
    cfg.minRegionArea = 6 * 6;
    cfg.mergeRegionArea = 20 * 20;
    cfg.maxVertsPerPoly = 6;
    cfg.detailSampleDist = 6.0f * cfg.cs;
    cfg.detailSampleMaxError = 1.0f * cfg.ch;
    rcCalcBounds(verts.data(), vertCount, cfg.bmin, cfg.bmax);
    rcCalcGridSize(cfg.bmin, cfg.bmax, cfg.cs, &cfg.width, &cfg.height);

    SilentContext ctx;
    rcHeightfield* hf = rcAllocHeightfield();
    rcCompactHeightfield* chf = rcAllocCompactHeightfield();
    rcContourSet* cset = rcAllocContourSet();
    rcPolyMesh* pmesh = rcAllocPolyMesh();
    rcPolyMeshDetail* dmesh = rcAllocPolyMeshDetail();
    auto cleanup = [&]() {
        rcFreeHeightField(hf);
        rcFreeCompactHeightfield(chf);
        rcFreeContourSet(cset);
        rcFreePolyMesh(pmesh);
        rcFreePolyMeshDetail(dmesh);
    };
    std::vector<unsigned char> areas(static_cast<std::size_t>(triCount), 0);
    bool ok = hf && chf && cset && pmesh && dmesh &&
              rcCreateHeightfield(&ctx, *hf, cfg.width, cfg.height, cfg.bmin, cfg.bmax, cfg.cs, cfg.ch);
    if (ok) {
        rcMarkWalkableTriangles(&ctx, cfg.walkableSlopeAngle, verts.data(), vertCount, tris.data(),
                                triCount, areas.data());
        ok = rcRasterizeTriangles(&ctx, verts.data(), vertCount, tris.data(), areas.data(), triCount,
                                  *hf, cfg.walkableClimb);
    }
    if (ok) {
        rcFilterLowHangingWalkableObstacles(&ctx, cfg.walkableClimb, *hf);
        rcFilterLedgeSpans(&ctx, cfg.walkableHeight, cfg.walkableClimb, *hf);
        rcFilterWalkableLowHeightSpans(&ctx, cfg.walkableHeight, *hf);
        ok = rcBuildCompactHeightfield(&ctx, cfg.walkableHeight, cfg.walkableClimb, *hf, *chf) &&
             rcErodeWalkableArea(&ctx, cfg.walkableRadius, *chf);
        if (ok) {
            for (const ClimbLink& s : stairways) {
                float from[3], to[3];
                toArray(s.from, from);
                toArray(s.to, to);
                rcMarkBoxArea(&ctx, from, to, s.side == 2 ? AREA_SIDE_2 : AREA_SIDE_1, *chf);
            }
        }
        ok = ok && rcBuildDistanceField(&ctx, *chf) &&
             rcBuildRegions(&ctx, *chf, 0, cfg.minRegionArea, cfg.mergeRegionArea) &&
             rcBuildContours(&ctx, *chf, cfg.maxSimplificationError, cfg.maxEdgeLen, *cset) &&
             rcBuildPolyMesh(&ctx, *cset, cfg.maxVertsPerPoly, *pmesh) &&
             rcBuildPolyMeshDetail(&ctx, *pmesh, *chf, cfg.detailSampleDist, cfg.detailSampleMaxError,
                                   *dmesh);
    }
    if (!ok || pmesh->npolys == 0) {
        cleanup();
        return fail("Could not build walkable navmesh from the map.");
    }
    for (int p = 0; p < pmesh->npolys; ++p) {
        pmesh->flags[p] = pmesh->areas[p] != RC_NULL_AREA ? FLAG_WALKABLE : 0;
        if (pmesh->flags[p] == 0 || (buildings.empty() && sectors.empty())) continue;
        const unsigned short* polyVerts = &pmesh->polys[static_cast<std::size_t>(p) * pmesh->nvp * 2];
        Vec3 center{};
        int count = 0;
        for (int e = 0; e < pmesh->nvp && polyVerts[e] != RC_MESH_NULL_IDX; ++e) {
            const unsigned short* v = &pmesh->verts[static_cast<std::size_t>(polyVerts[e]) * 3];
            center.x += pmesh->bmin[0] + static_cast<float>(v[0]) * pmesh->cs;
            center.z += pmesh->bmin[2] + static_cast<float>(v[2]) * pmesh->cs;
            ++count;
        }
        if (count == 0) continue;
        center.x /= static_cast<float>(count);
        center.z /= static_cast<float>(count);
        const float bldgMargin = params.radius >= 1.0f ? params.radius * 0.5f : 0.0f;
        for (const Building& bldg : buildings) {
            if (center.x >= bldg.x0 - bldgMargin && center.x <= bldg.x1 + bldgMargin &&
                center.z >= bldg.z0 - bldgMargin && center.z <= bldg.z1 + bldgMargin) {
                pmesh->flags[p] = static_cast<unsigned short>(pmesh->flags[p] | FLAG_BUILDING);
            }
        }
        for (const SectorDef& sec : sectors) {
            if (sec.id >= 0 && sec.id < 4 && sec.containsXZ(center)) {
                pmesh->flags[p] =
                    static_cast<unsigned short>(pmesh->flags[p] | static_cast<unsigned short>(FLAG_SECTOR_0 << sec.id));
            }
        }
    }

    // --- Off-mesh climb links from blocks + compact heightfield ---
    generateClimbLinks(blocks, *chf, params, i.climbLinks);
    std::vector<float> offVerts;
    std::vector<float> offRad;
    std::vector<unsigned short> offFlags;
    std::vector<unsigned char> offAreas;
    std::vector<unsigned char> offDir;
    std::vector<unsigned int> offUserId;
    offVerts.reserve(i.climbLinks.size() * 6);
    offRad.reserve(i.climbLinks.size());
    offFlags.reserve(i.climbLinks.size());
    offAreas.reserve(i.climbLinks.size());
    offDir.reserve(i.climbLinks.size());
    offUserId.reserve(i.climbLinks.size());
    for (std::size_t idx = 0; idx < i.climbLinks.size(); ++idx) {
        const NavClimbLink& link = i.climbLinks[idx];
        offVerts.push_back(link.a.x);
        offVerts.push_back(link.a.y);
        offVerts.push_back(link.a.z);
        offVerts.push_back(link.b.x);
        offVerts.push_back(link.b.y);
        offVerts.push_back(link.b.z);
        offRad.push_back(0.60f);
        unsigned short linkFlags = FLAG_CLIMB;
        for (const SectorDef& sec : sectors) {
            if (sec.id >= 0 && sec.id < 4 && (sec.containsXZ(link.a) || sec.containsXZ(link.b))) {
                linkFlags = static_cast<unsigned short>(linkFlags | static_cast<unsigned short>(FLAG_SECTOR_0 << sec.id));
            }
        }
        offFlags.push_back(linkFlags);
        offAreas.push_back(link.vault ? AREA_VAULT : AREA_CLIMB);
        offDir.push_back(DT_OFFMESH_CON_BIDIR);
        offUserId.push_back(static_cast<unsigned int>(idx));
    }

    // --- Detour: navmesh data ---
    dtNavMeshCreateParams p{};
    p.verts = pmesh->verts;
    p.vertCount = pmesh->nverts;
    p.polys = pmesh->polys;
    p.polyAreas = pmesh->areas;
    p.polyFlags = pmesh->flags;
    p.polyCount = pmesh->npolys;
    p.nvp = pmesh->nvp;
    p.detailMeshes = dmesh->meshes;
    p.detailVerts = dmesh->verts;
    p.detailVertsCount = dmesh->nverts;
    p.detailTris = dmesh->tris;
    p.detailTriCount = dmesh->ntris;
    if (!i.climbLinks.empty()) {
        p.offMeshConVerts = offVerts.data();
        p.offMeshConRad = offRad.data();
        p.offMeshConFlags = offFlags.data();
        p.offMeshConAreas = offAreas.data();
        p.offMeshConDir = offDir.data();
        p.offMeshConUserID = offUserId.data();
        p.offMeshConCount = static_cast<int>(i.climbLinks.size());
    }
    p.walkableHeight = params.height;
    p.walkableRadius = params.radius;
    p.walkableClimb = params.stepHeight;
    rcVcopy(p.bmin, pmesh->bmin);
    rcVcopy(p.bmax, pmesh->bmax);
    p.cs = cfg.cs;
    p.ch = cfg.ch;
    p.buildBvTree = true;
    unsigned char* data = nullptr;
    int dataSize = 0;
    ok = dtCreateNavMeshData(&p, &data, &dataSize);
    i.polys = pmesh->npolys;
    cleanup();
    if (!ok) return fail("Failed to create navmesh data.");

    i.mesh.reset(dtAllocNavMesh());
    if (!i.mesh || dtStatusFailed(i.mesh->init(data, dataSize, DT_TILE_FREE_DATA))) {
        if (!i.mesh) dtFree(data);
        return fail("Failed to initialize navmesh.");
    }
    i.query.reset(dtAllocNavMeshQuery());
    if (!i.query || dtStatusFailed(i.query->init(i.mesh.get(), 4096))) {
        return fail("Failed to initialize navmesh query.");
    }
    i.crowd.reset(dtAllocCrowd());
    const float maxAgentRadius = std::max(0.6f, params.radius + 0.1f);
    if (!i.crowd || !i.crowd->init(MAX_AGENTS, maxAgentRadius, i.mesh.get())) {
        return fail("Failed to initialize crowd.");
    }
    dtObstacleAvoidanceParams avoid;
    std::memcpy(&avoid, i.crowd->getObstacleAvoidanceParams(0), sizeof(avoid));
    avoid.velBias = 0.5f;
    avoid.adaptiveDivs = 7;
    avoid.adaptiveRings = 2;
    avoid.adaptiveDepth = 3;
    i.crowd->setObstacleAvoidanceParams(0, &avoid);
    // Six agent filter types (paired by stairway side 1/2):
    //   0/1: normal non-climbers (Armored, Juggernaut, Grenadier, Shield)
    //   2/3: outdoors-only non-climbers (Sniper)
    //   4/5: mantling-capable enemies (Rusher, Soldier, Infiltrator, Bomber)
    for (int kind = 0; kind < 6; ++kind) {
        dtQueryFilter* f = i.crowd->getEditableFilter(kind);
        const bool climber = kind >= 4;
        f->setAreaCost(kind % 2 == 0 ? AREA_SIDE_1 : AREA_SIDE_2, COST_AVOIDED);
        if (climber) {
            f->setAreaCost(AREA_CLIMB, COST_CLIMB);
            f->setAreaCost(AREA_VAULT, COST_VAULT);
        }
    }
    i.applySectorFilters();
    return true;
}

int Navigation::removeIslands(Vec3 seed) {
    Impl& i = *impl_;
    if (!i.mesh) return 0;
    dtQueryFilter seedFilter;
    seedFilter.setIncludeFlags(FLAG_WALKABLE);
    seedFilter.setExcludeFlags(FLAG_CLIMB);
    float point[3];
    const dtPolyRef start = i.findWithFilter(seed, 3.0f, point, &seedFilter);
    if (start == 0) return 0;
    const dtNavMesh& mesh = *i.mesh;
    const dtMeshTile* tile = mesh.getTile(0);
    if (!tile || !tile->header) return 0;
    const dtPolyRef base = mesh.getPolyRefBase(tile);
    const int count = tile->header->polyCount;

    // Pass 1: Polygons reachable on foot (without off-mesh climb links).
    std::vector<char> onFoot(static_cast<std::size_t>(count), 0);
    std::vector<dtPolyRef> open{start};
    onFoot[static_cast<std::size_t>(start - base)] = 1;
    while (!open.empty()) {
        const dtPolyRef ref = open.back();
        open.pop_back();
        const dtPoly& poly = tile->polys[ref - base];
        for (unsigned int k = poly.firstLink; k != DT_NULL_LINK; k = tile->links[k].next) {
            const dtPolyRef neighbor = tile->links[k].ref;
            if (neighbor == 0 || neighbor < base || neighbor - base >= static_cast<dtPolyRef>(count)) continue;
            const dtPoly& np = tile->polys[neighbor - base];
            if (np.getType() == DT_POLYTYPE_OFFMESH_CONNECTION || (np.flags & FLAG_CLIMB) != 0) continue;
            char& marked = onFoot[static_cast<std::size_t>(neighbor - base)];
            if (marked) continue;
            marked = 1;
            open.push_back(neighbor);
        }
    }

    // Pass 2: Flood from all on-foot polygons across climb links (container roofs, dumpsters, etc.).
    std::vector<char> withClimb = onFoot;
    for (int p = 0; p < count; ++p) {
        if (onFoot[static_cast<std::size_t>(p)]) open.push_back(base | static_cast<dtPolyRef>(p));
    }
    while (!open.empty()) {
        const dtPolyRef ref = open.back();
        open.pop_back();
        const dtPoly& poly = tile->polys[ref - base];
        for (unsigned int k = poly.firstLink; k != DT_NULL_LINK; k = tile->links[k].next) {
            const dtPolyRef neighbor = tile->links[k].ref;
            if (neighbor == 0 || neighbor < base || neighbor - base >= static_cast<dtPolyRef>(count)) continue;
            char& marked = withClimb[static_cast<std::size_t>(neighbor - base)];
            if (marked) continue;
            marked = 1;
            open.push_back(neighbor);
        }
    }

    int remaining = 0;
    for (int p = 0; p < count; ++p) {
        const dtPolyRef ref = base | static_cast<dtPolyRef>(p);
        if (onFoot[static_cast<std::size_t>(p)]) {
            ++remaining;
        } else if (withClimb[static_cast<std::size_t>(p)]) {
            const unsigned short preserve =
                static_cast<unsigned short>(tile->polys[p].flags & (FLAG_BUILDING | FLAG_ALL_SECTORS));
            i.mesh->setPolyFlags(ref, static_cast<unsigned short>(FLAG_CLIMB | preserve));
        } else {
            i.mesh->setPolyFlags(ref, 0);
        }
    }
    i.polys = remaining;
    return remaining;
}

std::optional<Vec3> Navigation::nearestPoint(Vec3 pos, float range, bool withClimbing, bool avoidBuildings) const {
    float point[3];
    if (impl_->find(pos, range, point, avoidBuildings, withClimbing) == 0) return std::nullopt;
    if (std::hypot(point[0] - pos.x, point[2] - pos.z) > range * 1.01f + 0.01f) return std::nullopt;
    return toVec(point);
}

std::vector<Vec3> Navigation::findPath(Vec3 from, Vec3 to, bool avoidBuildings, bool withClimbing) const {
    const Impl& i = *impl_;
    std::vector<Vec3> result;
    float start[3], goal[3];
    const dtQueryFilter* filter = withClimbing ? (avoidBuildings ? &i.filterClimbOutdoors : &i.filterClimb)
                                               : (avoidBuildings ? &i.filterOutdoors : &i.filter);
    const dtPolyRef a = i.find(from, 2.0f, start, avoidBuildings, withClimbing);
    const dtPolyRef b = i.find(to, 2.0f, goal, avoidBuildings, withClimbing);
    if (a == 0 || b == 0) return result;
    dtPolyRef polys[MAX_PATH];
    int count = 0;
    if (dtStatusFailed(i.query->findPath(a, b, start, goal, filter, polys, &count, MAX_PATH)) || count == 0) {
        return result;
    }
    if (polys[count - 1] != b) return result;
    float corners[MAX_PATH * 3];
    int cornerCount = 0;
    if (dtStatusFailed(i.query->findStraightPath(start, goal, polys, count, corners, nullptr, nullptr, &cornerCount,
                                                 MAX_PATH))) {
        return result;
    }
    for (int e = 0; e < cornerCount; ++e) result.push_back(toVec(&corners[e * 3]));
    return result;
}

float Navigation::pathLength(Vec3 from, Vec3 to) const {
    const std::vector<Vec3> p = findPath(from, to);
    if (p.empty()) return -1.0f;
    float sum = 0.0f;
    for (std::size_t e = 1; e < p.size(); ++e) sum += length(p[e] - p[e - 1]);
    return sum;
}

std::optional<Vec3> Navigation::randomPoint(Vec3 center, float radius, Random& rng) const {
    const Impl& i = *impl_;
    float start[3];
    const dtPolyRef ref = i.find(center, 4.0f, start);
    if (ref == 0) return std::nullopt;
    currentRandom = &rng;
    dtPolyRef targetRef = 0;
    float point[3];
    const dtStatus status = i.query->findRandomPointAroundCircle(ref, start, radius, &i.filter, rngUnit, &targetRef,
                                                                 point);
    currentRandom = nullptr;
    if (dtStatusFailed(status) || targetRef == 0) return std::nullopt;
    return toVec(point);
}

std::optional<Vec3> Navigation::randomPointOnMap(Random& rng, bool avoidBuildings) const {
    const Impl& i = *impl_;
    if (!i.query) return std::nullopt;
    const dtQueryFilter* f = avoidBuildings ? &i.filterOutdoors : &i.filter;
    currentRandom = &rng;
    dtPolyRef targetRef = 0;
    float point[3];
    const dtStatus status = i.query->findRandomPoint(f, rngUnit, &targetRef, point);
    currentRandom = nullptr;
    if (dtStatusFailed(status) || targetRef == 0) return std::nullopt;
    return toVec(point);
}

bool Navigation::isLineClear(Vec3 a, Vec3 b) const {
    const Impl& i = *impl_;
    float start[3], goal[3];
    const dtPolyRef ref = i.find(a, 1.0f, start);
    if (ref == 0) return false;
    toArray(b, goal);
    float t = 0.0f;
    float normal[3];
    dtPolyRef polys[64];
    int count = 0;
    if (dtStatusFailed(i.query->raycast(ref, start, goal, &i.filter, &t, normal, polys, &count, 64))) return false;
    return t >= 1.0f;
}

int Navigation::addAgent(Vec3 pos, float speed, bool avoidBuildings, bool canClimb) {
    Impl& i = *impl_;
    if (!i.crowd) return -1;
    const float searchRange = std::max(3.0f, i.params.radius + 2.0f);
    const bool forceOutdoors = avoidBuildings && i.params.radius >= 1.0f;
    float point[3];
    const dtPolyRef startRef = i.find(pos, searchRange, point, forceOutdoors, canClimb);
    if (startRef == 0) toArray(pos, point);
    unsigned short startFlags = 0;
    if (!forceOutdoors && startRef != 0 && dtStatusSucceed(i.mesh->getPolyFlags(startRef, &startFlags)) &&
        (startFlags & FLAG_BUILDING) != 0) {
        avoidBuildings = false;
    }
    dtCrowdAgentParams p{};
    p.radius = i.params.radius + 0.05f;
    p.height = i.params.height;
    p.maxAcceleration = 14.0f;
    p.maxSpeed = speed;
    p.collisionQueryRange = p.radius * 12.0f;
    p.pathOptimizationRange = p.radius * 30.0f;
    p.updateFlags = DT_CROWD_ANTICIPATE_TURNS | DT_CROWD_OPTIMIZE_VIS | DT_CROWD_OPTIMIZE_TOPO |
                    DT_CROWD_OBSTACLE_AVOIDANCE | DT_CROWD_SEPARATION;
    p.obstacleAvoidanceType = 0;
    int kinds[2] = {0, 0};
    for (int n = 0; n < MAX_AGENTS; ++n) {
        if (i.active[n] && !i.isObstacle(n)) ++kinds[i.crowd->getAgent(n)->params.queryFilterType % 2 == 1 ? 1 : 0];
    }
    const int kind = kinds[0] < kinds[1] ? 0 : (kinds[1] < kinds[0] ? 1 : i.nextSide);
    if (kinds[0] == kinds[1]) i.nextSide = 1 - i.nextSide;
    const int baseFilter = (canClimb && !avoidBuildings) ? 4 : (avoidBuildings ? 2 : 0);
    p.queryFilterType = static_cast<unsigned char>(kind + baseFilter);
    p.separationWeight = SEPARATION_WEIGHT;
    const int id = i.crowd->addAgent(point, &p);
    if (id >= 0 && id < MAX_AGENTS) {
        i.active[id] = true;
        i.jam[id] = 0.0f;
        i.climbs[id] = ClimbState{};
        dtVcopy(i.jamPos[id], point);
        dtVcopy(i.planTarget[id], point);
        if (startRef != 0) {
            dtCrowdAgent* a = i.crowd->getEditableAgent(id);
            if (a->state == DT_CROWDAGENT_STATE_INVALID) {
                dtVcopy(a->npos, point);
                a->corridor.reset(startRef, point);
                a->boundary.reset();
                a->state = DT_CROWDAGENT_STATE_WALKING;
            }
        }
    }
    return id;
}

void Navigation::removeAgent(int id) {
    Impl& i = *impl_;
    if (!i.crowd || id < 0 || id >= MAX_AGENTS || !i.active[id]) return;
    i.crowd->removeAgent(id);
    i.active[id] = false;
    i.climbs[id] = ClimbState{};
}

bool Navigation::setTarget(int id, Vec3 target) {
    Impl& i = *impl_;
    if (!i.crowd || id < 0 || id >= MAX_AGENTS || !i.active[id]) return false;
    if (i.climbs[id].active) {
        i.climbs[id].target = target;
        i.climbs[id].hadTarget = true;
        return true;
    }
    dtCrowdAgent* a = i.crowd->getEditableAgent(id);
    const dtQueryFilter* agentFilter = i.crowd->getFilter(a->params.queryFilterType);
    float point[3];
    const dtPolyRef ref = i.findWithFilter(target, 3.0f, point, agentFilter);
    if (ref == 0) return false;
    const bool hasOrSeeking = a->targetState == DT_CROWDAGENT_TARGET_VALID ||
                              a->targetState == DT_CROWDAGENT_TARGET_REQUESTING ||
                              a->targetState == DT_CROWDAGENT_TARGET_WAITING_FOR_QUEUE ||
                              a->targetState == DT_CROWDAGENT_TARGET_WAITING_FOR_PATH;
    if (hasOrSeeking && a->targetRef == ref && dtVdistSqr(a->targetPos, point) < 0.2f * 0.2f) return true;
    if (a->targetState == DT_CROWDAGENT_TARGET_VALID && !a->partial) {
        const float moving = dtVdist(i.planTarget[id], point);
        const float dist = dtVdist(a->npos, point);
        if (dtVdistSqr(a->targetPos, point) < 3.0f * 3.0f && moving < std::max(2.0f, 0.25f * dist)) {
            if (a->corridor.moveTargetPosition(point, i.query.get(), agentFilter) && a->corridor.getLastPoly() == ref &&
                dtVdist2DSqr(a->corridor.getTarget(), point) < 0.1f * 0.1f) {
                a->targetRef = ref;
                dtVcopy(a->targetPos, point);
                return true;
            }
        }
    }
    toArray(toVec(point), i.planTarget[id]);
    return i.crowd->requestMoveTarget(id, ref, point);
}

void Navigation::stopAgent(int id) {
    Impl& i = *impl_;
    if (!i.crowd || id < 0 || id >= MAX_AGENTS || !i.active[id]) return;
    if (i.climbs[id].active) {
        i.climbs[id].hadTarget = false;
        return;
    }
    i.crowd->resetMoveTarget(id);
    const float zero[3] = {0.0f, 0.0f, 0.0f};
    i.crowd->requestMoveVelocity(id, zero);
}

void Navigation::setSpeed(int id, float speed) {
    Impl& i = *impl_;
    if (!i.crowd || id < 0 || id >= MAX_AGENTS || !i.active[id]) return;
    const dtCrowdAgent* a = i.crowd->getAgent(id);
    if (!a || a->params.maxSpeed == speed) return;
    dtCrowdAgentParams p = a->params;
    p.maxSpeed = speed;
    i.crowd->updateAgentParameters(id, &p);
}

void Navigation::teleportAgent(int id, Vec3 pos) {
    Impl& i = *impl_;
    if (!i.crowd || id < 0 || id >= MAX_AGENTS || !i.active[id]) return;
    i.climbs[id] = ClimbState{};
    dtCrowdAgent* a = i.crowd->getEditableAgent(id);
    const dtQueryFilter* agentFilter = i.crowd->getFilter(a->params.queryFilterType);
    float point[3];
    const float searchRange = std::max(3.0f, i.params.radius + 2.0f);
    const dtPolyRef ref = i.findWithFilter(pos, searchRange, point, agentFilter);
    if (ref == 0) return;
    dtVcopy(a->npos, point);
    dtVset(a->vel, 0.0f, 0.0f, 0.0f);
    dtVset(a->dvel, 0.0f, 0.0f, 0.0f);
    dtVset(a->nvel, 0.0f, 0.0f, 0.0f);
    a->corridor.reset(ref, point);
    a->boundary.reset();
    a->topologyOptTime = 0.0f;
    a->state = DT_CROWDAGENT_STATE_WALKING;
    i.crowd->resetMoveTarget(id);
}

void Navigation::setObstacle(Vec3 pos, Vec3 vel, bool active) {
    setObstacleAtSlot(0, pos, vel, active);
}

void Navigation::setObstacleAtSlot(int slot, Vec3 pos, Vec3 vel, bool active) {
    Impl& i = *impl_;
    if (!i.crowd || slot < 0 || slot >= Impl::MAX_OBSTACLES) return;
    int& obstacle = i.obstacles[slot];
    float point[3];
    const dtPolyRef ref = active ? i.find(pos, 0.6f, point, false, true) : 0;
    if (ref == 0) {
        if (obstacle >= 0) {
            i.crowd->removeAgent(obstacle);
            i.active[obstacle] = false;
            obstacle = -1;
        }
        return;
    }
    if (obstacle < 0) {
        dtCrowdAgentParams p{};
        p.radius = 0.45f;
        p.height = 1.8f;
        p.maxAcceleration = 100.0f;
        p.maxSpeed = 0.0f;
        p.collisionQueryRange = 2.0f;
        p.pathOptimizationRange = 1.0f;
        p.updateFlags = 0;
        p.separationWeight = 0.0f;
        obstacle = i.crowd->addAgent(point, &p);
        if (obstacle < 0) return;
        i.active[obstacle] = true;
    }
    dtCrowdAgent* a = i.crowd->getEditableAgent(obstacle);
    dtVcopy(a->npos, point);
    a->corridor.reset(ref, point);
    a->vel[0] = vel.x;
    a->vel[1] = 0.0f;
    a->vel[2] = vel.z;
    dtVcopy(a->nvel, a->vel);
    dtVcopy(a->dvel, a->vel);
}

void Navigation::step(float dt) {
    Impl& i = *impl_;
    if (!i.crowd) return;

    // 1. Intercept off-mesh climb links before dtCrowd::update starts its fast linear animation.
    for (int n = 0; n < MAX_AGENTS; ++n) {
        if (!i.active[n] || i.isObstacle(n) || i.climbs[n].active) continue;
        dtCrowdAgent* a = i.crowd->getEditableAgent(n);
        if (a->state != DT_CROWDAGENT_STATE_WALKING) continue;
        if (a->targetState == DT_CROWDAGENT_TARGET_NONE || a->targetState == DT_CROWDAGENT_TARGET_VELOCITY) continue;
        const float trigger = a->params.radius * 2.65f;
        dtPolyRef offMeshRef = 0;
        if (a->ncorners > 0 && (a->cornerFlags[a->ncorners - 1] & DT_STRAIGHTPATH_OFFMESH_CONNECTION) != 0) {
            const float* corner = &a->cornerVerts[(a->ncorners - 1) * 3];
            if (dtVdist2DSqr(a->npos, corner) <= trigger * trigger) {
                offMeshRef = a->cornerPolys[a->ncorners - 1];
            }
        } else if (a->corridor.getPathCount() >= 2) {
            const dtPolyRef next = a->corridor.getPath()[1];
            if (const dtOffMeshConnection* con = i.mesh->getOffMeshConnectionByRef(next)) {
                const float d0 = dtVdist2DSqr(a->npos, &con->pos[0]);
                const float d1 = dtVdist2DSqr(a->npos, &con->pos[3]);
                if (std::min(d0, d1) <= trigger * trigger) offMeshRef = next;
            }
        }
        if (offMeshRef != 0) i.startClimb(n, a, offMeshRef);
    }

    // Keep player obstacles fixed during crowd update.
    float obsPos[Impl::MAX_OBSTACLES][3] = {};
    bool hasObs[Impl::MAX_OBSTACLES] = {};
    for (int p = 0; p < Impl::MAX_OBSTACLES; ++p) {
        if (i.obstacles[p] >= 0) {
            hasObs[p] = true;
            dtVcopy(obsPos[p], i.crowd->getAgent(i.obstacles[p])->npos);
        }
    }
    i.crowd->update(dt, nullptr);
    for (int p = 0; p < Impl::MAX_OBSTACLES; ++p) {
        if (hasObs[p]) {
            dtCrowdAgent* a = i.crowd->getEditableAgent(i.obstacles[p]);
            dtVcopy(a->npos, obsPos[p]);
        }
    }

    // 2. Advance active climbs deterministically.
    for (int n = 0; n < MAX_AGENTS; ++n) {
        if (!i.active[n] || !i.climbs[n].active) continue;
        ClimbState& cl = i.climbs[n];
        dtCrowdAgent* a = i.crowd->getEditableAgent(n);
        const Vec3 prev = toVec(a->npos);
        cl.time += dt;
        const float t = cl.duration > 1.0e-4f ? std::min(cl.time / cl.duration, 1.0f) : 1.0f;
        const Vec3 next = i.computeClimbPos(cl, t);
        toArray(next, a->npos);
        if (dt > 1.0e-6f) {
            const Vec3 v = (next - prev) * (1.0f / dt);
            toArray(v, a->vel);
        } else {
            dtVset(a->vel, 0.0f, 0.0f, 0.0f);
        }
        dtVset(a->dvel, 0.0f, 0.0f, 0.0f);
        dtVset(a->nvel, 0.0f, 0.0f, 0.0f);
        i.jam[n] = 0.0f;
        dtVcopy(i.jamPos[n], a->npos);
        if (t >= 1.0f) {
            const bool hadTarget = cl.hadTarget;
            const Vec3 target = cl.target;
            const dtPolyRef endRef = cl.endRef;
            const Vec3 endPos = cl.to;
            cl = ClimbState{};
            float point[3];
            toArray(endPos, point);
            dtPolyRef ref = endRef;
            const dtQueryFilter* agentFilter = i.crowd->getFilter(a->params.queryFilterType);
            if (ref == 0 || !i.query->isValidPolyRef(ref, agentFilter)) {
                ref = i.findWithFilter(endPos, 1.5f, point, agentFilter);
            }
            dtVcopy(a->npos, point);
            dtVset(a->vel, 0.0f, 0.0f, 0.0f);
            dtVset(a->dvel, 0.0f, 0.0f, 0.0f);
            dtVset(a->nvel, 0.0f, 0.0f, 0.0f);
            if (ref != 0) {
                a->corridor.reset(ref, point);
                a->boundary.reset();
                a->topologyOptTime = 0.0f;
                a->ncorners = 0;
                a->nneis = 0;
                a->state = DT_CROWDAGENT_STATE_WALKING;
                i.crowd->resetMoveTarget(n);
                if (hadTarget) setTarget(n, target);
            }
        }
    }

    // Track jam time: agent has a target but doesn't leave a circle of JAM_RADIUS.
    for (int n = 0; n < MAX_AGENTS; ++n) {
        if (!i.active[n] || i.climbs[n].active) continue;
        const dtCrowdAgent* a = i.crowd->getAgent(n);
        const bool wantsToMove = a->targetState != DT_CROWDAGENT_TARGET_NONE &&
                                 a->targetState != DT_CROWDAGENT_TARGET_FAILED &&
                                 a->targetState != DT_CROWDAGENT_TARGET_VELOCITY;
        if (!wantsToMove || dtVdist2DSqr(a->npos, i.jamPos[n]) > JAM_RADIUS * JAM_RADIUS) {
            dtVcopy(i.jamPos[n], a->npos);
            i.jam[n] = 0.0f;
        } else {
            i.jam[n] += dt;
        }
    }
}

Vec3 Navigation::position(int id) const {
    const Impl& i = *impl_;
    if (!i.crowd || id < 0 || id >= MAX_AGENTS || !i.active[id]) return {};
    return toVec(i.crowd->getAgent(id)->npos);
}

Vec3 Navigation::velocity(int id) const {
    const Impl& i = *impl_;
    if (!i.crowd || id < 0 || id >= MAX_AGENTS || !i.active[id]) return {};
    return toVec(i.crowd->getAgent(id)->vel);
}

bool Navigation::isClimbing(int id) const {
    const Impl& i = *impl_;
    if (id < 0 || id >= MAX_AGENTS || !i.active[id]) return false;
    return i.climbs[id].active;
}

float Navigation::climbDirection(int id) const {
    const Impl& i = *impl_;
    if (id < 0 || id >= MAX_AGENTS || !i.active[id] || !i.climbs[id].active) return 0.0f;
    return i.climbs[id].direction;
}

bool Navigation::isClimbingUp(int id) const {
    const Impl& i = *impl_;
    if (id < 0 || id >= MAX_AGENTS || !i.active[id] || !i.climbs[id].active) return false;
    return i.climbs[id].up;
}

bool Navigation::isMoving(int id) const {
    const Impl& i = *impl_;
    if (!i.crowd || id < 0 || id >= MAX_AGENTS || !i.active[id]) return false;
    if (i.climbs[id].active) return true;
    const dtCrowdAgent* a = i.crowd->getAgent(id);
    if (a->targetState == DT_CROWDAGENT_TARGET_NONE || a->targetState == DT_CROWDAGENT_TARGET_VELOCITY) return false;
    if (a->targetState == DT_CROWDAGENT_TARGET_FAILED) return false;
    if (a->targetState != DT_CROWDAGENT_TARGET_VALID) return true;
    const float* target = a->corridor.getTarget();
    const float dx = target[0] - a->npos[0], dz = target[2] - a->npos[2];
    const float dist2 = dx * dx + dz * dz;
    if (dist2 <= 0.25f * 0.25f) return false;
    if (dist2 < 3.0f * 3.0f && std::fabs(target[1] - a->npos[1]) < 1.0f && i.jam[id] > 0.8f) return false;
    return true;
}

bool Navigation::isTight(int id) const {
    const Impl& i = *impl_;
    if (!i.crowd || id < 0 || id >= MAX_AGENTS || !i.active[id]) return false;
    const dtCrowdAgent* a = i.crowd->getAgent(id);
    const dtPolyRef ref = a->corridor.getFirstPoly();
    if (i.tightAt(ref, a->npos)) return true;
    const float speed = std::hypot(a->vel[0], a->vel[2]);
    if (speed < 0.3f) return false;
    const float back = 1.3f / speed;
    const float behind[3] = {a->npos[0] - a->vel[0] * back, a->npos[1], a->npos[2] - a->vel[2] * back};
    float point[3];
    dtPolyRef visited[16];
    int count = 0;
    if (dtStatusFailed(i.query->moveAlongSurface(ref, a->npos, behind, &i.filter, point, visited, &count, 16)) ||
        count == 0) {
        return false;
    }
    return i.tightAt(visited[count - 1], point);
}

bool Navigation::othersWantPast(int id, float radius) const {
    const Impl& i = *impl_;
    if (!i.crowd || id < 0 || id >= MAX_AGENTS || !i.active[id]) return false;
    const dtCrowdAgent* a = i.crowd->getAgent(id);
    for (int n = 0; n < MAX_AGENTS; ++n) {
        if (n == id || !i.active[n] || i.isObstacle(n)) continue;
        const dtCrowdAgent* b = i.crowd->getAgent(n);
        if (b->targetState == DT_CROWDAGENT_TARGET_NONE || b->targetState == DT_CROWDAGENT_TARGET_FAILED ||
            b->targetState == DT_CROWDAGENT_TARGET_VELOCITY) {
            continue;
        }
        if (std::fabs(b->npos[1] - a->npos[1]) > 3.0f) continue;
        if (dtVdist2DSqr(a->npos, b->npos) < radius * radius) return true;
    }
    return false;
}

float Navigation::stuckTime(int id) const {
    const Impl& i = *impl_;
    if (!i.crowd || id < 0 || id >= MAX_AGENTS || !i.active[id]) return 0.0f;
    return i.jam[id];
}

int Navigation::avoidSide(int id) const {
    const Impl& i = *impl_;
    if (!i.crowd || id < 0 || id >= MAX_AGENTS || !i.active[id]) return 0;
    return i.crowd->getAgent(id)->params.queryFilterType % 2 == 1 ? 2 : 1;
}

std::uint64_t Navigation::checksum() const {
    const Impl& i = *impl_;
    Fnv1a fnv;
    auto bytes = [&fnv](const void* data, std::size_t count) { fnv.bytes(data, count); };
    bytes(&i.polys, sizeof i.polys);
    if (!i.crowd) return fnv.h;
    for (int n = 0; n < MAX_AGENTS; ++n) {
        if (!i.active[n]) continue;
        const dtCrowdAgent* a = i.crowd->getAgent(n);
        bytes(a->npos, sizeof(float) * 3);
        bytes(a->vel, sizeof(float) * 3);
        const unsigned char clActive = i.climbs[n].active ? 1u : 0u;
        bytes(&clActive, sizeof clActive);
        if (i.climbs[n].active) bytes(&i.climbs[n].time, sizeof(float));
    }
    return fnv.h;
}

} // namespace milly
