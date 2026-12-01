// Fixed timestep: the game core always steps in equal increments,
// regardless of how fast the renderer is currently drawing.
#pragma once

#include <algorithm>

namespace milly {

inline constexpr int TICKS_PER_SECOND = 60;
inline constexpr double TICK_DURATION = 1.0 / TICKS_PER_SECOND;

// Accumulates elapsed time and reports how many ticks are due.
class TickClock {
public:
    // Maximum number of ticks to catch up per frame. Prevents the game from
    // spending minutes catching up after a long stall (e.g. moving the window).
    static constexpr int MAX_TICKS_PER_FRAME = 8;

    // Report elapsed time. Returns the number of ticks to simulate now.
    int elapsed(double seconds) {
        if (seconds < 0.0) seconds = 0.0;
        remainder_ += seconds;
        int ticks = static_cast<int>(remainder_ / TICK_DURATION);
        if (ticks > MAX_TICKS_PER_FRAME) {
            ticks = MAX_TICKS_PER_FRAME;
            remainder_ = 0.0; // discard backlog instead of catching up
        } else {
            remainder_ -= ticks * TICK_DURATION;
        }
        return ticks;
    }

    // How far the next tick has progressed (0 to 1).
    // Used by the renderer to smoothly interpolate between states.
    double alpha() const { return std::clamp(remainder_ / TICK_DURATION, 0.0, 1.0); }

    void reset() { remainder_ = 0.0; }

private:
    double remainder_ = 0.0;
};

} // namespace milly
