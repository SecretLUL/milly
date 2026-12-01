// FNV-1a (64-bit) over raw bytes: shared hash behind the checksums of game, world,
// navigation, and physics. Pure integer math, so bit-identical on Windows and Linux.
#pragma once

#include <cstddef>
#include <cstdint>

namespace milly {

struct Fnv1a {
    std::uint64_t h = 0xCBF29CE484222325ull;

    void bytes(const void* data, std::size_t count) {
        const unsigned char* p = static_cast<const unsigned char*>(data);
        for (std::size_t i = 0; i < count; ++i) {
            h ^= p[i];
            h *= 0x100000001B3ull;
        }
    }
};

} // namespace milly
