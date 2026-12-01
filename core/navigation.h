#pragma once

#include "map.h"
#include "math.h"
#include "random.h"
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace milly {

// Navigation & pathfinding powered by Recast/Detour + DetourCrowd.
// Builds a walkable navmesh from map geometry, finds paths around obstacles,
// and coordinates multiple enemy agents with local avoidance.

struct NavParams {
    float radius = 0.35f;
    float height = 1.8f;
    float stepHeight = 0.6f;
    float maxSlopeDeg = 46.0f;
    bool climbEnabled = true;
    float climbMinHeight = 0.55f;
    float climbMaxHeight = 2.85f;
};

class Navigation {
public:
    Navigation();
    ~Navigation();

    Navigation(const Navigation&) = delete;
    Navigation& operator=(const Navigation&) = delete;

    // Builds the navmesh from map geometry (boxes + floor + optional climb links).
    bool build(const std::vector<Block>& blocks, const NavParams& params = {}, std::string* error = nullptr,
               const std::vector<ClimbLink>& stairways = {}, const std::vector<Building>& buildings = {});
    bool ready() const;

    // Removes unreachable navmesh islands (keeps only polygons reachable from seed).
    // Returns the number of remaining walkable polygons.
    int removeIslands(Vec3 seed);

    // Diagnostics: number of walkable polygons and climb links in the navmesh.
    int polyCount() const;
    int climbLinkCount() const;

    // Projects a world position onto the nearest walkable navmesh point.
    std::optional<Vec3> nearestPoint(Vec3 pos, float range = 4.0f, bool withClimbing = false,
                                     bool avoidBuildings = false) const;

    // Finds a path from `from` to `to`; returns waypoints.
    std::vector<Vec3> findPath(Vec3 from, Vec3 to, bool avoidBuildings = false, bool withClimbing = false) const;

    // Total path length along the navmesh (or -1 if unreachable).
    float pathLength(Vec3 from, Vec3 to) const;

    // Random walkable point around a center within radius.
    std::optional<Vec3> randomPoint(Vec3 center, float radius, Random& rng) const;

    // Random walkable point anywhere on the navmesh.
    std::optional<Vec3> randomPointOnMap(Random& rng, bool avoidBuildings = false) const;

    // Checks if a straight line on the navmesh is unobstructed.
    bool isLineClear(Vec3 a, Vec3 b) const;

    // Crowd agents (for enemy movement with local avoidance).
    int addAgent(Vec3 pos, float speed, bool avoidBuildings = false, bool canClimb = false);
    void removeAgent(int id);
    bool setTarget(int id, Vec3 target);
    void stopAgent(int id);
    void setSpeed(int id, float speed);
    void teleportAgent(int id, Vec3 pos);

    // Dynamic obstacle (e.g. player position for crowd avoidance).
    void setObstacle(Vec3 pos, Vec3 vel, bool active);
    void setObstacleAtSlot(int slot, Vec3 pos, Vec3 vel, bool active);

    // Advances the crowd simulation by dt seconds.
    void step(float dt);

    // Queries current agent state.
    Vec3 position(int id) const;
    Vec3 velocity(int id) const;
    bool isClimbing(int id) const;
    float climbDirection(int id) const;
    bool isClimbingUp(int id) const;
    bool isMoving(int id) const;
    bool isTight(int id) const;
    bool othersWantPast(int id, float radius = 3.0f) const;
    float stuckTime(int id) const;
    int avoidSide(int id) const;

    // Deterministic checksum of all active agent positions.
    std::uint64_t checksum() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace milly
