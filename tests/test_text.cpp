#include <doctest/doctest.h>

#include "client/text.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>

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
    REQUIRE(milly::loadTexts((langDir / "de.toml").string(), &err));
    CHECK(milly::textCount() > 100);
    CHECK(std::string(milly::T("main_menu.play")).size() > 0);
}
