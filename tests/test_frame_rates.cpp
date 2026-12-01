#include <doctest/doctest.h>

#include "core/frame_rates.h"

#include <vector>

using namespace milly;

TEST_CASE("Frame rates: average is frames divided by time") {
    // 100 frames at 4 ms each = 0.4 s -> 250 FPS.
    std::vector<double> times(100, 0.004);
    const FrameRateStats a = evaluateFrameRates(times, 0.0);
    CHECK(a.countedFrames == 100);
    CHECK(a.measureSeconds == doctest::Approx(0.4));
    CHECK(a.avgFps == doctest::Approx(250.0));
    CHECK(a.onePercentLowFps == doctest::Approx(250.0));
}

TEST_CASE("Frame rates: average is not the mean of per-frame FPS") {
    // 1 frame at 0.5 s (2 FPS) and 500 frames at 1 ms (1000 FPS).
    // Correct: 501 frames in 1.0 s = 501 FPS. The wrong mean would be ~998.
    std::vector<double> times(500, 0.001);
    times.push_back(0.5);
    const FrameRateStats a = evaluateFrameRates(times, 0.0);
    CHECK(a.avgFps == doctest::Approx(501.0));
}

TEST_CASE("Frame rates: 1% lows are the slowest 1% of frames") {
    // 990 fast frames (2 ms) and 10 slow frames (10 ms).
    std::vector<double> times(990, 0.002);
    for (int i = 0; i < 10; ++i) times.insert(times.begin() + i * 50, 0.010);
    const FrameRateStats a = evaluateFrameRates(times, 0.0);
    CHECK(a.countedFrames == 1000);
    CHECK(a.lowFrameCount == 10);
    CHECK(a.onePercentLowFps == doctest::Approx(100.0)); // 10 frames in 0.1 s
    CHECK(a.slowestFrameMs == doctest::Approx(10.0));
    CHECK(a.avgFrameMs == doctest::Approx(2.0));
}

TEST_CASE("Frame rates: a single outlier only pulls lows down proportionally") {
    // 10000 frames at 2 ms, one of them at 50 ms. Lows = 100 slowest frames.
    std::vector<double> times(10000, 0.002);
    times[1234] = 0.050;
    const FrameRateStats a = evaluateFrameRates(times, 0.0);
    CHECK(a.lowFrameCount == 100);
    // 99 * 2 ms + 50 ms = 248 ms for 100 frames
    CHECK(a.onePercentLowFps == doctest::Approx(100.0 / 0.248));
}

TEST_CASE("Frame rates: warmup time is not counted") {
    // 5 s slow (40 frames at 125 ms), then 1000 fast frames at 2 ms.
    std::vector<double> times(40, 0.125);
    times.insert(times.end(), 1000, 0.002);
    const FrameRateStats a = evaluateFrameRates(times, 5.0);
    CHECK(a.totalFrames == 1040);
    CHECK(a.warmupFrames == 40);
    CHECK(a.countedFrames == 1000);
    CHECK(a.avgFps == doctest::Approx(500.0));
    CHECK(a.onePercentLowFps == doctest::Approx(500.0));
}

TEST_CASE("Frame rates: empty or too-short measurement does not crash and does not pass") {
    const FrameRateLimit limit;
    const FrameRateStats empty = evaluateFrameRates({}, 5.0);
    CHECK(empty.countedFrames == 0);
    CHECK_FALSE(meetsFrameRateLimit(empty, limit));

    std::vector<double> shortRun(10, 0.001); // ends during warmup
    const FrameRateStats a = evaluateFrameRates(shortRun, 5.0);
    CHECK(a.countedFrames == 0);
    CHECK_FALSE(meetsFrameRateLimit(a, limit));
}

TEST_CASE("Frame rates: pass threshold 240 FPS average and 165 FPS lows") {
    const FrameRateLimit limit; // Default = plan target
    CHECK(limit.avgFps == 240.0);
    CHECK(limit.onePercentLowFps == 165.0);

    // 250 FPS steady -> passed.
    CHECK(meetsFrameRateLimit(evaluateFrameRates(std::vector<double>(5000, 1.0 / 250.0), 0.0), limit));
    // 200 FPS steady -> average too low.
    CHECK_FALSE(meetsFrameRateLimit(evaluateFrameRates(std::vector<double>(5000, 1.0 / 200.0), 0.0), limit));
    // High average, but 2% of frames at only 100 FPS -> lows too low.
    std::vector<double> stuttery(4900, 1.0 / 400.0);
    stuttery.insert(stuttery.end(), 100, 1.0 / 100.0);
    const FrameRateStats r = evaluateFrameRates(stuttery, 0.0);
    CHECK(r.avgFps > 240.0);
    CHECK(r.onePercentLowFps == doctest::Approx(100.0));
    CHECK_FALSE(meetsFrameRateLimit(r, limit));
}

TEST_CASE("Frame rates: report states result and both metrics") {
    const FrameRateLimit limit;
    const std::string report = formatFrameRateReport(evaluateFrameRates(std::vector<double>(5000, 0.002), 0.0), limit);
    CHECK(report.find("PASSED") != std::string::npos);
    CHECK(report.find("500.0 FPS") != std::string::npos);
    CHECK(report.find("1%") != std::string::npos);
}
