#include <doctest/doctest.h>

#include "client/aim_math.h"
#include "core/input.h"

#include <cstdio>
#include <filesystem>
#include <string>

using namespace milly;

TEST_CASE("Recording: text roundtrip yields the exact same recording") {
    Recording a;
    a.scene = "trial";
    a.seed = 123456789012345ull;
    a.ticks.push_back({BTN_FORWARD | BTN_SPRINT, 0.1f, -0.2f});
    a.ticks.push_back({0u, 3.14159274f, 1.0e-7f});
    a.ticks.push_back({BTN_TEST_SOUND, -123.456789f, 0.333333343f});

    std::string err;
    const auto b = recordingFromText(toText(a), &err);
    REQUIRE_MESSAGE(b.has_value(), err);
    CHECK(*b == a); // bit-exact, including floating-point numbers
}

TEST_CASE("Recording: 2000 generated ticks survive save and load bit-exact") {
    const Recording a = generateTestRecording(42, 2000);
    REQUIRE(a.ticks.size() == 2000);

    const std::filesystem::path file =
        std::filesystem::temp_directory_path() / "milly_test_recording.txt";
    REQUIRE(saveRecording(a, file.string()));
    std::string err;
    const auto b = loadRecording(file.string(), &err);
    std::filesystem::remove(file);
    REQUIRE_MESSAGE(b.has_value(), err);
    CHECK(*b == a);
}

TEST_CASE("Recording: same seed yields same test recording, different seed yields different") {
    CHECK(generateTestRecording(7, 600) == generateTestRecording(7, 600));
    CHECK_FALSE(generateTestRecording(7, 600) == generateTestRecording(8, 600));
}

TEST_CASE("Recording: test recording actually moves") {
    const Recording a = generateTestRecording(1, 600);
    bool moves = false, turns = false, sound = false;
    for (const Input& e : a.ticks) {
        if (e.buttons & (BTN_FORWARD | BTN_BACK | BTN_LEFT | BTN_RIGHT)) moves = true;
        if (e.yaw != 0.0f) turns = true;
        if (e.buttons & BTN_TEST_SOUND) sound = true;
    }
    CHECK(moves);
    CHECK(turns);
    CHECK(sound);
}

TEST_CASE("Recording: bot always looks down so the ground is in frame") {
    // Otherwise a test screenshot might only show the sky and prove nothing.
    for (std::uint64_t seed : {1ull, 2026ull, 99ull}) {
        const Recording a = generateTestRecording(seed, 3000);
        for (const Input& e : a.ticks) {
            CHECK(e.pitch <= -0.08f);
            CHECK(e.pitch >= -0.45f);
        }
    }
}

TEST_CASE("Recording: each tick returns the exact recorded input") {
    const Recording a = generateTestRecording(3, 100);
    for (std::size_t t = 0; t < a.ticks.size(); ++t) CHECK(a.forTick(t) == a.ticks[t]);
}

TEST_CASE("Recording: after the end no buttons are pressed, look angle holds") {
    Recording a;
    a.ticks.push_back({BTN_FORWARD, 1.0f, 0.5f});
    a.ticks.push_back({BTN_FIRE, 2.0f, 0.25f});
    const Input e = a.forTick(99);
    CHECK(e.buttons == 0u);
    CHECK(e.yaw == 2.0f);
    CHECK(e.pitch == 0.25f);

    const Recording empty;
    CHECK(empty.forTick(0) == Input{});
}

TEST_CASE("Recording: corrupt files are rejected with a clear error") {
    std::string err;
    CHECK_FALSE(recordingFromText("some random text", &err).has_value());
    CHECK_FALSE(err.empty());

    // Truncated: 3 ticks declared, only 1 present.
    err.clear();
    const std::string truncated =
        "MILLY-RECORDING 1\nscene trial\nseed 1\nticks_per_second 60\nticks 3\n1 0 0\n";
    CHECK_FALSE(recordingFromText(truncated, &err).has_value());
    CHECK(err.find("truncated") != std::string::npos);

    // Wrong version.
    CHECK_FALSE(recordingFromText("MILLY-RECORDING 99\n", &err).has_value());

    // File does not exist.
    CHECK_FALSE(loadRecording("does/not/exist.txt", &err).has_value());

    // Negative tick count must return a clean parse error instead of throwing via unsigned underflow.
    err.clear();
    const std::string negativeTicks =
        "MILLY-RECORDING 2\nscene trial\nseed 1\nticks_per_second 60\nticks -1\n";
    CHECK_FALSE(recordingFromText(negativeTicks, &err).has_value());
    CHECK_FALSE(err.empty());

    // Overflowing or excessively large tick count must be rejected cleanly without huge allocation.
    err.clear();
    const std::string overflowTicks =
        "MILLY-RECORDING 2\nscene trial\nseed 1\nticks_per_second 60\nticks 99999999999999999999\n";
    CHECK_FALSE(recordingFromText(overflowTicks, &err).has_value());
    CHECK_FALSE(err.empty());

    err.clear();
    const std::string tooLargeTicks =
        "MILLY-RECORDING 2\nscene trial\nseed 1\nticks_per_second 60\nticks 50000000\n";
    CHECK_FALSE(recordingFromText(tooLargeTicks, &err).has_value());
    CHECK_FALSE(err.empty());

    // Large (within limit) declared count on tiny input must fail as truncated without allocating gigabytes.
    err.clear();
    const std::string forgedLargeTicks =
        "MILLY-RECORDING 2\nscene trial\nseed 1\nticks_per_second 60\nticks 5000000\n";
    CHECK_FALSE(recordingFromText(forgedLargeTicks, &err).has_value());
    CHECK(err.find("truncated") != std::string::npos);

    // Non-finite angles in recording lines must be rejected cleanly.
    err.clear();
    const std::string nanLine =
        "MILLY-RECORDING 2\nscene trial\nseed 1\nticks_per_second 60\nticks 1\n0 nan 0\n";
    CHECK_FALSE(recordingFromText(nanLine, &err).has_value());
    CHECK_FALSE(err.empty());
}

TEST_CASE("Uniform aiming: Monitor Distance scaling matches camera projection and CS2/Valorant standards") {
    constexpr float ASPECT_16_9 = 16.0f / 9.0f;

    // Hipfire (zoomRatio == 1.0) is always 1.0 regardless of FOV or coefficient.
    for (float fov : {90.0f, 103.0f, 110.0f, 140.0f}) {
        for (float coeff : {0.0f, 1.0f, 1.33f, 1.78f, 2.0f}) {
            CHECK(monitorDistanceSensitivityScale(fov, ASPECT_16_9, 1.0f, coeff) == doctest::Approx(1.0f));
        }
    }

    // 0% Monitor Distance (crosshair center / focal length) must equal exact optical zoomRatio across all FOVs
    // (fixes the prior bug where curFov = baseFov * zoom made high-FOV scopes up to 35% too slow).
    for (float fov : {90.0f, 110.0f, 120.0f, 140.0f}) {
        CHECK(monitorDistanceSensitivityScale(fov, ASPECT_16_9, 0.125f, 0.0f) == doctest::Approx(0.125f).epsilon(1e-4f));
        CHECK(monitorDistanceSensitivityScale(fov, ASPECT_16_9, 0.78f, 0.0f) == doctest::Approx(0.78f).epsilon(1e-4f));
    }

    // Continuous limit as coeff approaches 0 from above.
    CHECK(monitorDistanceSensitivityScale(110.0f, ASPECT_16_9, 0.125f, 0.001f) ==
          doctest::Approx(0.125f).epsilon(1e-3f));

    // 133% MDV (4/3, CS2 / Battlefield / CoD standard) matches 75% horizontal distance on 16:9.
    // At 90 deg horiz FOV, tan(45 deg) = 1.0 -> atan(0.75 * 0.125) / atan(0.75) ~= 0.14527.
    const float cs2Scale90 = monitorDistanceSensitivityScale(90.0f, ASPECT_16_9, 0.125f, 4.0f / 3.0f);
    CHECK(cs2Scale90 == doctest::Approx(0.14527f).epsilon(1e-3f));
    const float cs2Default90 = monitorDistanceSensitivityScale(90.0f, ASPECT_16_9, 0.125f, DEFAULT_ADS_MONITOR_COEFF);
    CHECK(cs2Default90 == doctest::Approx(cs2Scale90).epsilon(1e-3f));

    // 178% MDV (16/9, Valorant standard) matches 100% horizontal FOV ratio on 16:9.
    // At 90 deg horiz FOV, 8x optical zoom gives horiz half-angle atan(0.125) = 7.125 deg -> 7.125 / 45 = 0.15833.
    const float valScale90 = monitorDistanceSensitivityScale(90.0f, ASPECT_16_9, 0.125f, ASPECT_16_9);
    CHECK(valScale90 == doctest::Approx(0.15833f).epsilon(1e-3f));
    const float valPreset90 = monitorDistanceSensitivityScale(90.0f, ASPECT_16_9, 0.125f, 1.78f);
    CHECK(valPreset90 == doctest::Approx(valScale90).epsilon(1e-3f));

    // Monotonicity across presets for both scopes (8x) and iron sights / red dot (0.78).
    for (float zoom : {0.125f, 0.4f, 0.78f}) {
        const float s0 = monitorDistanceSensitivityScale(110.0f, ASPECT_16_9, zoom, 0.0f);
        const float s133 = monitorDistanceSensitivityScale(110.0f, ASPECT_16_9, zoom, 1.33f);
        const float s178 = monitorDistanceSensitivityScale(110.0f, ASPECT_16_9, zoom, 1.78f);
        CHECK(s0 < s133);
        CHECK(s133 < s178);
        CHECK(s178 < 1.0f);
    }

    // ADS optical zoom transition boundaries.
    CHECK(adsOpticalZoomRatio(0.125f, 0.0f) == doctest::Approx(1.0f));
    CHECK(adsOpticalZoomRatio(0.125f, 1.0f) == doctest::Approx(0.125f));
    CHECK(adsOpticalZoomRatio(0.125f, 0.5f) == doctest::Approx(std::sqrt(0.125f)).epsilon(1e-4f));
}
