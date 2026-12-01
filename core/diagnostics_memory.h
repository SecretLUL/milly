// Anonymous server store & anonymization for crash, exception, and freeze reports.
// Runs in the game core (Windows & Linux) without external libraries.
#pragma once

#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <unordered_map>

namespace milly {

// Strips personal identifiers (Windows user paths, online account names, Bearer/session tokens)
// from log and diagnostics texts while preserving technical data (stack frames, GPU, phase).
std::string anonymizeDiagnosticsText(const std::string& text);

struct DiagnosticsEntry {
    std::string type;    // crash | freeze | exception | unexpected_exit
    std::string version; // package/build revision + protocol
    std::string session; // ephemeral random ID for this run
    std::string report;  // technical diagnostics text
};

class DiagnosticsStore {
public:
    explicit DiagnosticsStore(std::string baseDir, bool rateLimitActive = true);

    void setRateLimit(bool active);

    // Validates inputs & rate limit, anonymizes the text, and atomically saves the report
    // under <baseDir>/diagnose/YYYY-MM-DD_HHMMSS_<type>_<4hex>.txt (without storing IP).
    bool saveReport(const DiagnosticsEntry& entry, const std::string& sourceIp,
                    std::string* fileNameOut = nullptr, std::string* errorOut = nullptr,
                    int* httpCodeOut = nullptr);

    std::string diagnosticsDir() const;

private:
    bool checkRateLimit(const std::string& sourceIp, std::int64_t now);
    void rotateFiles();

    std::string baseDir_;
    bool rateLimitActive_ = true;

    mutable std::mutex mutex_;
    std::unordered_map<std::string, std::deque<std::int64_t>> ipRequests_;
    std::deque<std::int64_t> totalRequests_;
};

} // namespace milly
