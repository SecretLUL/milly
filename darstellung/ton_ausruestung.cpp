// Track A (Ausrüstung & RPG): Prozedurale Klänge & Ereignis-Auswertung für RPG-7, Molotov,
// Feuer, C4, Claymore, Stim-Spritze und Munitions-/Plattenkisten.
#include "darstellung/ton_extras.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace milly {

namespace {

constexpr double RATE = static_cast<double>(TON_EXTRA_RATE);
constexpr double ZWEI_PI = 6.28318530717958647692;

struct Rauschen {
    std::uint64_t z = 0xA4093822299F31D0ull;
    explicit Rauschen(std::uint64_t saat) : z(saat ? saat : 1ull) {}
    double naechstes() {
        z ^= z >> 12;
        z ^= z << 25;
        z ^= z >> 27;
        const std::uint64_t r = z * 0x2545F4914F6CDD1Dull;
        return static_cast<double>(r >> 40) / 8388608.0 - 1.0;
    }
};

struct Bandpass {
    double b0 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
    double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
    Bandpass(double hz, double q) {
        const double w0 = ZWEI_PI * std::clamp(hz, 20.0, 0.45 * RATE) / RATE;
        const double alpha = std::sin(w0) / (2.0 * std::max(q, 0.2));
        const double a0 = 1.0 + alpha;
        b0 = alpha / a0;
        b2 = -alpha / a0;
        a1 = (-2.0 * std::cos(w0)) / a0;
        a2 = (1.0 - alpha) / a0;
    }
    double verarbeite(double x) {
        const double y = b0 * x + b2 * x2 - a1 * y1 - a2 * y2;
        x2 = x1;
        x1 = x;
        y2 = y1;
        y1 = y;
        return y;
    }
};

double sinus(double hz, double t) {
    return std::sin(ZWEI_PI * hz * t);
}

} // namespace

bool erzeugeTrackKlangAusruestung(Klang klang, TonPcm& aus) {
    aus.kanaele = 1;
    aus.daten.clear();

    switch (klang) {
    case Klang::SchussRpg: {
        // Wuchtiger RPG-7-Abschuss: metallischer Ausstoß-Schlag + donnernder Raketen-Whoosh + Rohr-Resonanz.
        constexpr double DAUER = 0.96;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        Rauschen r(0x52504737ull);
        Bandpass bpWhoosh(520.0, 1.1);
        Bandpass bpZisch(2200.0, 0.9);
        Bandpass bpRohr(210.0, 4.5);
        double subPhase = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double ein = t < 0.003 ? t / 0.003 : 1.0;
            const double ausb = (DAUER - t) < 0.14 ? (DAUER - t) / 0.14 : 1.0;
            const double n0 = r.naechstes();

            // 1. Druckvoller Ausstoß-Impuls (Sub-Kick 140 -> 44 Hz)
            const double subHz = 44.0 + 96.0 * std::exp(-t * 24.0);
            subPhase += subHz / RATE;
            const double kick = 1.25 * std::exp(-t * 14.0) * std::sin(ZWEI_PI * subPhase);

            // 2. Metallisches Rohr-Ploppen (hohle Stahl-Resonanz)
            const double rohr = 0.65 * std::exp(-t * 19.0) * bpRohr.verarbeite(n0);

            // 3. Raketentriebwerk-Whoosh (steigt nach 18 ms kurz auf und rauscht satt ab)
            const double whooshHuelle = (1.0 - std::exp(-t * 42.0)) * std::exp(-t * 3.1);
            const double whoosh = 1.15 * whooshHuelle * bpWhoosh.verarbeite(n0) +
                                  0.52 * std::exp(-t * 4.4) * bpZisch.verarbeite(n0);

            // 4. Anfangs-Knall der Treibladung
            const double knall = 0.95 * std::exp(-t * 65.0) * n0;

            const double summe = kick + rohr + whoosh + knall;
            aus.daten[static_cast<std::size_t>(i)] = static_cast<float>(std::tanh(1.55 * summe) * ein * ausb);
        }
        normalisiere(aus.daten, 0.95f);
        return true;
    }
    case Klang::MolotovBruch: {
        // Klirrendes zerschellendes Glas + sofortiges Entflammen (Whoosh).
        constexpr double DAUER = 0.72;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        Rauschen r(0x4D4F4C4Full);
        Bandpass bpGlas(4600.0, 1.4);
        Bandpass bpFeuer(420.0, 0.9);
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double ein = t < 0.001 ? t / 0.001 : 1.0;
            const double ausb = (DAUER - t) < 0.10 ? (DAUER - t) / 0.10 : 1.0;
            const double n0 = r.naechstes();

            // Klirrende Glas-Scherben (mehrere kristalline Hochton-Partiale + gestaffelte Klicks)
            const double scherben =
                std::exp(-t * 28.0) * (0.42 * sinus(3180.0, t) + 0.36 * sinus(4520.0, t) + 0.30 * sinus(6140.0, t)) +
                (t > 0.025 ? std::exp(-(t - 0.025) * 34.0) * (0.28 * sinus(5120.0, t) + 0.24 * sinus(7280.0, t)) : 0.0) +
                (t > 0.060 ? std::exp(-(t - 0.060) * 26.0) * (0.20 * sinus(3940.0, t) + 0.18 * sinus(6680.0, t)) : 0.0);
            const double glasRausch = 1.05 * std::exp(-t * 42.0) * bpGlas.verarbeite(n0);

            // Entflammen (weicher, warmer Benzin-Whoosh ab 20 ms)
            const double u = std::max(t - 0.015, 0.0);
            const double feuer = 0.95 * (1.0 - std::exp(-u * 24.0)) * std::exp(-u * 4.2) * bpFeuer.verarbeite(n0);

            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.35 * (scherben + glasRausch + feuer)) * ein * ausb);
        }
        normalisiere(aus.daten, 0.90f);
        return true;
    }
    case Klang::FeuerKnistern: {
        // Warmes knisterndes Flammenfeld: tiefes Flackern + feine scharfe Glut-Knackser.
        constexpr double DAUER = 0.85;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        Rauschen r(0x46455545ull);
        Bandpass bpRumble(220.0, 0.8);
        Bandpass bpKnister(3200.0, 1.8);
        double lp = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double ein = t < 0.06 ? t / 0.06 : 1.0;
            const double ausb = (DAUER - t) < 0.12 ? (DAUER - t) / 0.12 : 1.0;
            const double n0 = r.naechstes();
            const double n1 = r.naechstes();

            const double flack = 0.72 + 0.28 * std::sin(ZWEI_PI * 6.5 * t);
            const double grund = 0.65 * flack * bpRumble.verarbeite(n0);
            const double impuls = std::fabs(n1) > 0.986 ? n1 * 4.2 : 0.0;
            lp = lp * 0.82 + impuls;
            const double knister = 0.85 * bpKnister.verarbeite(lp);
            aus.daten[static_cast<std::size_t>(i)] = static_cast<float>(std::tanh(1.25 * (grund + knister)) * ein * ausb);
        }
        normalisiere(aus.daten, 0.62f);
        return true;
    }
    case Klang::C4Kleben: {
        // Dumpfes Klatschen beim Festkleben + kurzes Bestätigungs-Piepen.
        constexpr double DAUER = 0.24;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        Rauschen r(0x43344B4Cull);
        Bandpass bpSlap(680.0, 1.2);
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double ein = t < 0.001 ? t / 0.001 : 1.0;
            const double ausb = (DAUER - t) < 0.02 ? (DAUER - t) / 0.02 : 1.0;
            const double slap = 1.15 * std::exp(-t * 58.0) * bpSlap.verarbeite(r.naechstes()) +
                                0.55 * std::exp(-t * 42.0) * sinus(130.0, t);
            const double piep = (t > 0.055 && t < 0.145) ? 0.36 * std::exp(-(t - 0.055) * 28.0) * sinus(1980.0, t) : 0.0;
            aus.daten[static_cast<std::size_t>(i)] = static_cast<float>(std::tanh(1.30 * (slap + piep)) * ein * ausb);
        }
        normalisiere(aus.daten, 0.86f);
        return true;
    }
    case Klang::C4Zuender: {
        // Taktischer Clacker-Doppelklick + scharfes Fernzünder-Signal.
        constexpr double DAUER = 0.22;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        Rauschen r(0x43345A55ull);
        Bandpass bpKlick(2800.0, 2.5);
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double n0 = r.naechstes();
            const double k1 = 1.10 * std::exp(-t * 240.0) * bpKlick.verarbeite(n0);
            const double k2 = t > 0.032 ? 0.90 * std::exp(-(t - 0.032) * 260.0) * bpKlick.verarbeite(n0) : 0.0;
            const double piep = t > 0.045 ? 0.52 * std::exp(-(t - 0.045) * 22.0) * (sinus(2450.0, t) + 0.35 * sinus(3675.0, t)) : 0.0;
            const double ausb = (DAUER - t) < 0.015 ? (DAUER - t) / 0.015 : 1.0;
            aus.daten[static_cast<std::size_t>(i)] = static_cast<float>(std::tanh(1.35 * (k1 + k2 + piep)) * ausb);
        }
        normalisiere(aus.daten, 0.88f);
        return true;
    }
    case Klang::ClaymoreStellen: {
        // Metallbeine aufklappen + Boden-Aufsetzen + scharf schalten.
        constexpr double DAUER = 0.36;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        Rauschen r(0x434C4159ull);
        Bandpass bpMetall(2100.0, 3.0);
        Bandpass bpBoden(240.0, 1.0);
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double n0 = r.naechstes();
            const double klick = 0.80 * std::exp(-t * 95.0) * bpMetall.verarbeite(n0);
            const double thud = t > 0.065 ? 1.05 * std::exp(-(t - 0.065) * 28.0) *
                                                (bpBoden.verarbeite(n0) + 0.55 * sinus(98.0, t - 0.065))
                                          : 0.0;
            const double arm = t > 0.17 ? 0.35 * std::exp(-(t - 0.17) * 18.0) * sinus(1320.0, t) : 0.0;
            const double ausb = (DAUER - t) < 0.03 ? (DAUER - t) / 0.03 : 1.0;
            aus.daten[static_cast<std::size_t>(i)] = static_cast<float>(std::tanh(1.25 * (klick + thud + arm)) * ausb);
        }
        normalisiere(aus.daten, 0.85f);
        return true;
    }
    case Klang::ClaymoreKlick: {
        // Scharfes Auslöse-Klicken + dringender Doppelpiep direkt vor der Detonation.
        constexpr double DAUER = 0.16;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        Rauschen r(0x434D4B4Cull);
        Bandpass bpKlick(3600.0, 2.8);
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double klick = 1.00 * std::exp(-t * 280.0) * bpKlick.verarbeite(r.naechstes());
            const double p1 = (t >= 0.015 && t < 0.065) ? 0.65 * sinus(2950.0, t) : 0.0;
            const double p2 = (t >= 0.085 && t < 0.145) ? 0.78 * sinus(3420.0, t) : 0.0;
            const double ausb = (DAUER - t) < 0.012 ? (DAUER - t) / 0.012 : 1.0;
            aus.daten[static_cast<std::size_t>(i)] = static_cast<float>(std::tanh(1.40 * (klick + p1 + p2)) * ausb);
        }
        normalisiere(aus.daten, 0.92f);
        return true;
    }
    case Klang::StimInjektion: {
        // Auto-Injektor-Federklick + knackiges Druckluft-Zischen + belebender Adrenalin-Impuls.
        constexpr double DAUER = 0.48;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        Rauschen r(0x5354494Dull);
        Bandpass bpKlick(3100.0, 2.4);
        Bandpass bpZisch(5200.0, 1.1);
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double ein = t < 0.0015 ? t / 0.0015 : 1.0;
            const double ausb = (DAUER - t) < 0.06 ? (DAUER - t) / 0.06 : 1.0;
            const double n0 = r.naechstes();
            const double schnapp = 1.05 * std::exp(-t * 160.0) * bpKlick.verarbeite(n0);
            const double u = std::max(t - 0.020, 0.0);
            const double zisch = t > 0.020 ? 0.88 * (1.0 - std::exp(-u * 55.0)) * std::exp(-u * 7.8) * bpZisch.verarbeite(n0) : 0.0;
            const double adrenalin = t > 0.040 ? 0.28 * std::exp(-(t - 0.040) * 6.5) *
                                                     (sinus(523.25, t) + 0.55 * sinus(783.99, t) + 0.35 * sinus(1046.5, t))
                                               : 0.0;
            aus.daten[static_cast<std::size_t>(i)] = static_cast<float>(std::tanh(1.25 * (schnapp + zisch + adrenalin)) * ein * ausb);
        }
        normalisiere(aus.daten, 0.86f);
        return true;
    }
    case Klang::KisteAufstellen: {
        // Schweres taktisches Absetzen einer Stahl-/Polymer-Kiste + Einrasten der Verschlüsse.
        constexpr double DAUER = 0.42;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        Rauschen r(0x4B495354ull);
        Bandpass bpStahl(980.0, 2.2);
        Bandpass bpDumpf(165.0, 0.9);
        double subPhase = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double ein = t < 0.002 ? t / 0.002 : 1.0;
            const double ausb = (DAUER - t) < 0.05 ? (DAUER - t) / 0.05 : 1.0;
            const double n0 = r.naechstes();

            const double subHz = 52.0 + 68.0 * std::exp(-t * 22.0);
            subPhase += subHz / RATE;
            const double thud = 1.15 * std::exp(-t * 16.0) * std::sin(ZWEI_PI * subPhase) +
                                0.72 * std::exp(-t * 24.0) * bpDumpf.verarbeite(n0);
            const double klack = t > 0.075 ? 0.70 * std::exp(-(t - 0.075) * 42.0) * bpStahl.verarbeite(n0) : 0.0;
            const double riegel = t > 0.155 ? 0.48 * std::exp(-(t - 0.155) * 55.0) * bpStahl.verarbeite(n0) : 0.0;
            aus.daten[static_cast<std::size_t>(i)] = static_cast<float>(std::tanh(1.35 * (thud + klack + riegel)) * ein * ausb);
        }
        normalisiere(aus.daten, 0.90f);
        return true;
    }
    default:
        return false;
    }
}

bool spieleTrackEreignisAusruestung(const Ereignis& e, const TonEreignisKontext& ctx) {
    const bool eigener = ctx.eigenerPlatz < 0 || e.spieler == ctx.eigenerPlatz;
    switch (e.art) {
    case EreignisArt::MolotovBruch:
        ctx.ton.spiele(Klang::MolotovBruch, &e.ort, 0.96f, ctx.tonhoehe(0.06f), e.verzoegerung, ctx.verdeckt(e.ort));
        ctx.ton.spiele(Klang::FeuerKnistern, &e.ort, 0.72f, ctx.tonhoehe(0.08f), e.verzoegerung + 0.12f,
                       ctx.verdeckt(e.ort));
        return true;
    case EreignisArt::C4Klebt:
        ctx.ton.spiele(Klang::C4Kleben, &e.ort, 0.92f, ctx.tonhoehe(0.05f), e.verzoegerung, ctx.verdeckt(e.ort));
        return true;
    case EreignisArt::C4Zuenden:
        ctx.ton.spiele(Klang::C4Zuender, eigener ? nullptr : &e.ort, 0.95f, ctx.tonhoehe(0.04f), e.verzoegerung,
                       !eigener && ctx.verdeckt(e.ort));
        return true;
    case EreignisArt::ClaymorePlatz:
        ctx.ton.spiele(Klang::ClaymoreStellen, &e.ort, 0.90f, ctx.tonhoehe(0.05f), e.verzoegerung, ctx.verdeckt(e.ort));
        return true;
    case EreignisArt::ClaymoreAusloesen:
        ctx.ton.spiele(Klang::ClaymoreKlick, &e.ort, 1.0f, ctx.tonhoehe(0.03f), e.verzoegerung, ctx.verdeckt(e.ort));
        return true;
    case EreignisArt::StimNutzen:
        ctx.ton.spiele(Klang::StimInjektion, eigener ? nullptr : &e.ort, 0.94f, ctx.tonhoehe(0.04f), e.verzoegerung,
                       !eigener && ctx.verdeckt(e.ort));
        return true;
    case EreignisArt::FeldKistePlatz:
        ctx.ton.spiele(Klang::KisteAufstellen, &e.ort, 0.94f, ctx.tonhoehe(0.05f), e.verzoegerung, ctx.verdeckt(e.ort));
        return true;
    case EreignisArt::FeldKisteNutzen:
        ctx.ton.spiele(Klang::Aufheben, eigener ? nullptr : &e.ort, 0.96f, e.wert == 1 ? 0.92f : 1.06f, e.verzoegerung,
                       !eigener && ctx.verdeckt(e.ort));
        return true;
    case EreignisArt::RaketeAbschuss:
        // SchussRpg wird für eigene/Mitspieler-Schüsse bereits über EreignisArt::Schuss (WaffenKlasse::Rpg) ausgelöst.
        return true;
    default:
        return false;
    }
}

} // namespace milly
