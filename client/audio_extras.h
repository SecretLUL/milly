// Extension points for procedural sounds & event audio.
// Each track has its own .cpp file (audio_equipment.cpp, audio_events.cpp, audio_coop_ping.cpp),
// keeping audio.cpp and main.cpp conflict-free.
#pragma once

#include "client/audio.h"
#include "core/event.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace milly {

// --- Shared sound synthesis building blocks ---
// LCG noise generator with values in -1..1. Each sound keeps its own seed so it sounds identical.
struct LcgNoise {
    std::uint32_t state = 1u;
    explicit LcgNoise(std::uint32_t seed) : state(seed ? seed : 1u) {}
    double next() {
        state = state * 1664525u + 1013904223u;
        return static_cast<double>(state >> 8) / 8388608.0 - 1.0;
    }
    // Same sequence in float (for sounds originally mixed in float).
    float nextF() {
        state = state * 1664525u + 1013904223u;
        return (static_cast<float>(state >> 8) / 8388608.0f) - 1.0f;
    }
};

// Scales the buffer so its loudest sample reaches `targetPeak`.
inline void normalizePcm(std::vector<float>& data, float targetPeak) {
    float peak = 0.0f;
    for (float v : data) peak = std::max(peak, std::fabs(v));
    if (peak > 1.0e-5f) {
        const float f = targetPeak / peak;
        for (float& v : data) v *= f;
    }
}

// Amplitude envelope: fade in over `fadeIn` seconds, fade out over the last `fadeOut` seconds of `duration`.
inline double fadeInOut(double t, double duration, double fadeIn, double fadeOut) {
    const double a = (fadeIn > 0.0 && t < fadeIn) ? (t / fadeIn) : 1.0;
    const double b = (fadeOut > 0.0 && (duration - t) < fadeOut) ? std::max(0.0, (duration - t) / fadeOut) : 1.0;
    return a * b;
}

class World;

inline constexpr int AUDIO_EXTRA_RATE = 44100;

struct SoundPcm {
    int channels = 1;
    std::vector<float> data; // 44100 Hz float samples (-1..1)
};

struct SoundEventContext {
    Audio& audio;
    const World& world;
    Vec3 listenerPos;
    int ownSlot = -1;
    bool (*isOccluded)(const World&, Vec3, Vec3) = nullptr;
    float (*randomPitch)(void* user, float spread) = nullptr;
    void* randomUser = nullptr;

    bool occluded(Vec3 pos) const { return isOccluded ? isOccluded(world, listenerPos, pos) : false; }
    float pitch(float spread) const { return randomPitch ? randomPitch(randomUser, spread) : 1.0f; }
};

// --- Procedural sound synthesis (called by audio_synth.cpp::generateSound()) ---
bool generateTrackSoundEquipment(SoundId sound, SoundPcm& out);
bool generateTrackSoundEvents(SoundId sound, SoundPcm& out);
bool generateTrackSoundCoopPing(SoundId sound, SoundPcm& out);
bool generateTrackSoundFieldNew(SoundId sound, SoundPcm& out);
bool generateTrackSoundKsAirstrike(SoundId sound, SoundPcm& out);
bool generateTrackSoundKsTurret(SoundId sound, SoundPcm& out);
bool generateTrackSoundKsJuggernaut(SoundId sound, SoundPcm& out);
bool generateTrackSoundKsK9(SoundId sound, SoundPcm& out);

struct VexVoiceTickCooldown {
    bool hasVoice = false;
    std::uint64_t lastVoiceTick = 0;
    bool hasModule = false;
    std::uint64_t lastModuleTick = 0;
};

struct VexVoiceHit {
    SoundId sound = SoundId::BossVexLanding;
    int line = 0;            // 1..10 (matches HudExtras::vexSubtitleLine)
    float delay = 0.0f;
    float duration = 0.0f;   // actual WAV clip length + tail/fade buffer
};

// Centrally decides for both audio & HUD subtitles whether Commander VEX speaks on this event.
bool checkVexVoice(const Event& e, const World& world, VexVoiceTickCooldown& cooldown, VexVoiceHit& out);

// --- Event evaluation (called by playEvents() in client/main_audio.cpp) ---
bool playTrackEventEquipment(const Event& e, const SoundEventContext& ctx);
bool playTrackEventEvents(const Event& e, const SoundEventContext& ctx);
bool playTrackEventCoopPing(const Event& e, const SoundEventContext& ctx);
bool playTrackEventFieldNew(const Event& e, const SoundEventContext& ctx);
bool playTrackEventKsAirstrike(const Event& e, const SoundEventContext& ctx);
bool playTrackEventKsTurret(const Event& e, const SoundEventContext& ctx);
bool playTrackEventKsJuggernaut(const Event& e, const SoundEventContext& ctx);
bool playTrackEventKsK9(const Event& e, const SoundEventContext& ctx);

} // namespace milly
