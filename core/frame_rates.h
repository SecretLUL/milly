// Frame rate evaluation for the stress test.
#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace milly {

struct FrameRateStats {
    std::size_t totalFrames = 0;   // all measured frames
    std::size_t warmupFrames = 0;  // excluded warmup frames
    std::size_t countedFrames = 0;
    double measureSeconds = 0.0;   // duration of counted frames

    // Average = counted frames divided by measurement duration.
    double avgFps = 0.0;
    // 1% lows = average frame rate of the slowest 1% of all frames.
    double onePercentLowFps = 0.0;
    std::size_t lowFrameCount = 0;

    double slowestFrameMs = 0.0;
    double avgFrameMs = 0.0; // median
};

// frameTimesSeconds: duration of each frame in measurement order.
// warmupSeconds: initial time excluded from measurement.
FrameRateStats evaluateFrameRates(const std::vector<double>& frameTimesSeconds,
                                  double warmupSeconds);

struct FrameRateLimit {
    double avgFps = 240.0;
    double onePercentLowFps = 165.0;
};

bool meetsFrameRateLimit(const FrameRateStats& stats, const FrameRateLimit& limit);

// Short human-readable report for file and console output.
std::string formatFrameRateReport(const FrameRateStats& stats, const FrameRateLimit& limit);

} // namespace milly
