// FNV-1a (64 Bit) über rohe Bytes: die gemeinsame Rechnung hinter den Prüfsummen von Spiel, Welt, Navigation und
// Physik (Refactoring Phase 3, 29.11.2026; vorher vier gleiche Lambdas). Reine Ganzzahl-Rechnung, also auf
// Windows und Linux bitgleich.
#pragma once

#include <cstddef>
#include <cstdint>

namespace milly {

struct Fnv1a {
    std::uint64_t h = 0xCBF29CE484222325ull;

    void bytes(const void* daten, std::size_t anzahl) {
        const unsigned char* p = static_cast<const unsigned char*>(daten);
        for (std::size_t i = 0; i < anzahl; ++i) {
            h ^= p[i];
            h *= 0x100000001B3ull;
        }
    }
};

} // namespace milly
