// Shared time-window helper for rate limits (Account API & Diagnostics Store).
#pragma once

#include <cstdint>
#include <deque>

namespace milly {

inline void pruneTimeWindow(std::deque<std::int64_t>& times, std::int64_t cutoff) {
    while (!times.empty() && times.front() < cutoff) times.pop_front();
}

} // namespace milly
