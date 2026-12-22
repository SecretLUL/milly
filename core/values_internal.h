// Internal TOML reader helpers for core/values.cpp, core/values_enemies.cpp, and core/values_catalog.cpp.
#pragma once

#include "core/values.h"

#include <toml++/toml.hpp>

#include <cstdint>
#include <initializer_list>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace milly::values_internal {

inline constexpr int FILE_COUNT = 10;
inline constexpr const char* FILES[FILE_COUNT] = {"player.toml", "weapons.toml", "enemies.toml", "attachments.toml",
                                                  "waves.toml",  "perks.toml",   "progress.toml", "pvp.toml",
                                                  "overdrive.toml", "fortress.toml"};
// progress.toml, pvp.toml, overdrive.toml, and fortress.toml do not affect base PvE simulation checksums:
// tuning XP, PvP, Overdrive, or Fortress does not invalidate base PvE recordings.
inline constexpr int FILES_IN_CHECKSUM = 6;

// Reads values from a TOML section and tracks which keys were accessed.
// Unknown keys (typos) are reported as errors.
class Section {
public:
    Section(const toml::table& file, const std::string& fileName, const std::string& name,
            std::vector<std::string>& errors)
        : fileName_(fileName), name_(name), errors_(errors) {
        table_ = file[name].as_table();
        if (!table_) report("Section [" + name + "] is missing.");
    }

    float number(const char* key, double min, double max) {
        read_.insert(key);
        if (!table_) return 0.0f;
        const std::optional<double> val = (*table_)[key].value<double>();
        if (!val) {
            report(std::string("Value \"") + key + "\" is missing or not a number.");
            return 0.0f;
        }
        if (*val < min || *val > max) {
            std::ostringstream text;
            text << "Value \"" << key << "\" = " << *val << " is out of allowed range ("
                 << min << " to " << max << ").";
            report(text.str());
        }
        return static_cast<float>(*val);
    }

    int integer(const char* key, int min, int max) {
        return static_cast<int>(number(key, min, max) + 0.5f);
    }

    std::string text(const char* key) {
        read_.insert(key);
        if (!table_) return {};
        const std::optional<std::string> val = (*table_)[key].value<std::string>();
        if (!val || val->empty()) {
            report(std::string("Text \"") + key + "\" is missing.");
            return {};
        }
        return *val;
    }

    // Like number(), but optional (returns defaultVal if missing).
    float optNumber(const char* key, double min, double max, float defaultVal = 0.0f) {
        read_.insert(key);
        if (!table_ || !table_->contains(key)) return defaultVal;
        return number(key, min, max);
    }

    bool optBool(const char* key, bool defaultVal = false) {
        read_.insert(key);
        if (!table_ || !table_->contains(key)) return defaultVal;
        const std::optional<bool> val = (*table_)[key].value<bool>();
        if (!val) {
            report(std::string("Value \"") + key + "\" must be true or false.");
            return defaultVal;
        }
        return *val;
    }

    std::string optText(const char* key) {
        read_.insert(key);
        if (!table_ || !table_->contains(key)) return {};
        const std::optional<std::string> val = (*table_)[key].value<std::string>();
        if (!val) {
            report(std::string("Value \"") + key + "\" must be a quoted string.");
            return {};
        }
        return *val;
    }

    void error(const std::string& msg) { report(msg); }
    // Mark this key as known (when read by a custom helper).
    void mark(const char* key) { read_.insert(key); }
    const toml::table* table() const { return table_; }

    std::vector<RecoilStep> pattern(const char* key) {
        read_.insert(key);
        std::vector<RecoilStep> result;
        if (!table_) return result;
        const toml::array* list = (*table_)[key].as_array();
        if (!list || list->empty()) {
            report(std::string("List \"") + key + "\" is missing or empty.");
            return result;
        }
        for (const toml::node& entry : *list) {
            const toml::array* pair = entry.as_array();
            std::optional<double> side, up;
            if (pair && pair->size() == 2) {
                side = (*pair)[0].value<double>();
                up = (*pair)[1].value<double>();
            }
            if (!side || !up) {
                report(std::string("In list \"") + key +
                       "\", each entry must be two numbers: [side, up].");
                return {};
            }
            result.push_back({static_cast<float>(*side), static_cast<float>(*up)});
        }
        return result;
    }

    // Reports all keys in the section that were not read.
    void checkUnknown() {
        if (!table_) return;
        for (const auto& [key, val] : *table_) {
            (void)val;
            const std::string name(key.str());
            if (!read_.count(name)) {
                report("Unknown key \"" + name + "\". Possible typo?");
            }
        }
    }

private:
    void report(const std::string& msg) { errors_.push_back(fileName_ + ", [" + name_ + "]: " + msg); }

    const toml::table* table_ = nullptr;
    std::string fileName_;
    std::string name_;
    std::vector<std::string>& errors_;
    std::set<std::string> read_;
};

// Reports sections in a file that are not in the known list.
inline void checkSections(const toml::table& file, const std::string& fileName,
                          std::initializer_list<const char*> known, std::vector<std::string>& errors) {
    for (const auto& [key, val] : file) {
        (void)val;
        const std::string name(key.str());
        bool isKnown = false;
        for (const char* b : known) isKnown = isKnown || name == b;
        if (!isKnown) errors.push_back(fileName + ": Unknown section [" + name + "].");
    }
}

// Parses a hex color like "#6B7A4F".
inline bool parseColor(const std::string& text, std::uint32_t* color) {
    if (text.size() != 7 || text[0] != '#') return false;
    std::uint32_t val = 0;
    for (std::size_t i = 1; i < 7; ++i) {
        const char c = text[i];
        std::uint32_t digit = 0;
        if (c >= '0' && c <= '9') digit = static_cast<std::uint32_t>(c - '0');
        else if (c >= 'a' && c <= 'f') digit = static_cast<std::uint32_t>(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') digit = static_cast<std::uint32_t>(c - 'A' + 10);
        else return false;
        val = val * 16 + digit;
    }
    *color = val;
    return true;
}

void readEnemies(const toml::table& file, Values& values, std::vector<std::string>& errors);
void readProgress(const toml::table& file, Values& values, std::vector<std::string>& errors);

} // namespace milly::values_internal
