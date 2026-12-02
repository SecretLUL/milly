// Track C (Co-op Ping): Procedural sonar/radar ping & event audio evaluation for pings.
#include "client/audio_extras.h"

#include "core/game_state.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace milly {

namespace {

// client/audio.cpp plays generated buffers at 48000 Hz.
constexpr double SAMPLE_RATE = 48000.0;
constexpr double TWO_PI = 6.283185307179586;

double sineWave(double hz, double t) {
    return std::sin(TWO_PI * hz * t);
}

void normalizeSound(SoundPcm& pcm, float targetPeak) {
    float peak = 0.0f;
    for (float s : pcm.data) peak = std::max(peak, std::fabs(s));
    if (peak > 1.0e-6f) {
        const float scale = targetPeak / peak;
        for (float& s : pcm.data) s *= scale;
    }
}

// Crisp tactical sonar/radar ping (0.24 s) with subtle click transient & harmonic tail.
void generatePingSignal(SoundPcm& out) {
    constexpr double DURATION = 0.24;
    const int length = static_cast<int>(DURATION * SAMPLE_RATE);
    out.channels = 1;
    out.data.resize(static_cast<std::size_t>(length));

    for (int i = 0; i < length; ++i) {
        const double t = static_cast<double>(i) / SAMPLE_RATE;
        const double attack = t < 0.0018 ? t / 0.0018 : 1.0;
        const double tail = (DURATION - t) < 0.010 ? (DURATION - t) / 0.010 : 1.0;

        // 1. Subtle tactical UI click at start
        const double click = 0.42 * std::exp(-t * 280.0) * (sineWave(3100.0, t) + 0.5 * sineWave(4650.0, t));
        // 2. Clean primary sonar tone (1180 Hz + octave + subtle fifth)
        const double mainEnv = std::exp(-t * 20.0);
        const double mainTone = mainEnv * (0.85 * sineWave(1180.0, t) + 0.28 * sineWave(2360.0, t) + 0.14 * sineWave(1770.0, t));
        // 3. Brief glassy confirmation overtone after 48 ms
        double confirm = 0.0;
        if (t > 0.048) {
            const double u = t - 0.048;
            const double on = u < 0.002 ? u / 0.002 : 1.0;
            confirm = on * std::exp(-u * 18.0) * (0.34 * sineWave(1575.0, u) + 0.16 * sineWave(3150.0, u));
        }

        const double val = (click + mainTone + confirm) * attack * tail;
        out.data[static_cast<std::size_t>(i)] = static_cast<float>(std::tanh(1.15 * val));
    }
    normalizeSound(out, 0.86f);
}

} // namespace

bool generateTrackSoundCoopPing(SoundId sound, SoundPcm& out) {
    if (sound == SoundId::PingSignal) {
        generatePingSignal(out);
        return true;
    }
    return false;
}

bool playTrackEventCoopPing(const Event& e, const SoundEventContext& ctx) {
    if (e.kind != EventKind::Ping) return false;

    const PingKind kind = static_cast<PingKind>(e.value);
    switch (kind) {
    case PingKind::Enemy:
        if (e.weapon < static_cast<std::uint8_t>(ENEMY_TYPE_COUNT) &&
            isBossEnemy(static_cast<EnemyType>(e.weapon))) {
            // High-priority boss alert triple-chirp (distinct from regular enemies)
            ctx.audio.play(SoundId::PingSignal, nullptr, 1.0f, 0.92f, 0.0f);
            ctx.audio.play(SoundId::PingSignal, nullptr, 0.96f, 1.24f, 0.085f);
            ctx.audio.play(SoundId::PingSignal, nullptr, 0.92f, 1.52f, 0.17f);
            return true;
        }
        // Urgent double-chirp for enemy mark
        ctx.audio.play(SoundId::PingSignal, nullptr, 0.95f, 1.28f, 0.0f);
        ctx.audio.play(SoundId::PingSignal, nullptr, 0.90f, 1.44f, 0.095f);
        return true;
    case PingKind::Sentry:
        // Tactical high-tech double-chirp for enemy sentry gun
        ctx.audio.play(SoundId::PingSignal, nullptr, 0.92f, 1.36f, 0.0f);
        ctx.audio.play(SoundId::PingSignal, nullptr, 0.88f, 1.56f, 0.085f);
        return true;
    case PingKind::Barrel:
        // Warning double-chirp for explosive barrel
        ctx.audio.play(SoundId::PingSignal, nullptr, 0.90f, 1.14f, 0.0f);
        ctx.audio.play(SoundId::PingSignal, nullptr, 0.85f, 1.26f, 0.105f);
        return true;
    case PingKind::Crate:
        ctx.audio.play(SoundId::PingSignal, nullptr, 0.82f, 1.04f);
        return true;
    case PingKind::LootDrop:
        ctx.audio.play(SoundId::PingSignal, nullptr, 0.86f, 1.18f);
        return true;
    case PingKind::Location:
    default:
        ctx.audio.play(SoundId::PingSignal, nullptr, 0.78f, 0.94f);
        return true;
    }
}

} // namespace milly
