// Procedural sound synthesis & shot shaping without miniaudio dependency (split from client/audio.cpp).
#pragma once

#include "client/audio.h"

#include <cstddef>
#include <vector>

namespace milly {

inline constexpr int AUDIO_SAMPLE_RATE = 48000;

// A sound as a ready-to-play sample buffer in memory.
struct SoundBuffer {
    std::vector<float> data;
    int channels = 1;
    std::size_t length() const { return data.size() / static_cast<std::size_t>(channels); }
};

SoundBuffer generateSound(SoundId sound);
SoundBuffer generateOverdriveMusicLoop();
SoundBuffer suppressShot(const SoundBuffer& shot);
SoundBuffer deepenLmg(const SoundBuffer& shot);
SoundBuffer shapeDmr(const SoundBuffer& shot);
SoundBuffer shapeVal(const SoundBuffer& shot);
SoundBuffer shapeShotVariant(const SoundBuffer& shot, double factor, double maxDuration, float punchFreq, float punchGain,
                             float snapFreq, float snapGain, float drive);
void boostHeadshotKill(SoundBuffer& buf);

} // namespace milly
