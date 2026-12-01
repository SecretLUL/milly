// Gemeinsame Zeitfenster-Helfer für Rate-Limits (Konto-API & Diagnose-Speicher).
#pragma once

#include <cstdint>
#include <deque>

namespace milly {

inline void bereinigeZeitfenster(std::deque<std::int64_t>& zeiten, std::int64_t grenze) {
    while (!zeiten.empty() && zeiten.front() < grenze) zeiten.pop_front();
}

} // namespace milly
