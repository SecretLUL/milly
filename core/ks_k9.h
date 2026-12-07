// State of the K9 Unit killstreak (3 friendly tactical K9 dogs for 30 s, 12 kills).
// Separate from EnemyType::K9 (hostile dogs in GameState::soldiers).
#pragma once

#include "core/math.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace milly {

namespace net_bytes {
struct Writer;
struct Reader;
} // namespace net_bytes

// --- World: GameState::fieldKs.k9 (PacketType::FieldKsWorld bit 4, only if non-empty) ---
// Hard cap keeps PacketFieldKsWorld comfortably under the 1,350 B ENet MTU budget.
inline constexpr std::size_t MAX_FRIENDLY_K9 = 12; // up to 4 simultaneous packs of 3 dogs

struct FriendlyK9 {
    std::uint16_t id = 0;
    std::int8_t owner = -1;       // player slot (0 in solo, 0..MAX_COOP_PLAYERS-1 in co-op)
    Vec3 pos{};                   // paws on ground
    float yaw = 0.0f;             // facing direction (0 = +Z)
    float walkPhase = 0.0f;       // gallop cycle phase (radians)
    float stride = 0.0f;          // 0 = idle, 1 = full gallop
    float biteRatio = 0.0f;       // 1 right after lunge/bite, decays to 0
    float hitFlash = 0.0f;        // 1 right after taking damage, decays to 0
    float health = 0.0f;
    float healthMax = 0.0f;
    float remaining = 0.0f;       // seconds until pack expires
    std::int16_t targetEnemy = -1; // index in GameState::soldiers (-1 = patrolling/following owner)

    bool operator==(const FriendlyK9&) const = default;
};

struct KsK9World {
    std::vector<FriendlyK9> dogs;

    bool operator==(const KsK9World&) const = default;
};

bool hasKsK9World(const KsK9World& w);
void writeKsK9World(net_bytes::Writer& w, const KsK9World& world);
bool readKsK9World(net_bytes::Reader& r, KsK9World& world);

// --- Core-only (not networked) ---
struct KsK9Internal {
    std::uint16_t id = 0;
    std::vector<Vec3> path;       // navmesh waypoints
    std::size_t pathStep = 0;
    float pathTimer = 0.0f;
    Vec3 pathTarget{};
    bool pathUsesClimb = false;   // true when path uses off-mesh climb links (fallback)
    Vec3 stuckPos{};              // reference position for stuck detection
    float stuckTimer = 0.0f;      // seconds spent without progress while following a path
    bool jumping = false;         // airborne in a deterministic jump-down arc off an elevated ledge
    Vec3 jumpVel{};               // current velocity (m/s) while airborne
    bool seekingDrop = false;     // running toward a verified roof/ledge drop-off edge
    Vec3 dropLaunch{};            // roof/ledge edge point to launch from
    Vec3 dropLand{};              // verified lower landing point (ground/navmesh)
    float targetTimer = 0.0f;
    float biteCooldown = 0.0f;
    float barkTimer = 0.0f;
    float guardAngle = 0.0f;      // preferred guard angle around owner when no enemies exist
};

struct KsK9WorldInternal {
    std::uint16_t nextId = 1;
    std::vector<KsK9Internal> dogs;
};

} // namespace milly
