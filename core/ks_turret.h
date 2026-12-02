// State of the Automated Sentry Turret (player sentry) and Hunter Drone Swarm killstreaks.
// Note: Engineer boss sentry guns are separate (SentryState in core/game_state.h, whose 4-bit target index
// points to players). Player sentries target enemies (index in GameState::soldiers).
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

// HUD hints for the local player (KsTurretPlayer::hint, 2 bits over the network).
inline constexpr std::uint8_t KS_TURRET_HINT_NONE = 0;
inline constexpr std::uint8_t KS_TURRET_HINT_NO_SPACE = 1;     // no space in front of player for sentry
inline constexpr std::uint8_t KS_TURRET_HINT_ALREADY_PLACED = 2; // own sentry is still active
inline constexpr std::uint8_t KS_TURRET_HINT_AIRSPACE_FULL = 3; // too many drones already airborne

// --- Visible state per player: PlayerState::ksTurret (own player's snapshot, Protocol v14+) ---
// 1 byte over the network (bit 0 placement mode, bit 1 space clear, bits 2-3 hint), only if non-zero.
struct KsTurretPlayer {
    bool sentryPreview = false; // player is in placement mode (ring + [LMB]/[RMB])
    bool previewClear = false;  // placement spot is clear (green), otherwise red
    std::uint8_t hint = KS_TURRET_HINT_NONE; // brief HUD hint after key press

    bool operator==(const KsTurretPlayer&) const = default;
};
// Teammate bits (TeammateState::ksTurretBits, 2 bits): bit 0 = placement preview (currently unused).
std::uint8_t ksTurretTeammateBits(const KsTurretPlayer& s);
bool hasKsTurretPlayer(const KsTurretPlayer& s);
void writeKsTurretPlayer(net_bytes::Writer& w, const KsTurretPlayer& s);
bool readKsTurretPlayer(net_bytes::Reader& r, KsTurretPlayer& s);

// --- World: GameState::fieldKs.turret (PacketType::FieldKsWorld, only if non-empty) ---
// Separate lists, do NOT count against the 24 world objects (C4/Claymore/crates).
inline constexpr std::size_t MAX_PLAYER_SENTRIES = 10; // at most one per player
inline constexpr std::size_t MAX_HUNTER_DRONES = 15;   // global (5 simultaneous launches x 3 drones)
struct PlayerSentry {
    std::uint16_t id = 0;
    std::int8_t owner = -1;      // player slot
    Vec3 pos;                    // base on ground
    float yaw = 0.0f, pitch = 0.0f;
    float health = 0.0f, healthMax = 0.0f;
    int ammo = 0;
    float remaining = 0.0f;      // seconds of active time remaining
    float deployFraction = 0.0f; // 0..1 unfolding
    std::int16_t targetEnemy = -1; // index in GameState::soldiers (-1 = no target)
    float muzzleFlash = 0.0f;    // 1 right after firing

    bool operator==(const PlayerSentry&) const = default;
};
// Drone phases (HunterDrone::phase)
inline constexpr std::uint8_t HUNTER_PHASE_LAUNCH = 0; // ascending near player
inline constexpr std::uint8_t HUNTER_PHASE_SEARCH = 1; // no target: orbiting owner
inline constexpr std::uint8_t HUNTER_PHASE_ATTACK = 2; // flying toward target (glows red)
struct HunterDrone {
    std::uint16_t id = 0;
    std::int8_t owner = -1;      // player slot
    Vec3 pos;
    Vec3 vel;                    // for smooth client extrapolation
    std::int16_t targetEnemy = -1; // index in GameState::soldiers
    std::uint8_t phase = 0;      // HUNTER_PHASE_*
    float age = 0.0f;

    bool operator==(const HunterDrone&) const = default;
};
struct KsTurretWorld {
    std::vector<PlayerSentry> sentries;
    std::vector<HunterDrone> drones;

    bool operator==(const KsTurretWorld&) const = default;
};
bool hasKsTurretWorld(const KsTurretWorld& w);
void writeKsTurretWorld(net_bytes::Writer& w, const KsTurretWorld& world);
bool readKsTurretWorld(net_bytes::Reader& r, KsTurretWorld& world);

// Targeting laser ray emitted strictly along the player sentry barrel's actual current (yaw, pitch).
struct PlayerSentryLaser {
    bool active = false;
    Vec3 start;
    Vec3 dir;
    float maxLength = 0.0f;
};
PlayerSentryLaser computePlayerSentryLaser(const PlayerSentry& se, float maxRange);

inline constexpr float HUNTER_RADIUS = 0.22f; // wall clearance kept by drones

// --- Core-only (not networked) ---
struct KsTurretPlayerInternal {
    float hintRem = 0.0f;         // remaining HUD hint time
    float prevFieldCharge = 0.0f; // detects [C] use in same tick (cancels placement mode like napalm)
};
struct KsSentryInternal {
    std::uint16_t id = 0;
    float shotTimer = 0.0f;   // until next shot
    float targetTimer = 0.0f; // until next target search
};
struct KsDroneInternal {
    std::uint16_t id = 0;
    std::vector<Vec3> path;     // waypoints on navmesh (without flight altitude)
    std::size_t pathStep = 0;   // current waypoint index
    float pathTimer = 0.0f;     // until path recomputation
    Vec3 pathTarget;            // target for which path was computed
    float searchTimer = 0.0f;   // until next target search
    float humTimer = 0.0f;      // until next propeller hum event
    Vec3 lastPos;               // position at last progress check
    float progressTimer = 0.0f; // time since last progress check
    float stuckTime = 0.0f;     // how long drone has been stuck despite target
};
struct KsDroneLaunch {
    std::int8_t owner = -1;
    float timer = 0.0f; // seconds until launch
    int index = 0;      // 0, 1, 2 (lateral offset at launch)
};
struct KsTurretWorldInternal {
    std::uint16_t nextId = 1;
    std::vector<KsSentryInternal> sentries; // per PlayerSentry (by id)
    std::vector<KsDroneInternal> drones;    // per HunterDrone (by id)
    std::vector<KsDroneLaunch> launches;    // drones queued for launch
};

} // namespace milly
