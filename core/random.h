// Deterministic PRNG with fixed seed: the same seed always yields the same sequence.
// Ensures every test run is reproducible.
#pragma once

#include <cstdint>

namespace milly {

class Random {
public:
    explicit Random(std::uint64_t seed) : state_(seed) {}

    // Next 64-bit number (SplitMix64).
    std::uint64_t next() {
        state_ += 0x9E3779B97F4A7C15ull;
        std::uint64_t z = state_;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }

    // Number between 0 (inclusive) and 1 (exclusive).
    float unit() { return static_cast<float>(next() >> 40) / 16777216.0f; }

    // Number between min and max.
    float range(float min, float max) { return min + (max - min) * unit(); }

    // Integer from 0 to count-1.
    std::uint32_t nextInt(std::uint32_t count) {
        return count == 0 ? 0u : static_cast<std::uint32_t>(next() % count);
    }

private:
    std::uint64_t state_;
};

} // namespace milly
