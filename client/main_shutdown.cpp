// Main client shutdown report after the frame loop:
// round stats, audio report, recording, frame rate benchmark, and missing icons/texts.
#include "client/main_internal.h"

#include "client/coop_client.h"
#include "client/icons.h"
#include "client/options.h"
#include "client/renderer.h"
#include "client/settings.h"
#include "client/text.h"
#include "core/frame_rates.h"
#include "core/tick.h"
#include "core/values.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>

namespace milly::main_internal {

// Shutdown: round stats, raw mouse, audio report, and recording to log.
void writeShutdownReport(AppState& a, double totalTime) {
    a.log.line("Finished after %.1f s, %lld frames, and %llu ticks%s", totalTime, a.stats.frames,
               static_cast<unsigned long long>(a.world->state().tick), a.aborted ? " (aborted)" : "");
    a.log.line("Core checksum: %016llx", static_cast<unsigned long long>(a.world->checksum()));
    if (a.isGame) {
        const GameState& gs = a.world->state().game;
        a.log.line("Round: %d XP, %d kills, %d headshots, %d shots, %d deaths",
                   gs.hud.xpTotal, gs.hud.kills, gs.hud.headshots, gs.weapon.shotNumber, a.stats.deaths);
        {
            std::string list;
            for (int m = 0; m < MEDAL_COUNT; ++m) {
                const int count = gs.hud.medals[static_cast<std::size_t>(m)];
                if (count > 0) list += TextFormat("%s%s %d", list.empty() ? "" : ", ", medalName(static_cast<Medal>(m)), count);
            }
            a.log.line("Medals: %s; best streak: %d kills", list.empty() ? "none" : list.c_str(), gs.hud.bestStreak);
        }
        a.log.line("End position: %.2f / %.2f / %.2f, look: yaw %.1f deg, pitch %.1f deg", gs.player.pos.x,
                   gs.player.pos.y, gs.player.pos.z, gs.player.yaw * 180.0f / PI, gs.player.pitch * 180.0f / PI);
        if (a.audioOn && a.isGame) {
            a.log.line("Heartbeat: %d beats played, max muffle %.2f", a.heartbeats, a.muffleMax);
        }
        if (!a.stats.explosionTicks.empty()) {
            std::string list;
            for (std::uint64_t tick : a.stats.explosionTicks) list += (list.empty() ? "" : ", ") + std::to_string(tick);
            a.log.line("First explosions at tick: %s", list.c_str());
        }
        if (!a.stats.smokeTicks.empty()) {
            std::string list;
            for (std::uint64_t tick : a.stats.smokeTicks) list += (list.empty() ? "" : ", ") + std::to_string(tick);
            a.log.line("Smoke grenades deployed at tick: %s", list.c_str());
        }
        if (!a.stats.killTicks.empty()) {
            std::string list;
            for (std::uint64_t tick : a.stats.killTicks) list += (list.empty() ? "" : ", ") + std::to_string(tick);
            a.log.line("First kills at tick: %s", list.c_str());
            list.clear();
            for (const Vec3& pos : a.stats.killPositions) {
                list += TextFormat("%s(%.1f / %.1f / %.1f)", list.empty() ? "" : ", ", pos.x, pos.y, pos.z);
            }
            a.log.line("Positions of these kills: %s", list.c_str());
        }
    }
    if (a.live) {
        a.log.line("Raw mouse input: %s",
                   a.rawMouseWasActive ? "active" : "NOT active (did the window have focus?)");
    }
    if (a.audioOn) {
        // Wait briefly so any just-started test tone finishes and is counted.
        AudioStatus t = a.audio->status();
        for (int i = 0; i < 60 && t.tonesFinished < t.tonesStarted; ++i) {
            WaitTime(0.01);
            t = a.audio->status();
        }
        if (t.tonesStarted > 0) {
            a.log.line("Test tone: %d started, %d played to completion", t.tonesStarted, t.tonesFinished);
        }
        a.log.line("Sounds played: %d", t.soundsStarted);
        a.log.line("Audio report: peak pre-limiter %.3f, post-limiter %.3f (%d engagements), reverb %.2f (RMS %.1f dB), occluded %d, distant %d",
                   t.peakPreLimiter, t.peakPostLimiter, t.limiterEngagements, t.reverbAmount, t.reverbRmsDb,
                   t.soundsOccluded, t.soundsDistant);
        a.log.line("Group loudness (RMS dB): SFX %.1f, Hits %.1f, Music %.1f, Menu %.1f",
                   t.groupRmsDb[0], t.groupRmsDb[1], t.groupRmsDb[2], t.groupRmsDb[3]);
        a.log.line("Ambient & Music: ambient %s (wind %.2f / industrial %.2f / hall %.2f), music %s (%s)",
                   t.ambientReady ? "ready" : "off", t.ambientLevels[0], t.ambientLevels[1], t.ambientLevels[2],
                   t.musicReady ? "ready" : "off", t.musicActive ? "active" : "muted");
    }

    if (a.o.record) {
        const std::string file = a.output + "/recording.txt";
        if (a.recording.ticks.empty() && a.recordingSavedThisSession) {
            a.log.line("Recording preserved from earlier active scene (current scene had 0 ticks): %s", file.c_str());
        } else if (saveRecording(a.recording, file)) {
            a.recordingSavedThisSession = true;
            a.log.line("Recording saved: %s (%zu ticks)", file.c_str(), a.recording.ticks.size());
            if (a.valuesChangedDuringRecording) {
                a.log.line("NOTE: Values were changed during recording. "
                           "Playback will therefore not match identically.");
            }
        } else {
            a.log.line("ERROR: Could not save recording: %s", file.c_str());
        }
    }
}

// Shutdown: frame rate benchmark, gate announcements, missing icons/texts, and update restart to log.
void writeShutdownEvaluation(AppState& a, int& exitCode) {
    const Renderer& renderer = *a.renderer;
    if (a.o.benchmark) {
        const FrameRateLimit limit;
        const FrameRateStats stats = evaluateFrameRates(a.stats.frameTimes, a.o.warmup);
        std::string report;
        bool ok = false;

        char env[800];
        std::snprintf(env, sizeof env,
                      "  Frame: %d x %d (3D: %d x %d, %d %%), Window: %d x %d%s\n"
                      "  Quality: %s, MSAA: %dx, Shadows: %d x %d (Distant: %s)\n"
                      "  Post-effects: %s, SSAO: %s\n"
                      "  Vsync: %s, FPS limit: %s\n"
                      "  Instances per frame: %d\n"
                      "  GPU: %s\n"
                      "  OpenGL: %s\n",
                      renderer.width(), renderer.height(), renderer.width3d(), renderer.height3d(),
                      renderer.renderScalePercent(), a.windowWidth, a.windowHeight,
                      a.fullscreenActive ? " (Fullscreen)" : " (Windowed)", graphicsQualityName(a.settings.graphicsQuality),
                      renderer.msaa(), renderer.shadowResolution(), renderer.shadowResolution(),
                      renderer.distantShadows() ? "on" : "off", renderer.postEffects() ? "on" : "off",
                      renderer.ssao() ? "on" : "off", a.settings.vsync ? "on" : "off",
                      a.settings.fpsLimit > 0 ? std::to_string(a.settings.fpsLimit).c_str() : "off",
                      renderer.lastInstances(), a.gpu.c_str(), a.opengl.c_str());

        if (a.stressTest) {
            const bool spec = renderer.width() == 2560 && renderer.height() == 1440 && a.windowWidth == 2560 &&
                              a.windowHeight == 1440 && a.fullscreenActive && renderer.msaa() == 4 &&
                              renderer.shadowResolution() == 2048 && !a.settings.vsync &&
                              a.settings.fpsLimit == 0 && a.world->state().figures.size() == 50 &&
                              stats.measureSeconds >= 54.9 && !a.aborted;
            ok = meetsFrameRateLimit(stats, limit) && spec;
            report = "Milly Stress Test - " + nowAsText() + "\n\n";
            report += formatFrameRateReport(stats, limit);
            report += "\nTest scene matches specification: ";
            report += spec ? "YES\n" : "NO (measurement does not count as proof)\n";
            report += "  Figures: " + std::to_string(a.world->state().figures.size()) + " with " +
                      std::to_string(PARTS_PER_FIGURE) + " parts each\n";
            report += env;
            if (a.aborted) report += "  The run was aborted early.\n";
            if (stats.avgFps > 160.0 && stats.avgFps < 170.0) {
                report += "  Note: Average is close to 165. Is Vsync or a driver FPS cap limiting it?\n";
            }
            report += std::string("\nOverall: ") + (ok ? "PASSED" : "FAILED") + "\n";
        } else {
            ok = meetsFrameRateLimit(stats, limit);
            report = "Milly Frame Rate Benchmark (Scene " + a.sceneName + ") - " + nowAsText() + "\n\n";
            report += formatFrameRateReport(stats, limit);
            report += "\n";
            report += env;
        }

        std::ofstream(a.output + "/zusammenfassung.txt", std::ios::binary) << report;
        std::ofstream times(a.output + "/bildzeiten.csv", std::ios::binary);
        times << "frame_time_ms\n";
        for (double t : a.stats.frameTimes) times << t * 1000.0 << '\n';

        a.log.line("");
        a.log.line("%s", report.c_str());
        a.log.line("Metrics: %s/zusammenfassung.txt and %s/bildzeiten.csv", a.output.c_str(), a.output.c_str());
        exitCode = ok ? 0 : 1;
    }

    if (a.isGame && a.world->state().game.waves.phase != WavePhase::Off) {
        const WaveState& ws = a.world->state().game.waves;
        a.log.line("Gate announcements: %d up to wave %d (last: %s)", a.stats.gateAnnouncements, ws.wave,
                   ws.gate >= 0 ? gateName(ws.gate) : "none");
    }
    if (!icons().missing().empty()) {
        std::string names;
        for (const std::string& n : icons().missing()) names += (names.empty() ? "" : ", ") + n;
        a.log.line("MISSING ICONS (no file in assets/icons): %s", names.c_str());
    } else {
        a.log.line("Icons: none missing");
    }
    if (const std::vector<std::string> missing = missingTexts(); !missing.empty()) {
        std::string names;
        for (const std::string& n : missing) names += (names.empty() ? "" : ", ") + n;
        a.log.line("MISSING TEXTS (not in %s): %s", loadedLanguageFile().c_str(), names.c_str());
    } else {
        a.log.line("Texts: none missing");
    }
    if (const std::vector<std::string> missing = missingTerms(); !missing.empty()) {
        std::string names;
        for (const std::string& n : missing) names += (names.empty() ? "" : " | ") + n;
        a.log.line("UNTRANSLATED TERMS (%d, not in term file for %s): %s", static_cast<int>(missing.size()),
                   loadedLanguageFile().c_str(), names.c_str());
    }
    if (!missingProfileGraphics().empty()) {
        std::string names;
        for (const std::string& n : missingProfileGraphics()) names += (names.empty() ? "" : ", ") + n;
        a.log.line("MISSING PROFILE GRAPHIC (no readable file in assets/profile): %s", names.c_str());
    } else {
        a.log.line("Profile: none missing");
    }
    if (a.updateRestartRequested) {
        a.saveSettingsNow();
        if (a.coop->isActive()) a.coop->disconnect();
        a.log.line("Update restart requested: closing game and relaunching Milly.exe.");
    }
}

} // namespace milly::main_internal
