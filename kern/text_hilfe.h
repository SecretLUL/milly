// Kleine Text-Helfer (Refactoring Phase 3, 29.11.2026): vorher je eine Kopie in Konten, Konto-API, Konto-Client,
// Diagnose und Tasten.
#pragma once

#include <cctype>
#include <string>
#include <utility>

namespace milly {

// Leerzeichen, Tabs und Zeilenumbrüche vorn und hinten entfernen.
inline std::string kuerzeRand(std::string s) {
    const std::size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return {};
    const std::size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

// Ränder kürzen und umschließende Anführungszeichen entfernen ("abc" -> abc).
inline std::string ohneAnfuehrung(std::string s) {
    s = kuerzeRand(std::move(s));
    if (s.size() >= 2 && s.front() == '"' && s.back() == '"') s = s.substr(1, s.size() - 2);
    return s;
}

// Alle Buchstaben klein (std::tolower, C-Locale).
inline std::string klein(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

} // namespace milly
