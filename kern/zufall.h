// Zufallszahlen mit fester Saat: gleiche Saat ergibt immer dieselbe Folge.
// Dadurch läuft jeder Testlauf gleich ab (PLAN.md, Abschnitt 9 „Testmodus“).
#pragma once

#include <cstdint>

namespace milly {

class Zufall {
public:
    explicit Zufall(std::uint64_t saat) : zustand_(saat) {}

    // Nächste 64-Bit-Zahl (Verfahren: SplitMix64).
    std::uint64_t naechste() {
        zustand_ += 0x9E3779B97F4A7C15ull;
        std::uint64_t z = zustand_;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }

    // Zahl zwischen 0 (einschließlich) und 1 (ausschließlich).
    float einheit() { return static_cast<float>(naechste() >> 40) / 16777216.0f; }

    // Zahl zwischen von und bis.
    float bereich(float von, float bis) { return von + (bis - von) * einheit(); }

    // Ganze Zahl von 0 bis anzahl-1.
    std::uint32_t ganzzahl(std::uint32_t anzahl) {
        return anzahl == 0 ? 0u : static_cast<std::uint32_t>(naechste() % anzahl);
    }

private:
    std::uint64_t zustand_;
};

} // namespace milly
