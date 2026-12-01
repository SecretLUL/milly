// State of the three field equipment items:
// Medic Station, Special Magazine, and Emergency Adrenaline.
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

// --- Visible state per player: PlayerState::fieldExtra (travels in own player's snapshot, Protocol v14+) ---
struct FieldExtraPlayer {
    int specialMagRounds = 0;         // > 0: special ammo rounds remaining in magazine
    float adrenalineShieldRem = 0.0f; // seconds of brief invulnerability after self-revive
    float reviveFraction = 0.0f;      // 0..1: stand-up animation after adrenaline (1st-person)
    bool inHealRing = false;          // currently standing inside a Medic Station ring (green HUD glow)

    bool operator==(const FieldExtraPlayer&) const = default;
};
// Teammates see 2 bits of this (TeammateState::fieldNewBits): bit 0 = special mag loaded, bit 1 = in heal ring.
std::uint8_t fieldExtraTeammateBits(const FieldExtraPlayer& s);
// Only send when non-empty (otherwise 0 extra bytes).
bool hasFieldExtraPlayer(const FieldExtraPlayer& s);
void writeFieldExtraPlayer(net_bytes::Writer& w, const FieldExtraPlayer& s);
bool readFieldExtraPlayer(net_bytes::Reader& r, FieldExtraPlayer& s);

// --- World: GameState::fieldKs.field (travels in PacketType::FieldKsWorld, only if non-empty) ---
// At most one station per player (MAX_COOP_PLAYERS = 10). Separate list, does NOT count against the 24 world objects.
inline constexpr std::size_t MAX_MEDIC_STATIONS = 10;
struct MedicStation {
    std::int8_t owner = -1; // player slot
    Vec3 pos;
    float yaw = 0.0f;
    float age = 0.0f;       // seconds since placement
    float duration = 0.0f;  // lifetime in seconds (from [feld_sanitaeter])
    float health = 0.0f;    // 0 = indestructible

    bool operator==(const MedicStation&) const = default;
};
struct FieldExtraWorld {
    std::vector<MedicStation> stations;

    bool operator==(const FieldExtraWorld&) const = default;
};
bool hasFieldExtraWorld(const FieldExtraWorld& w);
void writeFieldExtraWorld(net_bytes::Writer& w, const FieldExtraWorld& world);
bool readFieldExtraWorld(net_bytes::Reader& r, FieldExtraWorld& world);

// --- Core-only (not networked) ---
// Per player (loaded/saved with player context in co-op: Game::p_.fieldExtra <-> PlayerSlot::internal.fieldExtra).
struct FieldExtraPlayerInternal {
    // Special Magazine: special rounds reside in ONE weapon's magazine (slot + kind). Switching weapons preserves
    // them in that magazine and resumes effect on switch-back; reloading or a new magazine ends them.
    int smSlot = -1;           // weapon slot with special ammo (-1 = none)
    int smKind = -1;           // WeaponKind when loaded (different weapon in slot ends effect)
    int smRounds = 0;          // special rounds remaining in magazine
    int smMagsRemaining = 0;   // additional full special magazines after reload ([feld_spezialmagazin] magazine - 1)
    int smLastAmmo = 0;        // ammo at last check (more ammo = new magazine)
    bool smRefill = false;     // reload in progress, and next magazine is also special ammo
    bool smLoadingSpecial = false; // [C] special-magazine reload animation in progress (loaded at end)
    int smLoadSlot = -1;       // weapon slot currently reloading special magazine
    int smLoadKind = -1;       // WeaponKind at start of special reload
    // Emergency Adrenaline
    bool adrenalineWasReady = false; // for "ready again" notification (only on transition to ready)
};
// Once per game (Game::fieldNewWorld_).
struct FieldExtraWorldInternal {
    // Age of all explosions in GameState::explosions at the last world tick (in list order).
    // Ensures each explosion hits stations exactly once, even two explosions at the same position.
    std::vector<float> explosionAges;
};

} // namespace milly
