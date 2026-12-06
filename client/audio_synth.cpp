// Procedural sound synthesis & shot shaping without miniaudio dependency (split from client/audio.cpp).
#include "client/audio_synth.h"
#include "client/audio_extras.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <utility>

namespace milly {

namespace {

constexpr int RATE = AUDIO_SAMPLE_RATE;
constexpr double TWO_PI = 6.283185307179586;

// --- Procedurally generated sounds (including legacy M5a sounds for sound test comparison) ---

struct NoiseGen {
    unsigned int state = 12345u;
    float next() {
        state = state * 1664525u + 1013904223u;
        return static_cast<float>((state >> 8) & 0xFFFFu) / 32768.0f - 1.0f;
    }
};

// Unconditionally stable trapezoidal bandpass (Cytomic ZDF SVF) for sharp ceramic/UI transients.
struct Bandpass {
    double k = 1.0, a1 = 0.0, a2 = 0.0, a3 = 0.0;
    double ic1eq = 0.0, ic2eq = 0.0;
    Bandpass(double hz, double q) {
        const double g = std::tan(3.141592653589793 * hz / RATE);
        k = 1.0 / q;
        a1 = 1.0 / (1.0 + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    double process(double v0) {
        const double v3 = v0 - ic2eq;
        const double v1 = a1 * ic1eq + a2 * v3;
        const double v2 = ic2eq + a2 * ic1eq + a3 * v3;
        ic1eq = 2.0 * v1 - ic1eq;
        ic2eq = 2.0 * v2 - ic2eq;
        return v1 * k; // 0 dB peak gain at resonance frequency
    }
};

SoundBuffer synthesize(double duration, const std::function<double(double)>& wave) {
    SoundBuffer buf;
    const int len = static_cast<int>(duration * RATE);
    buf.data.resize(static_cast<std::size_t>(len));
    for (int i = 0; i < len; ++i) {
        const double t = static_cast<double>(i) / RATE;
        const double attack = t < 0.002 ? t / 0.002 : 1.0;
        const double release = (duration - t) < 0.004 ? (duration - t) / 0.004 : 1.0;
        buf.data[static_cast<std::size_t>(i)] = static_cast<float>(wave(t) * attack * release);
    }
    return buf;
}

} // namespace

SoundBuffer generateSound(SoundId sound) {
    auto sine = [](double hz, double t) { return std::sin(TWO_PI * hz * t); };
    NoiseGen rng;
    switch (sound) {
    case SoundId::TestTone:
        return synthesize(0.45, [&](double t) { return 0.55 * std::exp(-t * 9.0) * (sine(880, t) + 0.35 * sine(1760, t)); });
    case SoundId::Hitmarker:
    case SoundId::LegacyHitmarker:
        return synthesize(0.055, [&](double t) {
            return 0.7 * std::exp(-t * 85.0) * (sine(1900, t) + 0.5 * sine(3100, t)) + 0.25 * std::exp(-t * 400.0) * rng.next();
        });
    case SoundId::Headshot:
    case SoundId::LegacyHeadshot:
        return synthesize(0.28, [&](double t) {
            return 0.6 * std::exp(-t * 16.0) * (sine(2350, t) + 0.6 * sine(3525, t) + 0.3 * sine(4700, t));
        });
    case SoundId::Kill:
    case SoundId::LegacyKill:
        return synthesize(0.36, [&](double t) {
            const double low = std::exp(-t * 22.0) * sine(190, t);
            const double high = t > 0.045 ? std::exp(-(t - 0.045) * 11.0) * (sine(1320, t) + 0.5 * sine(1980, t)) : 0.0;
            return 0.75 * low + 0.45 * high;
        });
    case SoundId::DryFire:
        return synthesize(0.05, [&](double t) {
            return 0.6 * std::exp(-t * 160.0) * rng.next() + 0.4 * std::exp(-t * 90.0) * sine(2600, t);
        });
    case SoundId::Death:
        return synthesize(0.9, [&](double t) { return 0.6 * std::exp(-t * 3.0) * sine(140.0 - 60.0 * t, t); });
    case SoundId::GrenadeLaunch:
        return synthesize(0.32, [&](double t) {
            return 0.85 * std::exp(-t * 15.0) * sine(170.0 - 190.0 * t, t) + 0.30 * std::exp(-t * 70.0) * rng.next();
        });
    case SoundId::ShotGrenadeLauncher: {
        double low = 0.0;
        return synthesize(0.40, [&, low](double t) mutable {
            const double r = rng.next();
            low += 0.14 * (r - low);
            // Punchy 40mm tube thump + dry drum click
            const double tube = 0.92 * std::exp(-t * 11.5) * sine(142.0 - 155.0 * std::min(t, 0.25), t);
            const double sub = 0.55 * std::exp(-t * 9.0) * sine(68.0 - 30.0 * t, t);
            const double click = 0.38 * std::exp(-t * 180.0) * sine(1850.0, t);
            const double pressure = 0.85 * std::exp(-t * 28.0) * low;
            return std::tanh(1.25 * (tube + sub + click + pressure));
        });
    }
    case SoundId::Explosion: {
        double low = 0.0, mid = 0.0;
        return synthesize(1.6, [&, low, mid](double t) mutable {
            const double r = rng.next();
            low += 0.035 * (r - low);
            mid += 0.25 * (r - mid);
            const double crack = 0.9 * std::exp(-t * 28.0) * mid;
            const double rumble = 3.2 * std::exp(-t * 3.4) * low;
            const double blast = 0.8 * std::exp(-t * 6.0) * sine(62.0 - 22.0 * t, t);
            return std::tanh(1.4 * (crack + rumble + blast));
        });
    }
    case SoundId::ToggleMode:
        return synthesize(0.045, [&](double t) {
            return 0.5 * std::exp(-t * 220.0) * rng.next() + 0.5 * std::exp(-t * 130.0) * sine(3400, t);
        });
    case SoundId::Throw: {
        double low = 0.0;
        return synthesize(0.28, [&, low](double t) mutable {
            low += 0.18 * (rng.next() - low);
            const double env = std::sin(3.14159 * std::min(t / 0.28, 1.0));
            return 1.6 * env * env * low;
        });
    }
    case SoundId::EarRing:
        return synthesize(3.2, [&](double t) {
            return 0.30 * std::exp(-t * 0.9) * (sine(3550, t) + 0.25 * sine(3570, t));
        });
    case SoundId::SmokeHiss: {
        double high = 0.0;
        return synthesize(2.6, [&, high](double t) mutable {
            const double r = rng.next();
            high += 0.55 * (r - high);
            const double env = std::min(t / 0.05, 1.0) * std::exp(-t * 0.7);
            return 0.45 * env * (r - high);
        });
    }
    case SoundId::WaveStart:
        return synthesize(1.1, [&](double t) {
            const double one = t < 0.45 ? std::exp(-t * 3.0) : 0.0;
            const double two = t > 0.5 ? std::exp(-(t - 0.5) * 3.0) : 0.0;
            return 0.5 * (one * (sine(196, t) + 0.5 * sine(392, t)) + two * (sine(147, t) + 0.5 * sine(294, t)));
        });
    case SoundId::WaveEnd:
        return synthesize(1.0, [&](double t) {
            const double a = std::exp(-t * 4.0) * sine(523, t);
            const double b = t > 0.12 ? std::exp(-(t - 0.12) * 4.0) * sine(659, t) : 0.0;
            const double c = t > 0.24 ? std::exp(-(t - 0.24) * 3.0) * sine(784, t) : 0.0;
            return 0.35 * (a + b + c);
        });
    case SoundId::HeadshotKill:
    case SoundId::LegacyHeadshotKill: {
        // Punchy sub-bass + razor-sharp crack + clear metallic ring.
        Bandpass bpCrack(3200.0, 1.5);
        return synthesize(0.56, [&, bpCrack](double t) mutable {
            const double sub = 1.05 * std::exp(-t * 14.0) * std::sin(TWO_PI * (72.0 * t - 36.0 * t * t));
            const double chest = 0.45 * std::exp(-t * 24.0) * sine(155.0 - 45.0 * t, t);
            const double crack = 0.55 * std::exp(-t * 240.0) * bpCrack.process(rng.next());
            const double metal = t > 0.022
                                     ? std::exp(-(t - 0.022) * 10.5) *
                                           (sine(1520, t) + 0.60 * sine(2280, t) + 0.35 * sine(3800, t))
                                     : 0.0;
            return std::tanh(1.35 * (0.85 * sub + chest + crack)) * 0.68 + 0.28 * metal;
        });
    }
    case SoundId::Streak:
    case SoundId::LegacyStreak:
        return synthesize(0.55, [&](double t) {
            const double a = std::exp(-t * 7.0) * (sine(659, t) + 0.4 * sine(1318, t) + 0.15 * sine(1977, t));
            const double b = t > 0.075 ? std::exp(-(t - 0.075) * 6.0) * (sine(880, t) + 0.4 * sine(1760, t) + 0.15 * sine(2640, t))
                                       : 0.0;
            return 0.42 * (a + b);
        });
    case SoundId::Medal:
    case SoundId::LegacyMedal:
        return synthesize(0.5, [&](double t) {
            const double shimmer = 1.0 + 0.004 * std::sin(TWO_PI * 6.0 * t);
            const double a = std::exp(-t * 10.0) * (sine(1568 * shimmer, t) + 0.5 * sine(2349, t));
            const double b = t > 0.06 ? std::exp(-(t - 0.06) * 8.0) * (sine(2093 * shimmer, t) + 0.4 * sine(3136, t)) : 0.0;
            return 0.35 * (a + b);
        });
    case SoundId::Heartbeat:
    case SoundId::LegacyHeartbeat:
        return synthesize(0.5, [&](double t) {
            auto beat = [&](double s, double strength) {
                if (s < 0.0) return 0.0;
                const double env = std::exp(-s * 26.0) * std::min(s / 0.006, 1.0);
                return strength * env * (sine(52, s) + 0.45 * sine(104, s) + 0.12 * sine(156, s));
            };
            return 0.9 * (beat(t, 1.0) + beat(t - 0.21, 0.75));
        });
    case SoundId::Detected:
        return synthesize(0.18, [&](double t) {
            const double one = std::exp(-t * 60.0) * sine(1400, t);
            const double two = t > 0.09 ? std::exp(-(t - 0.09) * 60.0) * sine(1700, t) : 0.0;
            return 0.5 * (one + two);
        });
    case SoundId::BomberScream: {
        // Synthetic battle cry ("AAAAAAAA!"): rough vocal wave with "A" formants & vibrato.
        // Automatically overridden if assets/sounds/bomber_scream.wav (or _1.wav / .ogg) exists.
        double f1 = 0.0, f2 = 0.0, phase = 0.0;
        return synthesize(1.35, [&, f1, f2, phase](double t) mutable {
            const double env = std::min(t / 0.06, 1.0) * std::min((1.35 - t) / 0.14, 1.0);
            const double freq = 260.0 + 135.0 * std::sin(std::min(t / 0.9, 1.0) * 1.6) + 14.0 * std::sin(TWO_PI * 7.2 * t);
            phase += freq / RATE;
            const double saw = 2.0 * (phase - std::floor(phase)) - 1.0;
            const double voice = saw + 0.35 * rng.next();
            const double a = std::sin(TWO_PI * 780.0 * t) * 0.45 + std::sin(TWO_PI * 1240.0 * t) * 0.30;
            f1 += 0.12 * (voice * (0.55 + 0.45 * a) - f1);
            f2 += 0.28 * (voice - f2);
            return 0.78 * env * std::tanh(2.1 * (0.65 * f1 + 0.35 * (f2 - f1)));
        });
    }
    case SoundId::BomberCall: {
        // Synthetic 3-syllable battle cry ("FOR OUR LEADER!" cadence).
        double lp = 0.0, phase = 0.0;
        return synthesize(1.10, [&, lp, phase](double t) mutable {
            auto syllable = [&](double start, double dur, double f0, double f1) {
                if (t < start || t > start + dur) return 0.0;
                const double u = (t - start) / dur;
                const double env = std::sin(3.14159265 * u);
                const double freq = f0 + (f1 - f0) * u;
                phase += freq / RATE;
                const double saw = 2.0 * (phase - std::floor(phase)) - 1.0;
                return env * (saw + 0.30 * rng.next());
            };
            const double raw = syllable(0.02, 0.20, 210.0, 250.0) + syllable(0.26, 0.18, 225.0, 270.0) +
                               syllable(0.48, 0.24, 310.0, 285.0) + syllable(0.74, 0.30, 270.0, 220.0);
            lp += 0.18 * (raw - lp);
            return 0.78 * std::tanh(2.0 * lp);
        });
    }
    case SoundId::BomberBeep:
        // Three rapid rising C4 fuse beeps (0.42 s until detonation)
        return synthesize(0.42, [&](double t) {
            auto beep = [&](double start, double hz) {
                const double u = t - start;
                if (u < 0.0 || u > 0.075) return 0.0;
                const double env = std::min(u / 0.004, 1.0) * std::min((0.075 - u) / 0.008, 1.0);
                return env * (0.75 * sine(hz, u) + 0.25 * sine(hz * 2.0, u));
            };
            return 0.85 * (beep(0.00, 2750.0) + beep(0.13, 3050.0) + beep(0.26, 3450.0));
        });
    case SoundId::ShotCrossbow: {
        // Tight string twang + mechanical trigger click + soft bolt hiss (silent to enemies).
        double hiss = 0.0;
        return synthesize(0.24, [&, hiss](double t) mutable {
            const double r = rng.next();
            hiss += 0.35 * (r - hiss);
            const double click = 0.36 * std::exp(-t * 220.0) * sine(2600.0, t);
            const double string = 0.42 * std::exp(-t * 22.0) * (sine(215.0 + 45.0 * std::exp(-t * 40.0), t) +
                                                                0.45 * sine(430.0, t));
            const double air = 0.28 * std::exp(-t * 18.0) * (r - hiss);
            return click + string + air;
        });
    }
    case SoundId::JuggernautStep: {
        // Deep seismic ground stomp + heavy steel plate clank + short hydraulic decay.
        double lp = 0.0, bp = 0.0;
        return synthesize(0.42, [&, lp, bp](double t) mutable {
            const double r = rng.next();
            lp += 0.06 * (r - lp);
            bp += 0.22 * (r - bp);
            // Seismic sub-bass thump (46 Hz -> 25 Hz)
            const double sub = 1.15 * std::exp(-t * 9.5) * std::sin(TWO_PI * (46.0 * t - 26.0 * t * t));
            // Heavy steel boot impact + resonant metal clank
            const double metal =
                std::exp(-t * 16.0) * (0.42 * sine(178.0, t) + 0.30 * sine(312.0, t) + 0.20 * sine(548.0, t) + 0.12 * sine(890.0, t));
            // Crunching concrete + heavy armor rattle
            const double crunch = 0.70 * std::exp(-t * 28.0) * lp + 0.28 * std::exp(-t * 18.0) * (bp - lp);
            // Trailing servo click after 45 ms
            const double servo = t > 0.045 ? 0.32 * std::exp(-(t - 0.045) * 26.0) * (sine(240.0, t) + 0.45 * sine(610.0, t)) : 0.0;
            return 0.86 * std::tanh(1.35 * (sub + metal + crunch + servo));
        });
    }
    case SoundId::JuggernautSpinup: {
        // Unmistakable warning tone + accelerating rotary minigun spinup (0.72 s).
        double motorPhase = 0.0, clickPhase = 0.0, lp = 0.0;
        return synthesize(0.72, [&, motorPhase, clickPhase, lp](double t) mutable {
            const double u = std::clamp(t / 0.72, 0.0, 1.0);
            const double r = rng.next();
            lp += 0.18 * (r - lp);
            // 1. Deep menacing industrial warning blast at start (0..0.40 s)
            const double hornEnv = std::min(t / 0.03, 1.0) * std::exp(-std::max(t - 0.12, 0.0) * 6.5);
            const double horn =
                hornEnv * (0.55 * sine(78.0, t) + 0.45 * sine(82.5, t) + 0.32 * sine(156.0, t) + 0.22 * sine(234.0, t));
            // 2. Electric rotary drive: whines up from 135 Hz to 660 Hz
            const double motorHz = 135.0 + 525.0 * u * u;
            motorPhase += motorHz / RATE;
            const double saw = 2.0 * (motorPhase - std::floor(motorPhase)) - 1.0;
            const double motorEnv = std::min(t / 0.05, 1.0) * (0.45 + 0.55 * u);
            const double motor = motorEnv * (0.42 * std::sin(TWO_PI * motorPhase) + 0.22 * saw);
            // 3. Accelerating mechanical barrel rattle (10 Hz -> 42 Hz)
            const double clickHz = 10.0 + 32.0 * u * u;
            clickPhase += clickHz / RATE;
            const double fr = clickPhase - std::floor(clickPhase);
            const double rattle = (fr < 0.18 ? std::exp(-fr * 22.0) : 0.0) * (0.35 + 0.45 * u) *
                                  (0.65 * sine(1250.0 + 700.0 * u, t) + 0.35 * (r - lp));
            return 0.84 * std::tanh(1.45 * (horn + motor + rattle));
        });
    }
    case SoundId::JuggernautHorn: {
        // Deep, chilling boss war horn on spawn / first sight (1.35 s).
        double lp = 0.0;
        return synthesize(1.35, [&, lp](double t) mutable {
            const double r = rng.next();
            lp += 0.05 * (r - lp);
            const double env = std::min(t / 0.10, 1.0) * std::exp(-std::max(t - 0.55, 0.0) * 2.6);
            const double f0 = 56.0 - 4.5 * std::min(t / 1.35, 1.0);
            const double base = 0.85 * sine(f0, t) + 0.60 * sine(f0 * 2.0, t) + 0.42 * sine(f0 * 2.06, t) +
                                0.35 * sine(f0 * 3.0, t) + 0.22 * sine(f0 * 4.01, t);
            const double brass = 0.24 * sine(f0 * 5.0, t) * (0.7 + 0.3 * sine(6.5, t));
            return 0.86 * env * std::tanh(1.85 * (base + brass + 0.30 * lp));
        });
    }
    case SoundId::JuggernautShot: {
        // Heavy, booming rotary minigun blast with metallic barrel clack.
        double lp = 0.0;
        return synthesize(0.19, [&, lp](double t) mutable {
            const double r = rng.next();
            lp += 0.16 * (r - lp);
            const double punch = 1.05 * std::exp(-t * 24.0) * std::sin(TWO_PI * (78.0 * t - 42.0 * t * t));
            const double tube = 0.52 * std::exp(-t * 36.0) * sine(195.0, t);
            const double crack = 0.85 * std::exp(-t * 48.0) * lp + 0.45 * std::exp(-t * 140.0) * (r - lp);
            const double clack = 0.26 * std::exp(-t * 110.0) * sine(1620.0, t);
            return 0.84 * std::tanh(1.40 * (punch + tube + crack + clack));
        });
    }
    case SoundId::ArmorBreak: {
        // Distinct armor-break ("all plates broken"):
        // 1) razor-sharp ceramic/composite CRACK transient (2-6.5 kHz),
        // 2) punchy low-mid chest thud (~140-230 Hz),
        // 3) 4 staggered brittle shatter bursts (24/56/96/146 ms) + fine shard crackle,
        // 4) short metallic-ceramic ring that cuts cleanly through gunfire & explosions.
        SoundBuffer buf;
        constexpr double DURATION = 0.54;
        const int len = static_cast<int>(DURATION * RATE);
        buf.data.resize(static_cast<std::size_t>(len));

        Bandpass bpSnap(3600.0, 1.3);
        Bandpass bpShatter(5600.0, 1.6);
        Bandpass bpCrunch(1750.0, 1.2);
        Bandpass bpDebris(4500.0, 2.2);
        NoiseGen debrisRng{987654321u};
        double thudPhase = 0.0, subPhase = 0.0, hollowPhase = 0.0;
        double shardTail = 0.0;
        float peak = 0.0f;

        for (int i = 0; i < len; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double attack = t < 0.0004 ? t / 0.0004 : 1.0;
            const double release = (DURATION - t) < 0.025 ? (DURATION - t) / 0.025 : 1.0;

            const double r = rng.next();
            const double rDebris = debrisRng.next();
            const double sSnap = bpSnap.process(r);
            const double sShatter = bpShatter.process(r);
            const double sCrunch = bpCrunch.process(r);

            // 1. Razor-sharp main CRACK transient (0..28 ms)
            const double crackSnap = std::exp(-t * 145.0) * (1.45 * sSnap + 1.25 * sShatter + 0.55 * r);
            const double microClick =
                std::exp(-t * 520.0) * (0.90 * sine(4200.0, t) + 0.65 * sine(2650.0, t) + 0.80 * r);
            const double crunchBody = std::exp(-t * 48.0) * 1.15 * sCrunch;

            // 2. Punchy low-mid chest thud (integrated phase: 230 -> 115 Hz & 150 -> 78 Hz)
            const double thudHz = 115.0 + 115.0 * std::exp(-t * 38.0);
            thudPhase += thudHz / RATE;
            const double thud = 1.08 * std::exp(-t * 22.0) * std::sin(TWO_PI * thudPhase);

            const double subHz = 78.0 + 72.0 * std::exp(-t * 24.0);
            subPhase += subHz / RATE;
            const double sub = 0.56 * std::exp(-t * 14.0) * std::sin(TWO_PI * subPhase);

            // 3. Staggered brittle ceramic shatter cascade (24, 56, 96, 146 ms)
            auto shatter = [&](double start, double decay, double f1, double f2, double f3, double weight) {
                const double u = t - start;
                if (u < 0.0) return 0.0;
                const double on = u < 0.0006 ? u / 0.0006 : 1.0;
                const double crash = std::exp(-u * decay * 1.35) * (0.95 * sShatter + 0.80 * sSnap);
                const double shard =
                    std::exp(-u * decay) * (0.42 * sine(f1, u) + 0.34 * sine(f2, u) + 0.24 * sine(f3, u));
                return weight * on * (crash + shard);
            };
            const double cascade = shatter(0.024, 92.0, 2920.0, 4410.0, 6180.0, 0.88) +
                                   shatter(0.056, 68.0, 2240.0, 3580.0, 5340.0, 0.96) +
                                   shatter(0.096, 54.0, 3180.0, 4890.0, 6720.0, 0.72) +
                                   shatter(0.146, 42.0, 2680.0, 4120.0, 5880.0, 0.44);

            // Fine scattered ceramic shards (granular micro-cracks between 12 and 320 ms)
            const double impulse = (t > 0.012 && t < 0.34 && std::fabs(rDebris) > 0.965) ? rDebris * 3.2 : 0.0;
            shardTail = shardTail * 0.92 + impulse;
            const double shards =
                t > 0.012 ? std::exp(-(t - 0.012) * 11.5) * 0.65 * bpDebris.process(shardTail) : 0.0;

            // 4. Short metallic-ceramic ring + "armor gone" drop
            const double ring = 0.34 * std::exp(-t * 15.0) * sine(1640.0, t) +
                                0.28 * std::exp(-t * 18.0) * sine(2510.0, t) +
                                0.22 * std::exp(-t * 22.0) * sine(3820.0, t) +
                                0.14 * std::exp(-t * 28.0) * sine(5460.0, t);
            double hollow = 0.0;
            if (t > 0.018) {
                const double u = t - 0.018;
                const double hollowHz = 126.0 + 70.0 * std::exp(-u * 18.0);
                hollowPhase += hollowHz / RATE;
                hollow = 0.26 * std::exp(-u * 15.0) * std::sin(TWO_PI * hollowPhase);
            }

            const double sum = crackSnap + microClick + crunchBody + thud + sub + cascade + shards + ring + hollow;
            const float val = static_cast<float>(std::tanh(1.45 * sum) * attack * release);
            buf.data[static_cast<std::size_t>(i)] = val;
            peak = std::max(peak, std::fabs(val));
        }
        if (peak > 0.0f) {
            for (float& w : buf.data) w *= 0.94f / peak;
        }
        return buf;
    }
    case SoundId::WaveCountdown: {
        // Calm, precise tactical clock/radar pulse for seconds 5 and 4 before wave start (D5 = 587 Hz).
        SoundBuffer buf;
        constexpr double DURATION = 0.13;
        const int len = static_cast<int>(DURATION * RATE);
        buf.data.resize(static_cast<std::size_t>(len));

        Bandpass bpClick(2400.0, 2.2);
        float peak = 0.0f;
        for (int i = 0; i < len; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double attack = t < 0.0008 ? t / 0.0008 : 1.0;
            const double release = (DURATION - t) < 0.012 ? (DURATION - t) / 0.012 : 1.0;
            const double click = 0.42 * std::exp(-t * 260.0) * bpClick.process(rng.next());
            const double pulse = 0.74 * std::exp(-t * 28.0) * sine(587.33, t) +
                                 0.22 * std::exp(-t * 48.0) * sine(1174.66, t);
            const float val = static_cast<float>(std::tanh(1.15 * (click + pulse)) * attack * release);
            buf.data[static_cast<std::size_t>(i)] = val;
            peak = std::max(peak, std::fabs(val));
        }
        if (peak > 0.0f) {
            for (float& w : buf.data) w *= 0.82f / peak;
        }
        return buf;
    }
    case SoundId::WaveCountdownUrgent: {
        // Sharper, higher tactical countdown tick for 3, 2, 1 (G5 = 784 Hz, matching G3-D3 wave start horn).
        SoundBuffer buf;
        constexpr double DURATION = 0.17;
        const int len = static_cast<int>(DURATION * RATE);
        buf.data.resize(static_cast<std::size_t>(len));

        Bandpass bpClick(3400.0, 2.4);
        float peak = 0.0f;
        for (int i = 0; i < len; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double attack = t < 0.0005 ? t / 0.0005 : 1.0;
            const double release = (DURATION - t) < 0.015 ? (DURATION - t) / 0.015 : 1.0;
            const double bp = bpClick.process(rng.next());
            const double click1 = 0.50 * std::exp(-t * 280.0) * bp;
            const double click2 = t > 0.018 ? 0.18 * std::exp(-(t - 0.018) * 320.0) * bp : 0.0;
            const double core = 0.78 * std::exp(-t * 20.0) * sine(783.99, t) +
                                0.34 * std::exp(-t * 32.0) * sine(1567.98, t) +
                                0.14 * std::exp(-t * 48.0) * sine(2351.97, t) +
                                0.22 * std::exp(-t * 36.0) * sine(392.00, t);
            const float val = static_cast<float>(std::tanh(1.20 * (click1 + click2 + core)) * attack * release);
            buf.data[static_cast<std::size_t>(i)] = val;
            peak = std::max(peak, std::fabs(val));
        }
        if (peak > 0.0f) {
            for (float& w : buf.data) w *= 0.88f / peak;
        }
        return buf;
    }
    case SoundId::WorkbenchOpen: {
        // Subtle tactical workbench latch: short matte table thud + crisp mechanical detent click.
        SoundBuffer buf;
        constexpr double DURATION = 0.23;
        const int len = static_cast<int>(DURATION * RATE);
        buf.data.resize(static_cast<std::size_t>(len));

        Bandpass bpSlide(920.0, 1.3);
        Bandpass bpLatch(2350.0, 2.6);
        float peak = 0.0f;
        for (int i = 0; i < len; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double attack = t < 0.004 ? t / 0.004 : 1.0;
            const double release = (DURATION - t) < 0.025 ? (DURATION - t) / 0.025 : 1.0;
            // Soft, damped table/rubber-mat sound at start
            const double fTable = 105.0 - 32.0 * std::min(t / 0.09, 1.0);
            const double table = 0.48 * std::exp(-t * 28.0) * sine(fTable, t) +
                                 0.18 * std::exp(-t * 42.0) * sine(195.0, t);
            const double slide = 0.26 * std::exp(-t * 24.0) * bpSlide.process(rng.next());
            // Crisp mechanical latch after ~78 ms (two closely spaced impulses, slightly rising)
            double latch = 0.0;
            if (t >= 0.078) {
                const double tr = t - 0.078;
                const double rEnv = std::exp(-tr * 195.0);
                latch += 0.56 * rEnv * bpLatch.process(rng.next());
                latch += 0.24 * std::exp(-tr * 82.0) * sine(1420.0, tr);
            }
            if (t >= 0.104) {
                const double tr2 = t - 0.104;
                latch += 0.30 * std::exp(-tr2 * 220.0) * bpLatch.process(rng.next());
                latch += 0.18 * std::exp(-tr2 * 64.0) * sine(1860.0, tr2);
            }
            const float val = static_cast<float>(std::tanh(1.05 * (table + slide + latch)) * attack * release);
            buf.data[static_cast<std::size_t>(i)] = val;
            peak = std::max(peak, std::fabs(val));
        }
        if (peak > 0.0f) {
            for (float& w : buf.data) w *= 0.72f / peak;
        }
        return buf;
    }
    case SoundId::WorkbenchClose: {
        // Subtle release / step back from tactical table: soft downward click + damped table tail.
        SoundBuffer buf;
        constexpr double DURATION = 0.19;
        const int len = static_cast<int>(DURATION * RATE);
        buf.data.resize(static_cast<std::size_t>(len));

        Bandpass bpRelease(1850.0, 2.3);
        Bandpass bpMatte(760.0, 1.4);
        float peak = 0.0f;
        for (int i = 0; i < len; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double attack = t < 0.003 ? t / 0.003 : 1.0;
            const double release = (DURATION - t) < 0.025 ? (DURATION - t) / 0.025 : 1.0;
            const double click = 0.44 * std::exp(-t * 210.0) * bpRelease.process(rng.next()) +
                                 0.20 * std::exp(-t * 95.0) * sine(1320.0, t);
            double setDown = 0.0;
            if (t >= 0.045) {
                const double ts = t - 0.045;
                const double fBase = 86.0 - 26.0 * std::min(ts / 0.09, 1.0);
                setDown = 0.46 * std::exp(-ts * 30.0) * sine(fBase, ts) +
                          0.20 * std::exp(-ts * 32.0) * bpMatte.process(rng.next());
            }
            const float val = static_cast<float>(std::tanh(1.05 * (click + setDown)) * attack * release);
            buf.data[static_cast<std::size_t>(i)] = val;
            peak = std::max(peak, std::fabs(val));
        }
        if (peak > 0.0f) {
            for (float& w : buf.data) w *= 0.68f / peak;
        }
        return buf;
    }
    default: {
        SoundPcm pcm;
        if (generateTrackSoundEquipment(sound, pcm) || generateTrackSoundEvents(sound, pcm) ||
            generateTrackSoundCoopPing(sound, pcm) ||
            generateTrackSoundFieldNew(sound, pcm) || generateTrackSoundKsAirstrike(sound, pcm) ||
            generateTrackSoundKsTurret(sound, pcm) || generateTrackSoundKsJuggernaut(sound, pcm) ||
            generateTrackSoundKsK9(sound, pcm)) {
            SoundBuffer buf;
            buf.channels = pcm.channels > 0 ? pcm.channels : 1;
            buf.data = std::move(pcm.data);
            return buf;
        }
        return SoundBuffer{};
    }
    }
}

// Derive a suppressed shot from a normal shot.
SoundBuffer suppressShot(const SoundBuffer& shot) {
    SoundBuffer buf;
    buf.channels = shot.channels;
    const std::size_t ch = static_cast<std::size_t>(shot.channels);
    const std::size_t len = std::min<std::size_t>(shot.data.size() / ch, static_cast<std::size_t>(0.42 * RATE));
    buf.data.resize(len * ch);
    const float alpha = 1.0f - std::exp(-6.2831853f * 1500.0f / RATE);
    NoiseGen rng;
    float peak = 0.0f;
    for (std::size_t k = 0; k < ch; ++k) {
        float stage1 = 0.0f, stage2 = 0.0f, hiss = 0.0f;
        for (std::size_t i = 0; i < len; ++i) {
            const float t = static_cast<float>(i) / RATE;
            stage1 += alpha * (shot.data[i * ch + k] - stage1);
            stage2 += alpha * (stage1 - stage2);
            const float r = rng.next();
            hiss += 0.5f * (r - hiss);
            const float env = std::exp(-t * 11.0f) * (t > 0.36f ? (0.42f - t) / 0.06f : 1.0f);
            const float val = stage2 * env + 0.05f * (r - hiss) * std::exp(-t * 55.0f);
            buf.data[i * ch + k] = val;
            peak = std::max(peak, std::fabs(val));
        }
    }
    if (peak > 0.0f) {
        for (float& val : buf.data) val *= 0.8f / peak;
    }
    return buf;
}

// Derive a deeper, punchier LMG shot (M249) from a rifle SoundBuffer.
SoundBuffer deepenLmg(const SoundBuffer& shot) {
    SoundBuffer buf;
    buf.channels = shot.channels;
    const std::size_t ch = static_cast<std::size_t>(shot.channels);
    const std::size_t srcFrames = shot.data.size() / ch;
    if (srcFrames == 0) return buf;
    constexpr double FACTOR = 0.82; // deeper and fuller than M4A1
    const std::size_t dstFrames = std::min<std::size_t>(static_cast<std::size_t>(static_cast<double>(srcFrames) / FACTOR),
                                                        static_cast<std::size_t>(0.75 * RATE));
    buf.data.resize(dstFrames * ch);
    float peak = 0.0f;
    for (std::size_t i = 0; i < dstFrames; ++i) {
        const double q = static_cast<double>(i) * FACTOR;
        const std::size_t j = std::min(static_cast<std::size_t>(q), srcFrames - 1);
        const std::size_t j1 = std::min(j + 1, srcFrames - 1);
        const float f = static_cast<float>(q - static_cast<double>(j));
        const double t = static_cast<double>(i) / RATE;
        const float punch = static_cast<float>(0.22 * std::exp(-t * 22.0) * std::sin(TWO_PI * (92.0 - 28.0 * t) * t));
        for (std::size_t k = 0; k < ch; ++k) {
            const float x = shot.data[j * ch + k] * (1.0f - f) + shot.data[j1 * ch + k] * f;
            const float y = std::tanh(1.20f * (x + punch));
            buf.data[i * ch + k] = y;
            peak = std::max(peak, std::fabs(y));
        }
    }
    if (peak > 0.0f) {
        for (float& val : buf.data) val *= 0.90f / peak;
    }
    return buf;
}

// Derive a crisp, punchy 7.62mm DMR shot (SKS) from a rifle SoundBuffer.
SoundBuffer shapeDmr(const SoundBuffer& shot) {
    SoundBuffer buf;
    buf.channels = shot.channels;
    const std::size_t ch = static_cast<std::size_t>(shot.channels);
    const std::size_t srcFrames = shot.data.size() / ch;
    if (srcFrames == 0) return buf;
    constexpr double FACTOR = 0.88; // slightly deeper & fuller than 5.56mm, tighter than LMG
    const std::size_t dstFrames = std::min<std::size_t>(static_cast<std::size_t>(static_cast<double>(srcFrames) / FACTOR),
                                                        static_cast<std::size_t>(0.68 * RATE));
    buf.data.resize(dstFrames * ch);
    float peak = 0.0f;
    for (std::size_t i = 0; i < dstFrames; ++i) {
        const double q = static_cast<double>(i) * FACTOR;
        const std::size_t j = std::min(static_cast<std::size_t>(q), srcFrames - 1);
        const std::size_t j1 = std::min(j + 1, srcFrames - 1);
        const float f = static_cast<float>(q - static_cast<double>(j));
        const double t = static_cast<double>(i) / RATE;
        const float punch = static_cast<float>(0.26 * std::exp(-t * 28.0) * std::sin(TWO_PI * (125.0 - 40.0 * t) * t));
        const float snap = static_cast<float>(0.16 * std::exp(-t * 140.0) * std::sin(TWO_PI * 1650.0 * t));
        for (std::size_t k = 0; k < ch; ++k) {
            const float x = shot.data[j * ch + k] * (1.0f - f) + shot.data[j1 * ch + k] * f;
            const float y = std::tanh(1.24f * (x + punch + snap));
            buf.data[i * ch + k] = y;
            peak = std::max(peak, std::fabs(y));
        }
    }
    if (peak > 0.0f) {
        for (float& val : buf.data) val *= 0.90f / peak;
    }
    return buf;
}

// Derive the tight, quiet integral suppressor of the AS VAL (9x39mm subsonic) from a rifle SoundBuffer.
SoundBuffer shapeVal(const SoundBuffer& shot) {
    SoundBuffer buf;
    buf.channels = shot.channels;
    const std::size_t ch = static_cast<std::size_t>(shot.channels);
    const std::size_t len = std::min<std::size_t>(shot.data.size() / ch, static_cast<std::size_t>(0.26 * RATE));
    buf.data.resize(len * ch);
    const float alpha = 1.0f - std::exp(-6.2831853f * 1150.0f / RATE);
    NoiseGen rng;
    float peak = 0.0f;
    for (std::size_t k = 0; k < ch; ++k) {
        float stage1 = 0.0f, stage2 = 0.0f, hiss = 0.0f;
        for (std::size_t i = 0; i < len; ++i) {
            const float t = static_cast<float>(i) / RATE;
            stage1 += alpha * (shot.data[i * ch + k] - stage1);
            stage2 += alpha * (stage1 - stage2);
            const float r = rng.next();
            hiss += 0.45f * (r - hiss);
            const float env = std::exp(-t * 18.0f) * (t > 0.21f ? (0.26f - t) / 0.05f : 1.0f);
            // Dry bolt clack + tight subsonic hiss (characteristic of AS VAL / VSS)
            const float bolt =
                static_cast<float>(0.18 * std::exp(-t * 190.0) * std::sin(TWO_PI * 2450.0 * t) +
                                   0.10 * std::exp(-std::max(t - 0.018f, 0.0f) * 210.0) * (t > 0.018f ? 1.0 : 0.0) *
                                       std::sin(TWO_PI * 1920.0 * t));
            const float val = stage2 * env * 0.90f + 0.08f * (r - hiss) * std::exp(-t * 65.0f) + bolt;
            buf.data[i * ch + k] = val;
            peak = std::max(peak, std::fabs(val));
        }
    }
    if (peak > 0.0f) {
        for (float& val : buf.data) val *= 0.80f / peak;
    }
    return buf;
}

// Shape a punchy, deep, or high-frequency weapon shot from an existing SoundBuffer.
SoundBuffer shapeShotVariant(const SoundBuffer& shot, double factor, double maxDuration, float punchFreq, float punchGain,
                             float snapFreq, float snapGain, float drive) {
    SoundBuffer buf;
    buf.channels = shot.channels;
    const std::size_t ch = static_cast<std::size_t>(shot.channels);
    const std::size_t srcFrames = shot.data.size() / ch;
    if (srcFrames == 0) return buf;
    const std::size_t dstFrames = std::min<std::size_t>(static_cast<std::size_t>(static_cast<double>(srcFrames) / factor),
                                                        static_cast<std::size_t>(maxDuration * RATE));
    buf.data.resize(dstFrames * ch);
    float peak = 0.0f;
    for (std::size_t i = 0; i < dstFrames; ++i) {
        const double q = static_cast<double>(i) * factor;
        const std::size_t j = std::min(static_cast<std::size_t>(q), srcFrames - 1);
        const std::size_t j1 = std::min(j + 1, srcFrames - 1);
        const float f = static_cast<float>(q - static_cast<double>(j));
        const double t = static_cast<double>(i) / RATE;
        const float punch =
            punchGain * static_cast<float>(std::exp(-t * 24.0) * std::sin(TWO_PI * (punchFreq - 35.0 * t) * t));
        const float snap = snapGain * static_cast<float>(std::exp(-t * 165.0) * std::sin(TWO_PI * snapFreq * t));
        for (std::size_t k = 0; k < ch; ++k) {
            const float x = shot.data[j * ch + k] * (1.0f - f) + shot.data[j1 * ch + k] * f;
            const float y = std::tanh(drive * (x + punch + snap));
            buf.data[i * ch + k] = y;
            peak = std::max(peak, std::fabs(y));
        }
    }
    if (peak > 0.0f) {
        for (float& val : buf.data) val *= 0.90f / peak;
    }
    return buf;
}

// Add extra punchy sub-bass & metallic shimmer to the loaded headshot-kill sample.
void boostHeadshotKill(SoundBuffer& buf) {
    const std::size_t ch = static_cast<std::size_t>(std::max(buf.channels, 1));
    const std::size_t frames = buf.data.size() / ch;
    if (frames == 0) return;
    Bandpass bpSnap(3400.0, 1.6);
    NoiseGen rng{424242u};
    float peak = 0.0f;
    for (std::size_t i = 0; i < frames; ++i) {
        const double t = static_cast<double>(i) / RATE;
        const double attack = t < 0.0012 ? t / 0.0012 : 1.0;
        const double sub = 0.32 * attack * std::exp(-t * 17.0) * std::sin(TWO_PI * (68.0 * t - 32.0 * t * t));
        const double snap = 0.18 * std::exp(-t * 260.0) * bpSnap.process(rng.next());
        const double ping =
            t > 0.012 ? 0.14 * std::exp(-(t - 0.012) * 18.0) *
                            (std::sin(TWO_PI * 2640.0 * t) + 0.55 * std::sin(TWO_PI * 3960.0 * t))
                      : 0.0;
        const float extra = static_cast<float>(sub + snap + ping);
        for (std::size_t c = 0; c < ch; ++c) {
            const float y = std::tanh(1.12f * (buf.data[i * ch + c] + extra));
            buf.data[i * ch + c] = y;
            peak = std::max(peak, std::fabs(y));
        }
    }
    if (peak > 0.94f) {
        const float scale = 0.94f / peak;
        for (float& val : buf.data) val *= scale;
    }
}

SoundBuffer generateOverdriveMusicLoop() {
    // 128 BPM industrial/synth combat loop (4 bars = 16 beats = 7.500 s exact).
    // Note frequencies are phase-continuous and integer-periodic at 7.5 s so looping is click-free.
    SoundBuffer buf;
    buf.channels = 1;
    constexpr int BEATS = 16;
    constexpr int STEPS = 64; // 16th-note steps (4 bars)
    constexpr double BEAT_SEC = 60.0 / 128.0; // 0.46875 s
    constexpr double DURATION = static_cast<double>(BEATS) * BEAT_SEC; // 7.500000 s
    constexpr int SAMPLES = static_cast<int>(DURATION * RATE); // 360000 samples
    constexpr double STEP_SEC = DURATION / static_cast<double>(STEPS); // 0.1171875 s
    buf.data.resize(static_cast<std::size_t>(SAMPLES));

    // D minor bass progression across 4 bars (1 value per beat = 16 beats): D2, F2, G2, E2 / A1 turnaround
    constexpr double BASS_HZ[16] = {
        73.416, 73.416, 73.416, 73.416, // Bar 1: D2
        87.307, 87.307, 87.307, 87.307, // Bar 2: F2
        97.999, 97.999, 87.307, 87.307, // Bar 3: G2 -> F2
        82.407, 82.407, 55.000, 65.406, // Bar 4: E2 -> A1 -> C2
    };
    // Driving dark arpeggio offsets (MIDI semitones over D4 = 293.66 Hz)
    constexpr double ARP_HZ[16] = {
        293.665, 349.228, 440.000, 349.228, // D4 F4 A4 F4
        293.665, 349.228, 440.000, 523.251, // D4 F4 A4 C5
        293.665, 391.995, 440.000, 391.995, // D4 G4 A4 G4
        329.628, 391.995, 440.000, 587.330, // E4 G4 A4 D5
    };

    NoiseGen rng{0x0D15EA5Eu};
    Bandpass snareBp(1450.0, 1.3);
    Bandpass hatHp(6800.0, 0.9);
    double bassPhase = 0.0;
    double subPhase = 0.0;
    double arpPhase = 0.0;
    double snareLp = 0.0;
    double bassLp = 0.0;

    for (int i = 0; i < SAMPLES; ++i) {
        const double t = static_cast<double>(i) / RATE;
        const int beatIdx = std::min(static_cast<int>(t / BEAT_SEC), BEATS - 1);
        const double bt = t - static_cast<double>(beatIdx) * BEAT_SEC;
        const int stepIdx = std::min(static_cast<int>(t / STEP_SEC), STEPS - 1);
        const double st = t - static_cast<double>(stepIdx) * STEP_SEC;

        // 1. 4-on-the-floor punchy kick (sub sweep + sharp beater click)
        const double kickBody = std::sin(TWO_PI * (44.0 * bt + (96.0 / 42.0) * (1.0 - std::exp(-bt * 42.0)))) *
                                std::exp(-bt * 9.5);
        const double kickClick = std::sin(TWO_PI * 920.0 * bt) * std::exp(-bt * 165.0);
        const double kick = (0.78 * kickBody + 0.24 * kickClick) * (bt < 0.0015 ? bt / 0.0015 : 1.0);

        // 2. Industrial snare on beats 2 & 4 of every bar (beatIdx % 4 == 1 or 3)
        double snare = 0.0;
        const double noise = rng.next();
        const double bpSnare = snareBp.process(noise);
        snareLp += 0.24 * (noise - snareLp);
        if ((beatIdx % 2) == 1) {
            const double snap = std::sin(TWO_PI * 195.0 * bt * std::exp(-bt * 6.0)) * std::exp(-bt * 22.0);
            const double crack = (0.55 * bpSnare + 0.45 * snareLp) * std::exp(-bt * 15.0);
            const double metal = std::sin(TWO_PI * 640.0 * bt) * std::exp(-bt * 28.0);
            snare = 0.48 * snap + 0.52 * crack + 0.14 * metal;
        }

        // 3. Crisp 16th-note hi-hat groove (accent on off-beats)
        const double hatRaw = hatHp.process(noise);
        const bool offBeat = (stepIdx % 4) == 2;
        const double hatDecay = offBeat ? 26.0 : 58.0;
        const double hatGain = offBeat ? 0.24 : ((stepIdx % 2) == 1 ? 0.14 : 0.06);
        const double hat = hatGain * hatRaw * std::exp(-st * hatDecay);

        // 4. Driving 16th-note D-minor saw/square bassline
        const double bHz = BASS_HZ[beatIdx];
        bassPhase += bHz / RATE;
        if (bassPhase >= 1.0) bassPhase -= 1.0;
        subPhase += (0.5 * bHz) / RATE;
        if (subPhase >= 1.0) subPhase -= 1.0;
        const double saw = 2.0 * bassPhase - 1.0;
        const double pulse = bassPhase < 0.38 ? 1.0 : -1.0;
        const double bEnv = (0.28 + 0.72 * std::exp(-st * 13.0)) * (st < 0.002 ? st / 0.002 : 1.0);
        const double cutoffMod = 0.18 + 0.20 * std::exp(-st * 15.0);
        bassLp += cutoffMod * ((0.65 * saw + 0.35 * pulse) - bassLp);
        const double bass = bEnv * (0.68 * bassLp + 0.34 * std::sin(TWO_PI * subPhase));

        // 5. Rhythmic dark synth arp (comes through cleanly on steps 0,2,3,4,6...)
        const double aHz = ARP_HZ[stepIdx % 16];
        arpPhase += aHz / RATE;
        if (arpPhase >= 1.0) arpPhase -= 1.0;
        const double aSaw = 2.0 * arpPhase - 1.0;
        const bool arpGate = (stepIdx % 4) != 1 || (beatIdx % 4) >= 2;
        const double aEnv = arpGate ? std::exp(-st * 11.5) * (st < 0.003 ? st / 0.003 : 1.0) : 0.0;
        const double arp = 0.26 * aEnv * (0.6 * aSaw + 0.4 * std::sin(TWO_PI * arpPhase));

        // Slight sidechain pump when kick hits
        const double pump = 1.0 - 0.30 * std::exp(-bt * 16.0);
        const double mix = kick + 0.78 * snare + hat + pump * (bass + arp);
        buf.data[static_cast<std::size_t>(i)] = static_cast<float>(std::tanh(1.45 * mix) * 0.96);
    }

    // Wrap-crossfade the first/last 64 samples so the loop splice has zero discontinuity.
    constexpr std::size_t XFADE = 64;
    if (buf.data.size() > XFADE * 2) {
        for (std::size_t i = 0; i < XFADE; ++i) {
            const float u = static_cast<float>(i) / static_cast<float>(XFADE);
            const std::size_t endIdx = buf.data.size() - XFADE + i;
            const float a = buf.data[i];
            const float b = buf.data[endIdx];
            buf.data[i] = a * u + b * (1.0f - u) * 0.5f + a * (1.0f - u) * 0.5f;
            buf.data[endIdx] = b * (1.0f - u) + a * u * 0.5f + b * u * 0.5f;
        }
    }
    double peak = 0.0;
    for (float s : buf.data) peak = std::max(peak, static_cast<double>(std::fabs(s)));
    if (peak > 1.0e-4) {
        const float scale = static_cast<float>(0.78 / peak);
        for (float& s : buf.data) s *= scale;
    }
    return buf;
}

} // namespace milly
