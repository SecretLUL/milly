// Track A (Equipment & RPG): Procedural sounds & event dispatch for RPG-7, Molotov,
// fire, C4, Claymore, Stim syringe, and ammo/plate crates.
#include "client/audio_extras.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace milly {

namespace {

constexpr double RATE = static_cast<double>(AUDIO_EXTRA_RATE);
constexpr double TWO_PI = 6.28318530717958647692;

struct Noise {
    std::uint64_t s = 0xA4093822299F31D0ull;
    explicit Noise(std::uint64_t seed) : s(seed ? seed : 1ull) {}
    double next() {
        s ^= s >> 12;
        s ^= s << 25;
        s ^= s >> 27;
        const std::uint64_t r = s * 0x2545F4914F6CDD1Dull;
        return static_cast<double>(r >> 40) / 8388608.0 - 1.0;
    }
};

struct Bandpass {
    double b0 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
    double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
    Bandpass(double hz, double q) {
        const double w0 = TWO_PI * std::clamp(hz, 20.0, 0.45 * RATE) / RATE;
        const double alpha = std::sin(w0) / (2.0 * std::max(q, 0.2));
        const double a0 = 1.0 + alpha;
        b0 = alpha / a0;
        b2 = -alpha / a0;
        a1 = (-2.0 * std::cos(w0)) / a0;
        a2 = (1.0 - alpha) / a0;
    }
    double process(double x) {
        const double y = b0 * x + b2 * x2 - a1 * y1 - a2 * y2;
        x2 = x1;
        x1 = x;
        y2 = y1;
        y1 = y;
        return y;
    }
};

double sineWave(double hz, double t) {
    return std::sin(TWO_PI * hz * t);
}

} // namespace

bool generateTrackSoundEquipment(SoundId sound, SoundPcm& out) {
    out.channels = 1;
    out.data.clear();

    switch (sound) {
    case SoundId::ShotRpg: {
        // Heavy RPG-7 launch: metallic ejection thump + roaring rocket whoosh + tube resonance.
        constexpr double DURATION = 0.96;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        Noise rng(0x52504737ull);
        Bandpass bpWhoosh(520.0, 1.1);
        Bandpass bpHiss(2200.0, 0.9);
        Bandpass bpTube(210.0, 4.5);
        double subPhase = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double fadeIn = t < 0.003 ? t / 0.003 : 1.0;
            const double fadeOut = (DURATION - t) < 0.14 ? (DURATION - t) / 0.14 : 1.0;
            const double n0 = rng.next();

            // 1. Punchy ejection impulse (sub-kick 140 -> 44 Hz)
            const double subHz = 44.0 + 96.0 * std::exp(-t * 24.0);
            subPhase += subHz / RATE;
            const double kick = 1.25 * std::exp(-t * 14.0) * std::sin(TWO_PI * subPhase);

            // 2. Metallic tube pop (hollow steel resonance)
            const double tube = 0.65 * std::exp(-t * 19.0) * bpTube.process(n0);

            // 3. Rocket motor whoosh (rises briefly after 18 ms then decays richly)
            const double whooshEnv = (1.0 - std::exp(-t * 42.0)) * std::exp(-t * 3.1);
            const double whoosh = 1.15 * whooshEnv * bpWhoosh.process(n0) +
                                  0.52 * std::exp(-t * 4.4) * bpHiss.process(n0);

            // 4. Initial propellant crack
            const double crack = 0.95 * std::exp(-t * 65.0) * n0;

            const double sum = kick + tube + whoosh + crack;
            out.data[static_cast<std::size_t>(i)] = static_cast<float>(std::tanh(1.55 * sum) * fadeIn * fadeOut);
        }
        normalizePcm(out.data, 0.95f);
        return true;
    }
    case SoundId::MolotovBreak: {
        // Shattering glass + immediate ignition whoosh.
        constexpr double DURATION = 0.72;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        Noise rng(0x4D4F4C4Full);
        Bandpass bpGlass(4600.0, 1.4);
        Bandpass bpFire(420.0, 0.9);
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double fadeIn = t < 0.001 ? t / 0.001 : 1.0;
            const double fadeOut = (DURATION - t) < 0.10 ? (DURATION - t) / 0.10 : 1.0;
            const double n0 = rng.next();

            // Clinking glass shards (crystalline high partials + staggered clicks)
            const double shards =
                std::exp(-t * 28.0) * (0.42 * sineWave(3180.0, t) + 0.36 * sineWave(4520.0, t) + 0.30 * sineWave(6140.0, t)) +
                (t > 0.025 ? std::exp(-(t - 0.025) * 34.0) * (0.28 * sineWave(5120.0, t) + 0.24 * sineWave(7280.0, t)) : 0.0) +
                (t > 0.060 ? std::exp(-(t - 0.060) * 26.0) * (0.20 * sineWave(3940.0, t) + 0.18 * sineWave(6680.0, t)) : 0.0);
            const double glassNoise = 1.05 * std::exp(-t * 42.0) * bpGlass.process(n0);

            // Ignition (warm fuel whoosh starting at 15 ms)
            const double u = std::max(t - 0.015, 0.0);
            const double fire = 0.95 * (1.0 - std::exp(-u * 24.0)) * std::exp(-u * 4.2) * bpFire.process(n0);

            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.35 * (shards + glassNoise + fire)) * fadeIn * fadeOut);
        }
        normalizePcm(out.data, 0.90f);
        return true;
    }
    case SoundId::FireCrackle: {
        // Warm crackling flame pool: deep flicker + sharp ember pops.
        constexpr double DURATION = 0.85;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        Noise rng(0x46455545ull);
        Bandpass bpRumble(220.0, 0.8);
        Bandpass bpCrackle(3200.0, 1.8);
        double lp = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double fadeIn = t < 0.06 ? t / 0.06 : 1.0;
            const double fadeOut = (DURATION - t) < 0.12 ? (DURATION - t) / 0.12 : 1.0;
            const double n0 = rng.next();
            const double n1 = rng.next();

            const double flicker = 0.72 + 0.28 * std::sin(TWO_PI * 6.5 * t);
            const double base = 0.65 * flicker * bpRumble.process(n0);
            const double impulse = std::fabs(n1) > 0.986 ? n1 * 4.2 : 0.0;
            lp = lp * 0.82 + impulse;
            const double crackle = 0.85 * bpCrackle.process(lp);
            out.data[static_cast<std::size_t>(i)] = static_cast<float>(std::tanh(1.25 * (base + crackle)) * fadeIn * fadeOut);
        }
        normalizePcm(out.data, 0.62f);
        return true;
    }
    case SoundId::C4Stick: {
        // Dull slap on stick + brief confirmation beep.
        constexpr double DURATION = 0.24;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        Noise rng(0x43344B4Cull);
        Bandpass bpSlap(680.0, 1.2);
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double fadeIn = t < 0.001 ? t / 0.001 : 1.0;
            const double fadeOut = (DURATION - t) < 0.02 ? (DURATION - t) / 0.02 : 1.0;
            const double slap = 1.15 * std::exp(-t * 58.0) * bpSlap.process(rng.next()) +
                                0.55 * std::exp(-t * 42.0) * sineWave(130.0, t);
            const double beep = (t > 0.055 && t < 0.145) ? 0.36 * std::exp(-(t - 0.055) * 28.0) * sineWave(1980.0, t) : 0.0;
            out.data[static_cast<std::size_t>(i)] = static_cast<float>(std::tanh(1.30 * (slap + beep)) * fadeIn * fadeOut);
        }
        normalizePcm(out.data, 0.86f);
        return true;
    }
    case SoundId::C4Detonate: {
        // Tactical clacker double-click + sharp remote detonator chirp.
        constexpr double DURATION = 0.22;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        Noise rng(0x43345A55ull);
        Bandpass bpClick(2800.0, 2.5);
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double n0 = rng.next();
            const double k1 = 1.10 * std::exp(-t * 240.0) * bpClick.process(n0);
            const double k2 = t > 0.032 ? 0.90 * std::exp(-(t - 0.032) * 260.0) * bpClick.process(n0) : 0.0;
            const double beep = t > 0.045 ? 0.52 * std::exp(-(t - 0.045) * 22.0) * (sineWave(2450.0, t) + 0.35 * sineWave(3675.0, t)) : 0.0;
            const double fadeOut = (DURATION - t) < 0.015 ? (DURATION - t) / 0.015 : 1.0;
            out.data[static_cast<std::size_t>(i)] = static_cast<float>(std::tanh(1.35 * (k1 + k2 + beep)) * fadeOut);
        }
        normalizePcm(out.data, 0.88f);
        return true;
    }
    case SoundId::ClaymorePlace: {
        // Metal legs unfolding + ground thud + arming tone.
        constexpr double DURATION = 0.36;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        Noise rng(0x434C4159ull);
        Bandpass bpMetal(2100.0, 3.0);
        Bandpass bpGround(240.0, 1.0);
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double n0 = rng.next();
            const double click = 0.80 * std::exp(-t * 95.0) * bpMetal.process(n0);
            const double thud = t > 0.065 ? 1.05 * std::exp(-(t - 0.065) * 28.0) *
                                                (bpGround.process(n0) + 0.55 * sineWave(98.0, t - 0.065))
                                          : 0.0;
            const double arm = t > 0.17 ? 0.35 * std::exp(-(t - 0.17) * 18.0) * sineWave(1320.0, t) : 0.0;
            const double fadeOut = (DURATION - t) < 0.03 ? (DURATION - t) / 0.03 : 1.0;
            out.data[static_cast<std::size_t>(i)] = static_cast<float>(std::tanh(1.25 * (click + thud + arm)) * fadeOut);
        }
        normalizePcm(out.data, 0.85f);
        return true;
    }
    case SoundId::ClaymoreClick: {
        // Sharp trigger click + urgent double-beep right before detonation.
        constexpr double DURATION = 0.16;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        Noise rng(0x434D4B4Cull);
        Bandpass bpClick(3600.0, 2.8);
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double click = 1.00 * std::exp(-t * 280.0) * bpClick.process(rng.next());
            const double p1 = (t >= 0.015 && t < 0.065) ? 0.65 * sineWave(2950.0, t) : 0.0;
            const double p2 = (t >= 0.085 && t < 0.145) ? 0.78 * sineWave(3420.0, t) : 0.0;
            const double fadeOut = (DURATION - t) < 0.012 ? (DURATION - t) / 0.012 : 1.0;
            out.data[static_cast<std::size_t>(i)] = static_cast<float>(std::tanh(1.40 * (click + p1 + p2)) * fadeOut);
        }
        normalizePcm(out.data, 0.92f);
        return true;
    }
    case SoundId::StimInject: {
        // Auto-injector spring click + crisp pneumatic hiss + invigorating adrenaline chord.
        constexpr double DURATION = 0.48;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        Noise rng(0x5354494Dull);
        Bandpass bpClick(3100.0, 2.4);
        Bandpass bpHiss(5200.0, 1.1);
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double fadeIn = t < 0.0015 ? t / 0.0015 : 1.0;
            const double fadeOut = (DURATION - t) < 0.06 ? (DURATION - t) / 0.06 : 1.0;
            const double n0 = rng.next();
            const double snap = 1.05 * std::exp(-t * 160.0) * bpClick.process(n0);
            const double u = std::max(t - 0.020, 0.0);
            const double hiss = t > 0.020 ? 0.88 * (1.0 - std::exp(-u * 55.0)) * std::exp(-u * 7.8) * bpHiss.process(n0) : 0.0;
            const double adrenaline = t > 0.040 ? 0.28 * std::exp(-(t - 0.040) * 6.5) *
                                                      (sineWave(523.25, t) + 0.55 * sineWave(783.99, t) + 0.35 * sineWave(1046.5, t))
                                                : 0.0;
            out.data[static_cast<std::size_t>(i)] = static_cast<float>(std::tanh(1.25 * (snap + hiss + adrenaline)) * fadeIn * fadeOut);
        }
        normalizePcm(out.data, 0.86f);
        return true;
    }
    case SoundId::CrateDeploy: {
        // Heavy tactical drop of a steel/polymer crate + latches snapping shut.
        constexpr double DURATION = 0.42;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        Noise rng(0x4B495354ull);
        Bandpass bpSteel(980.0, 2.2);
        Bandpass bpThud(165.0, 0.9);
        double subPhase = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double fadeIn = t < 0.002 ? t / 0.002 : 1.0;
            const double fadeOut = (DURATION - t) < 0.05 ? (DURATION - t) / 0.05 : 1.0;
            const double n0 = rng.next();

            const double subHz = 52.0 + 68.0 * std::exp(-t * 22.0);
            subPhase += subHz / RATE;
            const double thud = 1.15 * std::exp(-t * 16.0) * std::sin(TWO_PI * subPhase) +
                                0.72 * std::exp(-t * 24.0) * bpThud.process(n0);
            const double clack = t > 0.075 ? 0.70 * std::exp(-(t - 0.075) * 42.0) * bpSteel.process(n0) : 0.0;
            const double latch = t > 0.155 ? 0.48 * std::exp(-(t - 0.155) * 55.0) * bpSteel.process(n0) : 0.0;
            out.data[static_cast<std::size_t>(i)] = static_cast<float>(std::tanh(1.35 * (thud + clack + latch)) * fadeIn * fadeOut);
        }
        normalizePcm(out.data, 0.90f);
        return true;
    }
    case SoundId::CryoBurst: {
        // Cryo / Concussion blast: deep sub-thump + crystalline ice shatter + pressurized frost hiss.
        constexpr double DURATION = 0.88;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        Noise rng(0x4352594Full);
        Bandpass bpIce(5200.0, 1.6);
        Bandpass bpHiss(2600.0, 0.8);
        double subPhase = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double fadeIn = t < 0.002 ? t / 0.002 : 1.0;
            const double fadeOut = (DURATION - t) < 0.14 ? (DURATION - t) / 0.14 : 1.0;
            const double n0 = rng.next();
            const double subHz = 42.0 + 110.0 * std::exp(-t * 20.0);
            subPhase += subHz / RATE;
            const double thump = 1.15 * std::exp(-t * 14.0) * std::sin(TWO_PI * subPhase);
            const double crystals =
                std::exp(-t * 20.0) * (0.36 * sineWave(2840.0, t) + 0.32 * sineWave(4280.0, t) + 0.28 * sineWave(5960.0, t)) +
                (t > 0.03 ? std::exp(-(t - 0.03) * 24.0) * (0.26 * sineWave(4920.0, t) + 0.22 * sineWave(6840.0, t)) : 0.0);
            const double shatter = 0.95 * std::exp(-t * 28.0) * bpIce.process(n0);
            const double frostHiss = 0.85 * (1.0 - std::exp(-t * 32.0)) * std::exp(-t * 3.4) * bpHiss.process(n0);
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.35 * (thump + crystals + shatter + frostHiss)) * fadeIn * fadeOut);
        }
        normalizePcm(out.data, 0.92f);
        return true;
    }
    case SoundId::ThrowingKnifeThrow: {
        // Fast, quiet tactical blade whoosh.
        constexpr double DURATION = 0.20;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        Noise rng(0x4B4E4946ull);
        Bandpass bpAir(1350.0, 1.3);
        Bandpass bpSteel(3800.0, 2.8);
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double env = std::sin(std::clamp(t / DURATION, 0.0, 1.0) * 3.14159265358979323846);
            const double n0 = rng.next();
            const double whoosh = 1.05 * env * env * bpAir.process(n0);
            const double ring = 0.18 * std::exp(-t * 34.0) * bpSteel.process(n0);
            out.data[static_cast<std::size_t>(i)] = static_cast<float>(std::tanh(1.25 * (whoosh + ring)));
        }
        normalizePcm(out.data, 0.72f);
        return true;
    }
    case SoundId::ThrowingKnifeStick: {
        // Crisp low thud + brief steel twang when blade embeds into wood/stone/target.
        constexpr double DURATION = 0.22;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        Noise rng(0x53544943ull);
        Bandpass bpThud(290.0, 1.1);
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double fadeIn = t < 0.001 ? t / 0.001 : 1.0;
            const double fadeOut = (DURATION - t) < 0.03 ? (DURATION - t) / 0.03 : 1.0;
            const double thud = 1.15 * std::exp(-t * 48.0) * bpThud.process(rng.next()) +
                                0.60 * std::exp(-t * 38.0) * sineWave(145.0, t);
            const double twang = 0.34 * std::exp(-t * 28.0) * (sineWave(1680.0, t) + 0.55 * sineWave(2540.0, t));
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.30 * (thud + twang)) * fadeIn * fadeOut);
        }
        normalizePcm(out.data, 0.85f);
        return true;
    }
    default:
        return false;
    }
}

bool playTrackEventEquipment(const Event& e, const SoundEventContext& ctx) {
    const bool isOwn = ctx.ownSlot < 0 || e.player == ctx.ownSlot;
    switch (e.kind) {
    case EventKind::MolotovBreak:
        ctx.audio.play(SoundId::MolotovBreak, &e.pos, 0.96f, ctx.pitch(0.06f), e.delay, ctx.occluded(e.pos));
        ctx.audio.play(SoundId::FireCrackle, &e.pos, 0.72f, ctx.pitch(0.08f), e.delay + 0.12f,
                       ctx.occluded(e.pos));
        return true;
    case EventKind::C4Stick:
        ctx.audio.play(SoundId::C4Stick, &e.pos, 0.92f, ctx.pitch(0.05f), e.delay, ctx.occluded(e.pos));
        return true;
    case EventKind::C4Detonate:
        ctx.audio.play(SoundId::C4Detonate, isOwn ? nullptr : &e.pos, 0.95f, ctx.pitch(0.04f), e.delay,
                       !isOwn && ctx.occluded(e.pos));
        return true;
    case EventKind::ClaymorePlace:
        ctx.audio.play(SoundId::ClaymorePlace, &e.pos, 0.90f, ctx.pitch(0.05f), e.delay, ctx.occluded(e.pos));
        return true;
    case EventKind::ClaymoreTrigger:
        ctx.audio.play(SoundId::ClaymoreClick, &e.pos, 1.0f, ctx.pitch(0.03f), e.delay, ctx.occluded(e.pos));
        return true;
    case EventKind::StimUse:
        ctx.audio.play(SoundId::StimInject, isOwn ? nullptr : &e.pos, 0.94f, ctx.pitch(0.04f), e.delay,
                       !isOwn && ctx.occluded(e.pos));
        return true;
    case EventKind::FieldCratePlace:
        ctx.audio.play(SoundId::CrateDeploy, &e.pos, 0.94f, ctx.pitch(0.05f), e.delay, ctx.occluded(e.pos));
        return true;
    case EventKind::FieldCrateUse:
        ctx.audio.play(SoundId::Revive, isOwn ? nullptr : &e.pos, 0.96f, e.value == 1 ? 0.92f : 1.06f, e.delay,
                       !isOwn && ctx.occluded(e.pos));
        return true;
    case EventKind::RocketLaunch:
        // ShotRpg is already triggered for own/teammate shots via EventKind::Shot (WeaponClass::Rpg).
        return true;
    case EventKind::CryoBurst:
        ctx.audio.play(SoundId::CryoBurst, &e.pos, 0.96f, ctx.pitch(0.05f), e.delay, ctx.occluded(e.pos));
        return true;
    case EventKind::ThrowingKnifeThrow:
        ctx.audio.play(SoundId::ThrowingKnifeThrow, isOwn ? nullptr : &e.pos, 0.85f, ctx.pitch(0.06f), e.delay,
                       !isOwn && ctx.occluded(e.pos));
        return true;
    case EventKind::ThrowingKnifeStick:
        ctx.audio.play(SoundId::ThrowingKnifeStick, &e.pos, 0.92f, ctx.pitch(0.06f), e.delay, ctx.occluded(e.pos));
        return true;
    default:
        return false;
    }
}

} // namespace milly
