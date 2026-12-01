#pragma once

#include "figures.h"
#include "map.h"
#include "math.h"
#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace milly {

// Physics world powered by JoltPhysics — collision, characters, raycasts, and ragdolls.
// Runs deterministically in the core without graphics dependencies.

struct CharacterShape {
    float radius = 0.36f;
    float standHeight = 1.80f;
    float crouchHeight = 1.15f;
};

struct CharacterMotion {
    Vec3 pos{};
    Vec3 vel{};
    bool onGround = false;
    Vec3 groundNormal{0.0f, 1.0f, 0.0f};
};

struct RayHit {
    bool hit = false;
    float distance = 0.0f;
    Vec3 pos{};
    Vec3 normal{};
};

using RagdollParts = std::array<Mat4, PARTS_PER_FIGURE>;

class Physics {
public:
    Physics();
    ~Physics();

    Physics(const Physics&) = delete;
    Physics& operator=(const Physics&) = delete;

    // Builds static map geometry (floor + boxes + smooth stair wedges).
    void buildMap(const std::vector<Block>& blocks);

    // Dynamically adds or removes a static box (e.g., barrels / player-placed cover).
    // Returns a handle >= 1, or -1 on error.
    int addBox(const Block& block);
    void removeBox(int handle);

    // Creates a player character (capsule) at start position.
    // Slot 0 is the primary player; slots 1..MAX_PLAYERS-1 are co-op players.
    void createCharacter(const CharacterShape& shape, Vec3 pos);
    void createCharacterAtSlot(int slot, const CharacterShape& shape, Vec3 pos);
    void removeCharacterAtSlot(int slot);
    void selectCharacter(int slot);

    // Moves the active character (dt = 1/60s, gravity & slope handling inside Jolt).
    CharacterMotion moveCharacter(Vec3 desiredVel, float dt, float gravity);

    // Switches between standing and crouched capsule (returns false if no headroom).
    bool setCrouched(bool crouched);
    bool isCrouched() const;

    // Teleports the active character (e.g., on restart/respawn).
    void teleportCharacter(Vec3 pos);

    // Checks if the character capsule fits at pos without overlapping static geometry.
    bool characterFits(Vec3 pos, bool crouched) const;

    // Raycast against static map geometry.
    RayHit raycast(Vec3 origin, Vec3 dir, float maxDistance, bool withRailings = false) const;

    // Dynamic ragdoll (multi-part articulated corpse). Returns handle >= 1.
    int createRagdoll(const FigurePose& pose, Vec3 vel, int hitPart, Vec3 impulse);
    void removeRagdoll(int handle);
    bool readRagdoll(int handle, RagdollParts& parts) const;

    // Advances the physics world (ragdoll bodies).
    void step(float dt);

    // Deterministic checksum of active characters and ragdoll bodies.
    std::uint64_t checksum() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace milly
