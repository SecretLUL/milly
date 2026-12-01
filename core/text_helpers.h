// Small text helpers shared across accounts, account API, account client,
// diagnostics, and input.
#pragma once

#include <cctype>
#include <string>
#include <utility>

namespace milly {

// Trim leading and trailing whitespace (spaces, tabs, newlines).
inline std::string trim(std::string s) {
    const std::size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return {};
    const std::size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

// Trim whitespace and strip surrounding double quotes ("abc" -> abc).
inline std::string stripQuotes(std::string s) {
    s = trim(std::move(s));
    if (s.size() >= 2 && s.front() == '"' && s.back() == '"') s = s.substr(1, s.size() - 2);
    return s;
}

// Convert all characters to lowercase (std::tolower, C locale).
inline std::string toLower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

} // namespace milly
