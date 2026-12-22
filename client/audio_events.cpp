// Track B (Events & Killstreaks): Procedural sounds (44.1 kHz) & event dispatch
// for Blackout / PowerRestore, UavLaunch & UavPulse, MortarWhistle, rare LootDrop,
// mini-contracts (Start / Success), and OverdriveActive.
#include "client/audio_extras.h"

#include "core/fortress.h"
#include "core/game_state.h"
#include "core/world.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace milly {

namespace {

constexpr double PI_D = 3.14159265358979323846;

struct TickCooldown {
    bool has = false;
    std::uint64_t tick = 0;

    bool ready(std::uint64_t now, std::uint64_t interval) {
        if (has && now < tick) has = false;
        return !has || (now - tick) >= interval;
    }
    void mark(std::uint64_t now) {
        has = true;
        tick = now;
    }
};

bool hasLivingBossNear(const World& world, EnemyType type, Vec3 pos, float maxDist) {
    if (!hasGameRules(world.scene())) return false;
    for (const SoldierState& s : world.state().game.soldiers) {
        if (!s.alive || s.dummy || s.type != type) continue;
        if (length((s.figure.pos + Vec3{0.0f, 1.0f, 0.0f}) - pos) < maxDist) return true;
    }
    return false;
}

} // namespace

bool generateTrackSoundEvents(SoundId sound, SoundPcm& out) {
    constexpr double RATE = static_cast<double>(AUDIO_EXTRA_RATE);
    out.channels = 1;
    LcgNoise noise(0x51A7BEEFu);

    switch (sound) {
    case SoundId::Blackout: {
        // Dramatic industrial blackout: heavy breaker clack + falling turbine/transformer hum + sparks.
        constexpr double DURATION = 1.45;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        double phase = 0.0;
        double phase2 = 0.0;
        double lowpass = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double freq = 225.0 * std::exp(-t * 2.15) + 28.0;
            phase += 2.0 * PI_D * freq / RATE;
            phase2 += 2.0 * PI_D * (freq * 1.995) / RATE;
            const double hum = (0.65 * std::sin(phase) + 0.30 * std::sin(phase2) + 0.14 * std::sin(3.0 * phase)) *
                               std::exp(-t * 1.45);
            // Heavy main breaker impact at t=0
            const double r = noise.nextF();
            lowpass += 0.12 * (r - lowpass);
            const double breaker = 0.95 * std::exp(-t * 42.0) * std::sin(2.0 * PI_D * 82.0 * t) +
                                   0.55 * std::exp(-t * 85.0) * lowpass;
            // Electric arc sparks at 0.06 s and 0.24 s
            const double spark1 = (t > 0.05 && t < 0.14) ? 0.38 * std::exp(-(t - 0.05) * 38.0) * r : 0.0;
            const double spark2 = (t > 0.22 && t < 0.32) ? 0.25 * std::exp(-(t - 0.22) * 45.0) * r : 0.0;
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.15 * (hum + breaker + spark1 + spark2)) * fadeInOut(t, DURATION, 0.002, 0.18));
        }
        normalizePcm(out.data, 0.90f);
        return true;
    }

    case SoundId::PowerRestore: {
        // Spinning-up generator + relay clack + bright power-restored chord.
        constexpr double DURATION = 1.10;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        double phase = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double freq = 52.0 + 185.0 * (1.0 - std::exp(-t * 3.4));
            phase += 2.0 * PI_D * freq / RATE;
            const double spinup = (0.48 * std::sin(phase) + 0.22 * std::sin(2.0 * phase)) *
                                  std::min(t / 0.12, 1.0) * std::exp(-std::max(0.0, t - 0.45) * 3.2);
            const double relay = (t > 0.34 && t < 0.42) ? 0.45 * std::exp(-(t - 0.34) * 90.0) * noise.nextF() : 0.0;
            double brightChord = 0.0;
            if (t >= 0.36) {
                const double tc = t - 0.36;
                brightChord = (0.42 * std::sin(2.0 * PI_D * 523.25 * tc) + 0.34 * std::sin(2.0 * PI_D * 659.25 * tc) +
                               0.28 * std::sin(2.0 * PI_D * 783.99 * tc)) *
                              std::exp(-tc * 4.2);
            }
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.1 * (spinup + relay + brightChord)) * fadeInOut(t, DURATION, 0.005, 0.12));
        }
        normalizePcm(out.data, 0.85f);
        return true;
    }

    case SoundId::UavLaunch: {
        // Radio confirmation + revving drone turbine + clear double sonar beep.
        constexpr double DURATION = 0.92;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        double phase = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double turbF = 340.0 + 620.0 * (1.0 - std::exp(-t * 3.8));
            phase += 2.0 * PI_D * turbF / RATE;
            const double turbine = 0.28 * std::sin(phase) * std::exp(-std::max(0.0, t - 0.35) * 3.5);
            const double funk = (t < 0.07) ? 0.32 * std::exp(-t * 48.0) * noise.nextF() : 0.0;
            double piep = 0.0;
            if (t >= 0.14 && t < 0.30) {
                const double tp = t - 0.14;
                piep += 0.62 * std::sin(2.0 * PI_D * 1046.5 * tp) * std::exp(-tp * 18.0);
            }
            if (t >= 0.32 && t < 0.56) {
                const double tp = t - 0.32;
                piep += 0.72 * std::sin(2.0 * PI_D * 1396.9 * tp) * std::exp(-tp * 14.0);
            }
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.05 * (turbine + funk + piep)) * fadeInOut(t, DURATION, 0.003, 0.08));
        }
        normalizePcm(out.data, 0.82f);
        return true;
    }

    case SoundId::UavPulse: {
        // Dezenter, sauberer Radar-Ping.
        constexpr double DURATION = 0.28;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double w = (0.76 * std::sin(2.0 * PI_D * 1318.5 * t) + 0.24 * std::sin(2.0 * PI_D * 2637.0 * t)) *
                             std::exp(-t * 14.5);
            out.data[static_cast<std::size_t>(i)] = static_cast<float>(w * fadeInOut(t, DURATION, 0.004, 0.04));
        }
        normalizePcm(out.data, 0.68f);
        return true;
    }

    case SoundId::MortarWhistle: {
        // Classic descending artillery/mortar incoming whistle + air rush.
        constexpr double DURATION = 0.95;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        double phase = 0.0;
        double lp = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double u = t / DURATION;
            const double freq = 1480.0 * std::pow(0.28, u);
            phase += 2.0 * PI_D * freq / RATE;
            const double huelle = std::sin(PI_D * std::pow(u, 0.72));
            const double r = noise.nextF();
            lp += 0.09 * (r - lp);
            const double pfeife = (0.65 * std::sin(phase) + 0.22 * std::sin(2.0 * phase)) * huelle;
            const double wind = 0.42 * lp * (0.35 + 0.65 * u);
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.15 * (pfeife + wind)) * fadeInOut(t, DURATION, 0.02, 0.04));
        }
        normalizePcm(out.data, 0.88f);
        return true;
    }

    case SoundId::LootDrop: {
        // Kristalliner Beute-Schimmer + kurzer metallischer Kisten-Impuls.
        constexpr double DURATION = 0.62;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double schlag = 0.55 * std::sin(2.0 * PI_D * 140.0 * t) * std::exp(-t * 36.0);
            const double ton1 = 0.50 * std::sin(2.0 * PI_D * 880.0 * t) * std::exp(-t * 8.5);
            const double ton2 = (t > 0.06) ? 0.48 * std::sin(2.0 * PI_D * 1108.73 * (t - 0.06)) * std::exp(-(t - 0.06) * 7.5) : 0.0;
            const double ton3 = (t > 0.12) ? 0.52 * std::sin(2.0 * PI_D * 1318.51 * (t - 0.12)) * std::exp(-(t - 0.12) * 6.5) : 0.0;
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.05 * (schlag + ton1 + ton2 + ton3)) * fadeInOut(t, DURATION, 0.002, 0.06));
        }
        normalizePcm(out.data, 0.82f);
        return true;
    }

    case SoundId::ContractStart: {
        // Tactical military radio call (distinctive double fanfare).
        constexpr double DURATION = 0.68;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double funk = (t < 0.05) ? 0.25 * std::exp(-t * 55.0) * noise.nextF() : 0.0;
            double melodie = 0.0;
            if (t >= 0.04 && t < 0.24) {
                const double tn = t - 0.04;
                melodie += (0.62 * std::sin(2.0 * PI_D * 587.33 * tn) + 0.25 * std::sin(2.0 * PI_D * 1174.66 * tn)) *
                           std::exp(-tn * 12.0);
            }
            if (t >= 0.20) {
                const double tn = t - 0.20;
                melodie += (0.72 * std::sin(2.0 * PI_D * 880.0 * tn) + 0.28 * std::sin(2.0 * PI_D * 1760.0 * tn)) *
                           std::exp(-tn * 7.5);
            }
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.1 * (funk + melodie)) * fadeInOut(t, DURATION, 0.002, 0.06));
        }
        normalizePcm(out.data, 0.84f);
        return true;
    }

    case SoundId::ContractSuccess: {
        // Triumphaler 3-Ton-Auftragsabschluss mit warmem Metall-Glanz.
        constexpr double DURATION = 0.88;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        constexpr double NOTEN[3] = {523.25, 659.25, 1046.50};
        constexpr double STARTS[3] = {0.0, 0.11, 0.22};
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            double summe = 0.0;
            for (int k = 0; k < 3; ++k) {
                if (t < STARTS[k]) continue;
                const double tn = t - STARTS[k];
                const double f = NOTEN[k];
                summe += (0.55 * std::sin(2.0 * PI_D * f * tn) + 0.22 * std::sin(2.0 * PI_D * 2.0 * f * tn) +
                          0.10 * std::sin(2.0 * PI_D * 3.0 * f * tn)) *
                         std::exp(-tn * (k == 2 ? 4.2 : 8.5));
            }
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.1 * summe) * fadeInOut(t, DURATION, 0.002, 0.08));
        }
        normalizePcm(out.data, 0.88f);
        return true;
    }

    case SoundId::OverdriveActive: {
        // Elektrisierender Energieschub: Sub-Bass-Punch + aufsteigender Synth-Sweep + elektrischer Oberton.
        constexpr double DURATION = 0.95;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        double phase = 0.0;
        double phaseSub = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double sweepF = 140.0 * std::pow(6.8, std::min(t / 0.45, 1.0));
            const double subF = 92.0 * std::exp(-t * 2.8) + 44.0;
            phase += 2.0 * PI_D * sweepF / RATE;
            phaseSub += 2.0 * PI_D * subF / RATE;
            const double sweep = (0.58 * std::sin(phase) + 0.28 * std::sin(1.5 * phase)) * std::exp(-t * 2.4);
            const double sub = 0.72 * std::sin(phaseSub) * std::exp(-t * 4.5);
            const double knister = 0.18 * noise.nextF() * std::exp(-t * 8.0);
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.22 * (sweep + sub + knister)) * fadeInOut(t, DURATION, 0.003, 0.10));
        }
        normalizePcm(out.data, 0.88f);
        return true;
    }

    // --- Phase 2 BIG BOSS: Commander VEX (15 procedural 44.1 kHz boss sounds) ---
    case SoundId::VexAnnounce: {
        // Bedrohliches tiefes Boss-Kriegshorn mit dissonanter Tritonus-Blech-Schicht & Sub-Grollen.
        constexpr double DURATION = 1.75;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        double p1 = 0.0, p2 = 0.0, pTri = 0.0, lp = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double u = t / DURATION;
            const double f0 = 49.0 - 5.5 * std::pow(u, 1.3);
            p1 += 2.0 * PI_D * f0 / RATE;
            p2 += 2.0 * PI_D * (f0 * 1.018) / RATE;
            pTri += 2.0 * PI_D * (f0 * 1.414) / RATE;
            const double env = std::min(t / 0.14, 1.0) * std::exp(-std::max(0.0, t - 0.80) * 2.4);
            const double horn = 0.78 * std::sin(p1) + 0.54 * std::sin(2.0 * p1) + 0.42 * std::sin(p2 * 2.0) +
                                0.34 * std::sin(3.0 * p1) + 0.24 * std::sin(pTri * 2.0) +
                                0.18 * std::sin(5.0 * p1) * (0.7 + 0.3 * std::sin(2.0 * PI_D * 6.0 * t));
            // Kurzer metallischer Warn-Klaxon-Akzent bei 0,18 s
            double klaxon = 0.0;
            if (t >= 0.18 && t < 0.62) {
                const double tk = t - 0.18;
                const double kEnv = std::min(tk / 0.02, 1.0) * std::exp(-tk * 5.2);
                klaxon = 0.28 * kEnv * (std::sin(2.0 * PI_D * 310.0 * tk) + 0.45 * std::sin(2.0 * PI_D * 465.0 * tk));
            }
            const double r = noise.nextF();
            lp += 0.045 * (r - lp);
            const double w = env * std::tanh(1.85 * (horn + 0.32 * lp)) + klaxon;
            out.data[static_cast<std::size_t>(i)] = static_cast<float>(std::tanh(1.15 * w) * fadeInOut(t, DURATION, 0.015, 0.18));
        }
        normalizePcm(out.data, 0.92f);
        return true;
    }

    case SoundId::VexThrusters: {
        // Rocket thruster descent roar: howling thruster turbine + heavy jet exhaust with Doppler drop.
        constexpr double DURATION = 1.65;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        double pTurb = 0.0, pJet = 0.0, lp1 = 0.0, lp2 = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double u = t / DURATION;
            const double r = noise.nextF();
            // Dynamisch enger werdendes Jet-Rauschen (schwerer beim Abbremsen kurz vor dem Boden)
            const double a1 = 0.06 + 0.18 * (1.0 - 0.55 * u);
            const double a2 = 0.38 - 0.16 * u;
            lp1 += a1 * (r - lp1);
            lp2 += a2 * (r - lp2);
            const double strahl = (1.35 * lp1 + 0.72 * (lp2 - lp1)) * (0.78 + 0.22 * std::sin(2.0 * PI_D * 34.0 * t));
            // Fallende Schub-Turbine (Doppler 780 Hz -> 240 Hz)
            const double turbF = 780.0 * std::pow(0.31, u);
            pTurb += 2.0 * PI_D * turbF / RATE;
            pJet += 2.0 * PI_D * (98.0 + 42.0 * u) / RATE;
            const double turbine = 0.28 * std::sin(pTurb) + 0.14 * std::sin(2.0 * pTurb);
            const double druecken = 0.42 * std::sin(pJet) * (0.45 + 0.55 * u);
            const double huelle = std::min(t / 0.12, 1.0) * (0.55 + 0.45 * std::sin(PI_D * std::min(u * 1.1, 1.0)));
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.35 * huelle * (strahl + turbine + druecken)) * fadeInOut(t, DURATION, 0.02, 0.14));
        }
        normalizePcm(out.data, 0.88f);
        return true;
    }

    case SoundId::VexLanding: {
        // Heavy seismic impact + metal crash + deep sub-bass pressure wave.
        constexpr double DURATION = 1.35;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        double pSub = 0.0, lp = 0.0, mid = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double r = noise.nextF();
            lp += 0.032 * (r - lp);
            mid += 0.24 * (r - mid);
            // Seismischer Sub-Drop 76 Hz -> 22 Hz
            const double subF = 22.0 + 54.0 * std::exp(-t * 6.5);
            pSub += 2.0 * PI_D * subF / RATE;
            const double sub = 1.35 * std::sin(pSub) * std::exp(-t * 3.1);
            // Harter Beton-/Stahl-Aufprall-Transient + hallende Exo-Panzerung
            const double krach = 1.15 * std::exp(-t * 32.0) * mid + 2.85 * std::exp(-t * 2.8) * lp;
            const double metall = std::exp(-t * 11.5) *
                                  (0.46 * std::sin(2.0 * PI_D * 285.0 * t) + 0.34 * std::sin(2.0 * PI_D * 512.0 * t) +
                                   0.24 * std::sin(2.0 * PI_D * 865.0 * t) + 0.15 * std::sin(2.0 * PI_D * 1380.0 * t));
            // Nachsetzendes hydraulisches Knie-Einrasten nach 140 ms
            double nach = 0.0;
            if (t >= 0.14) {
                const double tn = t - 0.14;
                nach = 0.38 * std::exp(-tn * 22.0) * (std::sin(2.0 * PI_D * 155.0 * tn) + 0.45 * std::sin(2.0 * PI_D * 640.0 * tn));
            }
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.55 * (sub + krach + metall + nach)) * fadeInOut(t, DURATION, 0.001, 0.16));
        }
        normalizePcm(out.data, 0.94f);
        return true;
    }

    case SoundId::VexPhaseChange: {
        // Phase 2: Panzerungs-Abspreng-Krachen (3 Sprengbolzen + Druckluft + fallende Stahlplatten).
        constexpr double DURATION = 1.25;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        double lp = 0.0, hp = 0.0;
        constexpr double BOLZEN[3] = {0.0, 0.085, 0.175};
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double r = noise.nextF();
            lp += 0.055 * (r - lp);
            hp += 0.42 * (r - hp);
            const double hoch = r - hp;
            double sum = 0.0;
            // Gestaffelte Sprengbolzen-Knalle
            for (int b = 0; b < 3; ++b) {
                if (t < BOLZEN[b]) continue;
                const double tb = t - BOLZEN[b];
                sum += (0.85 * std::sin(2.0 * PI_D * (115.0 - 45.0 * std::min(tb, 0.2)) * tb) * std::exp(-tb * 18.0) +
                        0.72 * std::exp(-tb * 48.0) * hoch +
                        0.32 * std::exp(-tb * 16.0) * std::sin(2.0 * PI_D * (920.0 + 210.0 * b) * tb));
            }
            // Compressed air burst after detachment
            if (t >= 0.12) {
                const double tz = t - 0.12;
                sum += 0.58 * std::min(tz / 0.025, 1.0) * std::exp(-tz * 3.8) * hoch;
            }
            // Schwere abgeworfene Stahlplatten krachen bei 0,42 s & 0,58 s auf den Boden
            for (int p = 0; p < 2; ++p) {
                const double ps = p == 0 ? 0.42 : 0.58;
                if (t < ps) continue;
                const double tp = t - ps;
                sum += 0.65 * std::exp(-tp * 9.0) *
                       (0.55 * std::sin(2.0 * PI_D * (230.0 + 45.0 * p) * tp) +
                        0.42 * std::sin(2.0 * PI_D * (495.0 + 85.0 * p) * tp) +
                        0.28 * std::sin(2.0 * PI_D * (1040.0 + 130.0 * p) * tp) + 0.85 * lp);
            }
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.38 * sum) * fadeInOut(t, DURATION, 0.002, 0.14));
        }
        normalizePcm(out.data, 0.92f);
        return true;
    }

    case SoundId::VexOverdrive: {
        // Phase 3: Aggressive reactor overdrive spin-up (rising twin turbine + alarm pulse + electric arcs).
        constexpr double DURATION = 1.40;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        double p1 = 0.0, p2 = 0.0, pSub = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double u = t / DURATION;
            const double f1 = 105.0 * std::pow(8.2, std::min(u * 1.15, 1.0));
            const double f2 = f1 * 1.503;
            const double fSub = 58.0 + 48.0 * u;
            p1 += 2.0 * PI_D * f1 / RATE;
            p2 += 2.0 * PI_D * f2 / RATE;
            pSub += 2.0 * PI_D * fSub / RATE;
            const double puls = 0.62 + 0.38 * std::sin(2.0 * PI_D * (6.0 + 10.0 * u) * t);
            const double reaktor = (0.58 * std::sin(p1) + 0.34 * std::sin(p2) + 0.20 * std::sin(3.0 * p1)) * puls;
            const double sub = 0.68 * std::sin(pSub) * (0.4 + 0.6 * u);
            // Elektrisches Knistern & finaler Overdrive-Impuls bei 0,92 s
            const double r = noise.nextF();
            const double funke = (std::fabs(r) > 0.92 ? r * 1.4 : 0.15 * r) * (0.25 + 0.75 * u);
            double peak = 0.0;
            if (t >= 0.92) {
                const double tp = t - 0.92;
                peak = 0.85 * std::exp(-tp * 5.2) *
                       (std::sin(2.0 * PI_D * 82.0 * tp) + 0.5 * std::sin(2.0 * PI_D * 880.0 * tp));
            }
            const double env = std::min(t / 0.06, 1.0) * std::exp(-std::max(0.0, t - 1.0) * 4.5);
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.42 * (env * (reaktor + sub + funke) + peak)) * fadeInOut(t, DURATION, 0.004, 0.12));
        }
        normalizePcm(out.data, 0.92f);
        return true;
    }

    case SoundId::VexLaser: {
        // Ansteigendes Hochspannungs-Laser-Aufladen (0..1,05 s) + schwerer Energie-Durchschuss (1,05..1,45 s).
        constexpr double DURATION = 1.45;
        constexpr double SCHUSS = 1.04;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        double pCharge = 0.0, pBeam = 0.0, lp = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double r = noise.nextF();
            lp += 0.25 * (r - lp);
            double w = 0.0;
            if (t < SCHUSS) {
                const double u = t / SCHUSS;
                const double f = 220.0 * std::pow(10.5, u * u);
                pCharge += 2.0 * PI_D * f / RATE;
                const double mod = 0.72 + 0.28 * std::sin(2.0 * PI_D * (18.0 + 44.0 * u) * t);
                const double env = std::min(t / 0.05, 1.0) * (0.28 + 0.72 * u * u);
                w = env * mod * (0.64 * std::sin(pCharge) + 0.32 * std::sin(2.0 * pCharge) + 0.22 * (r - lp));
            } else {
                const double ts = t - SCHUSS;
                const double bF = 62.0 + 280.0 * std::exp(-ts * 18.0);
                pBeam += 2.0 * PI_D * bF / RATE;
                const double knall = 1.25 * std::exp(-ts * 12.0) * std::sin(pBeam) +
                                     0.95 * std::exp(-ts * 45.0) * r +
                                     0.55 * std::exp(-ts * 9.5) * std::sin(2.0 * PI_D * 1480.0 * ts) * (0.6 + 0.4 * r);
                w = knall;
            }
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.38 * w) * fadeInOut(t, DURATION, 0.003, 0.08));
        }
        normalizePcm(out.data, 0.92f);
        return true;
    }

    case SoundId::VexFlare: {
        // Red signal flare: hollow ignition pop + bright magnesium hiss with crackling sparks.
        constexpr double DURATION = 1.15;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        double pPlopp = 0.0, lp = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double r = noise.nextF();
            lp += 0.34 * (r - lp);
            const double hoch = r - lp;
            // Ignition pop (0..0.10 s)
            const double ploppF = 110.0 + 180.0 * std::exp(-t * 36.0);
            pPlopp += 2.0 * PI_D * ploppF / RATE;
            const double plopp = 0.95 * std::exp(-t * 28.0) * std::sin(pPlopp) +
                                 0.38 * std::exp(-t * 52.0) * std::sin(2.0 * PI_D * 740.0 * t);
            // Fackel-Zischen + scharfe Funken-Knisterer
            const double zischEnv = std::min(std::max(t - 0.025, 0.0) / 0.04, 1.0) * std::exp(-t * 1.45);
            const double knister = (std::fabs(r) > 0.95 ? r * 2.2 : 0.0);
            const double zisch = zischEnv * (0.72 * hoch + 0.25 * knister);
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.22 * (plopp + zisch)) * fadeInOut(t, DURATION, 0.002, 0.14));
        }
        normalizePcm(out.data, 0.86f);
        return true;
    }

    case SoundId::VexRockets: {
        // 3er-Lock-On-Piep (aufsteigend) + 3 gestaffelte Schulter-Raketen-Salven.
        constexpr double DURATION = 1.38;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        constexpr double PIEP_START[3] = {0.00, 0.13, 0.26};
        constexpr double PIEP_HZ[3] = {1480.0, 1760.0, 2217.5};
        constexpr double RAK_START[3] = {0.42, 0.62, 0.82};
        double lp = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double r = noise.nextF();
            lp += 0.18 * (r - lp);
            double sum = 0.0;
            // 3 lock-on beeps
            for (int k = 0; k < 3; ++k) {
                const double tp = t - PIEP_START[k];
                if (tp >= 0.0 && tp < 0.085) {
                    const double env = std::min(tp / 0.004, 1.0) * std::min((0.085 - tp) / 0.010, 1.0);
                    sum += 0.65 * env * (std::sin(2.0 * PI_D * PIEP_HZ[k] * tp) + 0.30 * std::sin(2.0 * PI_D * 2.0 * PIEP_HZ[k] * tp));
                }
            }
            // 3 staggered rocket launches (ignition thump + hiss + descending whistle tail)
            for (int k = 0; k < 3; ++k) {
                const double tr = t - RAK_START[k];
                if (tr >= 0.0 && tr < 0.48) {
                    const double zuend = 0.82 * std::exp(-tr * 26.0) * std::sin(2.0 * PI_D * (135.0 - 70.0 * tr) * tr);
                    const double schub = 0.88 * std::min(tr / 0.015, 1.0) * std::exp(-tr * 5.6) * (0.65 * lp + 0.45 * (r - lp));
                    const double pfeif = 0.24 * std::exp(-tr * 6.5) * std::sin(2.0 * PI_D * (920.0 - 520.0 * tr) * tr);
                    sum += zuend + schub + pfeif;
                }
            }
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.28 * sum) * fadeInOut(t, DURATION, 0.002, 0.10));
        }
        normalizePcm(out.data, 0.92f);
        return true;
    }

    case SoundId::VexBlackoutHack: {
        // Digitaler Cyber-Hack-Glitch (0..0,48 s) + schwerer Blackout-Netz-Abfall (0,42..1,55 s).
        constexpr double DURATION = 1.55;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        double pDrop = 0.0, lp = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double r = noise.nextF();
            lp += 0.10 * (r - lp);
            double glitch = 0.0;
            if (t < 0.50) {
                // Gestufte digitale Bit-Glitch-Bursts
                const int stufe = static_cast<int>(t * 28.0);
                const double gf = (stufe % 4 == 0) ? 1920.0 : ((stufe % 4 == 1) ? 740.0 : ((stufe % 4 == 2) ? 2680.0 : 480.0));
                const double sq = std::sin(2.0 * PI_D * gf * t + 3.2 * std::sin(2.0 * PI_D * 95.0 * t)) >= 0.0 ? 1.0 : -1.0;
                const double gate = (stufe % 3 == 2) ? 0.35 : 0.95;
                glitch = 0.52 * gate * std::exp(-t * 1.4) * (0.65 * sq + 0.35 * r);
            }
            double blackout = 0.0;
            if (t >= 0.38) {
                const double tb = t - 0.38;
                const double f = 265.0 * std::exp(-tb * 2.4) + 25.0;
                pDrop += 2.0 * PI_D * f / RATE;
                const double schlag = 0.95 * std::exp(-tb * 36.0) * std::sin(2.0 * PI_D * 76.0 * tb) + 0.55 * std::exp(-tb * 60.0) * lp;
                const double abfall = (0.72 * std::sin(pDrop) + 0.32 * std::sin(2.0 * pDrop)) * std::exp(-tb * 1.55);
                blackout = schlag + abfall;
            }
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.25 * (glitch + blackout)) * fadeInOut(t, DURATION, 0.002, 0.16));
        }
        normalizePcm(out.data, 0.92f);
        return true;
    }

    case SoundId::VexShieldOverload: {
        // Resonanter Energie-Schild-Aufbau: schimmernder harmonischer Sweep + kristallines Einrasten.
        constexpr double DURATION = 1.05;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        double p1 = 0.0, p2 = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double u = t / DURATION;
            const double f = 175.0 + 340.0 * (1.0 - std::exp(-t * 3.6));
            p1 += 2.0 * PI_D * f / RATE;
            p2 += 2.0 * PI_D * (f * 1.5) / RATE;
            const double brumm = 0.72 + 0.28 * std::sin(2.0 * PI_D * 19.0 * t);
            const double feld = (0.58 * std::sin(p1) + 0.36 * std::sin(p2) + 0.22 * std::sin(2.0 * p1)) * brumm *
                                std::min(t / 0.08, 1.0) * std::exp(-std::max(0.0, t - 0.55) * 3.8);
            // Kristallines Kraftfeld-Einrasten bei 0,52 s
            double rast = 0.0;
            if (t >= 0.52) {
                const double tr = t - 0.52;
                rast = 0.55 * std::exp(-tr * 6.5) *
                       (std::sin(2.0 * PI_D * 1046.5 * tr) + 0.55 * std::sin(2.0 * PI_D * 1568.0 * tr) +
                        0.32 * std::sin(2.0 * PI_D * 2093.0 * tr));
            }
            const double sub = 0.45 * std::sin(2.0 * PI_D * (72.0 + 24.0 * u) * t) * std::exp(-t * 2.2);
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.18 * (feld + rast + sub)) * fadeInOut(t, DURATION, 0.004, 0.10));
        }
        normalizePcm(out.data, 0.88f);
        return true;
    }

    case SoundId::VexShieldBreak: {
        // Elektrisches Schild-Splittern + abfallender Feld-Kollaps + Entladungs-Knall.
        constexpr double DURATION = 0.90;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        double pKollaps = 0.0, lp = 0.0;
        constexpr double SPLITTER[4] = {0.00, 0.032, 0.075, 0.130};
        constexpr double SPL_HZ[4] = {2840.0, 3920.0, 2310.0, 4760.0};
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double r = noise.nextF();
            lp += 0.30 * (r - lp);
            const double hoch = r - lp;
            // Harter elektrischer Entladungs-Knall + kollabierendes Energiefeld
            const double fK = 960.0 * std::exp(-t * 4.8) + 65.0;
            pKollaps += 2.0 * PI_D * fK / RATE;
            const double knall = 1.05 * std::exp(-t * 22.0) * std::sin(2.0 * PI_D * 95.0 * t) + 0.85 * std::exp(-t * 44.0) * hoch;
            const double kollaps = 0.62 * std::sin(pKollaps) * std::exp(-t * 3.4);
            double split = 0.0;
            for (int k = 0; k < 4; ++k) {
                const double ts = t - SPLITTER[k];
                if (ts < 0.0) continue;
                split += 0.44 * std::exp(-ts * (18.0 + 4.0 * k)) *
                         (std::sin(2.0 * PI_D * SPL_HZ[k] * ts) + 0.50 * std::sin(2.0 * PI_D * SPL_HZ[k] * 1.37 * ts) +
                          0.65 * std::exp(-ts * 55.0) * hoch);
            }
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.35 * (knall + kollaps + split)) * fadeInOut(t, DURATION, 0.001, 0.10));
        }
        normalizePcm(out.data, 0.92f);
        return true;
    }

    case SoundId::VexModuleDestroyed: {
        // Metallic module explosion + shearing steel overtones + short-circuit sparks.
        constexpr double DURATION = 1.15;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        double lp = 0.0, mid = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double r = noise.nextF();
            lp += 0.045 * (r - lp);
            mid += 0.28 * (r - mid);
            const double blast = 1.15 * std::exp(-t * 14.0) * std::sin(2.0 * PI_D * (74.0 - 30.0 * std::min(t, 0.5)) * t) +
                                 1.85 * std::exp(-t * 4.5) * lp + 0.90 * std::exp(-t * 28.0) * (mid - lp);
            const double stahl = std::exp(-t * 9.5) *
                                 (0.45 * std::sin(2.0 * PI_D * 412.0 * t) + 0.35 * std::sin(2.0 * PI_D * 745.0 * t) +
                                  0.26 * std::sin(2.0 * PI_D * 1215.0 * t) + 0.18 * std::sin(2.0 * PI_D * 1890.0 * t));
            // Kurzschluss-Funken in 3 kurzen Blitzen (0,24 s, 0,48 s, 0,74 s)
            double funken = 0.0;
            constexpr double F_ZEIT[3] = {0.24, 0.48, 0.74};
            for (int f = 0; f < 3; ++f) {
                const double tf = t - F_ZEIT[f];
                if (tf >= 0.0 && tf < 0.11) {
                    funken += 0.55 * std::exp(-tf * 26.0) * ((r - mid) + 0.35 * std::sin(2.0 * PI_D * (3200.0 + 450.0 * f) * tf));
                }
            }
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.42 * (blast + stahl + funken)) * fadeInOut(t, DURATION, 0.001, 0.12));
        }
        normalizePcm(out.data, 0.94f);
        return true;
    }

    case SoundId::VexExoJump: {
        // Hydraulic thruster burst + heavy shockwave thump.
        constexpr double DURATION = 0.95;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        double pSub = 0.0, pJet = 0.0, lp = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double r = noise.nextF();
            lp += 0.14 * (r - lp);
            const double subF = 28.0 + 68.0 * std::exp(-t * 8.5);
            pSub += 2.0 * PI_D * subF / RATE;
            const double jetF = 380.0 - 240.0 * std::min(t / 0.45, 1.0);
            pJet += 2.0 * PI_D * jetF / RATE;
            const double wumms = 1.20 * std::sin(pSub) * std::exp(-t * 4.2);
            const double schub = 0.85 * std::exp(-t * 5.5) * (0.75 * lp + 0.45 * (r - lp)) +
                                 0.34 * std::sin(pJet) * std::exp(-t * 7.0);
            const double servo = 0.36 * std::exp(-t * 22.0) * (std::sin(2.0 * PI_D * 520.0 * t) + 0.5 * std::sin(2.0 * PI_D * 1090.0 * t));
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.40 * (wumms + schub + servo)) * fadeInOut(t, DURATION, 0.002, 0.12));
        }
        normalizePcm(out.data, 0.92f);
        return true;
    }

    case SoundId::VexBodyguardCall: {
        // Tactical alarm siren + radio command confirmation for bodyguard.
        constexpr double DURATION = 1.20;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        double pSir = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double r = noise.nextF();
            // Funk-Squelch am Start
            const double funk = (t < 0.07) ? 0.42 * std::exp(-t * 42.0) * r : 0.0;
            // Two urgent tactical siren pulses (0.06..0.82 s)
            double sirene = 0.0;
            if (t >= 0.06 && t < 0.84) {
                const double ts = t - 0.06;
                const double zyklus = std::fmod(ts, 0.39) / 0.39;
                const double f = 540.0 + 340.0 * std::sin(PI_D * zyklus);
                pSir += 2.0 * PI_D * f / RATE;
                const double env = std::sin(PI_D * zyklus);
                sirene = 0.72 * env * (std::sin(pSir) + 0.35 * std::sin(2.0 * pSir) + 0.15 * std::sin(3.0 * pSir));
            }
            // Doppel-Funk-Quittung am Ende (0,88 s & 1,00 s)
            double piep = 0.0;
            if (t >= 0.88 && t < 0.96) {
                const double tp = t - 0.88;
                piep += 0.58 * std::sin(2.0 * PI_D * 1174.7 * tp) * std::exp(-tp * 18.0);
            }
            if (t >= 0.99 && t < 1.14) {
                const double tp = t - 0.99;
                piep += 0.68 * std::sin(2.0 * PI_D * 1568.0 * tp) * std::exp(-tp * 14.0);
            }
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.18 * (funk + sirene + piep)) * fadeInOut(t, DURATION, 0.003, 0.08));
        }
        normalizePcm(out.data, 0.88f);
        return true;
    }

    case SoundId::VexDefeated: {
        // Kraftvolle Sieg-/Buff-Fanfare: tiefer Triumph-Impact + strahlende D-Dur-Blech/Synth-Fanfare.
        constexpr double DURATION = 1.85;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        constexpr double NOTEN[5] = {293.66, 369.99, 440.00, 587.33, 880.00};
        constexpr double STARTS[5] = {0.00, 0.14, 0.28, 0.44, 0.64};
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double impact = 0.82 * std::exp(-t * 7.5) * std::sin(2.0 * PI_D * (74.0 - 22.0 * std::min(t, 0.5)) * t);
            double fanfare = 0.0;
            for (int k = 0; k < 5; ++k) {
                if (t < STARTS[k]) continue;
                const double tn = t - STARTS[k];
                const double f = NOTEN[k];
                const double abfall = (k >= 3) ? 1.85 : 4.2;
                const double gewicht = (k >= 3) ? 0.56 : 0.44;
                const double vib = 1.0 + 0.003 * std::sin(2.0 * PI_D * 5.5 * tn);
                fanfare += gewicht * std::min(tn / 0.014, 1.0) * std::exp(-tn * abfall) *
                           (0.62 * std::sin(2.0 * PI_D * f * vib * tn) +
                            0.28 * std::sin(2.0 * PI_D * 2.0 * f * tn) +
                            0.14 * std::sin(2.0 * PI_D * 3.0 * f * tn));
            }
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.18 * (impact + fanfare)) * fadeInOut(t, DURATION, 0.003, 0.20));
        }
        normalizePcm(out.data, 0.90f);
        return true;
    }

    case SoundId::PhantomShurikenThrow: {
        // Crisp single shuriken throw (sharp air-slice whoosh + fine steel chirp for the 3-round burst).
        constexpr double DURATION = 0.22;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        double hpPrev = 0.0;
        double hpVal = 0.0;
        double bpVal = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double r = static_cast<double>(noise.nextF());
            hpVal = 0.86 * (hpVal + r - hpPrev);
            hpPrev = r;
            bpVal += 0.26 * (hpVal - bpVal);

            const double zisch = std::min(t / 0.005, 1.0) * std::exp(-t * 28.0) * (0.88 * hpVal + 0.58 * bpVal);
            const double f1 = 3550.0 - 1250.0 * std::min(t / 0.12, 1.0);
            const double f2 = f1 * 1.56;
            const double stahl = std::exp(-t * 36.0) * (0.32 * std::sin(2.0 * PI_D * f1 * t) +
                                                        0.18 * std::sin(2.0 * PI_D * f2 * t));
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.25 * (zisch + stahl)) * fadeInOut(t, DURATION, 0.002, 0.04));
        }
        normalizePcm(out.data, 0.88f);
        return true;
    }

    case SoundId::EmpCrackle: {
        // Electrical interference crackle + brief 120 Hz hum during active EMP disruption.
        constexpr double DURATION = 0.34;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        double hpPrev = 0.0;
        double hpVal = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double r = static_cast<double>(noise.nextF());
            hpVal = 0.88 * (hpVal + r - hpPrev);
            hpPrev = r;
            const double knister = (std::fabs(r) > 0.72 ? 1.45 : 0.28) * hpVal;
            const double brumm = 0.24 * std::sin(2.0 * PI_D * 120.0 * t) + 0.14 * std::sin(2.0 * PI_D * 240.0 * t);
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.15 * (knister + brumm)) * fadeInOut(t, DURATION, 0.015, 0.08));
        }
        normalizePcm(out.data, 0.62f);
        return true;
    }

    case SoundId::OverdriveKlaxon: {
        // Twin harsh industrial klaxon horn blasts + seismic sub-bass drop + metallic alarm resonance.
        constexpr double DURATION = 1.85;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        double subPhase = 0.0;
        double lp = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            // Bass drop at t = 0: 98 Hz -> 34 Hz
            const double subF = 34.0 + 64.0 * std::exp(-t * 3.8);
            subPhase += 2.0 * PI_D * subF / RATE;
            const double subImpact = 0.90 * std::exp(-t * 28.0) * noise.nextF();
            lp += 0.09 * (subImpact - lp);
            const double bassDrop = 0.92 * std::sin(subPhase) * std::min(t / 0.008, 1.0) * std::exp(-t * 1.45) + lp;

            // Two staggered industrial klaxon blasts: 0.00..0.68 s and 0.80..1.72 s
            double klaxon = 0.0;
            constexpr double STARTS[2] = {0.00, 0.80};
            constexpr double ENDS[2] = {0.68, 1.72};
            for (int k = 0; k < 2; ++k) {
                if (t < STARTS[k] || t > ENDS[k]) continue;
                const double tk = t - STARTS[k];
                const double len = ENDS[k] - STARTS[k];
                const double env = std::min(tk / 0.015, 1.0) * std::min((len - tk) / 0.075, 1.0);
                const double horn1 = std::tanh(2.4 * std::sin(2.0 * PI_D * 310.0 * tk));
                const double horn2 = std::tanh(2.0 * std::sin(2.0 * PI_D * 392.0 * tk));
                const double clang = 0.35 * std::sin(2.0 * PI_D * 930.0 * tk) + 0.18 * std::sin(2.0 * PI_D * 1490.0 * tk);
                klaxon += env * (0.52 * horn1 + 0.42 * horn2 + clang);
            }
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.25 * (bassDrop + klaxon)) * fadeInOut(t, DURATION, 0.003, 0.14));
        }
        normalizePcm(out.data, 0.94f);
        return true;
    }

    case SoundId::EvacFlare: {
        // Extraction flare pop + bright hiss + double tactical radar beacon chirp.
        constexpr double DURATION = 1.40;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        double lp = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double r = static_cast<double>(noise.nextF());
            lp += 0.32 * (r - lp);
            const double pop = 0.88 * std::exp(-t * 30.0) * std::sin(2.0 * PI_D * (145.0 - 60.0 * std::min(t, 0.1)) * t);
            const double hiss = std::min(t / 0.03, 1.0) * std::exp(-t * 1.65) * 0.52 * (r - lp);
            double ping = 0.0;
            constexpr double PINGS[2] = {0.22, 0.56};
            for (int k = 0; k < 2; ++k) {
                const double tp = t - PINGS[k];
                if (tp >= 0.0 && tp < 0.24) {
                    const double pFreq = k == 0 ? 1174.66 : 1567.98;
                    ping += 0.55 * std::min(tp / 0.004, 1.0) * std::exp(-tp * 14.0) * std::sin(2.0 * PI_D * pFreq * tp);
                }
            }
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.18 * (pop + hiss + ping)) * fadeInOut(t, DURATION, 0.002, 0.12));
        }
        normalizePcm(out.data, 0.90f);
        return true;
    }

    case SoundId::EvacVictory: {
        // Uplifting extraction victory chord fanfare (D4-A4-D5-F#5) + warm sub foundation.
        constexpr double DURATION = 2.35;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        constexpr double NOTES[4] = {293.665, 440.000, 587.330, 739.989};
        constexpr double STARTS[4] = {0.00, 0.16, 0.32, 0.52};
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double sub = 0.55 * std::exp(-t * 2.2) * std::sin(2.0 * PI_D * 73.416 * t);
            double chord = 0.0;
            for (int k = 0; k < 4; ++k) {
                if (t < STARTS[k]) continue;
                const double tn = t - STARTS[k];
                const double f = NOTES[k];
                const double env = std::min(tn / 0.018, 1.0) * std::exp(-tn * (k >= 2 ? 1.55 : 2.4));
                chord += 0.42 * env * (0.65 * std::sin(2.0 * PI_D * f * tn) + 0.25 * std::sin(2.0 * PI_D * 2.0 * f * tn));
            }
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.15 * (sub + chord)) * fadeInOut(t, DURATION, 0.004, 0.22));
        }
        normalizePcm(out.data, 0.90f);
        return true;
    }

    case SoundId::RadioCrackle: {
        // Crisp tactical radio squelch key click + brief static burst ("kssshh").
        constexpr double DURATION = 0.18;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        double lp1 = 0.0, lp2 = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double r = static_cast<double>(noise.nextF());
            lp1 += 0.35 * (r - lp1);
            lp2 += 0.10 * (r - lp2);
            const double band = lp1 - lp2;
            const double squelch = (t < 0.025 || t > 0.145) ? 0.55 * std::sin(2.0 * PI_D * 2150.0 * t) * std::exp(-std::fmod(t, 0.145) * 45.0) : 0.0;
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.30 * (band * 0.90 + squelch)) * fadeInOut(t, DURATION, 0.004, 0.03));
        }
        normalizePcm(out.data, 0.78f);
        return true;
    }

    case SoundId::MutatorAnnounce: {
        // Industrial tactical alert chord + punchy hazard pulse.
        constexpr double DURATION = 0.85;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double pulse = (t < 0.24 || (t >= 0.28 && t < 0.65)) ? 1.0 : 0.25;
            const double env = pulse * std::exp(-t * 2.8);
            const double base = 0.60 * std::sin(2.0 * PI_D * 392.0 * t) + 0.42 * std::sin(2.0 * PI_D * 587.33 * t) +
                                0.32 * std::sin(2.0 * PI_D * 784.0 * t);
            const double sub = 0.55 * std::sin(2.0 * PI_D * 74.0 * t) * std::exp(-t * 6.5);
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.18 * (base * env + sub)) * fadeInOut(t, DURATION, 0.004, 0.10));
        }
        normalizePcm(out.data, 0.86f);
        return true;
    }

    case SoundId::MidWaveFeverStart: {
        // High-energy ascending synth/turbine adrenaline surge.
        constexpr double DURATION = 0.92;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        double p1 = 0.0, p2 = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double u = std::min(t / 0.55, 1.0);
            const double f1 = 165.0 * std::pow(4.2, u);
            const double f2 = f1 * 1.498;
            p1 += 2.0 * PI_D * f1 / RATE;
            p2 += 2.0 * PI_D * f2 / RATE;
            const double sweep = (0.55 * std::sin(p1) + 0.35 * std::sin(p2) + 0.22 * std::sin(2.0 * p1)) * std::exp(-t * 1.9);
            const double punch = 0.72 * std::sin(2.0 * PI_D * (95.0 * std::exp(-t * 6.0) + 48.0) * t) * std::exp(-t * 4.5);
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.22 * (sweep + punch)) * fadeInOut(t, DURATION, 0.005, 0.12));
        }
        normalizePcm(out.data, 0.88f);
        return true;
    }

    case SoundId::MidWavePowerDown: {
        // Descending power-down sweep + 3 tactical warning ticks in the final 3 seconds.
        constexpr double DURATION = 2.65;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        double pSpin = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double u = t / DURATION;
            const double freq = 620.0 * std::pow(0.18, u);
            pSpin += 2.0 * PI_D * freq / RATE;
            const double spin = (0.48 * std::sin(pSpin) + 0.22 * std::sin(2.0 * pSpin)) * std::exp(-u * 0.9);
            double tick = 0.0;
            for (int k = 0; k < 3; ++k) {
                const double tk = t - static_cast<double>(k) * 0.85;
                if (tk >= 0.0 && tk < 0.12) {
                    tick += 0.45 * std::sin(2.0 * PI_D * (880.0 - 110.0 * k) * tk) * std::exp(-tk * 28.0);
                }
            }
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.10 * (spin + tick)) * fadeInOut(t, DURATION, 0.01, 0.22));
        }
        normalizePcm(out.data, 0.80f);
        return true;
    }

    case SoundId::RouletteSwap: {
        // Fast mechanical cylinder spin + bright lock-in ping.
        constexpr double DURATION = 0.36;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            double sum = 0.0;
            for (int k = 0; k < 4; ++k) {
                const double tk = t - static_cast<double>(k) * 0.045;
                if (tk >= 0.0 && tk < 0.03) {
                    sum += 0.38 * std::sin(2.0 * PI_D * (640.0 + 180.0 * k) * tk) * std::exp(-tk * 85.0);
                }
            }
            if (t >= 0.19) {
                const double tp = t - 0.19;
                sum += 0.65 * std::sin(2.0 * PI_D * 1320.0 * tp) * std::exp(-tp * 14.0);
            }
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.15 * sum) * fadeInOut(t, DURATION, 0.002, 0.05));
        }
        normalizePcm(out.data, 0.84f);
        return true;
    }

    case SoundId::UpgradeDraftOpen: {
        // Crisp tactical rising triad chime (D5 -> A5 -> D6).
        constexpr double DURATION = 0.48;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        constexpr double NOTES[3] = {587.33, 880.0, 1174.66};
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            double sum = 0.0;
            for (int k = 0; k < 3; ++k) {
                const double dt = t - static_cast<double>(k) * 0.065;
                if (dt >= 0.0) {
                    sum += 0.45 * std::sin(2.0 * PI_D * NOTES[k] * dt) * std::exp(-dt * 9.5);
                }
            }
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.1 * sum) * fadeInOut(t, DURATION, 0.003, 0.06));
        }
        normalizePcm(out.data, 0.82f);
        return true;
    }

    case SoundId::UpgradeSelect: {
        // Punchy lock-in chord + bright confirmation shimmer.
        constexpr double DURATION = 0.42;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double thump = 0.55 * std::sin(2.0 * PI_D * 140.0 * t * std::exp(-t * 14.0)) * std::exp(-t * 16.0);
            const double chord = (0.45 * std::sin(2.0 * PI_D * 659.25 * t) + 0.35 * std::sin(2.0 * PI_D * 987.77 * t) +
                                  0.25 * std::sin(2.0 * PI_D * 1318.51 * t)) *
                                 std::exp(-t * 7.2);
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.2 * (thump + chord)) * fadeInOut(t, DURATION, 0.002, 0.06));
        }
        normalizePcm(out.data, 0.86f);
        return true;
    }

    case SoundId::UpgradeLost: {
        // Descending muted warning drop (bleedout tier loss).
        constexpr double DURATION = 0.46;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double f = 440.0 * std::exp(-t * 2.2);
            const double body = 0.65 * std::sin(2.0 * PI_D * f * t) + 0.30 * std::sin(2.0 * PI_D * (0.71 * f) * t);
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.1 * body) * std::exp(-t * 4.5) * fadeInOut(t, DURATION, 0.003, 0.06));
        }
        normalizePcm(out.data, 0.80f);
        return true;
    }

    case SoundId::ChainLightningZap: {
        // High-voltage electric snap + crackle arc.
        constexpr double DURATION = 0.24;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        std::uint32_t rngState = 0x5A17E123u;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            rngState = rngState * 1664525u + 1013904223u;
            const double nse = static_cast<double>(static_cast<std::int32_t>(rngState)) / 2147483648.0;
            const double sweep = std::sin(2.0 * PI_D * (2200.0 * std::exp(-t * 14.0) + 180.0) * t);
            const double buzz = 0.55 * sweep + 0.45 * nse * ((i % 9) < 3 ? 1.0 : 0.25);
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.35 * buzz) * std::exp(-t * 12.0) * fadeInOut(t, DURATION, 0.001, 0.04));
        }
        normalizePcm(out.data, 0.84f);
        return true;
    }

    case SoundId::UpgradeShockwave: {
        // Heavy sub-bass concussion blast + metallic shimmer tail.
        constexpr double DURATION = 0.68;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        std::uint32_t rngState = 0x9E3779B9u;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            rngState = rngState * 1664525u + 1013904223u;
            const double nse = static_cast<double>(static_cast<std::int32_t>(rngState)) / 2147483648.0;
            const double sub = 0.80 * std::sin(2.0 * PI_D * (115.0 * std::exp(-t * 5.0) + 38.0) * t) * std::exp(-t * 3.8);
            const double air = 0.35 * nse * std::exp(-t * 8.5);
            const double chime = 0.22 * std::sin(2.0 * PI_D * 520.0 * t) * std::exp(-t * 6.0);
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.35 * (sub + air + chime)) * fadeInOut(t, DURATION, 0.002, 0.08));
        }
        normalizePcm(out.data, 0.94f);
        return true;
    }

    case SoundId::CrateSpawnSonar: {
        // Deep drop thud + resonant golden tactical sonar ping.
        constexpr double DURATION = 0.92;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double thump = 0.82 * std::sin(2.0 * PI_D * (120.0 * std::exp(-t * 9.0) + 42.0) * t) * std::exp(-t * 7.5);
            const double tp = std::max(t - 0.08, 0.0);
            const double ping = (t >= 0.08)
                                    ? 0.60 * std::sin(2.0 * PI_D * 1046.50 * tp) * std::exp(-tp * 3.8) +
                                          0.28 * std::sin(2.0 * PI_D * 1567.98 * tp) * std::exp(-tp * 5.0)
                                    : 0.0;
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.22 * (thump + ping)) * fadeInOut(t, DURATION, 0.003, 0.10));
        }
        normalizePcm(out.data, 0.88f);
        return true;
    }

    case SoundId::CrateRouletteTick: {
        // Crisp game-show roulette wheel click + bright harmonic bell (pitch scales +5%/tick).
        constexpr double DURATION = 0.13;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double click = 0.55 * std::sin(2.0 * PI_D * 2100.0 * t) * std::exp(-t * 90.0);
            const double tone = 0.65 * std::sin(2.0 * PI_D * 784.0 * t) * std::exp(-t * 22.0);
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.15 * (click + tone)) * fadeInOut(t, DURATION, 0.001, 0.02));
        }
        normalizePcm(out.data, 0.84f);
        return true;
    }

    case SoundId::CrateJackpot: {
        // Shining jackpot arpeggio (E5-G#5-B5-E6) + warm sub swell.
        constexpr double DURATION = 1.05;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        constexpr double NOTES[4] = {659.255, 830.609, 987.767, 1318.51};
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double sub = 0.50 * std::sin(2.0 * PI_D * 110.0 * t) * std::exp(-t * 3.0);
            double arp = 0.0;
            for (int k = 0; k < 4; ++k) {
                const double dt = t - static_cast<double>(k) * 0.065;
                if (dt >= 0.0) {
                    arp += 0.45 * std::sin(2.0 * PI_D * NOTES[k] * dt) * std::exp(-dt * 4.5);
                }
            }
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.18 * (sub + arp)) * fadeInOut(t, DURATION, 0.003, 0.12));
        }
        normalizePcm(out.data, 0.90f);
        return true;
    }

    case SoundId::CrateClownBuzzer: {
        // Game-show wrong-answer buzzer + comedic 2-tone clown horn honk!
        constexpr double DURATION = 0.95;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double buzz =
                (t < 0.48) ? 0.65 * std::tanh(2.5 * (std::sin(2.0 * PI_D * 142.0 * t) + 0.7 * std::sin(2.0 * PI_D * 150.0 * t))) *
                                 std::min(t / 0.01, 1.0) * std::min((0.48 - t) / 0.04, 1.0)
                           : 0.0;
            double honk = 0.0;
            if (t >= 0.46 && t < 0.68) {
                const double th = t - 0.46;
                honk += 0.55 * std::tanh(2.2 * std::sin(2.0 * PI_D * 523.25 * th)) * std::exp(-th * 5.0);
            } else if (t >= 0.70 && t < 0.93) {
                const double th = t - 0.70;
                honk += 0.58 * std::tanh(2.2 * std::sin(2.0 * PI_D * 440.0 * th)) * std::exp(-th * 4.5);
            }
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.22 * (buzz + honk)) * fadeInOut(t, DURATION, 0.003, 0.06));
        }
        normalizePcm(out.data, 0.90f);
        return true;
    }

    case SoundId::CrateTrollSting: {
        // Mischievous descending "wah-wah" trombone sting.
        constexpr double DURATION = 0.72;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double slide = (t < 0.22) ? 392.0 : ((t < 0.44) ? 369.99 : (349.23 - 65.0 * (t - 0.44)));
            const double sig = 0.60 * std::tanh(1.8 * std::sin(2.0 * PI_D * slide * t)) +
                               0.22 * std::sin(2.0 * PI_D * (2.0 * slide) * t);
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(sig * std::exp(-t * 1.9) * fadeInOut(t, DURATION, 0.005, 0.09));
        }
        normalizePcm(out.data, 0.86f);
        return true;
    }

    case SoundId::PeaShooterPlop: {
        // Comedic hollow cork-pop / "plop!" sound (rising sine sweep + soft pop tail).
        constexpr double DURATION = 0.16;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        double phase = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double f = 190.0 + 480.0 * (1.0 - std::exp(-t * 36.0));
            phase += 2.0 * PI_D * f / RATE;
            const double pop = 0.85 * std::sin(phase) * std::exp(-t * 24.0);
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(pop * fadeInOut(t, DURATION, 0.001, 0.025));
        }
        normalizePcm(out.data, 0.85f);
        return true;
    }

    case SoundId::DuelGong: {
        // Boxing ring gong / brass bell strike with rich shimmering overtones + referee whistle chirp.
        constexpr double DURATION = 1.05;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double bell = (0.72 * std::sin(2.0 * PI_D * 440.0 * t) +
                                 0.42 * std::sin(2.0 * PI_D * 882.5 * t) +
                                 0.26 * std::sin(2.0 * PI_D * 1318.5 * t)) *
                                std::exp(-t * 3.1);
            const double hit = 0.55 * std::sin(2.0 * PI_D * 2200.0 * t) * std::exp(-t * 42.0);
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.25 * (bell + hit)) * fadeInOut(t, DURATION, 0.002, 0.14));
        }
        normalizePcm(out.data, 0.92f);
        return true;
    }

    case SoundId::DuelLeadPing: {
        // Crisp 2-note rising lead-change notification chime.
        constexpr double DURATION = 0.28;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double n1 = 0.52 * std::sin(2.0 * PI_D * 880.0 * t) * std::exp(-t * 14.0);
            const double t2 = std::max(t - 0.075, 0.0);
            const double n2 = (t >= 0.075) ? (0.64 * std::sin(2.0 * PI_D * 1318.51 * t2) * std::exp(-t2 * 11.0)) : 0.0;
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.15 * (n1 + n2)) * fadeInOut(t, DURATION, 0.002, 0.04));
        }
        normalizePcm(out.data, 0.86f);
        return true;
    }

    case SoundId::DuelTick: {
        // Tight percussive final-5s clock tick (caller increments pitch +5% per tick).
        constexpr double DURATION = 0.11;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double click = 0.45 * std::sin(2.0 * PI_D * 1950.0 * t) * std::exp(-t * 95.0);
            const double ping = 0.68 * std::sin(2.0 * PI_D * 932.33 * t) * std::exp(-t * 26.0);
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.12 * (click + ping)) * fadeInOut(t, DURATION, 0.001, 0.02));
        }
        normalizePcm(out.data, 0.84f);
        return true;
    }

    case SoundId::DuelVictory: {
        // Victorious brass/synth 4-note crown fanfare (F5-A5-C6-F6).
        constexpr double DURATION = 1.10;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        constexpr double NOTES[4] = {698.456, 880.0, 1046.50, 1396.91};
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double bass = 0.50 * std::sin(2.0 * PI_D * 116.54 * t) * std::exp(-t * 2.8);
            double horn = 0.0;
            for (int k = 0; k < 4; ++k) {
                const double dt = t - static_cast<double>(k) * 0.070;
                if (dt >= 0.0) {
                    horn += 0.44 * std::tanh(1.3 * std::sin(2.0 * PI_D * NOTES[k] * dt)) * std::exp(-dt * 4.2);
                }
            }
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.2 * (bass + horn)) * fadeInOut(t, DURATION, 0.003, 0.14));
        }
        normalizePcm(out.data, 0.92f);
        return true;
    }

    case SoundId::DuelRoastCue: {
        // Dry comedic muted trombone "ba-dum-wah" sting for 0-point Co-op roast.
        constexpr double DURATION = 0.82;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double f = (t < 0.24) ? 293.66 : ((t < 0.46) ? 277.18 : (261.63 - 52.0 * (t - 0.46)));
            const double vib = 1.0 + (t >= 0.46 ? 0.018 * std::sin(2.0 * PI_D * 7.5 * t) : 0.0);
            const double br = 0.62 * std::tanh(2.1 * std::sin(2.0 * PI_D * f * vib * t)) +
                              0.22 * std::sin(2.0 * PI_D * (2.0 * f) * t);
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(br * std::exp(-t * 1.7) * fadeInOut(t, DURATION, 0.006, 0.10));
        }
        normalizePcm(out.data, 0.86f);
        return true;
    }

    case SoundId::TacticalNukeBlast: {
        // Massive nuclear shockwave boom: turbine siren drop + sub-bass detonation + crackling debris tail.
        constexpr double DURATION = 1.95;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        std::uint32_t rngState = 0x9E3779B9u;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            rngState = rngState * 1664525u + 1013904223u;
            const double nse = static_cast<double>(static_cast<std::int32_t>(rngState)) / 2147483648.0;
            const double sub = 0.95 * std::sin(2.0 * PI_D * (95.0 * std::exp(-t * 4.5) + 30.0) * t) * std::exp(-t * 2.0);
            const double roar = 0.72 * nse * std::exp(-t * 2.6);
            const double crack = 0.35 * std::tanh(2.2 * std::sin(2.0 * PI_D * 180.0 * t) * nse) * std::exp(-t * 5.2);
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.55 * (sub + roar + crack)) * fadeInOut(t, DURATION, 0.003, 0.22));
        }
        normalizePcm(out.data, 0.97f);
        return true;
    }

    case SoundId::VexCannonShot: {
        // Punchy Commander VEX heavy plasma-rail cannon blast.
        constexpr double DURATION = 0.24;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        std::uint32_t rngState = 0xA511E9B3u;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            rngState = rngState * 1664525u + 1013904223u;
            const double nse = static_cast<double>(static_cast<std::int32_t>(rngState)) / 2147483648.0;
            const double thump = 0.85 * std::sin(2.0 * PI_D * (210.0 * std::exp(-t * 18.0) + 52.0) * t) * std::exp(-t * 14.0);
            const double rail = 0.42 * std::sin(2.0 * PI_D * 920.0 * t) * std::exp(-t * 26.0);
            const double crisp = 0.32 * nse * std::exp(-t * 30.0);
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.38 * (thump + rail + crisp)) * fadeInOut(t, DURATION, 0.001, 0.03));
        }
        normalizePcm(out.data, 0.90f);
        return true;
    }

    default:
        return false;
    }
}

namespace {

bool vexTickReady(bool& hat, std::uint64_t& gemerkt, std::uint64_t jetzt, std::uint64_t abstand) {
    if (hat && jetzt < gemerkt) hat = false;
    return !hat || (jetzt - gemerkt) >= abstand;
}

} // namespace

bool checkVexVoice(const Event& e, const World& world, VexVoiceTickCooldown& cooldown, VexVoiceHit& out) {
    const std::uint64_t tick = world.state().tick;
    auto take = [&](SoundId sound, int line, float delay, float duration, std::uint64_t minGap) -> bool {
        if (minGap > 0u && !vexTickReady(cooldown.hasVoice, cooldown.lastVoiceTick, tick, minGap)) {
            return false;
        }
        cooldown.hasVoice = true;
        cooldown.lastVoiceTick = tick;
        out = {sound, line, delay, duration};
        return true;
    };

    switch (e.kind) {
    case EventKind::VexLanding:
        return take(SoundId::BossVexLanding, 1, e.delay + 0.45f, 3.85f, 0u);
    case EventKind::VexPhaseChange:
        if (e.value >= 3) return take(SoundId::BossVexPhase3, 3, e.delay + 0.35f, 4.70f, 0u);
        return take(SoundId::BossVexPhase2, 2, e.delay + 0.35f, 5.30f, 0u);
    case EventKind::VexLaserWarn:
        if (e.value == 2) return false; // EMP beam discharge phase — voice line already played on charge start
        if (e.value == 1) return take(SoundId::BossVexBlackout, 4, e.delay + 0.05f, 3.60f, 210u);
        return take(SoundId::BossVexLaser, 4, e.delay + 0.05f, 3.40f, 210u);
    case EventKind::VexRocketSalvo:
        return take(SoundId::BossVexRockets, 5, e.delay + 0.15f, 2.60f, 210u);
    case EventKind::VexBlackoutHack:
        return take(SoundId::BossVexBlackout, 6, e.delay + 0.35f, 4.20f, 180u);
    case EventKind::VexShieldOverload:
        return take(SoundId::BossVexShield, 7, e.delay + 0.15f, 2.70f, 210u);
    case EventKind::VexShieldBreak:
    case EventKind::VexModuleDestroyed:
        if (!world.state().game.vex.active) return false;
        if (!vexTickReady(cooldown.hasModule, cooldown.lastModuleTick, tick, 360u)) return false;
        if (!vexTickReady(cooldown.hasVoice, cooldown.lastVoiceTick, tick, 150u)) return false;
        cooldown.hasModule = true;
        cooldown.lastModuleTick = tick;
        return take(SoundId::BossVexModule, 8, e.delay + 0.22f, 4.30f, 0u);
    case EventKind::VexBodyguardCall:
        return take(SoundId::BossVexBodyguards, 9, e.delay + 0.30f, 3.75f, 180u);
    case EventKind::VexDefeated:
        return take(SoundId::BossVexDeath, 10, e.delay + 0.05f, 6.75f, 0u);
    default:
        return false;
    }
}

bool playTrackEventEvents(const Event& e, const SoundEventContext& ctx) {
    const std::uint64_t tick = ctx.world.state().tick;
    static TickCooldown sPyroFlammeRuf;
    static TickCooldown sPhantomTeleport;
    static TickCooldown sPhantomKatanaRuf;
    static TickCooldown sPhantomShurikenRuf;
    static TickCooldown sSentryRuf;

    switch (e.kind) {
    case EventKind::SpecialWaveAnnounce: {
        const auto kind = static_cast<SpecialWave>(e.value);
        if (kind == SpecialWave::Blackout) {
            if (e.strength < 0.0f) {
                ctx.audio.play(SoundId::PowerRestore, nullptr, 0.92f, 1.0f);
            } else if (e.strength > 0.5f) {
                ctx.audio.play(SoundId::Blackout, nullptr, 1.0f, 1.0f);
            } else {
                ctx.audio.play(SoundId::ContractStart, nullptr, 0.82f, 0.86f);
            }
        } else if (kind == SpecialWave::JuggernautDeploy && e.strength > 0.5f) {
            ctx.audio.play(SoundId::JuggernautHorn, nullptr, 0.95f, 0.92f);
        } else {
            ctx.audio.play(SoundId::ContractStart, nullptr, e.strength > 0.5f ? 0.95f : 0.78f,
                           e.strength > 0.5f ? 1.05f : 0.92f);
        }
        return true;
    }
    case EventKind::ContractStart:
        ctx.audio.play(SoundId::ContractStart, nullptr, 0.88f, e.value == static_cast<int>(MiniContractKind::Hvt) ? 1.0f : 1.08f);
        return true;
    case EventKind::ContractComplete:
        ctx.audio.play(SoundId::ContractSuccess, nullptr, 0.95f, 1.0f);
        return true;
    case EventKind::ContractFailed:
        ctx.audio.play(SoundId::ContractStart, nullptr, 0.72f, 0.68f);
        return true;
    case EventKind::LootRare: {
        const auto rarity = static_cast<LootRarity>(e.value);
        const float pitchVal = rarity == LootRarity::Legendary ? 1.22f
                               : (rarity == LootRarity::Epic ? 1.08f : 0.96f);
        if (e.strength > 0.5f) {
            // Picked up: directly at player
            ctx.audio.play(SoundId::LootDrop, nullptr, 0.90f, pitchVal);
        } else {
            // Dropped: spatial in world
            ctx.audio.play(SoundId::LootDrop, &e.pos, 0.82f, pitchVal, 0.0f, ctx.occluded(e.pos));
        }
        return true;
    }
    case EventKind::KillstreakReady: {
        const float pitchVal = e.value >= 3 ? 1.18f : (e.value == 2 ? 1.08f : 0.98f);
        ctx.audio.play(SoundId::ContractSuccess, nullptr, 0.86f, pitchVal);
        return true;
    }
    case EventKind::UavActive: {
        const bool isOwn = ctx.ownSlot < 0 || e.player < 0 || e.player == ctx.ownSlot;
        if (isOwn) {
            ctx.audio.play(SoundId::UavLaunch, nullptr, 0.90f, 1.0f);
            ctx.audio.play(SoundId::UavPulse, nullptr, 0.65f, 1.0f, 0.75f);
        } else {
            // Teammate UAV: subtle radio cue instead of own activation signal
            ctx.audio.play(SoundId::UavLaunch, nullptr, 0.44f, 1.08f);
        }
        return true;
    }
    case EventKind::MortarIncoming:
        ctx.audio.play(SoundId::MortarWhistle, &e.pos, 0.92f, ctx.pitch(0.06f), 0.0f, ctx.occluded(e.pos));
        return true;
    case EventKind::MortarImpact:
        ctx.audio.play(SoundId::Explosion, &e.pos, 1.0f, 0.82f * ctx.pitch(0.05f), 0.0f, ctx.occluded(e.pos));
        return true;
    case EventKind::OverdriveActive: {
        const bool isOwn = ctx.ownSlot < 0 || e.player < 0 || e.player == ctx.ownSlot;
        if (isOwn) {
            ctx.audio.play(SoundId::OverdriveActive, nullptr, 0.95f, 1.0f);
        } else {
            // Teammate Overdrive: only audible spatially at teammate (no 2D self-effect)
            ctx.audio.play(SoundId::OverdriveActive, &e.pos, 0.50f, 1.05f, 0.0f, ctx.occluded(e.pos));
        }
        return true;
    }
    // --- Boss offensive Phase 1 (Pyromancer, Phantom, Technician/Pioneer) ---
    case EventKind::PyroFlame: {
        // Limit to ~4.3 triggers/s (every 14 ticks) if flame jet is emitted per tick:
        // the 0.58s recording overlaps organically as a rich continuous jet without voice stuttering.
        static TickCooldown sPyroFlameTone;
        if (sPyroFlameTone.ready(tick, 14u)) {
            ctx.audio.play(SoundId::PyroFlame, &e.pos, 0.94f, ctx.pitch(0.06f), e.delay, ctx.occluded(e.pos));
            sPyroFlameTone.mark(tick);
        }
        if (sPyroFlammeRuf.ready(tick, 540u)) {
            ctx.audio.play(SoundId::BossPyroFlame, &e.pos, 1.0f, 1.0f, e.delay + 0.08f, ctx.occluded(e.pos));
            sPyroFlammeRuf.mark(tick);
        }
        return true;
    }
    case EventKind::PyroTankExplosion:
        ctx.audio.play(SoundId::PyroTankExplosion, &e.pos, 1.0f, ctx.pitch(0.04f), e.delay, ctx.occluded(e.pos));
        ctx.audio.play(SoundId::FireCrackle, &e.pos, 0.78f, ctx.pitch(0.07f), e.delay + 0.35f,
                       ctx.occluded(e.pos));
        if (hasLivingBossNear(ctx.world, EnemyType::Pyro, e.pos, 4.0f)) {
            ctx.audio.play(SoundId::BossPyroTank, &e.pos, 1.0f, 1.0f, e.delay + 0.28f, ctx.occluded(e.pos));
        }
        return true;
    case EventKind::EnemyDmr:
        ctx.audio.play(SoundId::ShotDmrSuppressed, &e.pos, 0.96f, ctx.pitch(0.05f) * 0.96f, e.delay,
                       ctx.occluded(e.pos));
        return true;
    case EventKind::PhantomTeleport: {
        // At close range (< 6 m, e.g. directly behind player) do not muffle, so teleport is immediately readable.
        const bool nearPlayer = length(e.pos - ctx.listenerPos) < 6.0f;
        ctx.audio.play(SoundId::PhantomTeleport, &e.pos, 1.0f, ctx.pitch(0.04f), e.delay,
                       nearPlayer ? false : ctx.occluded(e.pos));
        ctx.audio.play(SoundId::BossPhantomTeleport, &e.pos, 1.0f, 1.0f, e.delay + 0.08f, false);
        sPhantomTeleport.mark(tick);
        return true;
    }
    case EventKind::PhantomKatanaDraw: {
        const bool nearPlayer = length(e.pos - ctx.listenerPos) < 5.0f;
        ctx.audio.play(SoundId::PhantomKatanaDraw, &e.pos, 1.0f, ctx.pitch(0.03f), e.delay,
                       nearPlayer ? false : ctx.occluded(e.pos));
        return true;
    }
    case EventKind::PhantomKatanaSlash: {
        const float dist = length(e.pos - ctx.listenerPos);
        const bool nearPlayer = dist < 5.0f;
        ctx.audio.play(SoundId::PhantomKatanaSlash, &e.pos, 1.0f, ctx.pitch(0.04f), e.delay,
                       nearPlayer ? false : ctx.occluded(e.pos));
        if (sPhantomTeleport.ready(tick, 90u) && sPhantomKatanaRuf.ready(tick, 180u)) {
            ctx.audio.play(SoundId::BossPhantomKatana, &e.pos, 1.0f, 1.0f, e.delay, false);
            sPhantomKatanaRuf.mark(tick);
        }
        if (e.value == 1) {
            ctx.audio.play(SoundId::KnifeHit, dist < 2.8f ? nullptr : &e.pos, 0.78f, ctx.pitch(0.05f),
                           e.delay + 0.05f, nearPlayer ? false : ctx.occluded(e.pos));
        }
        return true;
    }
    case EventKind::PhantomShurikenThrow: {
        const bool nearPlayer = length(e.pos - ctx.listenerPos) < 6.0f;
        ctx.audio.play(SoundId::PhantomShurikenThrow, &e.pos, 0.96f, ctx.pitch(0.05f), e.delay,
                       nearPlayer ? false : ctx.occluded(e.pos));
        if (sPhantomTeleport.ready(tick, 180u) && sPhantomShurikenRuf.ready(tick, 600u)) {
            ctx.audio.play(SoundId::BossPhantomCombat, &e.pos, 1.0f, 1.0f, e.delay + 0.06f,
                           nearPlayer ? false : ctx.occluded(e.pos));
            sPhantomShurikenRuf.mark(tick);
        }
        return true;
    }
    case EventKind::SentryDeploy:
        ctx.audio.play(SoundId::SentryDeploy, &e.pos, 0.95f, ctx.pitch(0.04f), e.delay, ctx.occluded(e.pos));
        if (sSentryRuf.ready(tick, 420u)) {
            ctx.audio.play(SoundId::BossTechnicianSentry, &e.pos, 1.0f, 1.0f, e.delay + 0.15f, ctx.occluded(e.pos));
            sSentryRuf.mark(tick);
        }
        return true;
    case EventKind::SentryLock: {
        const bool prioAggro = e.value == 1;
        const float vol = prioAggro ? 1.0f : 0.82f;
        const float pitchVal = prioAggro ? (1.14f * ctx.pitch(0.03f)) : ctx.pitch(0.04f);
        ctx.audio.play(SoundId::SentryTarget, &e.pos, vol, pitchVal, e.delay,
                       prioAggro ? false : ctx.occluded(e.pos));
        return true;
    }
    case EventKind::SentryShot:
        ctx.audio.play(SoundId::SentryShot, &e.pos, 0.94f, ctx.pitch(0.05f), e.delay, ctx.occluded(e.pos));
        return true;
    case EventKind::DroneExplosion: {
        ctx.audio.play(SoundId::DroneExplosion, &e.pos, 1.0f, ctx.pitch(0.04f), e.delay, ctx.occluded(e.pos));
        if (e.value >= 0 && hasLivingBossNear(ctx.world, EnemyType::Technician, e.pos, 4.0f)) {
            ctx.audio.play(SoundId::BossTechnicianDrone, &e.pos, 1.0f, 1.0f, e.delay + 0.25f, ctx.occluded(e.pos));
        }
        const bool ownKill = ctx.ownSlot < 0 || e.value == ctx.ownSlot;
        if (ownKill) {
            ctx.audio.play(SoundId::HitmarkerArmor, nullptr, 0.85f, 1.18f);
        }
        return true;
    }
    case EventKind::EmpExplosion: {
        ctx.audio.play(SoundId::EmpExplosion, &e.pos, 1.0f, ctx.pitch(0.03f), e.delay, false);
        if (e.strength > 0.0f && length(e.pos - ctx.listenerPos) <= e.strength) {
            ctx.audio.play(SoundId::EmpExplosion, nullptr, 0.48f, 0.94f, e.delay + 0.03f);
        }
        return true;
    }
    // --- Boss-Offensive Phase 2: BIG BOSS Kommandant VEX ---
    // VEX voice lines + HUD subtitles are routed centrally via checkVexVoice(...) in main_tick.cpp.
    case EventKind::VexAnnounce:
        ctx.audio.play(SoundId::VexAnnounce, nullptr, 1.0f, 1.0f, e.delay);
        ctx.audio.play(SoundId::VexThrusters, &e.pos, 0.95f, ctx.pitch(0.03f), e.delay + 0.12f, false);
        return true;
    case EventKind::VexLanding:
        ctx.audio.play(SoundId::VexLanding, &e.pos, 1.0f, ctx.pitch(0.03f), e.delay, false);
        ctx.audio.play(SoundId::VexLanding, nullptr, 0.55f, 0.88f, e.delay);
        return true;
    case EventKind::VexPhaseChange:
        if (e.value >= 3) {
            ctx.audio.play(SoundId::VexPhaseChange, &e.pos, 0.90f, 0.92f, e.delay, false);
            ctx.audio.play(SoundId::VexOverdrive, nullptr, 0.96f, 1.0f, e.delay + 0.14f);
        } else {
            ctx.audio.play(SoundId::VexPhaseChange, &e.pos, 1.0f, ctx.pitch(0.03f), e.delay, false);
            ctx.audio.play(SoundId::VexPhaseChange, nullptr, 0.45f, 0.94f, e.delay);
        }
        return true;
    case EventKind::VexLaserWarn:
        if (e.value == 1) {
            // Commander VEX EMP Beam Phase 1: rising high-voltage electrical charge-up
            ctx.audio.play(SoundId::VexShieldOverload, &e.pos, 0.92f, 1.24f * ctx.pitch(0.03f), e.delay, false);
            ctx.audio.play(SoundId::FortressTesla, &e.pos, 0.78f, 0.82f * ctx.pitch(0.04f), e.delay + 0.08f, false);
            ctx.audio.play(SoundId::FortressEmpZap, nullptr, 0.34f, 1.28f, e.delay + 0.12f);
        } else if (e.value == 2) {
            // Commander VEX EMP Beam Phase 2: menacing deep electric EMP beam discharge
            ctx.audio.play(SoundId::EmpExplosion, &e.pos, 1.0f, 0.76f * ctx.pitch(0.03f), e.delay, false);
            ctx.audio.play(SoundId::FortressEmpZap, &e.pos, 1.0f, 0.68f * ctx.pitch(0.03f), e.delay + 0.02f, false);
            ctx.audio.play(SoundId::FortressTesla, &e.pos, 0.95f, 0.65f * ctx.pitch(0.04f), e.delay + 0.06f, false);
            ctx.audio.play(SoundId::FortressEmpZap, nullptr, 0.52f, 0.72f, e.delay + 0.04f);
        } else {
            ctx.audio.play(SoundId::VexLaser, &e.pos, 1.0f, ctx.pitch(0.02f), e.delay, false);
            ctx.audio.play(SoundId::VexLaser, nullptr, 0.36f, 1.0f, e.delay);
        }
        return true;
    case EventKind::VexFlare:
        ctx.audio.play(SoundId::VexFlare, &e.pos, 0.96f, ctx.pitch(0.05f), e.delay, ctx.occluded(e.pos));
        return true;
    case EventKind::VexRocketSalvo:
        ctx.audio.play(SoundId::VexRockets, &e.pos, 1.0f, ctx.pitch(0.03f), e.delay, false);
        ctx.audio.play(SoundId::VexRockets, nullptr, 0.36f, 1.0f, e.delay);
        return true;
    case EventKind::VexBlackoutHack:
        ctx.audio.play(SoundId::VexBlackoutHack, nullptr, 1.0f, 1.0f, e.delay);
        return true;
    case EventKind::VexShieldOverload:
        ctx.audio.play(SoundId::VexShieldOverload, &e.pos, 1.0f, ctx.pitch(0.03f), e.delay, false);
        return true;
    case EventKind::VexShieldBreak:
        ctx.audio.play(SoundId::VexShieldBreak, &e.pos, 1.0f, ctx.pitch(0.03f), e.delay, false);
        ctx.audio.play(SoundId::HitmarkerArmor, nullptr, 0.84f, 1.22f, e.delay);
        return true;
    case EventKind::VexModuleDestroyed:
        ctx.audio.play(SoundId::VexModuleDestroyed, &e.pos, 1.0f, ctx.pitch(0.04f), e.delay, false);
        ctx.audio.play(SoundId::ArmorBreak, nullptr, 0.72f, 0.88f, e.delay);
        return true;
    case EventKind::VexExoJump:
        ctx.audio.play(SoundId::VexExoJump, &e.pos, 1.0f, ctx.pitch(0.04f), e.delay, false);
        return true;
    case EventKind::VexBodyguardCall:
        ctx.audio.play(SoundId::VexBodyguardCall, nullptr, 0.96f, 1.0f, e.delay);
        return true;
    case EventKind::VexDefeated:
        ctx.audio.play(SoundId::VexDefeated, nullptr, 1.0f, 1.0f, e.delay);
        return true;
    // --- v3.0 Overdrive & Evacuation (M2) ---
    case EventKind::OverdriveVoteStart:
        ctx.audio.play(SoundId::RadioCrackle, nullptr, 0.75f, 1.0f, e.delay);
        ctx.audio.play(SoundId::ContractStart, nullptr, 0.88f, 0.94f, e.delay + 0.10f);
        return true;
    case EventKind::OverdriveEngaged:
        if (e.value == 1) {
            // 1.0 s silence -> industrial klaxon + bass drop + 0.8 s duck -> radio crackle
            ctx.audio.triggerSilence(1.0f);
            ctx.audio.triggerDuck(0.8f, 0.60f, true, 1.0f);
            ctx.audio.play(SoundId::OverdriveKlaxon, nullptr, 1.0f, 1.0f, e.delay + 1.0f);
            ctx.audio.play(SoundId::RadioCrackle, nullptr, 0.68f, 1.0f, e.delay + 2.55f);
        } else {
            ctx.audio.triggerDuck(0.8f, 0.60f, true, 0.0f);
            ctx.audio.play(SoundId::RadioCrackle, nullptr, 0.72f, 1.04f, e.delay);
            ctx.audio.play(SoundId::OverdriveKlaxon, nullptr, 0.70f, 1.12f, e.delay + 0.08f);
        }
        return true;
    case EventKind::EvacStart:
        ctx.audio.triggerDuck(0.8f, 0.60f, true, 0.0f);
        ctx.audio.play(SoundId::RadioCrackle, nullptr, 0.72f, 1.0f, e.delay);
        ctx.audio.play(SoundId::EvacFlare, &e.pos, 0.96f, 1.0f, e.delay + 0.06f, false);
        return true;
    case EventKind::EvacSuccess:
        ctx.audio.triggerDuck(0.8f, 0.60f, false, 0.0f);
        ctx.audio.play(SoundId::EvacVictory, nullptr, 1.0f, 1.0f, e.delay);
        return true;
    // --- v3.0 Chaos Mutators & Mid-Wave Events (M3) ---
    case EventKind::ChaosMutatorAnnounce:
        ctx.audio.triggerDuck(0.55f, 0.68f, true, 0.0f);
        ctx.audio.play(SoundId::RadioCrackle, nullptr, 0.72f, 1.0f, e.delay);
        ctx.audio.play(SoundId::MutatorAnnounce, nullptr, 0.92f, 1.0f, e.delay + 0.06f);
        ctx.audio.play(SoundId::RadioCrackle, nullptr, 0.55f, 1.05f, e.delay + 0.86f);
        return true;
    case EventKind::MidWaveEventStart:
        ctx.audio.triggerDuck(0.8f, 0.60f, true, 0.0f);
        ctx.audio.play(SoundId::RadioCrackle, nullptr, 0.75f, 1.0f, e.delay);
        ctx.audio.play(SoundId::MidWaveFeverStart, nullptr, 0.98f, 1.0f, e.delay + 0.06f);
        return true;
    case EventKind::MidWaveEventWarning:
        ctx.audio.play(SoundId::MidWavePowerDown, nullptr, 0.88f, 1.0f, e.delay);
        return true;
    case EventKind::MidWaveEventEnd:
        ctx.audio.play(SoundId::RadioCrackle, nullptr, 0.65f, 0.92f, e.delay);
        return true;
    case EventKind::WeaponRouletteSwap:
        if (ctx.ownSlot < 0 || e.player < 0 || e.player == ctx.ownSlot) {
            ctx.audio.play(SoundId::RouletteSwap, nullptr, 0.88f, 1.0f, e.delay);
        }
        return true;
    case EventKind::ChainReactionBlast:
        ctx.audio.play(SoundId::OverdriveActive, &e.pos, 0.75f, 1.25f, e.delay, ctx.occluded(e.pos));
        return true;
    // --- v3.0 Run-Upgrades (M4) ---
    case EventKind::UpgradeDraftStart:
        if (ctx.ownSlot < 0 || e.player < 0 || e.player == ctx.ownSlot) {
            ctx.audio.play(SoundId::RadioCrackle, nullptr, 0.52f, 1.04f, e.delay);
            ctx.audio.play(SoundId::UpgradeDraftOpen, nullptr, 0.90f, 1.0f, e.delay + 0.04f);
        }
        return true;
    case EventKind::UpgradePicked:
        if (ctx.ownSlot < 0 || e.player < 0 || e.player == ctx.ownSlot) {
            ctx.audio.play(SoundId::UpgradeSelect, nullptr, 0.92f, 1.0f, e.delay);
        }
        return true;
    case EventKind::UpgradeLost:
        if (ctx.ownSlot < 0 || e.player < 0 || e.player == ctx.ownSlot) {
            ctx.audio.play(SoundId::UpgradeLost, nullptr, 0.90f, 1.0f, e.delay);
        }
        return true;
    case EventKind::ChainLightningArc:
        ctx.audio.play(SoundId::ChainLightningZap, &e.direction, 0.78f,
                       1.0f + 0.06f * static_cast<float>(e.value) + ctx.pitch(0.04f), e.delay,
                       ctx.occluded(e.direction));
        return true;
    case EventKind::UpgradeShockwave:
        ctx.audio.play(SoundId::UpgradeShockwave, &e.pos, 0.98f, e.value == 2 ? 1.12f : 1.0f, e.delay,
                       ctx.occluded(e.pos));
        return true;
    case EventKind::FocusFireBlast:
        ctx.audio.play(SoundId::OverdriveActive, &e.pos, 0.82f, 1.18f, e.delay, ctx.occluded(e.pos));
        return true;
    case EventKind::UpgradeProc:
        if (ctx.ownSlot < 0 || e.player < 0 || e.player == ctx.ownSlot) {
            ctx.audio.play(SoundId::LootDrop, nullptr, 0.50f, 1.16f, e.delay);
        }
        return true;
    case EventKind::MysteryCrateSpawn:
        ctx.audio.play(SoundId::CrateSpawnSonar, &e.pos, 0.92f, 1.0f, e.delay, false);
        ctx.audio.play(SoundId::RadioCrackle, nullptr, 0.42f, 1.05f, e.delay + 0.05f);
        return true;
    case EventKind::MysteryCrateOpen:
        ctx.audio.play(SoundId::MenuClick, &e.pos, 0.72f, 1.15f, e.delay, false);
        return true;
    case EventKind::MysteryCrateTick:
        ctx.audio.play(SoundId::CrateRouletteTick, &e.pos, 0.86f,
                       1.0f + 0.05f * static_cast<float>(std::clamp(e.value, 0, 12)), e.delay, false);
        return true;
    case EventKind::MysteryCrateResult: {
        const auto oc = static_cast<MysteryOutcome>(e.value);
        if (oc == MysteryOutcome::ClownTrap) {
            ctx.audio.triggerDuck(0.80f, 0.58f, true, e.delay);
            ctx.audio.play(SoundId::CrateClownBuzzer, &e.pos, 0.98f, 1.0f, e.delay, false);
        } else if (oc == MysteryOutcome::AggroMagnet || oc == MysteryOutcome::SelfishDeal ||
                   oc == MysteryOutcome::PeaShooter) {
            ctx.audio.triggerDuck(0.70f, 0.62f, true, e.delay);
            ctx.audio.play(SoundId::CrateTrollSting, nullptr, 0.92f, 1.0f, e.delay);
        } else {
            ctx.audio.triggerDuck(0.75f, 0.62f, true, e.delay);
            ctx.audio.play(SoundId::CrateJackpot, nullptr, 0.96f, 1.0f, e.delay);
        }
        return true;
    }
    case EventKind::PeaShooterShot:
        ctx.audio.play(SoundId::PeaShooterPlop, (ctx.ownSlot >= 0 && e.player != ctx.ownSlot) ? &e.pos : nullptr,
                       0.90f, ctx.pitch(0.08f), e.delay,
                       (ctx.ownSlot >= 0 && e.player != ctx.ownSlot) ? ctx.occluded(e.pos) : false);
        return true;
    case EventKind::DuelStart:
        ctx.audio.triggerDuck(0.80f, 0.58f, true, e.delay);
        ctx.audio.play(SoundId::DuelGong, nullptr, 0.96f, 1.0f, e.delay);
        ctx.audio.play(SoundId::RadioCrackle, nullptr, 0.45f, 1.04f, e.delay + 0.08f);
        return true;
    case EventKind::DuelLeadChange:
        ctx.audio.play(SoundId::DuelLeadPing, nullptr, 0.82f, 1.0f, e.delay);
        return true;
    case EventKind::DuelFinalTick:
        ctx.audio.play(SoundId::DuelTick, nullptr, 0.84f,
                       1.0f + 0.05f * static_cast<float>(std::clamp(e.value, 0, 5)), e.delay);
        return true;
    case EventKind::DuelEnd: {
        const bool won = (e.value & 256) != 0;
        ctx.audio.triggerDuck(0.75f, 0.62f, true, e.delay);
        ctx.audio.play(won ? SoundId::DuelVictory : SoundId::CrateTrollSting, nullptr, 0.94f, 1.0f, e.delay);
        return true;
    }
    case EventKind::DuelRoast:
        ctx.audio.triggerDuck(0.55f, 0.70f, true, e.delay);
        ctx.audio.play(SoundId::DuelRoastCue, nullptr, 0.88f, 1.0f, e.delay);
        return true;
    case EventKind::TacticalNukeDetonate:
        ctx.audio.triggerDuck(1.0f, 0.50f, true, e.delay);
        ctx.audio.play(SoundId::TacticalNukeBlast, nullptr, 1.0f, 1.0f, e.delay);
        return true;
    case EventKind::CrownLost:
        if (ctx.ownSlot < 0 || e.player < 0 || e.player == ctx.ownSlot) {
            ctx.audio.play(SoundId::CrateTrollSting, nullptr, 0.88f, 0.92f, e.delay);
        }
        return true;
    case EventKind::DictatorChosen:
        if (ctx.ownSlot < 0 || e.player < 0 || e.player == ctx.ownSlot) {
            ctx.audio.play(SoundId::MenuClick, nullptr, 0.86f, 1.12f, e.delay);
        }
        return true;
    case EventKind::VexCannonShot:
        ctx.audio.play(SoundId::VexCannonShot, (ctx.ownSlot >= 0 && e.player != ctx.ownSlot) ? &e.pos : nullptr,
                       0.92f, ctx.pitch(0.05f), e.delay,
                       (ctx.ownSlot >= 0 && e.player != ctx.ownSlot) ? ctx.occluded(e.pos) : false);
        return true;
    // --- v4.0 Operation Fortress cues (economy, shop, loadout drop, sectors, fortification online, pads) ---
    case EventKind::FortressCash: {
        const bool isOwn = ctx.ownSlot < 0 || e.player < 0 || e.player == ctx.ownSlot;
        if (isOwn && e.value >= 100) {
            ctx.audio.play(SoundId::Medal, nullptr, 0.36f, e.value >= 350 ? 1.26f : 1.14f, e.delay);
        }
        return true;
    }
    case EventKind::FortressShop: {
        const bool isOwn = ctx.ownSlot < 0 || e.player < 0 || e.player == ctx.ownSlot;
        switch (e.value) {
        case FORTRESS_SHOP_EV_LOADOUT_DROP_CALL:
            ctx.audio.play(SoundId::RadioCrackle, isOwn ? nullptr : &e.pos, 0.70f, 1.02f, e.delay);
            ctx.audio.play(SoundId::CrateDeploy, &e.pos, 0.90f, 0.96f, e.delay + 0.06f, ctx.occluded(e.pos));
            break;
        case FORTRESS_SHOP_EV_OVERCLOCK:
            if (isOwn) ctx.audio.play(SoundId::UpgradeSelect, nullptr, 0.90f, 1.12f, e.delay);
            break;
        case FORTRESS_SHOP_EV_K9_PACK:
            ctx.audio.play(SoundId::K9DeployWhistle, isOwn ? nullptr : &e.pos, isOwn ? 0.88f : 0.65f, 1.04f, e.delay,
                           isOwn ? false : ctx.occluded(e.pos));
            break;
        case FORTRESS_SHOP_EV_INSTANT_KS:
            if (isOwn) ctx.audio.play(SoundId::ContractSuccess, nullptr, 0.86f, 1.12f, e.delay);
            break;
        case FORTRESS_SHOP_EV_EMERGENCY_REPAIR:
            ctx.audio.play(SoundId::PowerRestore, nullptr, 0.85f, 1.06f, e.delay);
            break;
        case FORTRESS_SHOP_EV_OVERCHARGE_WAVE:
            ctx.audio.play(SoundId::OverdriveActive, nullptr, 0.82f, 1.14f, e.delay);
            break;
        case FORTRESS_SHOP_EV_BREAK_READY:
            ctx.audio.play(SoundId::MenuClick, nullptr, 0.72f, 1.18f, e.delay);
            break;
        case FORTRESS_SHOP_EV_LOADOUT_APPLIED:
            if (isOwn) {
                ctx.audio.play(SoundId::WorkbenchClose, nullptr, 0.82f, 1.08f, e.delay);
                ctx.audio.play(SoundId::WeaponDraw, nullptr, 0.78f, 1.0f, e.delay + 0.05f);
            }
            break;
        default:
            if (isOwn) ctx.audio.play(SoundId::MenuClick, nullptr, 0.70f, 1.0f, e.delay);
            break;
        }
        return true;
    }
    case EventKind::FortressSector: {
        static TickCooldown sBaseAttackAlert;
        const int action = e.value & ~15;
        const int baseId = e.value & 15;
        switch (action) {
        case FORTRESS_SEC_EV_UNLOCKED:
            ctx.audio.play(SoundId::PowerRestore, &e.pos, 0.96f, 0.92f, e.delay, false);
            ctx.audio.play(SoundId::ContractSuccess, nullptr, 0.88f, 1.04f, e.delay + 0.08f);
            break;
        case FORTRESS_SEC_EV_BASE_ATTACK:
            if (sBaseAttackAlert.ready(tick, 180u)) {
                const float pitch = (baseId == FORTRESS_MAIN_BASE_ID) ? 0.90f : 1.04f;
                ctx.audio.play(SoundId::FortressUnderAttack, nullptr, 0.86f, pitch, e.delay);
                sBaseAttackAlert.mark(tick);
            }
            break;
        case FORTRESS_SEC_EV_BASE_DESTROYED: {
            const bool isMain = (baseId == FORTRESS_MAIN_BASE_ID);
            ctx.audio.triggerDuck(isMain ? 0.55f : 0.72f, isMain ? 0.90f : 0.55f, true, e.delay);
            ctx.audio.play(SoundId::FortressCollapse, &e.pos, 1.00f, isMain ? 0.78f : 0.94f, e.delay, false);
            ctx.audio.play(SoundId::FortressUnderAttack, nullptr, 0.94f, isMain ? 0.74f : 0.88f, e.delay + 0.06f);
            break;
        }
        case FORTRESS_SEC_EV_FLAWLESS_BONUS:
            ctx.audio.play(SoundId::ContractSuccess, nullptr, 0.84f, 1.10f, e.delay);
            break;
        case FORTRESS_SEC_EV_TOKEN_GRANTED:
            ctx.audio.play(SoundId::ContractStart, nullptr, 0.90f, 1.06f, e.delay);
            break;
        case FORTRESS_SEC_EV_VICTORY:
            ctx.audio.triggerDuck(0.65f, 0.80f, true, e.delay);
            ctx.audio.play(SoundId::PowerRestore, nullptr, 0.96f, 1.05f, e.delay);
            ctx.audio.play(SoundId::ContractSuccess, nullptr, 0.96f, 1.00f, e.delay + 0.12f);
            break;
        default:
            ctx.audio.play(SoundId::MenuClick, &e.pos, 0.78f, 1.10f, e.delay, ctx.occluded(e.pos));
            break;
        }
        return true;
    }
    case EventKind::FortressOnline:
        ctx.audio.triggerDuck(0.70f, 0.64f, true, e.delay);
        ctx.audio.play(SoundId::PowerRestore, nullptr, 0.96f, 1.0f, e.delay);
        ctx.audio.play(SoundId::ContractStart, nullptr, 0.88f, 1.08f, e.delay + 0.14f);
        return true;
    case EventKind::FortressPad: {
        static TickCooldown sUnderAttackAlert;
        const int action = (e.value >> 5) & 0x07;
        switch (action) {
        case FORTRESS_PAD_EV_BUILD:
            ctx.audio.play(SoundId::PlayerSentryDeploy, &e.pos, 0.92f, ctx.pitch(0.04f), e.delay, ctx.occluded(e.pos));
            break;
        case FORTRESS_PAD_EV_UPGRADE:
            ctx.audio.play(SoundId::UpgradeSelect, &e.pos, 0.88f, 1.08f, e.delay, ctx.occluded(e.pos));
            break;
        case FORTRESS_PAD_EV_REPAIR:
            ctx.audio.play(SoundId::WorkbenchOpen, &e.pos, 0.82f, 1.12f, e.delay, ctx.occluded(e.pos));
            break;
        case FORTRESS_PAD_EV_SELL:
            ctx.audio.play(SoundId::MenuClick, &e.pos, 0.76f, 0.88f, e.delay, ctx.occluded(e.pos));
            break;
        case FORTRESS_PAD_EV_COLLAPSE: {
            const bool nearPlayer = length(e.pos - ctx.listenerPos) < 16.0f;
            ctx.audio.play(SoundId::FortressCollapse, &e.pos, 1.00f, ctx.pitch(0.04f), e.delay,
                           nearPlayer ? false : ctx.occluded(e.pos));
            ctx.audio.play(SoundId::FortressUnderAttack, nullptr, 0.86f, 0.84f, e.delay + 0.06f);
            break;
        }
        case FORTRESS_PAD_EV_EMP:
            ctx.audio.play(SoundId::FortressEmpZap, &e.pos, 0.92f, ctx.pitch(0.05f), e.delay, ctx.occluded(e.pos));
            break;
        case FORTRESS_PAD_EV_UNDER_ATTACK:
            if (sUnderAttackAlert.ready(tick, 180u)) {
                ctx.audio.play(SoundId::FortressUnderAttack, nullptr, 0.78f, 1.0f, e.delay);
                sUnderAttackAlert.mark(tick);
            }
            break;
        default:
            break;
        }
        return true;
    }
    case EventKind::FortressTurretFire: {
        static std::array<TickCooldown, FORTRESS_PAD_COUNT> sPadFireCd{};
        const int padId = std::clamp(e.value & 0x1F, 0, FORTRESS_PAD_COUNT - 1);
        const auto kind = static_cast<StructureKind>((e.value >> 5) & 0x0F);
        const auto branch = static_cast<Tier3Branch>((e.value >> 9) & 0x03);
        TickCooldown& cd = sPadFireCd[static_cast<std::size_t>(padId)];
        const bool occ = ctx.occluded(e.pos);

        switch (kind) {
        case StructureKind::HeavyRailgun: {
            const float p = (branch == Tier3Branch::PathB ? 1.12f : 0.96f) * ctx.pitch(0.03f);
            ctx.audio.play(SoundId::FortressRailgun, &e.pos, 0.98f, p, e.delay, occ);
            break;
        }
        case StructureKind::SiegeHowitzer: {
            const float p = (branch == Tier3Branch::PathB ? 0.88f : 1.00f) * ctx.pitch(0.04f);
            ctx.audio.play(SoundId::FortressHowitzer, &e.pos, 1.00f, p, e.delay, occ);
            break;
        }
        case StructureKind::CiwsPhalanx:
            if (cd.ready(tick, 9u)) {
                const float p = (branch == Tier3Branch::PathA ? 1.08f : 0.94f) * ctx.pitch(0.04f);
                ctx.audio.play(SoundId::FortressCiws, &e.pos, 0.88f, p, e.delay, occ);
                cd.mark(tick);
            }
            break;
        case StructureKind::MlrsLauncher: {
            const float p = (branch == Tier3Branch::PathB ? 0.82f : 1.04f) * ctx.pitch(0.05f);
            ctx.audio.play(SoundId::FortressMlrs, &e.pos, 0.94f, p, e.delay, occ);
            break;
        }
        case StructureKind::HeliosLaser:
            if (cd.ready(tick, 14u)) {
                const float p = (branch == Tier3Branch::PathB ? 1.16f : 0.98f) * ctx.pitch(0.03f);
                ctx.audio.play(SoundId::FortressHelios, &e.pos, 0.86f, p, e.delay, occ);
                cd.mark(tick);
            }
            break;
        case StructureKind::TeslaCoil:
            ctx.audio.play(SoundId::FortressTesla, &e.pos, 0.88f, ctx.pitch(0.06f), e.delay, occ);
            if (branch == Tier3Branch::PathB) {
                ctx.audio.play(SoundId::FortressEmpZap, &e.pos, 0.68f, 1.12f * ctx.pitch(0.04f), e.delay + 0.02f, occ);
            }
            break;
        case StructureKind::TwinAutocannon:
            if (cd.ready(tick, 4u)) {
                const float p = (branch == Tier3Branch::PathB ? 0.84f : (branch == Tier3Branch::PathA ? 1.12f : 1.0f)) *
                                ctx.pitch(0.05f);
                ctx.audio.play(SoundId::FortressAutocannon, &e.pos, 0.80f, p, e.delay, occ);
                cd.mark(tick);
            }
            break;
        case StructureKind::SniperTurret: {
            const float p = (branch == Tier3Branch::PathB ? 0.82f : 1.04f) * ctx.pitch(0.04f);
            ctx.audio.play(SoundId::FortressSniper, &e.pos, 0.90f, p, e.delay, occ);
            break;
        }
        case StructureKind::FlakShotgunTurret: {
            const float p = (branch == Tier3Branch::PathB ? 0.88f : 1.02f) * ctx.pitch(0.05f);
            ctx.audio.play(SoundId::FortressFlak, &e.pos, 0.90f, p, e.delay, occ);
            break;
        }
        case StructureKind::InfernoThrower:
            if (cd.ready(tick, 12u)) {
                const float p = (branch == Tier3Branch::PathB ? 1.28f : 0.98f) * ctx.pitch(0.05f);
                ctx.audio.play(SoundId::PyroFlame, &e.pos, 0.82f, p, e.delay, occ);
                cd.mark(tick);
            }
            break;
        case StructureKind::SteelBarricade:
            if (cd.ready(tick, 10u)) {
                if (branch == Tier3Branch::PathB) {
                    ctx.audio.play(SoundId::FortressTesla, &e.pos, 0.78f, 1.12f * ctx.pitch(0.05f), e.delay, occ);
                } else {
                    ctx.audio.play(SoundId::FortressRailgun, &e.pos, 0.62f, 1.38f * ctx.pitch(0.05f), e.delay, occ);
                }
                cd.mark(tick);
            }
            break;
        case StructureKind::FloorTrap:
            if (cd.ready(tick, 18u)) {
                ctx.audio.play(branch == Tier3Branch::PathA ? SoundId::CryoBurst : SoundId::FireCrackle, &e.pos, 0.65f,
                               ctx.pitch(0.06f), e.delay, occ);
                cd.mark(tick);
            }
            break;
        case StructureKind::MineLaserBarrier:
            if (cd.ready(tick, 12u)) {
                ctx.audio.play(branch == Tier3Branch::PathA ? SoundId::FortressHelios : SoundId::ClaymoreClick, &e.pos,
                               0.78f, 1.15f * ctx.pitch(0.05f), e.delay, occ);
                cd.mark(tick);
            }
            break;
        case StructureKind::RepairSupportHub:
            if (cd.ready(tick, 30u)) {
                ctx.audio.play(SoundId::MedicHum, &e.pos, 0.50f, 1.06f, e.delay, occ);
                cd.mark(tick);
            }
            break;
        default:
            ctx.audio.play(SoundId::FortressAutocannon, &e.pos, 0.78f, ctx.pitch(0.06f), e.delay, occ);
            break;
        }
        return true;
    }
    default:
        return false;
    }
}

} // namespace milly
