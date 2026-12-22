#include "core/input.h"

#include "core/math.h"
#include "core/random.h"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace milly {

namespace {
const char* const HEADER_TAG = "MILLY-RECORDING";
const int FORMAT_VERSION = 2; // Version 1 (without build) is still supported

void setError(std::string* error, const std::string& text) {
    if (error) *error = text;
}
} // namespace

Input Recording::forTick(std::size_t tick) const {
    if (tick < ticks.size()) return ticks[tick];
    Input e;
    if (!ticks.empty()) {
        e.yaw = ticks.back().yaw;
        e.pitch = ticks.back().pitch;
    }
    return e;
}

std::string toText(const Recording& recording) {
    std::ostringstream out;
    out << HEADER_TAG << ' ' << FORMAT_VERSION << '\n';
    out << "scene " << recording.scene << '\n';
    out << "seed " << recording.seed << '\n';
    out << "ticks_per_second " << recording.ticksPerSecond << '\n';
    out << "config " << recording.valuesChecksum << '\n';
    out << "build " << (recording.build.empty() ? "-" : recording.build) << '\n';
    for (const BuildChange& change : recording.buildChanges) {
        out << "build_change " << change.tick << ' ' << (change.build.empty() ? "-" : change.build) << '\n';
    }
    out << "ticks " << recording.ticks.size() << '\n';
    out << "# buttons yaw pitch\n";
    char line[200];
    for (const Input& e : recording.ticks) {
        // %.9g is enough for exact float round-tripping.
        int n = std::snprintf(line, sizeof line, "%u %.9g %.9g", e.buttons,
                              static_cast<double>(e.yaw), static_cast<double>(e.pitch));
        if (n > 0 && static_cast<std::size_t>(n) < sizeof line && e.hasNapalmOrder) {
            const int added = std::snprintf(line + n, sizeof line - static_cast<std::size_t>(n),
                                            " N %.9g %.9g %.9g", static_cast<double>(e.napalmX),
                                            static_cast<double>(e.napalmZ), static_cast<double>(e.napalmDir));
            if (added > 0) n += added;
        }
        if (n > 0 && static_cast<std::size_t>(n) < sizeof line && e.hasFortressCmd) {
            const int added = std::snprintf(line + n, sizeof line - static_cast<std::size_t>(n), " F %u %u %u",
                                            static_cast<unsigned>(e.fortressCmd),
                                            static_cast<unsigned>(e.fortressArg0),
                                            static_cast<unsigned>(e.fortressArg1));
            if (added > 0) n += added;
        }
        out << line << '\n';
    }
    return out.str();
}

std::optional<Recording> recordingFromText(const std::string& text, std::string* error) {
    std::istringstream in(text);
    std::string tag;
    int version = 0;
    if (!(in >> tag >> version) || tag != HEADER_TAG) {
        setError(error, "Not a valid Milly recording (missing header).");
        return std::nullopt;
    }
    if (version != 1 && version != FORMAT_VERSION) {
        setError(error, "Unknown recording version: " + std::to_string(version));
        return std::nullopt;
    }

    Recording recording;
    std::size_t count = 0;
    std::string word;
    bool countRead = false;
    constexpr std::size_t MAX_RECORDING_TICKS = 10'000'000;
    while (!countRead && (in >> word)) {
        if (word == "scene") {
            in >> recording.scene;
        } else if (word == "seed") {
            in >> recording.seed;
        } else if (word == "ticks_per_second") {
            in >> recording.ticksPerSecond;
        } else if (word == "config") {
            in >> recording.valuesChecksum;
        } else if (word == "build") {
            in >> recording.build;
        } else if (word == "build_change") {
            BuildChange change;
            in >> change.tick >> change.build;
            recording.buildChanges.push_back(change);
        } else if (word == "ticks") {
            std::string countText;
            if (!(in >> countText)) break;
            if (countText.empty() ||
                !std::all_of(countText.begin(), countText.end(), [](unsigned char ch) { return ch >= '0' && ch <= '9'; })) {
                setError(error, "Invalid tick count in recording header: " + countText);
                return std::nullopt;
            }
            errno = 0;
            char* endPtr = nullptr;
            const unsigned long long parsed = std::strtoull(countText.c_str(), &endPtr, 10);
            if (errno == ERANGE || endPtr != countText.c_str() + countText.size() || parsed > MAX_RECORDING_TICKS) {
                setError(error, "Tick count in recording header is out of range: " + countText);
                return std::nullopt;
            }
            count = static_cast<std::size_t>(parsed);
            countRead = true;
        } else {
            setError(error, "Unknown recording header entry: " + word);
            return std::nullopt;
        }
    }
    if (!in || !countRead) {
        setError(error, "Recording header is incomplete.");
        return std::nullopt;
    }

    std::string line;
    std::getline(in, line); // remainder of the 'ticks' line
    // Never pre-allocate solely from an unverified header count; every tick line needs at least several bytes.
    const std::size_t maxPossibleLines = text.size() / 4;
    recording.ticks.reserve(std::min(count, maxPossibleLines));
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        Input e;
        const char* start = line.c_str();
        char* end = nullptr;
        e.buttons = static_cast<std::uint32_t>(std::strtoul(start, &end, 10));
        bool ok = end != start;
        start = end;
        e.yaw = std::strtof(start, &end);
        ok = ok && end != start && std::isfinite(e.yaw);
        start = end;
        e.pitch = std::strtof(start, &end);
        ok = ok && end != start && std::isfinite(e.pitch);
        start = end;
        while (*start == ' ' || *start == '\t') ++start;
        if (ok && *start == 'N') {
            ++start;
            e.hasNapalmOrder = true;
            e.napalmX = std::strtof(start, &end);
            ok = ok && end != start && std::isfinite(e.napalmX);
            start = end;
            e.napalmZ = std::strtof(start, &end);
            ok = ok && end != start && std::isfinite(e.napalmZ);
            start = end;
            e.napalmDir = std::strtof(start, &end);
            ok = ok && end != start && std::isfinite(e.napalmDir);
            start = end;
            while (*start == ' ' || *start == '\t') ++start;
        }
        if (ok && *start == 'F') {
            ++start;
            e.hasFortressCmd = true;
            const unsigned long c0 = std::strtoul(start, &end, 10);
            ok = ok && end != start && c0 <= 255ul;
            start = end;
            const unsigned long a0 = std::strtoul(start, &end, 10);
            ok = ok && end != start && a0 <= 255ul;
            start = end;
            const unsigned long a1 = std::strtoul(start, &end, 10);
            ok = ok && end != start && a1 <= 255ul;
            e.fortressCmd = static_cast<std::uint8_t>(c0);
            e.fortressArg0 = static_cast<std::uint8_t>(a0);
            e.fortressArg1 = static_cast<std::uint8_t>(a1);
        }
        if (!ok) {
            setError(error, "Unreadable line in recording: " + line);
            return std::nullopt;
        }
        recording.ticks.push_back(e);
    }
    if (recording.ticks.size() != count) {
        setError(error, "Recording is truncated: " + std::to_string(recording.ticks.size()) +
                            " of " + std::to_string(count) + " ticks present.");
        return std::nullopt;
    }
    return recording;
}

bool saveRecording(const Recording& recording, const std::string& file) {
    std::ofstream out(file, std::ios::binary);
    if (!out) return false;
    out << toText(recording);
    return static_cast<bool>(out);
}

std::optional<Recording> loadRecording(const std::string& file, std::string* error) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        setError(error, "File not found: " + file);
        return std::nullopt;
    }
    std::ostringstream content;
    content << in.rdbuf();
    return recordingFromText(content.str(), error);
}

namespace {

// Bot for "game" / "range" scenes: exercises all buttons so replay comparison covers most mechanics.
Recording generateGameRecording(std::uint64_t seed, int ticks, const std::string& scene) {
    Recording recording;
    recording.scene = scene;
    recording.seed = seed;
    recording.ticks.reserve(static_cast<std::size_t>(std::max(ticks, 0)));

    Random rng(seed ^ 0x5F17E1ull);
    float yaw = 0.0f, pitch = -0.10f;
    float yawSpeed = 0.0f, pitchSpeed = 0.0f;
    std::uint32_t buttons = 0;
    int remTicks = 0;

    for (int t = 0; t < ticks; ++t) {
        if (remTicks <= 0) {
            remTicks = 15 + static_cast<int>(rng.nextInt(55));
            buttons = 0;
            const std::uint32_t move = rng.nextInt(8);
            if (move <= 3) buttons |= BTN_FORWARD;
            if (move == 4) buttons |= BTN_FORWARD | BTN_LEFT;
            if (move == 5) buttons |= BTN_FORWARD | BTN_RIGHT;
            if (move == 6) buttons |= BTN_BACK;
            if (rng.nextInt(2) == 0) buttons |= BTN_SPRINT;
            if (rng.nextInt(3) == 0) buttons |= BTN_FIRE;
            if (rng.nextInt(4) == 0) buttons |= BTN_AIM;
            if (rng.nextInt(5) == 0) buttons |= BTN_CROUCH;
            if (rng.nextInt(4) == 0) buttons |= BTN_JUMP;
            yawSpeed = rng.range(-0.035f, 0.035f);
            pitchSpeed = rng.range(-0.006f, 0.006f);
        }
        --remTicks;

        yaw += yawSpeed;
        pitch = std::clamp(pitch + pitchSpeed, -0.35f, 0.05f);

        Input e;
        e.buttons = buttons;
        if (t % 240 == 200) e.buttons |= BTN_RELOAD;
        if (t % 400 == 150) e.buttons |= BTN_FIRE_MODE;
        if (t % 500 == 320) e.buttons |= BTN_UNDERBARREL;
        e.yaw = yaw;
        e.pitch = pitch;
        recording.ticks.push_back(e);
    }
    return recording;
}

} // namespace

Recording generateTestRecording(std::uint64_t seed, int ticks, const std::string& scene) {
    if (scene == "game" || scene == "range") return generateGameRecording(seed, ticks, scene);

    Recording recording;
    recording.scene = "trial";
    recording.seed = seed;
    recording.ticks.reserve(static_cast<std::size_t>(std::max(ticks, 0)));

    Random rng(seed);
    // Bot always looks slightly downward so the floor is in frame and any
    // position/look difference changes many pixels.
    float yaw = 0.0f, pitch = -0.20f;
    float yawSpeed = 0.0f, pitchSpeed = 0.0f; // radians per tick
    std::uint32_t buttons = 0;
    int remTicks = 0;

    for (int t = 0; t < ticks; ++t) {
        if (remTicks <= 0) {
            remTicks = 20 + static_cast<int>(rng.nextInt(50));
            buttons = 0;
            const std::uint32_t move = rng.nextInt(6);
            if (move == 0 || move == 1) buttons |= BTN_FORWARD;
            if (move == 2) buttons |= BTN_BACK;
            if (move == 3) buttons |= BTN_LEFT | BTN_FORWARD;
            if (move == 4) buttons |= BTN_RIGHT;
            if (rng.nextInt(4) == 0) buttons |= BTN_SPRINT;
            yawSpeed = rng.range(-0.03f, 0.03f);
            pitchSpeed = rng.range(-0.008f, 0.008f);
        }
        --remTicks;

        yaw += yawSpeed;
        pitch = std::clamp(pitch + pitchSpeed, -0.45f, -0.08f);

        Input e;
        e.buttons = buttons;
        if (t % 90 == 30) e.buttons |= BTN_TEST_SOUND;
        e.yaw = yaw;
        e.pitch = pitch;
        recording.ticks.push_back(e);
    }
    return recording;
}

} // namespace milly
