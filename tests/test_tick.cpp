#include <doctest/doctest.h>

#include "core/tick.h"
#include "core/random.h"

using namespace milly;

TEST_CASE("Tick: 60 ticks per second") {
    CHECK(TICKS_PER_SECOND == 60);
    CHECK(TICK_DURATION == doctest::Approx(1.0 / 60.0));
}

TEST_CASE("Tick: tick count does not depend on frame rate") {
    // 10 seconds of game time, at 30, 144, 165, and 1000 frames per second.
    for (int fps : {30, 144, 165, 1000}) {
        TickClock clock;
        long ticks = 0;
        for (int frame = 0; frame < fps * 10; ++frame) ticks += clock.elapsed(1.0 / fps);
        CAPTURE(fps);
        CHECK(ticks >= 599);
        CHECK(ticks <= 600);
    }
}

TEST_CASE("Tick: short frames accumulate until a tick is due") {
    TickClock clock;
    CHECK(clock.elapsed(0.010) == 0);
    CHECK(clock.alpha() == doctest::Approx(0.6));
    CHECK(clock.elapsed(0.010) == 1); // 20 ms > 16.67 ms
    CHECK(clock.alpha() == doctest::Approx(0.2));
}

TEST_CASE("Tick: after a long stall it does not catch up endlessly") {
    TickClock clock;
    CHECK(clock.elapsed(5.0) == TickClock::MAX_TICKS_PER_FRAME);
    CHECK(clock.alpha() == doctest::Approx(0.0));
    CHECK(clock.elapsed(-1.0) == 0); // negative time is ignored
}

TEST_CASE("Random: same seed, same sequence") {
    Random a(99), b(99), c(100);
    bool differs = false;
    for (int i = 0; i < 1000; ++i) {
        const auto x = a.next();
        CHECK(x == b.next());
        if (x != c.next()) differs = true;
    }
    CHECK(differs);
}

TEST_CASE("Random: bounds are respected") {
    Random r(5);
    for (int i = 0; i < 10000; ++i) {
        const float u = r.unit();
        CHECK(u >= 0.0f);
        CHECK(u < 1.0f);
        const float v = r.range(-2.0f, 3.0f);
        CHECK(v >= -2.0f);
        CHECK(v <= 3.0f);
        CHECK(r.nextInt(6) < 6u);
    }
}
