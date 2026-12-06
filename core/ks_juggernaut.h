// State of the Juggernaut Suit killstreak (custom 6-barrel minigun, heavy bonus armor, slower speed).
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

// --- Visible state per player: PlayerState::ksJuggernaut (own player's snapshot, Protocol v14+) ---
struct KsJuggernautPlayer {
    bool suitActive = false;   // wearing the suit: minigun replaces the held weapon
    bool firing = false;       // minigun is currently firing (barrels spun up, trigger held, ammo available)
    int ammo = 0;              // minigun rounds remaining
    float armor = 0.0f;        // bonus armor remaining
    float armorMax = 0.0f;
    float spinUp = 0.0f;       // 0..1: barrels spinning up (1 = firing)
    float remaining = 0.0f;    // seconds remaining (0 = until minigun is empty)

    bool operator==(const KsJuggernautPlayer&) const = default;
};
// Teammate bits (TeammateState::ksJuggernautBits, 2 bits): bit 0 = suit active, bit 1 = minigun firing.
std::uint8_t ksJuggernautTeammateBits(const KsJuggernautPlayer& s);
bool hasKsJuggernautPlayer(const KsJuggernautPlayer& s);
void writeKsJuggernautPlayer(net_bytes::Writer& w, const KsJuggernautPlayer& s);
bool readKsJuggernautPlayer(net_bytes::Reader& r, KsJuggernautPlayer& s);

// --- World: GameState::fieldKs.juggernaut (PacketType::FieldKsWorld, only if non-empty) ---
struct KsJuggernautWorld {
    std::uint8_t reserved = 0; // nothing world-wide yet

    bool operator==(const KsJuggernautWorld&) const = default;
};
bool hasKsJuggernautWorld(const KsJuggernautWorld& w);
void writeKsJuggernautWorld(net_bytes::Writer& w, const KsJuggernautWorld& world);
bool readKsJuggernautWorld(net_bytes::Reader& r, KsJuggernautWorld& world);

// --- Core-only (not networked) ---
struct KsJuggernautPlayerInternal {
    float shotTimer = 0.0f;  // seconds until next minigun shot
    float equipRem = 0.0f;   // equip gesture still running (no firing while > 0)
    float emptyRem = -1.0f;  // minigun empty: seconds until unequipping (-1 = not empty)
    bool spinning = false;   // trigger held and barrels spinning
    int shotCounter = 0;     // for tracer cadence (every n-th shot)
    float spinSoundCooldown = 0.0f; // deterministic anti-spam cooldown for spinup/spindown audio events
    // Co-op client (0-ms prediction): locally computed values; snapshot overwrites PlayerState::ksJuggernaut,
    // so prediction stores its state here and writes it back each tick.
    bool clientActive = false;
    float clientEquipRem = 0.0f;
    float clientSpinUp = 0.0f;
    float clientShotTimer = 0.0f;
    bool clientSpinning = false;
    float clientSpinSoundCooldown = 0.0f;
    bool clientEmptyReported = false;
};

} // namespace milly
