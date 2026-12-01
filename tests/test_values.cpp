#include <doctest/doctest.h>

#include "helpers.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <thread>

using namespace milly;
using namespace test_helpers;

namespace {

// Finds the line "name = value" and returns start of name, start and end of value.
// This keeps tests independent of the exact numbers currently in config files.
struct MatchSpan {
    std::size_t name = std::string::npos, valStart = 0, valEnd = 0;
};
MatchSpan findKey(const std::string& text, const std::string& name) {
    std::size_t line = 0;
    while (line < text.size()) {
        std::size_t end = text.find('\n', line);
        if (end == std::string::npos) end = text.size();
        const std::size_t start = text.find_first_not_of(" \t", line);
        if (start != std::string::npos && text.compare(start, name.size(), name) == 0) {
            const std::size_t after = start + name.size();
            const std::size_t eq = text.find_first_not_of(" \t", after);
            if (eq < end && text[eq] == '=') {
                MatchSpan f;
                f.name = start;
                f.valStart = eq + 1;
                f.valEnd = std::min(text.find('#', f.valStart), end);
                while (f.valEnd > f.valStart && (text[f.valEnd - 1] == ' ' || text[f.valEnd - 1] == '\r')) {
                    --f.valEnd;
                }
                return f;
            }
        }
        line = end + 1;
    }
    return {};
}

std::string setKey(std::string text, const std::string& name, const std::string& value) {
    const MatchSpan f = findKey(text, name);
    REQUIRE_MESSAGE(f.name != std::string::npos, "Key missing in config file: " << name);
    text.replace(f.valStart, f.valEnd - f.valStart, " " + value);
    return text;
}

std::string renameKey(std::string text, const std::string& name, const std::string& newName) {
    const MatchSpan f = findKey(text, name);
    REQUIRE_MESSAGE(f.name != std::string::npos, "Key missing in config file: " << name);
    text.replace(f.name, name.size(), newName);
    return text;
}

struct ConfigTexts {
    std::string player = readConfigFile("player.toml");
    std::string weapons = readConfigFile("weapons.toml");
    std::string enemies = readConfigFile("enemies.toml");
    std::string attachments = readConfigFile("attachments.toml");
    std::optional<Values> load(std::string* err) const {
        return loadValuesFromText(player, weapons, enemies, attachments, err);
    }
};

} // namespace

TEST_CASE("Values: project config files are valid") {
    std::string err;
    const auto values = loadValues(configDir(), &err);
    REQUIRE_MESSAGE(values.has_value(), err);
    CHECK(values->player.walkSpeed > 0.0f);
    CHECK(values->player.sprintSpeed > values->player.walkSpeed);
    CHECK(values->player.crouchSpeed < values->player.walkSpeed);
    CHECK(values->assaultRifle.magazine > 0);
    CHECK(values->assaultRifle.recoilPattern.size() >= 4);
    CHECK(values->soldier.health > 0.0f);
    CHECK(values->checksum != 0);
}

TEST_CASE("Values: weapon name comes from config file") {
    CHECK_FALSE(loadTestValues()->assaultRifle.name.empty());
    // Changing the name in the file changes it in the game.
    ConfigTexts d;
    d.weapons = setKey(d.weapons, "name", "\"TestRifle\"");
    std::string err;
    const auto modified = d.load(&err);
    REQUIRE_MESSAGE(modified.has_value(), err);
    CHECK(modified->assaultRifle.name == "TestRifle");
}

TEST_CASE("Values: a changed value arrives in the game") {
    ConfigTexts d;
    d.weapons = setKey(d.weapons, "magazine", "45");
    d.player = setKey(d.player, "walk_speed", "6.5");
    d.enemies = setKey(d.enemies, "count", "9");
    std::string err;
    const auto values = d.load(&err);
    REQUIRE_MESSAGE(values.has_value(), err);
    CHECK(values->assaultRifle.magazine == 45);
    CHECK(values->player.walkSpeed == doctest::Approx(6.5f));
    CHECK(values->soldier.count == 9);
}

TEST_CASE("Values: typo in a key name is reported") {
    ConfigTexts d;
    d.weapons = renameKey(d.weapons, "damage", "damge");
    std::string err;
    CHECK_FALSE(d.load(&err).has_value());
    CHECK(err.find("\"damge\"") != std::string::npos);  // wrong name is mentioned
    CHECK(err.find("\"damage\"") != std::string::npos); // and the missing right one
    CHECK(err.find("weapons.toml") != std::string::npos);
}

TEST_CASE("Values: invalid numbers are rejected") {
    std::string err;
    {
        ConfigTexts d;
        d.weapons = setKey(d.weapons, "fire_rate", "-5");
        CHECK_FALSE(d.load(&err).has_value());
        CHECK(err.find("fire_rate") != std::string::npos);
    }
    {
        ConfigTexts d; // crouched taller than standing
        d.player = setKey(d.player, "crouch_height", "1.95");
        d.player = setKey(d.player, "standing_height", "1.80");
        CHECK_FALSE(d.load(&err).has_value());
        CHECK(err.find("crouch_height") != std::string::npos);
    }
    {
        ConfigTexts d; // string instead of number
        d.enemies = setKey(d.enemies, "health", "\"many\"");
        CHECK_FALSE(d.load(&err).has_value());
        CHECK(err.find("health") != std::string::npos);
    }
}

TEST_CASE("Values: corrupt file reports the line") {
    ConfigTexts d;
    d.enemies = "[soldier]\nhealth = 100\nwalk_speed = = 2\n";
    std::string err;
    CHECK_FALSE(d.load(&err).has_value());
    CHECK(err.find("enemies.toml") != std::string::npos);
    CHECK(err.find("3") != std::string::npos);
}

TEST_CASE("Values: malformed recoil pattern is rejected") {
    ConfigTexts d;
    d.weapons = setKey(d.weapons, "recoil_pattern", "[ [0.1],");
    std::string err;
    CHECK_FALSE(d.load(&err).has_value());
    CHECK(err.find("recoil_pattern") != std::string::npos);
}

TEST_CASE("Values: missing file is reported") {
    std::string err;
    CHECK_FALSE(loadValues("does/not/exist", &err).has_value());
    CHECK(err.find("player.toml") != std::string::npos);
}

TEST_CASE("Values: checksum changes with values, not with line endings") {
    ConfigTexts d;
    std::string err;
    const auto a = d.load(&err);
    REQUIRE_MESSAGE(a.has_value(), err);

    ConfigTexts windows = d; // Windows line endings
    std::string withCr;
    for (char c : windows.weapons) {
        if (c == '\r') continue;
        if (c == '\n') withCr += '\r';
        withCr += c;
    }
    windows.weapons = withCr;
    const auto b = windows.load(&err);
    REQUIRE_MESSAGE(b.has_value(), err);
    CHECK(a->checksum == b->checksum);

    ConfigTexts different = d;
    different.weapons = setKey(different.weapons, "reload_time", "9.75");
    const auto c = different.load(&err);
    REQUIRE_MESSAGE(c.has_value(), err);
    CHECK(a->checksum != c->checksum);
}

TEST_CASE("Values: watcher detects a modified file") {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "milly_test_values";
    fs::create_directories(dir);
    for (const char* name : {"player.toml", "weapons.toml", "enemies.toml", "attachments.toml", "waves.toml"}) {
        std::ofstream(dir / name, std::ios::binary) << readConfigFile(name);
    }

    ValuesWatcher watcher(dir.string());
    CHECK_FALSE(watcher.changed()); // nothing happened

    // Rewrite file with a definitely different timestamp.
    std::ofstream(dir / "weapons.toml", std::ios::binary) << setKey(readConfigFile("weapons.toml"), "magazine", "31");
    fs::last_write_time(dir / "weapons.toml", fs::last_write_time(dir / "weapons.toml") + std::chrono::seconds(5));
    CHECK(watcher.changed());
    CHECK_FALSE(watcher.changed()); // report only once

    std::string err;
    const auto values = loadValues(dir.string(), &err);
    REQUIRE_MESSAGE(values.has_value(), err);
    CHECK(values->assaultRifle.magazine == 31);
    fs::remove_all(dir);
}
