// Per-tick inputs and their recording.
//
// Each tick, the game core receives a single Input: which buttons are pressed
// and where the player is looking. A Recording is simply the list of these inputs.
// Replaying it reproduces the exact same simulation.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace milly {

// Buttons as bitflags so each input stays compact (important for networking).
enum InputButton : std::uint32_t {
    BTN_FORWARD = 1u << 0,
    BTN_BACK = 1u << 1,
    BTN_LEFT = 1u << 2,
    BTN_RIGHT = 1u << 3,
    BTN_JUMP = 1u << 4,
    BTN_CROUCH = 1u << 5,
    BTN_SPRINT = 1u << 6,
    BTN_FIRE = 1u << 7,
    BTN_AIM = 1u << 8,
    BTN_TEST_SOUND = 1u << 9,
    BTN_RELOAD = 1u << 10,
    BTN_FIRE_MODE = 1u << 11,    // Semi / Burst / Auto (with fire-mode conversion)
    BTN_UNDERBARREL = 1u << 12,  // Toggle underbarrel weapon
    BTN_KNIFE = 1u << 13,        // Quick melee
    BTN_GRENADE = 1u << 14,      // Lethal grenade: hold to cook, release to throw
    BTN_TACTICAL = 1u << 15,     // Tactical grenade (flash, smoke, stim)
    BTN_PLATE = 1u << 16,        // Insert armor plate
    BTN_WEAPON_1 = 1u << 17,     // Equip primary weapon
    BTN_WEAPON_2 = 1u << 18,     // Equip secondary weapon
    BTN_WEAPON_SWAP = 1u << 19,  // Cycle to next weapon (mouse wheel)
    BTN_INSPECT = 1u << 20,      // Inspect weapon (key I, visual only)
    BTN_WEAPON_3 = 1u << 21,     // Equip 3rd weapon (special weapon with Gunsmith perk, key 3)
    BTN_WAVE_RISK = 1u << 22,    // Accept wave risk during intermission (key H)
    BTN_FIELD_UPGRADE = 1u << 23, // Activate field upgrade (key C)
    BTN_PING = 1u << 24,         // Context-sensitive ping (key T / MMB)
    BTN_STREAK_1 = 1u << 25,     // Killstreak 1 (key 4)
    BTN_STREAK_2 = 1u << 26,     // Killstreak 2 (key 5)
    BTN_STREAK_3 = 1u << 27,     // Killstreak 3 (key 6)
    BTN_DETONATE_C4 = 1u << 28,  // Detonate C4 manually (key J / Mouse 4 / double-G)
    BTN_EQUIP_KNIFE = 1u << 29,  // Equip combat knife as dedicated weapon slot (key 4)
    // Bits 30..31: discrete 2-bit Overdrive quick-choice channel (0 = none, 1..3 = Choice 1..3).
    // Never OR choice bits directly; always use encodeInputChoice / mergeInputChoice.
    BTN_CHOICE_SHIFT = 30,
    BTN_CHOICE_MASK = 3u << 30,
    BTN_CHOICE_1 = 1u << 30,
    BTN_CHOICE_2 = 2u << 30,
    BTN_CHOICE_3 = 3u << 30,
};

constexpr std::uint8_t inputChoice(std::uint32_t buttons) {
    return static_cast<std::uint8_t>((buttons & BTN_CHOICE_MASK) >> BTN_CHOICE_SHIFT);
}

constexpr std::uint32_t encodeInputChoice(std::uint8_t choice) {
    return (static_cast<std::uint32_t>(choice) & 3u) << BTN_CHOICE_SHIFT;
}

constexpr std::uint32_t mergeInputChoice(std::uint32_t baseButtons, std::uint32_t incomingButtons) {
    const std::uint32_t low = (baseButtons | incomingButtons) & ~BTN_CHOICE_MASK;
    const std::uint32_t incomingChoice = incomingButtons & BTN_CHOICE_MASK;
    const std::uint32_t choice = incomingChoice != 0u ? incomingChoice : (baseButtons & BTN_CHOICE_MASK);
    return low | choice;
}

struct Input {
    std::uint32_t buttons = 0;
    float yaw = 0.0f;   // horizontal look angle (radians)
    float pitch = 0.0f; // vertical look angle (radians)
    // Tactical map strike order (Napalm / A-10 tablet, Protocol v20+): 0 extra wire bytes when false.
    bool hasNapalmOrder = false;
    float napalmX = 0.0f;   // world X target coordinate (meters)
    float napalmZ = 0.0f;   // world Z target coordinate (meters)
    float napalmDir = 0.0f; // carpet flight yaw (radians)
    // Operation Fortress command (Shop, ReadyBreak, LoadoutDrop, Pads, Sectors, Protocol v27+):
    // 0 extra wire bytes when false.
    bool hasFortressCmd = false;
    std::uint8_t fortressCmd = 0;  // FortressCmd as uint8
    std::uint8_t fortressArg0 = 0; // slot / padId / sectorId / ksKind / presetIdx / supportKind
    std::uint8_t fortressArg1 = 0; // structureKind / tier3Branch / priority / extra

    bool operator==(const Input&) const = default;
};

// Weapon build was changed in the workbench. Applies starting at this tick.
struct BuildChange {
    std::uint64_t tick = 0;
    std::string build = "-"; // as toText(Build) in build.h

    bool operator==(const BuildChange&) const = default;
};

struct Recording {
    std::string scene = "trial";
    std::uint64_t seed = 1;
    int ticksPerSecond = 60;
    // Checksum of config files at recording time (0 = unknown).
    // With different values, the same recording will diverge.
    std::uint64_t valuesChecksum = 0;
    // Initial weapon build (as toText(Build); "-" = bare weapon)
    // and all changes during the recording.
    std::string build = "-";
    std::vector<BuildChange> buildChanges;
    std::vector<Input> ticks;

    // Input for a given tick. Past the end of the recording: no buttons pressed,
    // look direction stays at its last value.
    Input forTick(std::size_t tick) const;

    bool operator==(const Recording&) const = default;
};

// Human-readable text format (one line per tick) and back.
// Numbers are formatted so round-tripping produces exact float values.
std::string toText(const Recording& recording);
std::optional<Recording> recordingFromText(const std::string& text, std::string* error = nullptr);

bool saveRecording(const Recording& recording, const std::string& file);
std::optional<Recording> loadRecording(const std::string& file, std::string* error = nullptr);

// Generates a synthetic recording ("bot"). Same seed always yields the same recording.
Recording generateTestRecording(std::uint64_t seed, int ticks, const std::string& scene = "trial");

} // namespace milly
