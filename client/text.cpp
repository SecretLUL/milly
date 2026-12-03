#include "client/text.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <set>
#include <string_view>
#include <unordered_map>

namespace milly {

namespace {

// Look up directly with const char* / string_view without allocating a std::string per T() call.
struct TextHash {
    using is_transparent = void;
    std::size_t operator()(std::string_view s) const noexcept { return std::hash<std::string_view>{}(s); }
};
using TextTable = std::unordered_map<std::string, std::string, TextHash, std::equal_to<>>;

// Loaded tables stay alive until process exit (owned by gOwnedTables so ASan/LSan sees no leaks):
// old T()/Tw() pointers remain valid if any caller holds one across a language switch.
const TextTable gEmptyTable;
std::vector<std::unique_ptr<TextTable>> gOwnedTables;
const TextTable* gTextsPtr = &gEmptyTable;
const TextTable* gFallbackTextsPtr = &gEmptyTable;
const TextTable* gTermsPtr = &gEmptyTable;
#define gTexts (*gTextsPtr)
#define gFallbackTexts (*gFallbackTextsPtr)
#define gTerms (*gTermsPtr)
bool gTermsActive = false;
std::set<std::string> gMissingTerms;
std::string gFile;
bool gLoaded = false;
std::set<std::string> gMissing;
std::mutex gMissingMutex;

std::string trim(const std::string& s) {
    std::size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

bool readString(const std::string& s, std::size_t& pos, std::string& out, std::string* error, int lineNum) {
    if (pos >= s.size() || s[pos] != '"') {
        if (error) *error = "Line " + std::to_string(lineNum) + ": value must start with \".";
        return false;
    }
    ++pos;
    out.clear();
    while (pos < s.size()) {
        const char c = s[pos++];
        if (c == '"') return true;
        if (c == '\\') {
            if (pos >= s.size()) {
                if (error) *error = "Line " + std::to_string(lineNum) + ": incomplete escape sequence at end of line.";
                return false;
            }
            const char e = s[pos++];
            switch (e) {
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            default:
                if (error) *error = "Line " + std::to_string(lineNum) + ": unknown escape sequence \\" + std::string(1, e) + ".";
                return false;
            }
        } else {
            out.push_back(c);
        }
    }
    if (error) *error = "Line " + std::to_string(lineNum) + ": missing closing \".";
    return false;
}

// Reads a term file: each line "Source text" = "Target text" (key is the source text).
bool loadTerms(const std::string& file, TextTable& dst) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return false;
    std::string line;
    int lineNum = 0;
    while (std::getline(in, line)) {
        ++lineNum;
        if (lineNum == 1 && line.size() >= 3 && static_cast<unsigned char>(line[0]) == 0xEF) line.erase(0, 3);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const std::string t = trim(line);
        if (t.empty() || t[0] != '"') continue; // skip comments, sections, and blank lines
        std::size_t pos = 0;
        std::string key, value;
        if (!readString(t, pos, key, nullptr, lineNum)) continue;
        while (pos < t.size() && std::isspace(static_cast<unsigned char>(t[pos]))) ++pos;
        if (pos >= t.size() || t[pos] != '=') continue;
        ++pos;
        while (pos < t.size() && std::isspace(static_cast<unsigned char>(t[pos]))) ++pos;
        if (!readString(t, pos, value, nullptr, lineNum)) continue;
        if (!key.empty() && !value.empty()) dst[key] = std::move(value);
    }
    return true;
}

// Replaces every number in text with {0}, {1}, ... and records the numbers ("Kill 5 Rushers" -> "Kill {0} Rushers").
std::string numberPattern(const std::string& s, std::vector<std::string>& numbers) {
    std::string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size();) {
        if (std::isdigit(static_cast<unsigned char>(s[i]))) {
            std::size_t j = i;
            while (j < s.size() && (std::isdigit(static_cast<unsigned char>(s[j])) ||
                                    ((s[j] == '.' || s[j] == ',') && j + 1 < s.size() &&
                                     std::isdigit(static_cast<unsigned char>(s[j + 1])))))
                ++j;
            out += "{" + std::to_string(numbers.size()) + "}";
            numbers.push_back(s.substr(i, j - i));
            i = j;
        } else {
            out.push_back(s[i++]);
        }
    }
    return out;
}

bool hasLetters(std::string_view s) {
    for (const char c : s)
        if (std::isalpha(static_cast<unsigned char>(c)) || static_cast<unsigned char>(c) >= 0x80) return true;
    return false;
}

void recordMissingTerm(std::string_view s) {
    if (!gTermsActive || !hasLetters(s)) return;
    std::lock_guard<std::mutex> lock(gMissingMutex);
    if (gMissingTerms.size() < 2000) gMissingTerms.emplace(s);
}

bool parseTextFile(const std::string& file, TextTable& out, std::string* error) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        if (error) *error = "Language file not found: " + file;
        return false;
    }
    TextTable parsed;
    std::string section;
    std::string line;
    int lineNum = 0;
    while (std::getline(in, line)) {
        ++lineNum;
        if (lineNum == 1 && line.size() >= 3 && static_cast<unsigned char>(line[0]) == 0xEF &&
            static_cast<unsigned char>(line[1]) == 0xBB && static_cast<unsigned char>(line[2]) == 0xBF) {
            line.erase(0, 3); // strip UTF-8 BOM
        }
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const std::string t = trim(line);
        if (t.empty() || t[0] == '#') continue;

        if (t[0] == '[') {
            const std::size_t close = t.find(']');
            if (close == std::string::npos) {
                if (error) *error = file + ", Line " + std::to_string(lineNum) + ": missing closing ].";
                return false;
            }
            const std::string rest = trim(t.substr(close + 1));
            if (!rest.empty() && rest[0] != '#') {
                if (error) *error = file + ", Line " + std::to_string(lineNum) + ": unexpected text after ].";
                return false;
            }
            section = trim(t.substr(1, close - 1));
            continue;
        }

        const std::size_t eq = t.find('=');
        if (eq == std::string::npos) {
            if (error) *error = file + ", Line " + std::to_string(lineNum) + ": expected '='.";
            return false;
        }
        const std::string key = trim(t.substr(0, eq));
        if (key.empty()) {
            if (error) *error = file + ", Line " + std::to_string(lineNum) + ": empty key.";
            return false;
        }
        std::size_t pos = eq + 1;
        while (pos < t.size() && std::isspace(static_cast<unsigned char>(t[pos]))) ++pos;
        std::string value;
        if (!readString(t, pos, value, error, lineNum)) {
            if (error) *error = file + ", " + *error;
            return false;
        }
        const std::string rest = trim(t.substr(pos));
        if (!rest.empty() && rest[0] != '#') {
            if (error) *error = file + ", Line " + std::to_string(lineNum) + ": unexpected text after value.";
            return false;
        }
        const std::string full = section.empty() ? key : (section + "." + key);
        parsed[full] = std::move(value);
    }
    out = std::move(parsed);
    return true;
}

bool isEnglishFile(const std::string& file) {
    std::string name = std::filesystem::path(file).filename().string();
    std::transform(name.begin(), name.end(), name.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return name == "en.toml";
}

} // namespace

bool loadTexts(const std::string& file, std::string* error) {
    auto next = std::make_unique<TextTable>();
    if (!parseTextFile(file, *next, error)) return false;

    // For non-English files, load en.toml (sibling first, then default assets/lang/en.toml) as a
    // per-key fallback so missing translations gracefully show the current English text.
    auto fallback = std::make_unique<TextTable>();
    if (!isEnglishFile(file)) {
        const std::string sibling = (std::filesystem::path(file).parent_path() / "en.toml").string();
        if (!parseTextFile(sibling, *fallback, nullptr)) {
            const std::string defaultEn = languageFileFor("en");
            if (defaultEn != sibling) parseTextFile(defaultEn, *fallback, nullptr);
        }
    }

    // Terms (names from config/*.toml and hardcoded strings): <lang>_terms.toml next to the language file.
    auto terms = std::make_unique<TextTable>();
    gTermsActive = false;
    if (file.size() > 5 && file.compare(file.size() - 5, 5, ".toml") == 0) {
        gTermsActive = loadTerms(file.substr(0, file.size() - 5) + "_terms.toml", *terms);
    }

    gTextsPtr = next.get();
    gOwnedTables.push_back(std::move(next));
    if (!fallback->empty()) {
        gFallbackTextsPtr = fallback.get();
        gOwnedTables.push_back(std::move(fallback));
    } else {
        gFallbackTextsPtr = &gEmptyTable;
    }
    gTermsPtr = terms.get();
    gOwnedTables.push_back(std::move(terms));
    gFile = file;
    gLoaded = true;
    clearMissingTexts();
    return true;
}

int textCount() {
    return static_cast<int>(gTexts.size());
}

const std::string& loadedLanguageFile() {
    return gFile;
}

const char* T(const char* key, const char* fallback) {
    if (!key || !*key) return fallback ? fallback : "";
    const auto it = gTexts.find(std::string_view(key));
    if (it != gTexts.end()) return it->second.c_str();
    if (gLoaded) {
        std::lock_guard<std::mutex> lock(gMissingMutex);
        gMissing.insert(key);
    }
    const auto fb = gFallbackTexts.find(std::string_view(key));
    if (fb != gFallbackTexts.end()) return fb->second.c_str();
    return fallback ? fallback : key;
}

const char* Tw(const char* text) {
    if (!text || !*text || !gTermsActive) return text ? text : "";
    const auto it = gTerms.find(std::string_view(text));
    if (it != gTerms.end()) return it->second.c_str();
    recordMissingTerm(text);
    return text;
}

// Exact match or match via number pattern. Returns false if the text is unknown.
static bool lookupTerm(const std::string& text, std::string& out) {
    if (const auto it = gTerms.find(std::string_view(text)); it != gTerms.end()) {
        out = it->second;
        return true;
    }
    std::vector<std::string> numbers;
    const std::string pattern = numberPattern(text, numbers);
    if (numbers.empty()) return false;
    const auto it = gTerms.find(std::string_view(pattern));
    if (it == gTerms.end()) return false;
    const std::string& v = it->second;
    out.clear();
    for (std::size_t i = 0; i < v.size(); ++i) {
        if (v[i] == '{' && i + 2 < v.size() && std::isdigit(static_cast<unsigned char>(v[i + 1]))) {
            std::size_t j = i + 1, idx = 0;
            while (j < v.size() && std::isdigit(static_cast<unsigned char>(v[j]))) idx = idx * 10 + static_cast<std::size_t>(v[j++] - '0');
            if (j < v.size() && v[j] == '}' && idx < numbers.size()) {
                out += numbers[idx];
                i = j;
                continue;
            }
        }
        out.push_back(v[i]);
    }
    return true;
}

// Boundary between text chunks: before/after a space and before/after „ and “ (UTF-8: E2 80 9E / 9C).
static bool isChunkBoundary(const std::string& s, std::size_t i) {
    if (i == 0 || i >= s.size()) return true;
    if (s[i] == ' ' || s[i - 1] == ' ') return true;
    if (s[i] == ',' || s[i] == '.' || s[i] == ':' || s[i] == ';' || s[i] == ')' || s[i] == '!' || s[i - 1] == '(') return true;
    const auto quote = [&s](std::size_t k) {
        return k + 2 < s.size() && static_cast<unsigned char>(s[k]) == 0xE2 && static_cast<unsigned char>(s[k + 1]) == 0x80 &&
               (static_cast<unsigned char>(s[k + 2]) == 0x9E || static_cast<unsigned char>(s[k + 2]) == 0x9C);
    };
    return quote(i) || (i >= 3 && quote(i - 3));
}

std::string Tw(const std::string& text) {
    if (text.empty() || !gTermsActive) return text;
    // Small per-thread cache: the same texts are queried every frame.
    thread_local const TextTable* cacheTable = nullptr;
    thread_local std::unordered_map<std::string, std::string> cache;
    if (cacheTable != gTermsPtr || cache.size() > 4000) {
        cache.clear();
        cacheTable = gTermsPtr;
    }
    if (const auto it = cache.find(text); it != cache.end()) return it->second;

    std::string out;
    if (!lookupTerm(text, out)) {
        // Composite texts from the core ("250 XP to " + weaponName + " Level 13"): translate the longest
        // known chunk step by step; unknown chunks (numbers, "M4A1") remain unchanged.
        out.clear();
        bool matched = false;
        const std::size_t n = text.size();
        for (std::size_t pos = 0; pos < n;) {
            bool found = false;
            for (std::size_t end = n; end > pos; --end) {
                if (!isChunkBoundary(text, end)) continue;
                const std::string chunk = text.substr(pos, end - pos);
                std::string translated;
                // Very short chunks ("O", "NO", "Du", " in") only match as full text, never as sub-chunks.
                if (chunk.size() < 4 || !hasLetters(chunk) || !lookupTerm(chunk, translated)) continue;
                out += translated;
                pos = end;
                found = matched = true;
                break;
            }
            if (found) continue;
            std::size_t end = pos + 1;
            while (end < n && !isChunkBoundary(text, end)) ++end;
            out.append(text, pos, end - pos);
            pos = end;
        }
        if (!matched) {
            std::vector<std::string> numbers;
            const std::string pattern = numberPattern(text, numbers);
            recordMissingTerm(numbers.empty() ? text : pattern);
            out = text;
        }
    }
    cache.emplace(text, out);
    return out;
}

std::string languageFileFor(const std::string& code) {
    return std::string("assets/lang/") + (code == "de" ? "de" : "en") + ".toml";
}

std::vector<std::string> missingTerms() {
    std::lock_guard<std::mutex> lock(gMissingMutex);
    return std::vector<std::string>(gMissingTerms.begin(), gMissingTerms.end());
}

std::string Tf(const char* key, const char* fallback, std::initializer_list<std::string> values) {
    const std::string_view tmpl = T(key, fallback); // valid until the next loadTexts()
    const std::string* list = values.begin();
    const std::size_t count = values.size();
    std::string out;
    out.reserve(tmpl.size() + 32);
    for (std::size_t i = 0; i < tmpl.size(); ++i) {
        if (tmpl[i] == '{' && i + 2 < tmpl.size() && std::isdigit(static_cast<unsigned char>(tmpl[i + 1]))) {
            std::size_t j = i + 1;
            std::size_t idx = 0;
            while (j < tmpl.size() && std::isdigit(static_cast<unsigned char>(tmpl[j]))) {
                idx = idx * 10 + static_cast<std::size_t>(tmpl[j] - '0');
                ++j;
            }
            if (j < tmpl.size() && tmpl[j] == '}' && idx < count) {
                out += list[idx];
                i = j;
                continue;
            }
        }
        out.push_back(tmpl[i]);
    }
    return out;
}

std::vector<std::string> missingTexts() {
    std::lock_guard<std::mutex> lock(gMissingMutex);
    return std::vector<std::string>(gMissing.begin(), gMissing.end());
}

void clearMissingTexts() {
    std::lock_guard<std::mutex> lock(gMissingMutex);
    gMissing.clear();
    gMissingTerms.clear();
}

} // namespace milly
