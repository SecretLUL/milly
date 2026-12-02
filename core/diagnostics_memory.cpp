#include "core/diagnostics_memory.h"

#include "core/file.h"
#include "core/account.h"
#include "core/rate_limit.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <vector>

namespace milly {

namespace {

inline constexpr std::size_t MAX_DIAGNOSTIC_REPORT_BYTES = 64 * 1024;
inline constexpr std::size_t MAX_DIAGNOSTIC_FILES = 200;
inline constexpr std::size_t MAX_REPORTS_PER_IP_HOUR = 20;
inline constexpr std::size_t MAX_REPORTS_TOTAL_HOUR = 100;
inline constexpr std::int64_t RATE_WINDOW_SEC = 3600;

std::int64_t nowUnixSec() {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

void utcTimeParts(std::tm* out) {
    const std::time_t t = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    *out = tm;
}

bool isAsciiEqualIgnoreCase(const std::string& s, std::size_t pos, const char* pattern) {
    const std::size_t mLen = std::char_traits<char>::length(pattern);
    if (pos + mLen > s.size()) return false;
    for (std::size_t i = 0; i < mLen; ++i) {
        const char a = static_cast<char>(std::tolower(static_cast<unsigned char>(s[pos + i])));
        const char b = static_cast<char>(std::tolower(static_cast<unsigned char>(pattern[i])));
        if (a != b) return false;
    }
    return true;
}

bool isValidType(const std::string& type) {
    return type == "crash" || type == "freeze" || type == "exception" || type == "unexpected_exit";
}

std::string sanitizeVersion(const std::string& raw) {
    std::string out;
    out.reserve(std::min<std::size_t>(raw.size(), 64));
    for (unsigned char c : raw) {
        if (c >= 0x20u && c <= 0x7Eu && c != '\r' && c != '\n') {
            out.push_back(static_cast<char>(c));
            if (out.size() >= 64) break;
        }
    }
    if (out.empty()) out = "unknown";
    return out;
}

std::string sanitizeSession(const std::string& raw) {
    std::string out;
    out.reserve(std::min<std::size_t>(raw.size(), 16));
    for (unsigned char c : raw) {
        const bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F') ||
                        c == '_' || c == '-';
        if (ok) {
            out.push_back(static_cast<char>(c));
            if (out.size() >= 16) break;
        }
    }
    if (out.empty()) out = "00000000";
    return out;
}

bool writeFileAtomicLocal(const std::string& path, const std::string& content, std::string* error) {
    // Intentionally omit paths from messages: they are sent back to external clients.
    switch (milly::writeFileAtomic(path, content, ".tmp")) {
    case AtomicFileError::None: return true;
    case AtomicFileError::Create:
        if (error) *error = "Could not create diagnostic file.";
        return false;
    case AtomicFileError::Write:
        if (error) *error = "Write error on diagnostic file.";
        return false;
    case AtomicFileError::Replace: break;
    }
    if (error) *error = "Could not save diagnostic file.";
    return false;
}

} // namespace

std::string anonymizeDiagnosticsText(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    std::size_t i = 0;
    const std::size_t n = text.size();

    while (i < n) {
        // 1. Windows user paths: [A-Za-z]:\Users\<segment> or [A-Za-z]:/Users/<segment>
        if (i + 9 <= n && std::isalpha(static_cast<unsigned char>(text[i])) && text[i + 1] == ':' &&
            (text[i + 2] == '\\' || text[i + 2] == '/') &&
            isAsciiEqualIgnoreCase(text, i + 3, "users") &&
            (i + 8 < n && (text[i + 8] == '\\' || text[i + 8] == '/'))) {
            std::size_t segStart = i + 9;
            std::size_t j = segStart;
            while (j < n) {
                const char c = text[j];
                if (c == '\\' || c == '/' || c == '\r' || c == '\n' || c == '\t' || c == ' ' ||
                    c == '"' || c == '\'' || c == ')' || c == ';' || c == ',' || c == '<' || c == '>') {
                    break;
                }
                ++j;
            }
            if (j > segStart) {
                out += "<USER>";
                i = j;
                continue;
            }
        }

        // 2. "Online account active: <name> (" / legacy "Online-Konto aktiv: <name> ("
        static constexpr const char* ACCOUNT_EN_PATTERN = "Online account active: ";
        static constexpr std::size_t ACCOUNT_EN_LEN = 23;
        static constexpr const char* ACCOUNT_PATTERN = "Online-Konto aktiv: ";
        static constexpr std::size_t ACCOUNT_LEN = 20;
        if (i + ACCOUNT_EN_LEN <= n && text.compare(i, ACCOUNT_EN_LEN, ACCOUNT_EN_PATTERN) == 0) {
            out += ACCOUNT_EN_PATTERN;
            out += "<ANONYMOUS>";
            std::size_t j = i + ACCOUNT_EN_LEN;
            while (j < n && text[j] != '(' && text[j] != '\r' && text[j] != '\n') ++j;
            if (j < n && text[j] == '(') out += " ";
            i = j;
            continue;
        }
        if (i + ACCOUNT_LEN <= n && text.compare(i, ACCOUNT_LEN, ACCOUNT_PATTERN) == 0) {
            out += ACCOUNT_PATTERN;
            out += "<ANONYMOUS>";
            std::size_t j = i + ACCOUNT_LEN;
            while (j < n && text[j] != '(' && text[j] != '\r' && text[j] != '\n') ++j;
            if (j < n && text[j] == '(') out += " ";
            i = j;
            continue;
        }

        // 3. "Logged in as <name>" / legacy "Angemeldet als <name>"
        static constexpr const char* LOGGED_IN_EN_PATTERN = "Logged in as ";
        static constexpr std::size_t LOGGED_IN_EN_LEN = 13;
        static constexpr const char* LOGGED_IN_PATTERN = "Angemeldet als ";
        static constexpr std::size_t LOGGED_IN_LEN = 15;
        if (i + LOGGED_IN_EN_LEN <= n && text.compare(i, LOGGED_IN_EN_LEN, LOGGED_IN_EN_PATTERN) == 0) {
            out += LOGGED_IN_EN_PATTERN;
            out += "<ANONYMOUS>";
            std::size_t j = i + LOGGED_IN_EN_LEN;
            while (j < n && text[j] != '\r' && text[j] != '\n') ++j;
            i = j;
            continue;
        }
        if (i + LOGGED_IN_LEN <= n && text.compare(i, LOGGED_IN_LEN, LOGGED_IN_PATTERN) == 0) {
            out += LOGGED_IN_PATTERN;
            out += "<ANONYMOUS>";
            std::size_t j = i + LOGGED_IN_LEN;
            while (j < n && text[j] != '\r' && text[j] != '\n') ++j;
            i = j;
            continue;
        }

        // 4. "Username changed to <name>" / legacy "Benutzername geändert zu <name>" -> "<ANONYMOUS>"
        static constexpr const char* NAME_EN_PATTERN = "Username changed to ";
        static constexpr std::size_t NAME_EN_LEN = 20;
        static constexpr const char* NAME_AE_PATTERN = "Benutzername ge\xC3\xA4ndert zu ";
        static constexpr std::size_t NAME_AE_LEN = 26;
        static constexpr const char* NAME_ASCII_PATTERN = "Benutzername geaendert zu ";
        static constexpr std::size_t NAME_ASCII_LEN = 26;
        if (i + NAME_EN_LEN <= n && text.compare(i, NAME_EN_LEN, NAME_EN_PATTERN) == 0) {
            out += NAME_EN_PATTERN;
            out += "<ANONYMOUS>";
            std::size_t j = i + NAME_EN_LEN;
            while (j < n && text[j] != '\r' && text[j] != '\n') ++j;
            i = j;
            continue;
        }
        if (i + NAME_AE_LEN <= n && text.compare(i, NAME_AE_LEN, NAME_AE_PATTERN) == 0) {
            out += NAME_AE_PATTERN;
            out += "<ANONYMOUS>";
            std::size_t j = i + NAME_AE_LEN;
            while (j < n && text[j] != '\r' && text[j] != '\n') ++j;
            i = j;
            continue;
        }
        if (i + NAME_ASCII_LEN <= n && text.compare(i, NAME_ASCII_LEN, NAME_ASCII_PATTERN) == 0) {
            out += NAME_ASCII_PATTERN;
            out += "<ANONYMOUS>";
            std::size_t j = i + NAME_ASCII_LEN;
            while (j < n && text[j] != '\r' && text[j] != '\n') ++j;
            i = j;
            continue;
        }

        // 5. "Bearer <token>" -> "Bearer <REDACTED>"
        if (i + 7 <= n && isAsciiEqualIgnoreCase(text, i, "bearer ") &&
            (i == 0 || !std::isalnum(static_cast<unsigned char>(text[i - 1])))) {
            out += "Bearer <REDACTED>";
            std::size_t j = i + 7;
            while (j < n && text[j] == ' ') ++j;
            while (j < n && !std::isspace(static_cast<unsigned char>(text[j])) &&
                   text[j] != '"' && text[j] != '\'') {
                ++j;
            }
            i = j;
            continue;
        }

        // 6. token = "..." -> token = "<REDACTED>"
        if (i + 5 <= n && isAsciiEqualIgnoreCase(text, i, "token") &&
            (i == 0 || !std::isalnum(static_cast<unsigned char>(text[i - 1])))) {
            std::size_t k = i + 5;
            while (k < n && (text[k] == ' ' || text[k] == '\t')) ++k;
            if (k < n && text[k] == '=') {
                ++k;
                while (k < n && (text[k] == ' ' || text[k] == '\t')) ++k;
                if (k < n && text[k] == '"') {
                    std::size_t q = k + 1;
                    while (q < n && text[q] != '"' && text[q] != '\r' && text[q] != '\n') ++q;
                    if (q < n && text[q] == '"') {
                        out += "token = \"<REDACTED>\"";
                        i = q + 1;
                        continue;
                    }
                }
            }
        }

        out.push_back(text[i]);
        ++i;
    }
    return out;
}

DiagnosticsStore::DiagnosticsStore(std::string baseDir, bool rateLimitActive)
    : baseDir_(std::move(baseDir)), rateLimitActive_(rateLimitActive) {}

void DiagnosticsStore::setRateLimit(bool active) {
    std::lock_guard<std::mutex> lock(mutex_);
    rateLimitActive_ = active;
}

std::string DiagnosticsStore::diagnosticsDir() const {
    if (baseDir_.empty()) return {};
    return (std::filesystem::path(baseDir_) / "diagnostics").string();
}

bool DiagnosticsStore::checkRateLimit(const std::string& sourceIp, std::int64_t now) {
    if (!rateLimitActive_) return true;
    const std::int64_t cutoff = now - RATE_WINDOW_SEC;
    pruneTimeWindow(totalRequests_, cutoff);
    if (totalRequests_.size() >= MAX_REPORTS_TOTAL_HOUR) return false;

    const std::string ipKey = sourceIp.empty() ? "unknown" : sourceIp;
    auto& list = ipRequests_[ipKey];
    pruneTimeWindow(list, cutoff);
    if (list.size() >= MAX_REPORTS_PER_IP_HOUR) return false;

    list.push_back(now);
    totalRequests_.push_back(now);
    return true;
}

void DiagnosticsStore::rotateFiles() {
    namespace fs = std::filesystem;
    if (baseDir_.empty()) return;
    const fs::path dir = fs::path(baseDir_) / "diagnostics";
    std::error_code ec;
    if (!fs::exists(dir, ec)) return;

    std::vector<fs::path> files;
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        if (ec) break;
        if (!entry.is_regular_file(ec)) continue;
        if (entry.path().extension() == ".txt") {
            files.push_back(entry.path());
        }
    }
    if (files.size() <= MAX_DIAGNOSTIC_FILES) return;

    std::sort(files.begin(), files.end(), [](const fs::path& a, const fs::path& b) {
        return a.filename().string() < b.filename().string();
    });
    const std::size_t toDelete = files.size() - MAX_DIAGNOSTIC_FILES;
    for (std::size_t i = 0; i < toDelete; ++i) {
        fs::remove(files[i], ec);
    }
}

bool DiagnosticsStore::saveReport(const DiagnosticsEntry& entry, const std::string& sourceIp,
                                  std::string* fileNameOut, std::string* errorOut, int* httpCodeOut) {
    auto fail = [&](int code, const std::string& msg) {
        if (httpCodeOut) *httpCodeOut = code;
        if (errorOut) *errorOut = msg;
        return false;
    };

    if (!isValidType(entry.type)) {
        return fail(400, "Invalid diagnostic type.");
    }
    if (entry.report.empty()) {
        return fail(400, "Diagnostic report is empty.");
    }
    if (entry.report.size() > MAX_DIAGNOSTIC_REPORT_BYTES) {
        return fail(413, "Diagnostic report too large.");
    }

    const std::string version = sanitizeVersion(entry.version);
    const std::string session = sanitizeSession(entry.session);
    const std::string cleanReport = anonymizeDiagnosticsText(entry.report);

    std::lock_guard<std::mutex> lock(mutex_);
    if (baseDir_.empty()) {
        return fail(503, "Diagnostic storage is not configured.");
    }
    if (!checkRateLimit(sourceIp, nowUnixSec())) {
        return fail(429, "Too many diagnostic reports. Please try again later.");
    }

    namespace fs = std::filesystem;
    const fs::path dir = fs::path(baseDir_) / "diagnostics";
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec) {
        return fail(500, "Could not create diagnostics directory.");
    }

    std::tm utc{};
    utcTimeParts(&utc);

    std::string fileName;
    fs::path targetPath;
    for (int attempt = 0; attempt < 8; ++attempt) {
        std::uint8_t rnd[2] = {0, 0};
        if (!randomBytes(rnd, sizeof rnd)) {
            const auto nowTicks = static_cast<unsigned>(std::chrono::steady_clock::now().time_since_epoch().count());
            rnd[0] = static_cast<std::uint8_t>((nowTicks >> 8) + attempt * 17);
            rnd[1] = static_cast<std::uint8_t>(nowTicks + attempt * 31);
        }
        char nameBuf[96];
        std::snprintf(nameBuf, sizeof nameBuf, "%04d-%02d-%02d_%02d%02d%02d_%s_%02x%02x.txt",
                      utc.tm_year + 1900, utc.tm_mon + 1, utc.tm_mday,
                      utc.tm_hour, utc.tm_min, utc.tm_sec,
                      entry.type.c_str(), static_cast<unsigned>(rnd[0]), static_cast<unsigned>(rnd[1]));
        fileName = nameBuf;
        targetPath = dir / fileName;
        if (!fs::exists(targetPath, ec)) break;
    }

    char utcIso[64];
    std::snprintf(utcIso, sizeof utcIso, "%04d-%02d-%02dT%02d:%02d:%02dZ",
                  utc.tm_year + 1900, utc.tm_mon + 1, utc.tm_mday,
                  utc.tm_hour, utc.tm_min, utc.tm_sec);

    std::ostringstream out;
    out << "# Milly Diagnostic Report (anonymous)\n"
        << "received_utc = " << utcIso << "\n"
        << "type = " << entry.type << "\n"
        << "version = " << version << "\n"
        << "session = " << session << "\n"
        << "---\n"
        << cleanReport;
    if (!cleanReport.empty() && cleanReport.back() != '\n') out << '\n';

    std::string writeError;
    if (!writeFileAtomicLocal(targetPath.string(), out.str(), &writeError)) {
        return fail(500, writeError);
    }

    rotateFiles();
    if (fileNameOut) *fileNameOut = fileName;
    if (httpCodeOut) *httpCodeOut = 200;
    return true;
}

} // namespace milly
