#include <doctest/doctest.h>

#include "client/text.h"
#include "core/values_types.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace {

namespace fs = std::filesystem;

struct TempDir {
    fs::path path;
    explicit TempDir(const std::string& name) : path(fs::temp_directory_path() / name) {
        std::error_code ec;
        fs::remove_all(path, ec);
        fs::create_directories(path, ec);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

void writeFile(const fs::path& file, const std::string& content) {
    std::ofstream out(file, std::ios::binary);
    REQUIRE(out.good());
    out << content;
}

std::string readWholeFile(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return {};
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

// Strips C/C++ line and block comments while keeping string literals intact.
std::string stripCppComments(const std::string& src) {
    std::string out;
    out.reserve(src.size());
    bool inString = false;
    bool inChar = false;
    bool inLineComment = false;
    bool inBlockComment = false;
    for (std::size_t i = 0; i < src.size(); ++i) {
        const char c = src[i];
        const char next = (i + 1 < src.size()) ? src[i + 1] : '\0';
        if (inLineComment) {
            if (c == '\n') {
                inLineComment = false;
                out.push_back('\n');
            }
            continue;
        }
        if (inBlockComment) {
            if (c == '*' && next == '/') {
                inBlockComment = false;
                ++i;
            } else if (c == '\n') {
                out.push_back('\n');
            }
            continue;
        }
        if (inString) {
            out.push_back(c);
            if (c == '\\' && i + 1 < src.size()) {
                out.push_back(src[++i]);
            } else if (c == '"') {
                inString = false;
            }
            continue;
        }
        if (inChar) {
            out.push_back(c);
            if (c == '\\' && i + 1 < src.size()) {
                out.push_back(src[++i]);
            } else if (c == '\'') {
                inChar = false;
            }
            continue;
        }
        if (c == '/' && next == '/') {
            inLineComment = true;
            ++i;
            continue;
        }
        if (c == '/' && next == '*') {
            inBlockComment = true;
            ++i;
            continue;
        }
        if (c == '"') inString = true;
        else if (c == '\'') inChar = true;
        out.push_back(c);
    }
    return out;
}

bool isIdentChar(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_';
}

bool isLowerIdent(std::string_view s) {
    if (s.empty() || !std::islower(static_cast<unsigned char>(s[0]))) return false;
    for (const char c : s) {
        if (!(std::islower(static_cast<unsigned char>(c)) || std::isdigit(static_cast<unsigned char>(c)) || c == '_')) {
            return false;
        }
    }
    return true;
}

bool isFileExtension(std::string_view suffix) {
    static constexpr std::string_view EXTS[] = {
        "toml", "png", "svg", "wav", "ogg", "mp3", "ttf", "otf", "glsl",
        "vert", "frag", "txt", "log", "json", "exe", "bat", "sh", "cpp", "h",
    };
    for (const std::string_view e : EXTS) {
        if (suffix == e) return true;
    }
    return false;
}

std::set<std::string> parseTomlSections(const fs::path& file) {
    std::set<std::string> sections;
    std::ifstream in(file, std::ios::binary);
    std::string line;
    bool firstLine = true;
    while (std::getline(in, line)) {
        if (firstLine && line.size() >= 3 && static_cast<unsigned char>(line[0]) == 0xEF &&
            static_cast<unsigned char>(line[1]) == 0xBB && static_cast<unsigned char>(line[2]) == 0xBF) {
            line.erase(0, 3);
        }
        firstLine = false;
        std::size_t a = 0;
        while (a < line.size() && std::isspace(static_cast<unsigned char>(line[a]))) ++a;
        if (a < line.size() && line[a] == '[') {
            const std::size_t close = line.find(']', a + 1);
            if (close != std::string::npos) {
                std::string sec = line.substr(a + 1, close - a - 1);
                std::size_t s0 = 0, s1 = sec.size();
                while (s0 < s1 && std::isspace(static_cast<unsigned char>(sec[s0]))) ++s0;
                while (s1 > s0 && std::isspace(static_cast<unsigned char>(sec[s1 - 1]))) --s1;
                sec = sec.substr(s0, s1 - s0);
                if (!sec.empty()) sections.insert(std::move(sec));
            }
        }
    }
    return sections;
}

// Extracts direct T("section.key", ...) and Tf("section.key", ...) calls from comment-stripped C++ source.
void scanDirectTextCalls(const std::string& cleanSrc, const std::string& relPath,
                         std::map<std::string, std::set<std::string>>& keys) {
    bool inStr = false;
    bool inChr = false;
    for (std::size_t i = 0; i < cleanSrc.size(); ++i) {
        const char c = cleanSrc[i];
        if (inStr) {
            if (c == '\\' && i + 1 < cleanSrc.size()) ++i;
            else if (c == '"') inStr = false;
            continue;
        }
        if (inChr) {
            if (c == '\\' && i + 1 < cleanSrc.size()) ++i;
            else if (c == '\'') inChr = false;
            continue;
        }
        if (c == '"') {
            inStr = true;
            continue;
        }
        if (c == '\'') {
            inChr = true;
            continue;
        }
        if (c != 'T') continue;
        if (i > 0 && isIdentChar(cleanSrc[i - 1])) continue;
        std::size_t j = i + 1;
        if (j < cleanSrc.size() && cleanSrc[j] == 'f') ++j;
        if (j < cleanSrc.size() && isIdentChar(cleanSrc[j])) continue;
        while (j < cleanSrc.size() && std::isspace(static_cast<unsigned char>(cleanSrc[j]))) ++j;
        if (j >= cleanSrc.size() || cleanSrc[j] != '(') continue;
        ++j;
        while (j < cleanSrc.size() && std::isspace(static_cast<unsigned char>(cleanSrc[j]))) ++j;
        if (j >= cleanSrc.size() || cleanSrc[j] != '"') continue;
        const std::size_t strStart = j + 1;
        std::size_t k = strStart;
        while (k < cleanSrc.size() && cleanSrc[k] != '"') {
            if (cleanSrc[k] == '\\' && k + 1 < cleanSrc.size()) ++k;
            ++k;
        }
        if (k < cleanSrc.size() && k > strStart) {
            keys[cleanSrc.substr(strStart, k - strStart)].insert(relPath);
        }
    }
}

// Extracts table-driven localization key literals ("<en_section>.<key>") in client/ files
// (e.g. keys.cpp ACTIONS, workbench_values.cpp CHANGE_NAMES, workbench_loadout.cpp equipment tables).
void scanSectionPrefixedLiterals(const std::string& cleanSrc, const std::string& relPath,
                                 const std::set<std::string>& sections,
                                 std::map<std::string, std::set<std::string>>& keys) {
    bool inChr = false;
    for (std::size_t i = 0; i < cleanSrc.size(); ++i) {
        const char c = cleanSrc[i];
        if (inChr) {
            if (c == '\\' && i + 1 < cleanSrc.size()) ++i;
            else if (c == '\'') inChr = false;
            continue;
        }
        if (c == '\'') {
            inChr = true;
            continue;
        }
        if (c != '"') continue;
        const std::size_t start = i + 1;
        std::size_t end = start;
        while (end < cleanSrc.size() && cleanSrc[end] != '"') {
            if (cleanSrc[end] == '\\' && end + 1 < cleanSrc.size()) ++end;
            ++end;
        }
        if (end < cleanSrc.size()) {
            const std::string_view lit(cleanSrc.data() + start, end - start);
            const std::size_t dot = lit.find('.');
            if (dot != std::string_view::npos && lit.find('.', dot + 1) == std::string_view::npos) {
                const std::string_view sec = lit.substr(0, dot);
                const std::string_view key = lit.substr(dot + 1);
                if (isLowerIdent(sec) && isLowerIdent(key) && !isFileExtension(key) &&
                    sections.find(std::string(sec)) != sections.end()) {
                    keys[std::string(lit)].insert(relPath);
                }
            }
        }
        i = end;
    }
}

} // namespace

TEST_CASE("T() and Tf() fall back to sibling en.toml when keys are missing in de.toml") {
    TempDir dir("milly_test_text_fallback");
    const fs::path enFile = dir.path / "en.toml";
    const fs::path deFile = dir.path / "de.toml";

    writeFile(enFile,
              "[menu]\n"
              "play = \"PLAY\"\n"
              "new_mode = \"NEW MODE\"\n"
              "wave_info = \"Wave {0} of {1}\"\n");
    writeFile(deFile,
              "[menu]\n"
              "play = \"SPIELEN\"\n");

    std::string err;
    REQUIRE(milly::loadTexts(deFile.string(), &err));
    CHECK(err.empty());
    CHECK(milly::textCount() == 1);

    // Key present in de.toml uses German text.
    const char* germanPlay = milly::T("menu.play", "Inline Play");
    CHECK(std::string(germanPlay) == "SPIELEN");

    // Key missing in de.toml falls back to en.toml (over inline fallback and nullptr fallback).
    CHECK(std::string(milly::T("menu.new_mode", "Stale Inline")) == "NEW MODE");
    CHECK(std::string(milly::T("menu.new_mode")) == "NEW MODE");
    CHECK(milly::Tf("menu.wave_info", "Inline {0}/{1}", {"3", "10"}) == "Wave 3 of 10");

    // Key missing from both de.toml and en.toml falls back to inline fallback or key itself.
    CHECK(std::string(milly::T("menu.unknown_key_xyz", "Inline Fallback")) == "Inline Fallback");
    CHECK(std::string(milly::T("menu.unknown_key_xyz")) == "menu.unknown_key_xyz");

    // Missing keys from de.toml are still recorded for diagnostics (even when en.toml supplied text).
    const auto missing = milly::missingTexts();
    CHECK(std::find(missing.begin(), missing.end(), "menu.new_mode") != missing.end());
    CHECK(std::find(missing.begin(), missing.end(), "menu.wave_info") != missing.end());
    CHECK(std::find(missing.begin(), missing.end(), "menu.unknown_key_xyz") != missing.end());
    CHECK(std::find(missing.begin(), missing.end(), "menu.play") == missing.end());

    // Switching back to en.toml clears missing list and keeps earlier T() pointer valid (ASan check).
    REQUIRE(milly::loadTexts(enFile.string(), &err));
    CHECK(milly::textCount() == 3);
    CHECK(std::string(germanPlay) == "SPIELEN");
    CHECK(std::string(milly::T("menu.play", "Inline")) == "PLAY");
    CHECK(milly::missingTexts().empty());
}

TEST_CASE("Repository language files load cleanly") {
    const fs::path langDir = fs::path(MILLY_SOURCE_DIR) / "assets" / "lang";
    std::string err;
    REQUIRE(milly::loadTexts((langDir / "en.toml").string(), &err));
    CHECK(milly::textCount() > 100);
    CHECK(std::string(milly::T("main_menu.play")).size() > 0);
    // de.toml is syntax-checked only; missing German keys are synced in batches before releases
    // and fall back per-key to en.toml at runtime.
    REQUIRE(milly::loadTexts((langDir / "de.toml").string(), &err));
    CHECK(milly::textCount() > 100);
    CHECK(std::string(milly::T("main_menu.play")).size() > 0);
}

TEST_CASE("All code-referenced text keys exist in assets/lang/en.toml") {
    const fs::path root(MILLY_SOURCE_DIR);
    const fs::path enPath = root / "assets" / "lang" / "en.toml";

    std::string err;
    REQUIRE_MESSAGE(milly::loadTexts(enPath.string(), &err), "Failed to load en.toml: " << err);
    milly::clearMissingTexts();

    const std::set<std::string> sections = parseTomlSections(enPath);
    REQUIRE(sections.size() >= 20);

    std::map<std::string, std::set<std::string>> referencedKeys;

    // 1. Direct T("...") / Tf("...") calls across client/, core/, and server/,
    //    plus section-prefixed lookup-table keys across client/.
    for (const char* dirName : {"client", "core", "server"}) {
        const fs::path dir = root / dirName;
        if (!fs::is_directory(dir)) continue;
        const bool isClient = (std::string_view(dirName) == "client");
        for (const auto& entry : fs::recursive_directory_iterator(dir)) {
            if (!entry.is_regular_file()) continue;
            const std::string ext = entry.path().extension().string();
            if (ext != ".cpp" && ext != ".h") continue;
            const std::string raw = readWholeFile(entry.path());
            const std::string clean = stripCppComments(raw);
            const std::string rel = fs::relative(entry.path(), root).generic_string();
            scanDirectTextCalls(clean, rel, referencedKeys);
            if (isClient) scanSectionPrefixedLiterals(clean, rel, sections, referencedKeys);
        }
    }

    // 2. Core metadata tables (FieldUpgradeInfo & KillstreakInfo).
    for (int i = 0; i < milly::FIELD_COUNT; ++i) {
        const milly::FieldUpgradeInfo fi = milly::fieldUpgradeInfo(static_cast<milly::FieldUpgradeKind>(i));
        const std::string src = std::string("core fieldUpgradeInfo(") + fi.id + ")";
        referencedKeys[fi.shortKey].insert(src);
        referencedKeys[fi.longKey].insert(src);
        referencedKeys[fi.infoKey].insert(src);
    }
    for (int i = 0; i < milly::KILLSTREAK_COUNT; ++i) {
        const milly::KillstreakInfo ki = milly::killstreakInfo(static_cast<milly::KillstreakKind>(i));
        const std::string src = std::string("core killstreakInfo(") + ki.id + ")";
        referencedKeys[ki.nameKey].insert(src);
        referencedKeys[ki.shortKey].insert(src);
        referencedKeys[ki.descKey].insert(src);
    }

    REQUIRE(referencedKeys.size() > 500);

    // 3. Look up every referenced key strictly against en.toml (de.toml is intentionally NOT checked here).
    for (const auto& [key, sources] : referencedKeys) {
        (void)sources;
        (void)milly::T(key.c_str());
    }

    const std::vector<std::string> missing = milly::missingTexts();
    if (!missing.empty()) {
        std::ostringstream msg;
        msg << "Missing " << missing.size() << " text key(s) in assets/lang/en.toml:";
        for (const std::string& key : missing) {
            msg << "\n  - " << key << " (referenced by ";
            const auto it = referencedKeys.find(key);
            if (it != referencedKeys.end()) {
                bool first = true;
                for (const std::string& src : it->second) {
                    if (!first) msg << ", ";
                    msg << src;
                    first = false;
                }
            }
            msg << ")";
        }
        FAIL_CHECK(msg.str());
    }
    MESSAGE("Verified " << referencedKeys.size() << " referenced text keys against assets/lang/en.toml (0 missing)");
}
