// State of the Jammer Pulse (EMP flyover), Napalm Strike, and A-10 "BRRRT" Strafing Run killstreaks.
#pragma once

#include "core/math.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace milly {

class Game;
struct Input;
struct Map;

namespace net_bytes {
struct Writer;
struct Reader;
} // namespace net_bytes

// --- Visible state per player: PlayerState::ksAirstrike (own player's snapshot, Protocol v14+/v27) ---
// Napalm & A-10 share the tactical map tablet (click map to deploy, scroll/R to rotate, RMB/ESC to cancel).
struct KsAirstrikePlayer {
    bool napalmAiming = false;      // tactical Napalm map tablet is open
    bool a10Aiming = false;         // tactical A-10 Strafing Run map tablet is open (wire bit 3)
    bool napalmTargetValid = false; // target coordinate valid (always true while tablet open)
    bool napalmRoofBlocked = false; // unused in tablet mode (kept for wire layout compatibility)
    Vec3 napalmTargetPos{};         // center of the carpet / corridor
    float napalmDir = 0.0f;         // yaw of the carpet / corridor (flight direction)

    bool tabletOpen() const { return napalmAiming || a10Aiming; }
    bool operator==(const KsAirstrikePlayer&) const = default;
};
// Teammate bits (TeammateState::ksAirstrikeBits, 2 bits): bit 0 = holding Napalm tablet.
std::uint8_t ksAirstrikeTeammateBits(const KsAirstrikePlayer& s);
bool hasKsAirstrikePlayer(const KsAirstrikePlayer& s);
void writeKsAirstrikePlayer(net_bytes::Writer& w, const KsAirstrikePlayer& s);
bool readKsAirstrikePlayer(net_bytes::Reader& r, KsAirstrikePlayer& s);

// --- World: GameState::fieldKs.airstrike (PacketType::FieldKsWorld, only if non-empty) ---
inline constexpr std::size_t MAX_NAPALM_ZONES = 6;
inline constexpr std::size_t MAX_A10_RUNS = 4;
// Seconds the A-10 jet continues climbing out visually after the 30mm strafe sweep completes.
inline constexpr float A10_CLIMBOUT_DURATION = 1.0f;
// Maximum enemy slots carried by the jammer pulse mask (32 bytes); slots above are treated as unaffected.
inline constexpr std::size_t MAX_JAMMER_MASK_BYTES = 32;
// Seconds the napalm jet takes to ignite the carpet from back to front (fire front).
inline constexpr float NAPALM_IGNITE_DURATION = 0.4f;
// Carpet grid for impact heights (core and client compute identically): 2 m x 2 m.
inline constexpr float NAPALM_CELL = 2.0f;
struct NapalmZone {
    std::int8_t owner = -1; // player slot
    Vec3 center;            // center of the carpet
    float dir = 0.0f;       // yaw along length (jet flies in this direction)
    float length = 0.0f, width = 0.0f;
    float warning = 0.0f;   // seconds until impact (> 0: incoming)
    float age = 0.0f;       // seconds since impact
    float duration = 0.0f;  // burn duration in seconds

    bool operator==(const NapalmZone&) const = default;
};
struct A10StrafeRun {
    std::int8_t owner = -1; // player slot
    Vec3 center{};          // center of the gun-run corridor
    float dir = 0.0f;       // yaw along corridor (jet flies in this direction)
    float length = 36.0f;   // corridor length (m)
    float width = 7.0f;     // corridor width (m)
    float warning = 1.2f;   // seconds until 30mm sweep starts (> 0: diving inbound)
    float age = 0.0f;       // seconds since sweep start
    float duration = 0.65f; // seconds of 30mm sweep

    bool operator==(const A10StrafeRun&) const = default;
};
struct KsAirstrikeWorld {
    float jammerIncoming = 0.0f; // seconds until pulse (flyover visible)
    float jammerRemaining = 0.0f;      // seconds remaining of enemy debuff (global)
    std::int8_t jammerOwner = -1;
    // Which enemy slots (indexed like GameState::soldiers) are currently affected by the jammer pulse
    // (bit i = enemy i), so co-op clients also show sparks on those exact enemies.
    std::vector<std::uint8_t> jammerMask;
    std::vector<NapalmZone> napalm;
    std::vector<A10StrafeRun> a10Runs;

    bool operator==(const KsAirstrikeWorld&) const = default;
};
bool hasKsAirstrikeWorld(const KsAirstrikeWorld& w);
void writeKsAirstrikeWorld(net_bytes::Writer& w, const KsAirstrikeWorld& world);
bool readKsAirstrikeWorld(net_bytes::Reader& r, KsAirstrikeWorld& world);
// Is enemy `enemy` (indexed like GameState::soldiers) currently affected by the jammer pulse?
bool jamPulseAffected(const KsAirstrikeWorld& w, std::size_t enemy);

// Position of a point in the napalm carpet: along = along flight direction (center = 0), across = lateral.
struct NapalmAxes {
    float along = 0.0f;
    float across = 0.0f;
};
NapalmAxes napalmCoord(const NapalmZone& z, Vec3 point);
NapalmAxes a10RunCoord(const A10StrafeRun& r, Vec3 point);
// Is the point (horizontally) inside the carpet / A-10 corridor (plus `margin` meters)?
bool inNapalmCarpet(const NapalmZone& z, Vec3 point, float margin = 0.0f);
bool inA10Corridor(const A10StrafeRun& r, Vec3 point, float margin = 0.0f);
// How far the fire front has progressed (0 = nothing yet, 1 = entire carpet burning).
float napalmIgniteFraction(const NapalmZone& z);
// Is the carpet burning at this point (impact occurred, fire front passed, not yet extinguished)?
bool napalmBurningAt(const NapalmZone& z, Vec3 point);
// Playable X/Z bounds for Napalm tactical map tablet (shared identically by core clamping and client 2D map).
struct NapalmMapBounds {
    float minX = -60.0f;
    float maxX = 60.0f;
    float minZ = -45.0f;
    float maxZ = 45.0f;
};
NapalmMapBounds napalmMapBounds(const Map& map);

// Carpet grid dimensions (cells along x across) and center of a cell (horizontal, y = z.center.y).
int napalmCellsAlong(const NapalmZone& z);
int napalmCellsAcross(const NapalmZone& z);
Vec3 napalmCellCenter(const NapalmZone& z, int i, int j);

// --- Core-only (not networked) ---
struct KsAirstrikePlayerInternal {
    int napalmSlot = -1;       // which killstreak slot drew the designator
    float prevFieldCharge = 0.0f; // field charge at last aiming tick (detects [C] like mortar)
};
struct KsAirstrikeWorldInternal {
    std::vector<float> enemyDebuff; // Jammer Pulse: remaining debuff per enemy (indexed like GameState::soldiers)
    std::vector<float> enemyBurn;   // Napalm: afterburn per enemy (sets/clears SoldierState::burning)
    std::vector<std::int8_t> enemyBurnOwner; // Napalm: owner slot for afterburn damage attribution
    // Napalm: impact height per grid cell (indexed like fieldKs.airstrike.napalm; cell i * across + j).
    std::vector<std::vector<float>> napalmHeights;
};

// Center of the industrial map where the jammer drone flies over and triggers the EMP wave.
inline constexpr Vec3 JAMMER_PULSE_CENTER{0.0f, 0.0f, -8.0f};

// Logic helper with full access to Game (friend in core/game.h). Queries above are also used in tests.
struct KsAirstrikeLogic {
    // --- Queries (tests) ---
    static float debuffRem(const Game& game, std::size_t enemy);
    static float hitFactor(const Game& game, std::size_t enemy);
    static float speedFactor(const Game& game, std::size_t enemy);
    static int napalmSlot(const Game& game); // ready napalm slot of active player (-1 = none)
    static int a10Slot(const Game& game);    // ready A-10 slot of active player (-1 = none)
    // Impact heights of grid cells of a carpet (empty if zone does not exist).
    static std::vector<float> napalmHeights(const Game& game, std::size_t zone);

    // --- internal (core/game_ks_airstrike.cpp) ---
    static bool busy(const Game& game, bool client);
    static void updateTarget(Game& game);
    static void endAiming(Game& game, float cooldown);
    static void drawDesignator(Game& game, int slot, bool isA10);
    static void confirm(Game& game, int slot, bool isA10);
    static bool handleAiming(Game& game, const Input& e);
    static bool mortarKeyPressed(const Game& game, const Input& e);
    static bool startJamPulse(Game& game);
    static void triggerPulse(Game& game);
    static void tickJamPulse(Game& game);
    static bool standingInCarpet(const NapalmZone& z, const std::vector<float>& heights, Vec3 feet);
    static void tickNapalm(Game& game);
    static void tickA10Strafe(Game& game);
    static void maintainDesignators(Game& game);
};

} // namespace milly
