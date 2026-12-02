// Main client helpers and tools: timestamps, toast colors, screenshot saving,
// headless tools (image compare, recording generator, icon images, weapon check),
// friendly missing-file errors, window icon, and synthetic freeze for watchdog testing.
#include "client/main_internal.h"

#include "client/diagnostics.h"
#include "client/icons.h"
#include "client/message.h"
#include "client/options.h"
#include "client/renderer.h"
#include "client/text.h"
#include "core/bot.h"
#include "core/image_compare.h"
#include "core/values.h"

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <thread>

namespace milly::main_internal {

void Log::line(const char* format, ...) {
    char text[2048];
    va_list args;
    va_start(args, format);
    std::vsnprintf(text, sizeof text, format, args);
    va_end(args);
    std::printf("%s\n", text);
    std::fflush(stdout);
    crashNote(text); // recent lines are included in crash reports
    content_ += text;
    content_ += '\n';
}

void Log::save(const std::string& file) const {
    std::ofstream out(file, std::ios::binary);
    out << content_;
}

std::string nowAsText() {
    const std::time_t now = std::time(nullptr);
    char text[64];
    std::strftime(text, sizeof text, "%d.%m.%Y %H:%M:%S", std::localtime(&now));
    return text;
}

int todayFromClock() {
    const std::time_t now = std::time(nullptr);
    const std::tm* t = std::localtime(&now);
    return dayNumber(t->tm_year + 1900, t->tm_mon + 1, t->tm_mday);
}

Color colorFor(ProgressNotice::Kind kind) {
    switch (kind) {
    case ProgressNotice::Kind::PlayerLevel: return Color{255, 215, 90, 255};
    case ProgressNotice::Kind::WeaponLevel: return Color{140, 210, 255, 255};
    case ProgressNotice::Kind::Challenge: return Color{150, 255, 150, 255};
    case ProgressNotice::Kind::Camo: return Color{235, 175, 255, 255};
    case ProgressNotice::Kind::Trophy: return Color{255, 196, 82, 255};
    case ProgressNotice::Kind::Profile: return Color{120, 225, 235, 255};
    }
    return RAYWHITE;
}

Toast makeToast(const ProgressNotice& notice, double start) {
    Toast t;
    t.text = Tw(notice.text);
    t.color = colorFor(notice.kind);
    t.start = start;
    t.kind = notice.kind;
    t.itemId = notice.itemId;
    t.weapon = notice.weapon;
    return t;
}

namespace {

// Extracts the first double-quoted name ("Woodland", "Red Barrel", ...) from a progress message.
std::string extractQuotedName(const std::string& text) {
    const std::size_t q1 = text.find('"');
    if (q1 == std::string::npos) return {};
    const std::size_t q2 = text.find('"', q1 + 1);
    if (q2 == std::string::npos || q2 <= q1 + 1) return {};
    return text.substr(q1 + 1, q2 - q1 - 1);
}

} // namespace

Toast makeToastFromCoopText(const Values* values, const std::string& rawText, double start) {
    const bool isTrophy = rawText.find("Trophy") != std::string::npos || rawText.find("Trophäe") != std::string::npos;
    const bool isLevel = rawText.find("Level ") != std::string::npos;
    const bool isCamo = rawText.find("Camo") != std::string::npos || rawText.find("Tarnmuster") != std::string::npos;
    const bool isProfile = rawText.rfind("Skin ", 0) == 0 || rawText.rfind("Accessory ", 0) == 0 ||
                           rawText.rfind("Profile Picture ", 0) == 0 || rawText.rfind("Profile picture ", 0) == 0 ||
                           rawText.rfind("Banner ", 0) == 0;
    const bool isPlayerLevel = rawText.rfind("Player Level ", 0) == 0;
    const ProgressNotice::Kind kind =
        isProfile ? ProgressNotice::Kind::Profile
        : isTrophy ? ProgressNotice::Kind::Trophy
                   : (isLevel ? (isPlayerLevel ? ProgressNotice::Kind::PlayerLevel : ProgressNotice::Kind::WeaponLevel)
                              : (isCamo ? ProgressNotice::Kind::Camo : ProgressNotice::Kind::Challenge));

    Toast t;
    t.text = Tw(rawText);
    t.color = colorFor(kind);
    t.start = start;
    t.kind = kind;

    if (!values) return t;

    // Resolve weapon index if the message starts with a weapon name.
    for (int k = 0; k < WEAPON_COUNT; ++k) {
        const std::string& wn = values->baseWeapon(static_cast<WeaponClass>(k)).name;
        if (!wn.empty() && rawText.rfind(wn, 0) == 0) {
            t.weapon = k;
            break;
        }
    }

    const std::string quoted = extractQuotedName(rawText);
    if (kind == ProgressNotice::Kind::Profile && !quoted.empty()) {
        for (const ProfileItemValues& p : values->progress.profileItems) {
            if (p.name == quoted || Tw(p.name) == quoted) {
                t.itemId = p.id;
                break;
            }
        }
    } else if ((kind == ProgressNotice::Kind::Camo || kind == ProgressNotice::Kind::Trophy) && !quoted.empty()) {
        const Slot targetSlot = kind == ProgressNotice::Kind::Trophy ? Slot::Charm : Slot::Cosmetic;
        for (const AttachmentValues& att : values->attachments) {
            if (att.slot != targetSlot) continue;
            if (att.name == quoted || Tw(att.name) == quoted) {
                t.itemId = att.id;
                break;
            }
        }
    } else if (kind == ProgressNotice::Kind::PlayerLevel || kind == ProgressNotice::Kind::WeaponLevel) {
        // Check whether any camo or charm name appears in "- new: ...".
        const std::size_t newPos = rawText.find("new:");
        if (newPos != std::string::npos) {
            const std::string tail = rawText.substr(newPos);
            for (const AttachmentValues& att : values->attachments) {
                if (att.slot != Slot::Cosmetic && att.slot != Slot::Charm) continue;
                if (!att.name.empty() && tail.find(att.name) != std::string::npos) {
                    t.itemId = att.id;
                    break;
                }
            }
        }
    }
    return t;
}

bool saveScreenshot(const Renderer& renderer, const std::string& file) {
    Image img = renderer.readFrame();
    const bool ok = ExportImage(img, file.c_str());
    UnloadImage(img);
    return ok;
}

// --- Tool: compare two screenshots -------------------------------------------
int compareImageFiles(const Options& o) {
    Image a = LoadImage(o.imageA.c_str());
    Image b = LoadImage(o.imageB.c_str());
    if (!a.data || !b.data) {
        std::printf("ERROR: Cannot read image: %s\n", !a.data ? o.imageA.c_str() : o.imageB.c_str());
        if (a.data) UnloadImage(a);
        if (b.data) UnloadImage(b);
        return 2;
    }
    ImageFormat(&a, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    ImageFormat(&b, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    const auto* da = static_cast<const std::uint8_t*>(a.data);
    const auto* db = static_cast<const std::uint8_t*>(b.data);
    const std::vector<std::uint8_t> va(da, da + static_cast<std::size_t>(a.width) * a.height * 4);
    const std::vector<std::uint8_t> vb(db, db + static_cast<std::size_t>(b.width) * b.height * 4);
    const ImageComparison cmp = compareImages(va, a.width, a.height, vb, b.width, b.height);

    std::printf("Image A: %s (%d x %d)\n", o.imageA.c_str(), a.width, a.height);
    std::printf("Image B: %s (%d x %d)\n", o.imageB.c_str(), b.width, b.height);
    if (!cmp.comparable) {
        std::printf("Result: DIFFERENT (different image dimensions)\n");
    } else {
        std::printf("Differing pixels: %zu of %zu (%.4f %%, zero allowed)\n", cmp.differing, cmp.pixels,
                    cmp.diffRatio * 100.0);
        std::printf("Result: %s\n", cmp.isIdentical() ? "IDENTICAL" : "DIFFERENT");
    }
    UnloadImage(a);
    UnloadImage(b);
    return cmp.isIdentical() ? 0 : 1;
}

// --- Tool: generate synthetic recording --------------------------------------
int generateRecordingFile(const Options& o) {
    Recording rec;
    if (o.scene == "game" || o.scene == "range" || o.scene == "waves") {
        std::string error;
        const auto values = loadValues(o.valuesDir, &error);
        if (!values) {
            reportError(valuesErrorText(o.valuesDir, error));
            return 2;
        }
        Loadout loadout = loadoutFromText(o.build);
        const int removed = sanitize(loadout, *values);
        if (removed > 0) std::printf("NOTE: %d parts from --build do not exist; they were omitted.\n", removed);
        const auto w = std::make_shared<const Values>(*values);
        if (o.build.rfind("primary=", 0) == 0 || o.build.rfind("primaer=", 0) == 0) {
            rec = generateCombatRecording(w, o.seed, o.recordingTicks, o.scene, loadout);
        } else {
            Build build = loadout.buildOf(WeaponClass::AssaultRifle);
            build.smoke = loadout.smoke;
            rec = generateCombatRecording(w, o.seed, o.recordingTicks, o.scene, build);
        }
        std::printf("Loadout: %s\n", rec.build.c_str());
    } else {
        rec = generateTestRecording(o.seed, o.recordingTicks, o.scene);
    }
    const std::filesystem::path file(o.recordingFile);
    if (file.has_parent_path()) std::filesystem::create_directories(file.parent_path());
    if (!saveRecording(rec, o.recordingFile)) {
        std::printf("ERROR: Could not save recording: %s\n", o.recordingFile.c_str());
        return 2;
    }
    std::printf("Recording generated: %s (Scene %s, %zu ticks, Seed %llu)\n", o.recordingFile.c_str(),
                rec.scene.c_str(), rec.ticks.size(), static_cast<unsigned long long>(rec.seed));
    return 0;
}

// --- Friendly error messages instead of silent crashes -----------------------
std::string fileHint() {
    return "\n\nMilly requires the \"assets\" and \"config\" folders next to the executable. "
           "If you received the game as a ZIP archive, please extract the entire folder instead of "
           "launching directly from inside the ZIP.";
}

std::string valuesErrorText(const std::string& dir, const std::string& error) {
    std::error_code ec;
    if (!std::filesystem::is_directory(dir, ec)) {
        return "The folder \"" + dir + "\" with tuning value files is missing." + fileHint();
    }
    if (error.rfind("Values file not found", 0) == 0 || error.rfind("Werte-Datei nicht gefunden", 0) == 0) {
        return error + "." + fileHint();
    }
    return "There is an error in the tuning files (folder \"" + dir + "\"):\n\n" + error +
           "\n\nIf you edited a file yourself, please fix or revert the change. "
           "Otherwise, re-extracting the game may help.";
}

std::string missingGameFiles() {
    auto buildMsg = [](const std::string& reason, const std::error_code& errEc) {
        std::error_code pathEc;
        const std::filesystem::path cur = std::filesystem::current_path(pathEc);
        std::string msg = reason + fileHint();
        if (!pathEc && !cur.empty()) {
            msg += "\n\nCurrent directory: " + cur.string();
        }
        if (errEc) {
            msg += "\nSystem error: " + errEc.message() + " (code " + std::to_string(errEc.value()) + ")";
        }
        return msg;
    };
    std::error_code ec;
    if (!std::filesystem::is_directory("assets", ec)) {
        return buildMsg("The \"assets\" folder (images, sounds, fonts) is missing.", ec);
    }
    for (const char* dir : {"assets/shader", "assets/sounds", "assets/lang"}) {
        ec.clear();
        if (!std::filesystem::is_directory(dir, ec)) {
            return buildMsg(std::string("The \"") + dir + "\" folder is missing.", ec);
        }
    }
    return "";
}

void setWindowIcon() {
    std::vector<Image> images;
    for (int size : {16, 24, 32, 48, 64}) {
        Image img = loadSvgImage("assets/milly.svg", size);
        if (img.data) images.push_back(img);
    }
    if (!images.empty()) SetWindowIcons(images.data(), static_cast<int>(images.size()));
    for (Image& img : images) UnloadImage(img);
}

int writeIconImages(const std::string& dir) {
    std::filesystem::create_directories(dir);
    int written = 0;
    for (int size : {16, 24, 32, 48, 64, 128, 256}) {
        Image img = loadSvgImage("assets/milly.svg", size);
        if (!img.data) continue;
        const std::string file = dir + "/milly_" + std::to_string(size) + ".png";
        if (ExportImage(img, file.c_str())) ++written;
        UnloadImage(img);
    }
    std::printf("Wrote %d application icon images to %s\n", written, dir.c_str());
    return written == 7 ? 0 : 1;
}

int checkWeaponsCommand(const Options& o) {
    std::string error;
    const std::optional<Values> values = loadValues(o.valuesDir, &error);
    if (!values) {
        std::fprintf(stderr, "Failed to load values folder '%s': %s\n", o.valuesDir.c_str(), error.c_str());
        return 2;
    }
    std::vector<WeaponClass> list;
    std::vector<SpecialWeaponModel> specials;
    if (o.checkWeaponsFilter.empty() || o.checkWeaponsFilter == "all") {
        for (int i = 0; i < WEAPON_COUNT; ++i) list.push_back(static_cast<WeaponClass>(i));
        for (int i = 1; i <= SPECIAL_WEAPON_MODEL_COUNT; ++i) specials.push_back(static_cast<SpecialWeaponModel>(i));
    } else if (const std::optional<WeaponClass> k = weaponFromId(o.checkWeaponsFilter)) {
        list.push_back(*k);
    } else if (const std::optional<SpecialWeaponModel> sw = specialWeaponModelFromId(o.checkWeaponsFilter)) {
        specials.push_back(*sw);
    } else {
        std::fprintf(stderr, "Unknown weapon for --check-weapons: '%s'\n", o.checkWeaponsFilter.c_str());
        return 2;
    }

    int cleanCount = 0;
    for (WeaponClass wc : list) {
        const WeaponFullReport r = checkWeaponFull(*values, wc);
        const std::string report = formatWeaponCheckReport(r);
        std::printf("%s", report.c_str());
        if (r.isClean()) ++cleanCount;
    }
    for (SpecialWeaponModel w : specials) {
        const WeaponFullReport r = checkSpecialWeaponFull(w);
        const std::string report = formatWeaponCheckReport(r);
        std::printf("%s", report.c_str());
        if (r.isClean()) ++cleanCount;
    }
    const std::size_t total = list.size() + specials.size();
    std::printf("Total: %d/%zu weapons clean\n", cleanCount, total);
    return cleanCount == static_cast<int>(total) ? 0 : 1;
}

// Prevent inlining so the freeze stack trace is clearly identifiable in tests.
#ifdef _MSC_VER
__declspec(noinline)
#endif
void simulateTestFreeze() {
    watchdogPhase("test_freeze");
    std::this_thread::sleep_for(std::chrono::milliseconds(1800));
}

} // namespace milly::main_internal
