#include <doctest/doctest.h>

#include "core/game_state.h"
#include "core/values.h"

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

std::string readWholeFile(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return {};
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

// Strips C/C++ line and block comments while preserving string literals so commented-out code
// does not cause false positives.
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

bool isValidIconName(std::string_view s) {
    if (s.empty()) return false;
    for (const char c : s) {
        if (!(std::islower(static_cast<unsigned char>(c)) || std::isdigit(static_cast<unsigned char>(c)) || c == '_')) {
            return false;
        }
    }
    return true;
}

std::string trim(std::string_view sv) {
    std::size_t a = 0;
    std::size_t b = sv.size();
    while (a < b && std::isspace(static_cast<unsigned char>(sv[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(sv[b - 1]))) --b;
    return std::string(sv.substr(a, b - a));
}

// Extracts the `argIndex`-th top-level argument (0-based) from a function call starting at `openParen`.
// Returns empty string on parse failure.
std::string extractCallArg(const std::string& src, std::size_t openParen, int argIndex) {
    if (openParen >= src.size() || src[openParen] != '(') return {};
    int depth = 0;
    int currentArg = 0;
    bool inStr = false;
    bool inChr = false;
    std::size_t argStart = openParen + 1;
    for (std::size_t i = openParen + 1; i < src.size(); ++i) {
        const char c = src[i];
        if (inStr) {
            if (c == '\\' && i + 1 < src.size()) ++i;
            else if (c == '"') inStr = false;
            continue;
        }
        if (inChr) {
            if (c == '\\' && i + 1 < src.size()) ++i;
            else if (c == '\'') inChr = false;
            continue;
        }
        if (c == '"') {
            inStr = true;
        } else if (c == '\'') {
            inChr = true;
        } else if (c == '(' || c == '[' || c == '{') {
            ++depth;
        } else if (c == ')' || c == ']' || c == '}') {
            if (depth == 0) {
                if (c == ')' && currentArg == argIndex) {
                    return trim(std::string_view(src).substr(argStart, i - argStart));
                }
                return {};
            }
            --depth;
        } else if (c == ',' && depth == 0) {
            if (currentArg == argIndex) {
                return trim(std::string_view(src).substr(argStart, i - argStart));
            }
            ++currentArg;
            argStart = i + 1;
        }
    }
    return {};
}

// Extracts string literal icon name(s) from an argument expression:
// - exact literal: "lock"
// - ternary of literals: cond ? "check" : "lock"
void extractIconLiteralsFromExpr(const std::string& expr, std::vector<std::string>& out) {
    if (expr.size() >= 2 && expr.front() == '"' && expr.back() == '"') {
        // Make sure there is no unescaped quote in the middle (e.g. `"perk_" + id` starts/ends differently anyway).
        if (expr.find('"', 1) == expr.size() - 1) {
            const std::string inner = expr.substr(1, expr.size() - 2);
            if (isValidIconName(inner)) out.push_back(inner);
        }
        return;
    }
    const std::size_t qPos = expr.find('?');
    if (qPos == std::string::npos) return;
    const std::size_t colonPos = expr.find(':', qPos + 1);
    if (colonPos == std::string::npos) return;
    extractIconLiteralsFromExpr(trim(std::string_view(expr).substr(qPos + 1, colonPos - qPos - 1)), out);
    extractIconLiteralsFromExpr(trim(std::string_view(expr).substr(colonPos + 1)), out);
}

// Scans a C++ source file for direct icon-API call sites and collects referenced icon literals.
void scanClientFileForIcons(const std::string& cleanSrc, const std::string& relPath,
                            std::map<std::string, std::set<std::string>>& refs) {
    struct CallSpec {
        const char* token;
        int argIndex;
        bool isMethod; // preceded by '.' rather than identifier boundary
    };
    static constexpr CallSpec CALLS[] = {
        {"menuIcon", 0, false},
        {"menuIconAt", 1, false},
        {"menuIconCentered", 1, false},
        {"menuTile", 0, false},
        {"highlightCard", 0, false},
        {"drawIconTile", 1, false},
        {"colLeft", 0, false},
        {"practiceRow", 0, false},
        {"xpRow", 0, false},
        {"drawPvpLobbyButton", 9, false},
        {"draw", 0, true},
        {"drawCentered", 0, true},
        {"drawWithShadow", 0, true},
        {"width", 0, true},
        {"aspectRatio", 0, true},
        {"texture", 0, true},
    };
    static constexpr std::string_view ICON_RECEIVERS[] = {"icons()", "ico", "ic"};

    for (const CallSpec& spec : CALLS) {
        const std::string_view tok(spec.token);
        std::size_t pos = 0;
        while ((pos = cleanSrc.find(tok, pos)) != std::string::npos) {
            const std::size_t afterTok = pos + tok.size();
            if (spec.isMethod) {
                // Must be immediately preceded by '.' and an icon-registry receiver (icons(), ico, f.ico, ic).
                if (pos == 0 || cleanSrc[pos - 1] != '.') {
                    pos = afterTok;
                    continue;
                }
                std::size_t recEnd = pos - 1;
                while (recEnd > 0 && std::isspace(static_cast<unsigned char>(cleanSrc[recEnd - 1]))) --recEnd;
                bool matchedReceiver = false;
                for (const std::string_view rec : ICON_RECEIVERS) {
                    if (recEnd >= rec.size() &&
                        cleanSrc.compare(recEnd - rec.size(), rec.size(), rec) == 0 &&
                        (recEnd == rec.size() || !isIdentChar(cleanSrc[recEnd - rec.size() - 1]))) {
                        matchedReceiver = true;
                        break;
                    }
                }
                if (!matchedReceiver) {
                    pos = afterTok;
                    continue;
                }
            } else {
                if (pos > 0 && isIdentChar(cleanSrc[pos - 1])) {
                    pos = afterTok;
                    continue;
                }
            }

            std::size_t p = afterTok;
            while (p < cleanSrc.size() && std::isspace(static_cast<unsigned char>(cleanSrc[p]))) ++p;
            if (p >= cleanSrc.size() || cleanSrc[p] != '(') {
                pos = afterTok;
                continue;
            }

            const std::string arg = extractCallArg(cleanSrc, p, spec.argIndex);
            if (!arg.empty() && arg.find("const char*") == std::string::npos &&
                arg.find("string_view") == std::string::npos) {
                std::vector<std::string> names;
                extractIconLiteralsFromExpr(arg, names);
                for (const std::string& n : names) refs[n].insert(relPath);
            }
            pos = afterTok;
        }
    }
}

const char* enemyIconName(milly::EnemyType type) {
    switch (type) {
    case milly::EnemyType::Soldier: return "enemy_soldier";
    case milly::EnemyType::Rusher: return "enemy_rusher";
    case milly::EnemyType::Armored: return "enemy_heavy";
    case milly::EnemyType::Juggernaut: return "enemy_juggernaut";
    case milly::EnemyType::Infiltrator: return "enemy_infiltrator";
    case milly::EnemyType::Grenadier: return "enemy_grenadier";
    case milly::EnemyType::Sniper: return "enemy_sniper";
    case milly::EnemyType::Bomber: return "enemy_bomber";
    case milly::EnemyType::Shieldbearer: return "enemy_shieldbearer";
    case milly::EnemyType::Pyro: return "enemy_pyro";
    case milly::EnemyType::Phantom: return "enemy_phantom";
    case milly::EnemyType::Technician: return "enemy_technician";
    case milly::EnemyType::CommanderVex: return "enemy_vex";
    case milly::EnemyType::K9: return "enemy_k9";
    }
    return "";
}

} // namespace

TEST_CASE("All referenced icons and profile SVGs exist and are valid SVG files") {
    using namespace milly;

    const fs::path root(MILLY_SOURCE_DIR);
    const fs::path iconsDir = root / "assets" / "icons";
    const fs::path profileDir = root / "assets" / "profile";

    REQUIRE_MESSAGE(fs::is_directory(iconsDir), "Missing assets/icons directory: " << iconsDir.string());
    REQUIRE_MESSAGE(fs::is_directory(profileDir), "Missing assets/profile directory: " << profileDir.string());

    // 1. Inventory all SVGs in assets/icons/ and verify basic SVG validity.
    std::set<std::string> availableIcons;
    std::vector<std::string> invalidSvgs;
    for (const auto& entry : fs::directory_iterator(iconsDir)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".svg") continue;
        const std::string stem = entry.path().stem().string();
        availableIcons.insert(stem);
        const std::string content = readWholeFile(entry.path());
        if (content.empty() || content.find("<svg") == std::string::npos) {
            invalidSvgs.push_back("assets/icons/" + entry.path().filename().string());
        }
    }
    CHECK(availableIcons.size() >= 150);

    // Also verify app icon and custom profile SVGs are readable and valid.
    {
        const fs::path appIcon = root / "assets" / "milly.svg";
        const std::string content = readWholeFile(appIcon);
        const bool validAppIcon = !content.empty() && content.find("<svg") != std::string::npos;
        CHECK_MESSAGE(validAppIcon, "Missing or invalid application icon: assets/milly.svg");
    }
    std::set<std::string> availableProfileFiles;
    for (const auto& entry : fs::directory_iterator(profileDir)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".svg") continue;
        availableProfileFiles.insert(entry.path().filename().string());
        const std::string content = readWholeFile(entry.path());
        if (content.empty() || content.find("<svg") == std::string::npos) {
            invalidSvgs.push_back("assets/profile/" + entry.path().filename().string());
        }
    }
    if (!invalidSvgs.empty()) {
        std::ostringstream msg;
        msg << "Found " << invalidSvgs.size() << " empty or invalid SVG file(s):";
        for (const std::string& p : invalidSvgs) msg << "\n  - " << p;
        FAIL_CHECK(msg.str());
    }

    // 2. Collect every icon referenced by core/config catalogs and client code.
    std::map<std::string, std::set<std::string>> referencedIcons;
    auto requireIcon = [&](const std::string& name, const std::string& source) {
        if (name.empty()) {
            FAIL_CHECK("Empty icon name referenced by " << source);
            return;
        }
        referencedIcons[name].insert(source);
    };

    // Weapons (all WEAPON_COUNT classes + Juggernaut minigun)
    for (int i = 0; i < WEAPON_COUNT; ++i) {
        const auto wc = static_cast<WeaponClass>(i);
        requireIcon(std::string("weapon_") + weaponId(wc), "core WeaponClass::" + std::string(weaponId(wc)));
    }
    requireIcon("weapon_minigun", "core KillstreakKind::JuggernautSuit");

    // Weapon categories
    for (int i = 0; i < CATEGORY_COUNT; ++i) {
        const auto cat = static_cast<WeaponCategory>(i);
        requireIcon(std::string("category_") + categoryId(cat), "core WeaponCategory::" + std::string(categoryId(cat)));
    }

    // Medals
    for (int i = 0; i < MEDAL_COUNT; ++i) {
        const auto m = static_cast<Medal>(i);
        requireIcon(std::string("medal_") + medalId(m), "core Medal::" + std::string(medalId(m)));
    }

    // Attachment slots
    for (int i = 0; i < SLOT_COUNT; ++i) {
        const auto s = static_cast<Slot>(i);
        const std::string icon = (s == Slot::ConversionKit) ? "slot_conversion" : (std::string("slot_") + slotId(s));
        requireIcon(icon, "core Slot::" + std::string(slotId(s)));
    }

    // Field upgrades & killstreaks
    for (int i = 0; i < FIELD_COUNT; ++i) {
        const FieldUpgradeInfo info = fieldUpgradeInfo(static_cast<FieldUpgradeKind>(i));
        requireIcon(info.icon ? info.icon : "", "core fieldUpgradeInfo(" + std::string(info.id) + ")");
    }
    for (int i = 0; i < KILLSTREAK_COUNT; ++i) {
        const KillstreakInfo info = killstreakInfo(static_cast<KillstreakKind>(i));
        requireIcon(info.icon ? info.icon : "", "core killstreakInfo(" + std::string(info.id) + ")");
    }

    // Fortress turret & structure families (14 bespoke square 1:1 SVGs)
    for (int i = 1; i <= STRUCTURE_KIND_COUNT; ++i) {
        const auto kind = static_cast<StructureKind>(i);
        const std::string icon = structureIcon(kind);
        requireIcon(icon, "core structureIcon(" + std::string(structureId(kind)) + ")");
        const std::string svg = readWholeFile(iconsDir / (icon + ".svg"));
        CHECK_MESSAGE(svg.find("viewBox=\"0 0 24 24\"") != std::string::npos,
                      "Fortress structure icon must use square viewBox=\"0 0 24 24\": assets/icons/" << icon << ".svg");
        CHECK_MESSAGE(svg.find("width=\"192\" height=\"192\"") != std::string::npos,
                      "Fortress structure icon must be square 192x192: assets/icons/" << icon << ".svg");
    }

    // Enemy types + range dummy
    for (int i = 0; i < ENEMY_TYPE_COUNT; ++i) {
        const auto et = static_cast<EnemyType>(i);
        requireIcon(enemyIconName(et), "core EnemyType(" + std::to_string(i) + ")");
    }
    requireIcon("dummy", "client/hud_status.cpp enemyIcon(dummy)");

    // Config-driven perks & profile items (config/perks.toml, config/progress.toml)
    std::string valErr;
    const auto loadedValues = loadValues((root / "config").string(), &valErr);
    REQUIRE_MESSAGE(loadedValues.has_value(), "loadValues failed: " << valErr);
    const Values& values = *loadedValues;
    for (const PerkValues& perk : values.perks) {
        requireIcon("perk_" + perk.id, "config/perks.toml (" + perk.id + ")");
    }
    std::vector<std::string> missingProfileFiles;
    for (const ProfileItemValues& item : values.progress.profileItems) {
        if (!item.icon.empty()) {
            requireIcon(item.icon, "config/progress.toml [profile." + item.id + "]");
        }
        if (!item.file.empty() && availableProfileFiles.find(item.file) == availableProfileFiles.end()) {
            missingProfileFiles.push_back(item.file + " (from [profile." + item.id + "])");
        }
    }
    if (!missingProfileFiles.empty()) {
        std::ostringstream msg;
        msg << "Missing " << missingProfileFiles.size() << " profile SVG file(s) in assets/profile/:";
        for (const std::string& f : missingProfileFiles) msg << "\n  - " << f;
        FAIL_CHECK(msg.str());
    }

    // Direct icon references in client/*.cpp and client/*.h
    const fs::path clientDir = root / "client";
    REQUIRE(fs::is_directory(clientDir));
    for (const auto& entry : fs::recursive_directory_iterator(clientDir)) {
        if (!entry.is_regular_file()) continue;
        const std::string ext = entry.path().extension().string();
        if (ext != ".cpp" && ext != ".h") continue;
        const std::string raw = readWholeFile(entry.path());
        const std::string clean = stripCppComments(raw);
        const std::string rel = fs::relative(entry.path(), root).generic_string();
        scanClientFileForIcons(clean, rel, referencedIcons);
    }

    // 3. Verify every referenced icon has a matching SVG in assets/icons/.
    std::vector<std::string> missingIcons;
    for (const auto& [name, sources] : referencedIcons) {
        if (availableIcons.find(name) == availableIcons.end()) {
            std::string entry = name + " (referenced by ";
            bool first = true;
            for (const std::string& src : sources) {
                if (!first) entry += ", ";
                entry += src;
                first = false;
            }
            entry += ")";
            missingIcons.push_back(std::move(entry));
        }
    }

    if (!missingIcons.empty()) {
        std::ostringstream msg;
        msg << "Missing " << missingIcons.size() << " icon SVG file(s) in assets/icons/:";
        for (const std::string& m : missingIcons) msg << "\n  - " << m;
        FAIL_CHECK(msg.str());
    }
    MESSAGE("Verified " << referencedIcons.size() << " referenced icon names against " << availableIcons.size()
                      << " SVG files in assets/icons/ (0 missing)");
}
