#include "core/frame_rates.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>

namespace milly {

FrameRateStats evaluateFrameRates(const std::vector<double>& frameTimesSeconds,
                                  double warmupSeconds) {
    FrameRateStats s;
    s.totalFrames = frameTimesSeconds.size();

    // Skip warmup time: discard frames until warmup duration has elapsed.
    std::size_t start = 0;
    double elapsed = 0.0;
    while (start < frameTimesSeconds.size() && elapsed < warmupSeconds) {
        elapsed += frameTimesSeconds[start];
        ++start;
    }
    s.warmupFrames = start;

    std::vector<double> counted(frameTimesSeconds.begin() + static_cast<std::ptrdiff_t>(start),
                                frameTimesSeconds.end());
    s.countedFrames = counted.size();
    if (counted.empty()) return s;

    double sum = 0.0;
    for (double t : counted) sum += t;
    s.measureSeconds = sum;
    if (sum > 0.0) s.avgFps = static_cast<double>(counted.size()) / sum;

    // Slowest first.
    std::sort(counted.begin(), counted.end(), std::greater<double>());
    s.slowestFrameMs = counted.front() * 1000.0;
    s.avgFrameMs = counted[counted.size() / 2] * 1000.0;

    // Slowest 1% (rounded up, at least one frame).
    std::size_t count = static_cast<std::size_t>(std::ceil(static_cast<double>(counted.size()) * 0.01));
    count = std::clamp<std::size_t>(count, 1, counted.size());
    double sumLows = 0.0;
    for (std::size_t i = 0; i < count; ++i) sumLows += counted[i];
    s.lowFrameCount = count;
    if (sumLows > 0.0) s.onePercentLowFps = static_cast<double>(count) / sumLows;
    return s;
}

bool meetsFrameRateLimit(const FrameRateStats& s, const FrameRateLimit& limit) {
    return s.countedFrames > 0 && s.avgFps >= limit.avgFps &&
           s.onePercentLowFps >= limit.onePercentLowFps;
}

std::string formatFrameRateReport(const FrameRateStats& s, const FrameRateLimit& limit) {
    char text[1024];
    std::snprintf(
        text, sizeof text,
        "Result:              %s\n"
        "Average:             %.1f FPS   (Limit: at least %.0f)\n"
        "1%% Lows:             %.1f FPS   (Limit: at least %.0f)\n"
        "Slowest Frame:       %.2f ms\n"
        "Median Frame:        %.3f ms\n"
        "Duration:            %.1f s with %zu frames\n"
        "Warmup:              %zu frames excluded\n"
        "Low Frame Count:     %zu\n",
        meetsFrameRateLimit(s, limit) ? "PASSED" : "FAILED", s.avgFps, limit.avgFps,
        s.onePercentLowFps, limit.onePercentLowFps, s.slowestFrameMs, s.avgFrameMs,
        s.measureSeconds, s.countedFrames, s.warmupFrames, s.lowFrameCount);
    return text;
}

} // namespace milly
