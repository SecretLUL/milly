// Prozedurale Klang-Synthese & Schuss-Formung ohne miniaudio-Abhängigkeit (aus client/audio.cpp ausgelagert).
#include "client/audio_synth.h"
#include "client/audio_extras.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <utility>

namespace milly {

namespace {

constexpr int RATE = TON_RATE;
constexpr double ZWEI_PI = 6.283185307179586;

// --- Im Code erzeugte Töne (samt alter M5a-Töne für den Vergleich in der Klangprobe) ---

struct Rauschen {
    unsigned int zustand = 12345u;
    float naechstes() {
        zustand = zustand * 1664525u + 1013904223u;
        return static_cast<float>((zustand >> 8) & 0xFFFFu) / 32768.0f - 1.0f;
    }
};

// Unbedingt stabiler Trapez-Bandpass (Cytomic ZDF SVF) für scharfe Keramik-/UI-Transienten.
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
    double verarbeite(double v0) {
        const double v3 = v0 - ic2eq;
        const double v1 = a1 * ic1eq + a2 * v3;
        const double v2 = ic2eq + a2 * ic1eq + a3 * v3;
        ic1eq = 2.0 * v1 - ic1eq;
        ic2eq = 2.0 * v2 - ic2eq;
        return v1 * k; // 0 dB Spitzenverstärkung bei Resonanzfrequenz
    }
};

Aufnahme erzeuge(double dauer, const std::function<double(double)>& welle) {
    Aufnahme a;
    const int laenge = static_cast<int>(dauer * RATE);
    a.daten.resize(static_cast<std::size_t>(laenge));
    for (int i = 0; i < laenge; ++i) {
        const double t = static_cast<double>(i) / RATE;
        const double anstieg = t < 0.002 ? t / 0.002 : 1.0;
        const double ende = (dauer - t) < 0.004 ? (dauer - t) / 0.004 : 1.0;
        a.daten[static_cast<std::size_t>(i)] = static_cast<float>(welle(t) * anstieg * ende);
    }
    return a;
}

} // namespace

Aufnahme erzeugeKlang(Klang klang) {
    auto sinus = [](double hertz, double t) { return std::sin(ZWEI_PI * hertz * t); };
    Rauschen rauschen;
    switch (klang) {
    case Klang::Testton:
        return erzeuge(0.45, [&](double t) { return 0.55 * std::exp(-t * 9.0) * (sinus(880, t) + 0.35 * sinus(1760, t)); });
    case Klang::Hitmarker:
    case Klang::AltHitmarker:
        return erzeuge(0.055, [&](double t) {
            return 0.7 * std::exp(-t * 85.0) * (sinus(1900, t) + 0.5 * sinus(3100, t)) + 0.25 * std::exp(-t * 400.0) * rauschen.naechstes();
        });
    case Klang::Kopfschuss:
    case Klang::AltKopfschuss:
        return erzeuge(0.28, [&](double t) {
            return 0.6 * std::exp(-t * 16.0) * (sinus(2350, t) + 0.6 * sinus(3525, t) + 0.3 * sinus(4700, t));
        });
    case Klang::Kill:
    case Klang::AltKill:
        return erzeuge(0.36, [&](double t) {
            const double tief = std::exp(-t * 22.0) * sinus(190, t);
            const double hell = t > 0.045 ? std::exp(-(t - 0.045) * 11.0) * (sinus(1320, t) + 0.5 * sinus(1980, t)) : 0.0;
            return 0.75 * tief + 0.45 * hell;
        });
    case Klang::LeerKlick:
        return erzeuge(0.05, [&](double t) {
            return 0.6 * std::exp(-t * 160.0) * rauschen.naechstes() + 0.4 * std::exp(-t * 90.0) * sinus(2600, t);
        });
    case Klang::Tod:
        return erzeuge(0.9, [&](double t) { return 0.6 * std::exp(-t * 3.0) * sinus(140.0 - 60.0 * t, t); });
    case Klang::GranatAbschuss:
        return erzeuge(0.32, [&](double t) {
            return 0.85 * std::exp(-t * 15.0) * sinus(170.0 - 190.0 * t, t) + 0.30 * std::exp(-t * 70.0) * rauschen.naechstes();
        });
    case Klang::SchussGranatwerfer: {
        double tief = 0.0;
        return erzeuge(0.40, [&, tief](double t) mutable {
            const double r = rauschen.naechstes();
            tief += 0.14 * (r - tief);
            // Satter 40mm-Rohr-Thoomp + trockener Trommel-Schlag
            const double rohr = 0.92 * std::exp(-t * 11.5) * sinus(142.0 - 155.0 * std::min(t, 0.25), t);
            const double sub = 0.55 * std::exp(-t * 9.0) * sinus(68.0 - 30.0 * t, t);
            const double klick = 0.38 * std::exp(-t * 180.0) * sinus(1850.0, t);
            const double druck = 0.85 * std::exp(-t * 28.0) * tief;
            return std::tanh(1.25 * (rohr + sub + klick + druck));
        });
    }
    case Klang::Explosion: {
        double tief = 0.0, mittel = 0.0;
        return erzeuge(1.6, [&, tief, mittel](double t) mutable {
            const double r = rauschen.naechstes();
            tief += 0.035 * (r - tief);
            mittel += 0.25 * (r - mittel);
            const double knall = 0.9 * std::exp(-t * 28.0) * mittel;
            const double grollen = 3.2 * std::exp(-t * 3.4) * tief;
            const double druck = 0.8 * std::exp(-t * 6.0) * sinus(62.0 - 22.0 * t, t);
            return std::tanh(1.4 * (knall + grollen + druck));
        });
    }
    case Klang::Umschalten:
        return erzeuge(0.045, [&](double t) {
            return 0.5 * std::exp(-t * 220.0) * rauschen.naechstes() + 0.5 * std::exp(-t * 130.0) * sinus(3400, t);
        });
    case Klang::Wurf: {
        double tief = 0.0;
        return erzeuge(0.28, [&, tief](double t) mutable {
            tief += 0.18 * (rauschen.naechstes() - tief);
            const double huelle = std::sin(3.14159 * std::min(t / 0.28, 1.0));
            return 1.6 * huelle * huelle * tief;
        });
    }
    case Klang::Pfeifen:
        return erzeuge(3.2, [&](double t) {
            return 0.30 * std::exp(-t * 0.9) * (sinus(3550, t) + 0.25 * sinus(3570, t));
        });
    case Klang::RauchZischen: {
        double hell = 0.0;
        return erzeuge(2.6, [&, hell](double t) mutable {
            const double r = rauschen.naechstes();
            hell += 0.55 * (r - hell);
            const double huelle = std::min(t / 0.05, 1.0) * std::exp(-t * 0.7);
            return 0.45 * huelle * (r - hell);
        });
    }
    case Klang::WelleStart:
        return erzeuge(1.1, [&](double t) {
            const double eins = t < 0.45 ? std::exp(-t * 3.0) : 0.0;
            const double zwei = t > 0.5 ? std::exp(-(t - 0.5) * 3.0) : 0.0;
            return 0.5 * (eins * (sinus(196, t) + 0.5 * sinus(392, t)) + zwei * (sinus(147, t) + 0.5 * sinus(294, t)));
        });
    case Klang::WelleEnde:
        return erzeuge(1.0, [&](double t) {
            const double a = std::exp(-t * 4.0) * sinus(523, t);
            const double b = t > 0.12 ? std::exp(-(t - 0.12) * 4.0) * sinus(659, t) : 0.0;
            const double c = t > 0.24 ? std::exp(-(t - 0.24) * 3.0) * sinus(784, t) : 0.0;
            return 0.35 * (a + b + c);
        });
    case Klang::KopfschussKill:
    case Klang::AltKopfschussKill: {
        // Satter Sub-Bass-Punch + rasiermesserscharfer Crack + klarer metallischer Nachklang.
        Bandpass bpCrack(3200.0, 1.5);
        return erzeuge(0.56, [&, bpCrack](double t) mutable {
            const double sub = 1.05 * std::exp(-t * 14.0) * std::sin(ZWEI_PI * (72.0 * t - 36.0 * t * t));
            const double brust = 0.45 * std::exp(-t * 24.0) * sinus(155.0 - 45.0 * t, t);
            const double knack = 0.55 * std::exp(-t * 240.0) * bpCrack.verarbeite(rauschen.naechstes());
            const double metall = t > 0.022
                                      ? std::exp(-(t - 0.022) * 10.5) *
                                            (sinus(1520, t) + 0.60 * sinus(2280, t) + 0.35 * sinus(3800, t))
                                      : 0.0;
            return std::tanh(1.35 * (0.85 * sub + brust + knack)) * 0.68 + 0.28 * metall;
        });
    }
    case Klang::Serie:
    case Klang::AltSerie:
        return erzeuge(0.55, [&](double t) {
            const double a = std::exp(-t * 7.0) * (sinus(659, t) + 0.4 * sinus(1318, t) + 0.15 * sinus(1977, t));
            const double b = t > 0.075 ? std::exp(-(t - 0.075) * 6.0) * (sinus(880, t) + 0.4 * sinus(1760, t) + 0.15 * sinus(2640, t))
                                       : 0.0;
            return 0.42 * (a + b);
        });
    case Klang::Medaille:
    case Klang::AltMedaille:
        return erzeuge(0.5, [&](double t) {
            const double schwebung = 1.0 + 0.004 * std::sin(ZWEI_PI * 6.0 * t);
            const double a = std::exp(-t * 10.0) * (sinus(1568 * schwebung, t) + 0.5 * sinus(2349, t));
            const double b = t > 0.06 ? std::exp(-(t - 0.06) * 8.0) * (sinus(2093 * schwebung, t) + 0.4 * sinus(3136, t)) : 0.0;
            return 0.35 * (a + b);
        });
    case Klang::Herzschlag:
    case Klang::AltHerzschlag:
        return erzeuge(0.5, [&](double t) {
            auto schlag = [&](double s, double staerke) {
                if (s < 0.0) return 0.0;
                const double huelle = std::exp(-s * 26.0) * std::min(s / 0.006, 1.0);
                return staerke * huelle * (sinus(52, s) + 0.45 * sinus(104, s) + 0.12 * sinus(156, s));
            };
            return 0.9 * (schlag(t, 1.0) + schlag(t - 0.21, 0.75));
        });
    case Klang::Entdeckt:
        return erzeuge(0.18, [&](double t) {
            const double eins = std::exp(-t * 60.0) * sinus(1400, t);
            const double zwei = t > 0.09 ? std::exp(-(t - 0.09) * 60.0) * sinus(1700, t) : 0.0;
            return 0.5 * (eins + zwei);
        });
    case Klang::BomberSchrei: {
        // Synthetischer Kampf-Schrei („AAAAAAAA!“): raue Stimmband-Welle mit „A“-Formanten & Vibrato.
        // Wird automatisch ersetzt, sobald assets/sounds/bomber_scream.wav (oder _1.wav / .ogg) vorliegt!
        double f1 = 0.0, f2 = 0.0, phase = 0.0;
        return erzeuge(1.35, [&, f1, f2, phase](double t) mutable {
            const double env = std::min(t / 0.06, 1.0) * std::min((1.35 - t) / 0.14, 1.0);
            const double freq = 260.0 + 135.0 * std::sin(std::min(t / 0.9, 1.0) * 1.6) + 14.0 * std::sin(ZWEI_PI * 7.2 * t);
            phase += freq / RATE;
            const double saw = 2.0 * (phase - std::floor(phase)) - 1.0;
            const double stimme = saw + 0.35 * rauschen.naechstes();
            // Zwei einfache Resonanz-Bänder für Vokal „A“ (ca. 780 Hz und 1240 Hz)
            const double a = std::sin(ZWEI_PI * 780.0 * t) * 0.45 + std::sin(ZWEI_PI * 1240.0 * t) * 0.30;
            f1 += 0.12 * (stimme * (0.55 + 0.45 * a) - f1);
            f2 += 0.28 * (stimme - f2);
            return 0.78 * env * std::tanh(2.1 * (0.65 * f1 + 0.35 * (f2 - f1)));
        });
    }
    case Klang::BomberRuf: {
        // Synthetischer 3-Silben-Kampfruf („FOR OUR LEADER!“ Kadenz).
        // Wird automatisch ersetzt, sobald assets/sounds/bomber_call.wav (oder _1.wav / .ogg) vorliegt!
        double lp = 0.0, phase = 0.0;
        return erzeuge(1.10, [&, lp, phase](double t) mutable {
            auto silbe = [&](double start, double dauer, double f0, double f1) {
                if (t < start || t > start + dauer) return 0.0;
                const double u = (t - start) / dauer;
                const double env = std::sin(3.14159265 * u);
                const double freq = f0 + (f1 - f0) * u;
                phase += freq / RATE;
                const double saw = 2.0 * (phase - std::floor(phase)) - 1.0;
                return env * (saw + 0.30 * rauschen.naechstes());
            };
            const double roh = silbe(0.02, 0.20, 210.0, 250.0) + silbe(0.26, 0.18, 225.0, 270.0) +
                               silbe(0.48, 0.24, 310.0, 285.0) + silbe(0.74, 0.30, 270.0, 220.0);
            lp += 0.18 * (roh - lp);
            return 0.78 * std::tanh(2.0 * lp);
        });
    }
    case Klang::BomberPiep:
        // Drei schnelle, steigende C4-Zünder-Pieptöne (0,42 s bis zur Detonation)
        return erzeuge(0.42, [&](double t) {
            auto piep = [&](double start, double hz) {
                const double u = t - start;
                if (u < 0.0 || u > 0.075) return 0.0;
                const double env = std::min(u / 0.004, 1.0) * std::min((0.075 - u) / 0.008, 1.0);
                return env * (0.75 * sinus(hz, u) + 0.25 * sinus(hz * 2.0, u));
            };
            return 0.85 * (piep(0.00, 2750.0) + piep(0.13, 3050.0) + piep(0.26, 3450.0));
        });
    case Klang::SchussArmbrust: {
        // Straffes Sehnen-Surren + mechanischer Auslöseklick + leises Bolzen-Zischen (komplett lautlos für Gegner).
        double zisch = 0.0;
        return erzeuge(0.24, [&, zisch](double t) mutable {
            const double r = rauschen.naechstes();
            zisch += 0.35 * (r - zisch);
            const double klick = 0.36 * std::exp(-t * 220.0) * sinus(2600.0, t);
            const double sehne = 0.42 * std::exp(-t * 22.0) * (sinus(215.0 + 45.0 * std::exp(-t * 40.0), t) +
                                                               0.45 * sinus(430.0, t));
            const double zug = 0.28 * std::exp(-t * 18.0) * (r - zisch);
            return klick + sehne + zug;
        });
    }
    case Klang::JuggernautSchritt: {
        // Tiefer seismischer Boden-Stampf + schwerer Stahlplatten-Klank + kurzer Hydraulik-Nachhall.
        double lp = 0.0, bp = 0.0;
        return erzeuge(0.42, [&, lp, bp](double t) mutable {
            const double r = rauschen.naechstes();
            lp += 0.06 * (r - lp);
            bp += 0.22 * (r - bp);
            // Seismischer Sub-Bass-Schlag (46 Hz -> 25 Hz)
            const double sub = 1.15 * std::exp(-t * 9.5) * std::sin(ZWEI_PI * (46.0 * t - 26.0 * t * t));
            // Schwerer Stahlstiefel-Aufprall + hallender Metallklang
            const double metall =
                std::exp(-t * 16.0) * (0.42 * sinus(178.0, t) + 0.30 * sinus(312.0, t) + 0.20 * sinus(548.0, t) + 0.12 * sinus(890.0, t));
            // Knirschender Beton + schweres Panzerungs-Rasseln
            const double knirsch = 0.70 * std::exp(-t * 28.0) * lp + 0.28 * std::exp(-t * 18.0) * (bp - lp);
            // Nachschwingendes Servo-Klacken nach 45 ms
            const double nach = t > 0.045 ? 0.32 * std::exp(-(t - 0.045) * 26.0) * (sinus(240.0, t) + 0.45 * sinus(610.0, t)) : 0.0;
            return 0.86 * std::tanh(1.35 * (sub + metall + knirsch + nach));
        });
    }
    case Klang::JuggernautAnlauf: {
        // Unverwechselbares Warnsignal + beschleunigendes Rotary-Minigun-Hochdrehen (0,72 s).
        double motorPhase = 0.0, klickPhase = 0.0, lp = 0.0;
        return erzeuge(0.72, [&, motorPhase, klickPhase, lp](double t) mutable {
            const double u = std::clamp(t / 0.72, 0.0, 1.0);
            const double r = rauschen.naechstes();
            lp += 0.18 * (r - lp);
            // 1. Tiefer, bedrohlicher Industrie-Warnstoß zu Beginn (0..0,40 s)
            const double hornEnv = std::min(t / 0.03, 1.0) * std::exp(-std::max(t - 0.12, 0.0) * 6.5);
            const double horn =
                hornEnv * (0.55 * sinus(78.0, t) + 0.45 * sinus(82.5, t) + 0.32 * sinus(156.0, t) + 0.22 * sinus(234.0, t));
            // 2. Elektrischer Rotary-Antrieb: pfeift bedrohlich hoch von 135 Hz auf 660 Hz
            const double motorHz = 135.0 + 525.0 * u * u;
            motorPhase += motorHz / RATE;
            const double saw = 2.0 * (motorPhase - std::floor(motorPhase)) - 1.0;
            const double motorEnv = std::min(t / 0.05, 1.0) * (0.45 + 0.55 * u);
            const double motor = motorEnv * (0.42 * std::sin(ZWEI_PI * motorPhase) + 0.22 * saw);
            // 3. Beschleunigendes mechanisches Lauf-Rattern (10 Hz -> 42 Hz)
            const double klickHz = 10.0 + 32.0 * u * u;
            klickPhase += klickHz / RATE;
            const double fr = klickPhase - std::floor(klickPhase);
            const double rattern = (fr < 0.18 ? std::exp(-fr * 22.0) : 0.0) * (0.35 + 0.45 * u) *
                                   (0.65 * sinus(1250.0 + 700.0 * u, t) + 0.35 * (r - lp));
            return 0.84 * std::tanh(1.45 * (horn + motor + rattern));
        });
    }
    case Klang::JuggernautHorn: {
        // Tiefes, Gänsehaut erzeugendes Boss-Kriegshorn beim Auftauchen / ersten Sichtkontakt (1,35 s).
        double lp = 0.0;
        return erzeuge(1.35, [&, lp](double t) mutable {
            const double r = rauschen.naechstes();
            lp += 0.05 * (r - lp);
            const double env = std::min(t / 0.10, 1.0) * std::exp(-std::max(t - 0.55, 0.0) * 2.6);
            // Leichter bedrohlicher Abfall der Grundfrequenz + düstere Halbton-/Tritonus-Reibung
            const double f0 = 56.0 - 4.5 * std::min(t / 1.35, 1.0);
            const double grund = 0.85 * sinus(f0, t) + 0.60 * sinus(f0 * 2.0, t) + 0.42 * sinus(f0 * 2.06, t) +
                                 0.35 * sinus(f0 * 3.0, t) + 0.22 * sinus(f0 * 4.01, t);
            const double blech = 0.24 * sinus(f0 * 5.0, t) * (0.7 + 0.3 * sinus(6.5, t));
            return 0.86 * env * std::tanh(1.85 * (grund + blech + 0.30 * lp));
        });
    }
    case Klang::JuggernautSchuss: {
        // Wuchtiger, dröhnender Rotary-Minigun-Schussdruck mit metallischem Lauf-Klack.
        double lp = 0.0;
        return erzeuge(0.19, [&, lp](double t) mutable {
            const double r = rauschen.naechstes();
            lp += 0.16 * (r - lp);
            const double punch = 1.05 * std::exp(-t * 24.0) * std::sin(ZWEI_PI * (78.0 * t - 42.0 * t * t));
            const double rohr = 0.52 * std::exp(-t * 36.0) * sinus(195.0, t);
            const double knall = 0.85 * std::exp(-t * 48.0) * lp + 0.45 * std::exp(-t * 140.0) * (r - lp);
            const double klack = 0.26 * std::exp(-t * 110.0) * sinus(1620.0, t);
            return 0.84 * std::tanh(1.40 * (punch + rohr + knall + klack));
        });
    }
    case Klang::PanzerungBruch: {
        // Unverwechselbarer Plattenbruch („alle Platten gebrochen“):
        // 1) rasiermesserscharfer Keramik-/Verbundstoff-CRACK-Transient (2–6,5 kHz),
        // 2) satter Tiefmitten-Brustschlag (~140–230 Hz),
        // 3) 4 gestaffelte spröde Splitter-Brüche (24/56/96/146 ms) + feines Scherben-Knistern,
        // 4) kurzer metallisch-keramischer Nachklang, der sich klar durch Schüsse & Explosionen schneidet.
        Aufnahme a;
        constexpr double DAUER = 0.54;
        const int laenge = static_cast<int>(DAUER * RATE);
        a.daten.resize(static_cast<std::size_t>(laenge));

        Bandpass bpSnap(3600.0, 1.3);
        Bandpass bpShatter(5600.0, 1.6);
        Bandpass bpCrunch(1750.0, 1.2);
        Bandpass bpDebris(4500.0, 2.2);
        Rauschen debrisRauschen{987654321u};
        double thudPhase = 0.0, subPhase = 0.0, hollowPhase = 0.0;
        double splitterRest = 0.0;
        float spitze = 0.0f;

        for (int i = 0; i < laenge; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double anstieg = t < 0.0004 ? t / 0.0004 : 1.0;
            const double ende = (DAUER - t) < 0.025 ? (DAUER - t) / 0.025 : 1.0;

            const double r = rauschen.naechstes();
            const double rDebris = debrisRauschen.naechstes();
            const double sSnap = bpSnap.verarbeite(r);
            const double sShatter = bpShatter.verarbeite(r);
            const double sCrunch = bpCrunch.verarbeite(r);

            // 1. Rasiermesserscharfer Haupt-CRACK-Transient (0..28 ms)
            const double crackSnap = std::exp(-t * 145.0) * (1.45 * sSnap + 1.25 * sShatter + 0.55 * r);
            const double microClick =
                std::exp(-t * 520.0) * (0.90 * sinus(4200.0, t) + 0.65 * sinus(2650.0, t) + 0.80 * r);
            const double crunchBody = std::exp(-t * 48.0) * 1.15 * sCrunch;

            // 2. Satter Tiefmitten-Brustschlag (integrierte Phase: 230 -> 115 Hz & 150 -> 78 Hz)
            const double thudHz = 115.0 + 115.0 * std::exp(-t * 38.0);
            thudPhase += thudHz / RATE;
            const double thud = 1.08 * std::exp(-t * 22.0) * std::sin(ZWEI_PI * thudPhase);

            const double subHz = 78.0 + 72.0 * std::exp(-t * 24.0);
            subPhase += subHz / RATE;
            const double sub = 0.56 * std::exp(-t * 14.0) * std::sin(ZWEI_PI * subPhase);

            // 3. Gestaffelte spröde Keramik-Splitter-Kaskade (24, 56, 96, 146 ms)
            auto bruch = [&](double start, double abfall, double f1, double f2, double f3, double gewicht) {
                const double u = t - start;
                if (u < 0.0) return 0.0;
                const double on = u < 0.0006 ? u / 0.0006 : 1.0;
                const double krach = std::exp(-u * abfall * 1.35) * (0.95 * sShatter + 0.80 * sSnap);
                const double scherbe =
                    std::exp(-u * abfall) * (0.42 * sinus(f1, u) + 0.34 * sinus(f2, u) + 0.24 * sinus(f3, u));
                return gewicht * on * (krach + scherbe);
            };
            const double kaskade = bruch(0.024, 92.0, 2920.0, 4410.0, 6180.0, 0.88) +
                                   bruch(0.056, 68.0, 2240.0, 3580.0, 5340.0, 0.96) +
                                   bruch(0.096, 54.0, 3180.0, 4890.0, 6720.0, 0.72) +
                                   bruch(0.146, 42.0, 2680.0, 4120.0, 5880.0, 0.44);

            // Feine vereinzelte Keramik-Splitter (körnige Mikrorisse zwischen 12 und 320 ms)
            const double impuls = (t > 0.012 && t < 0.34 && std::fabs(rDebris) > 0.965) ? rDebris * 3.2 : 0.0;
            splitterRest = splitterRest * 0.92 + impuls;
            const double splitter =
                t > 0.012 ? std::exp(-(t - 0.012) * 11.5) * 0.65 * bpDebris.verarbeite(splitterRest) : 0.0;

            // 4. Kurzer metallisch-keramischer Nachklang + „Panzerung weg“-Abfall
            const double ring = 0.34 * std::exp(-t * 15.0) * sinus(1640.0, t) +
                                0.28 * std::exp(-t * 18.0) * sinus(2510.0, t) +
                                0.22 * std::exp(-t * 22.0) * sinus(3820.0, t) +
                                0.14 * std::exp(-t * 28.0) * sinus(5460.0, t);
            double hohl = 0.0;
            if (t > 0.018) {
                const double u = t - 0.018;
                const double hohlHz = 126.0 + 70.0 * std::exp(-u * 18.0);
                hollowPhase += hohlHz / RATE;
                hohl = 0.26 * std::exp(-u * 15.0) * std::sin(ZWEI_PI * hollowPhase);
            }

            const double summe = crackSnap + microClick + crunchBody + thud + sub + kaskade + splitter + ring + hohl;
            const float wert = static_cast<float>(std::tanh(1.45 * summe) * anstieg * ende);
            a.daten[static_cast<std::size_t>(i)] = wert;
            spitze = std::max(spitze, std::fabs(wert));
        }
        if (spitze > 0.0f) {
            for (float& w : a.daten) w *= 0.94f / spitze;
        }
        return a;
    }
    case Klang::WellenCountdown: {
        // Ruhiger, präziser taktischer Uhr-/Radar-Impuls für die Sekunden 5 und 4 vor Wellenstart (D5 = 587 Hz).
        Aufnahme a;
        constexpr double DAUER = 0.13;
        const int laenge = static_cast<int>(DAUER * RATE);
        a.daten.resize(static_cast<std::size_t>(laenge));

        Bandpass bpKlick(2400.0, 2.2);
        float spitze = 0.0f;
        for (int i = 0; i < laenge; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double anstieg = t < 0.0008 ? t / 0.0008 : 1.0;
            const double ende = (DAUER - t) < 0.012 ? (DAUER - t) / 0.012 : 1.0;
            const double klick = 0.42 * std::exp(-t * 260.0) * bpKlick.verarbeite(rauschen.naechstes());
            const double puls = 0.74 * std::exp(-t * 28.0) * sinus(587.33, t) +
                                0.22 * std::exp(-t * 48.0) * sinus(1174.66, t);
            const float wert = static_cast<float>(std::tanh(1.15 * (klick + puls)) * anstieg * ende);
            a.daten[static_cast<std::size_t>(i)] = wert;
            spitze = std::max(spitze, std::fabs(wert));
        }
        if (spitze > 0.0f) {
            for (float& w : a.daten) w *= 0.82f / spitze;
        }
        return a;
    }
    case Klang::WellenCountdownDringend: {
        // Schärferer, höherer taktischer Countdown-Tick für 3, 2, 1 (G5 = 784 Hz, passend zum G3-D3-Wellenstart-Horn).
        Aufnahme a;
        constexpr double DAUER = 0.17;
        const int laenge = static_cast<int>(DAUER * RATE);
        a.daten.resize(static_cast<std::size_t>(laenge));

        Bandpass bpKlick(3400.0, 2.4);
        float spitze = 0.0f;
        for (int i = 0; i < laenge; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double anstieg = t < 0.0005 ? t / 0.0005 : 1.0;
            const double ende = (DAUER - t) < 0.015 ? (DAUER - t) / 0.015 : 1.0;
            const double bp = bpKlick.verarbeite(rauschen.naechstes());
            const double klick1 = 0.50 * std::exp(-t * 280.0) * bp;
            const double klick2 = t > 0.018 ? 0.18 * std::exp(-(t - 0.018) * 320.0) * bp : 0.0;
            const double kern = 0.78 * std::exp(-t * 20.0) * sinus(783.99, t) +
                                0.34 * std::exp(-t * 32.0) * sinus(1567.98, t) +
                                0.14 * std::exp(-t * 48.0) * sinus(2351.97, t) +
                                0.22 * std::exp(-t * 36.0) * sinus(392.00, t);
            const float wert = static_cast<float>(std::tanh(1.20 * (klick1 + klick2 + kern)) * anstieg * ende);
            a.daten[static_cast<std::size_t>(i)] = wert;
            spitze = std::max(spitze, std::fabs(wert));
        }
        if (spitze > 0.0f) {
            for (float& w : a.daten) w *= 0.88f / spitze;
        }
        return a;
    }
    case Klang::WerkbankOeffnen: {
        // Dezentes taktisches Werkbank-Einrasten: kurzes mattes Tisch-Aufsetzen + feiner mechanischer Rast-Klick.
        Aufnahme a;
        constexpr double DAUER = 0.23;
        const int laenge = static_cast<int>(DAUER * RATE);
        a.daten.resize(static_cast<std::size_t>(laenge));

        Bandpass bpReib(920.0, 1.3);
        Bandpass bpRast(2350.0, 2.6);
        float spitze = 0.0f;
        for (int i = 0; i < laenge; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double anstieg = t < 0.004 ? t / 0.004 : 1.0;
            const double ende = (DAUER - t) < 0.025 ? (DAUER - t) / 0.025 : 1.0;
            // Sanftes, dumpfes Tisch-/Gummimatten-Geräusch am Anfang
            const double fTisch = 105.0 - 32.0 * std::min(t / 0.09, 1.0);
            const double tisch = 0.48 * std::exp(-t * 28.0) * sinus(fTisch, t) +
                                 0.18 * std::exp(-t * 42.0) * sinus(195.0, t);
            const double gleit = 0.26 * std::exp(-t * 24.0) * bpReib.verarbeite(rauschen.naechstes());
            // Feines mechanisches Einrasten nach ~78 ms (zwei eng liegende Impulse, leicht ansteigend)
            double rast = 0.0;
            if (t >= 0.078) {
                const double tr = t - 0.078;
                const double rEnv = std::exp(-tr * 195.0);
                rast += 0.56 * rEnv * bpRast.verarbeite(rauschen.naechstes());
                rast += 0.24 * std::exp(-tr * 82.0) * sinus(1420.0, tr);
            }
            if (t >= 0.104) {
                const double tr2 = t - 0.104;
                rast += 0.30 * std::exp(-tr2 * 220.0) * bpRast.verarbeite(rauschen.naechstes());
                rast += 0.18 * std::exp(-tr2 * 64.0) * sinus(1860.0, tr2);
            }
            const float wert = static_cast<float>(std::tanh(1.05 * (tisch + gleit + rast)) * anstieg * ende);
            a.daten[static_cast<std::size_t>(i)] = wert;
            spitze = std::max(spitze, std::fabs(wert));
        }
        if (spitze > 0.0f) {
            for (float& w : a.daten) w *= 0.72f / spitze;
        }
        return a;
    }
    case Klang::WerkbankSchliessen: {
        // Dezentes Lösen / Zurücktreten vom Taktik-Tisch: weicher Abwärts-Klick + gedämpfter Tisch-Ausklang.
        Aufnahme a;
        constexpr double DAUER = 0.19;
        const int laenge = static_cast<int>(DAUER * RATE);
        a.daten.resize(static_cast<std::size_t>(laenge));

        Bandpass bpLoes(1850.0, 2.3);
        Bandpass bpMatt(760.0, 1.4);
        float spitze = 0.0f;
        for (int i = 0; i < laenge; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double anstieg = t < 0.003 ? t / 0.003 : 1.0;
            const double ende = (DAUER - t) < 0.025 ? (DAUER - t) / 0.025 : 1.0;
            // Kurzes sanftes Entriegeln am Anfang
            const double klick = 0.44 * std::exp(-t * 210.0) * bpLoes.verarbeite(rauschen.naechstes()) +
                                 0.20 * std::exp(-t * 95.0) * sinus(1320.0, t);
            // Weiches Absetzen nach ~48 ms (leicht tiefer)
            double absetzen = 0.0;
            if (t >= 0.045) {
                const double ts = t - 0.045;
                const double fBoden = 86.0 - 26.0 * std::min(ts / 0.09, 1.0);
                absetzen = 0.46 * std::exp(-ts * 30.0) * sinus(fBoden, ts) +
                           0.20 * std::exp(-ts * 32.0) * bpMatt.verarbeite(rauschen.naechstes());
            }
            const float wert = static_cast<float>(std::tanh(1.05 * (klick + absetzen)) * anstieg * ende);
            a.daten[static_cast<std::size_t>(i)] = wert;
            spitze = std::max(spitze, std::fabs(wert));
        }
        if (spitze > 0.0f) {
            for (float& w : a.daten) w *= 0.68f / spitze;
        }
        return a;
    }
    default: {
        TonPcm pcm;
        if (erzeugeTrackKlangAusruestung(klang, pcm) || erzeugeTrackKlangEvents(klang, pcm) ||
            erzeugeTrackKlangKoopPing(klang, pcm) ||
            // Grundgerüst 29.11.2026: neue Feld-Ausrüstungen & Killserien
            erzeugeTrackKlangFeldNeu(klang, pcm) || erzeugeTrackKlangKsLuftschlag(klang, pcm) ||
            erzeugeTrackKlangKsGeschuetz(klang, pcm) || erzeugeTrackKlangKsJuggernaut(klang, pcm)) {
            Aufnahme a;
            a.kanaele = pcm.kanaele > 0 ? pcm.kanaele : 1;
            a.daten = std::move(pcm.daten);
            return a;
        }
        return Aufnahme{};
    }
    }
}

// Errechnet aus einem normalen Schuss den Schuss mit Schalldämpfer.
Aufnahme daempfe(const Aufnahme& schuss) {
    Aufnahme a;
    a.kanaele = schuss.kanaele;
    const std::size_t kanaele = static_cast<std::size_t>(schuss.kanaele);
    const std::size_t laenge = std::min<std::size_t>(schuss.daten.size() / kanaele, static_cast<std::size_t>(0.42 * RATE));
    a.daten.resize(laenge * kanaele);
    const float anteil = 1.0f - std::exp(-6.2831853f * 1500.0f / RATE);
    Rauschen rauschen;
    float spitze = 0.0f;
    for (std::size_t k = 0; k < kanaele; ++k) {
        float stufe1 = 0.0f, stufe2 = 0.0f, zischen = 0.0f;
        for (std::size_t i = 0; i < laenge; ++i) {
            const float t = static_cast<float>(i) / RATE;
            stufe1 += anteil * (schuss.daten[i * kanaele + k] - stufe1);
            stufe2 += anteil * (stufe1 - stufe2);
            const float r = rauschen.naechstes();
            zischen += 0.5f * (r - zischen);
            const float huelle = std::exp(-t * 11.0f) * (t > 0.36f ? (0.42f - t) / 0.06f : 1.0f);
            const float wert = stufe2 * huelle + 0.05f * (r - zischen) * std::exp(-t * 55.0f);
            a.daten[i * kanaele + k] = wert;
            spitze = std::max(spitze, std::fabs(wert));
        }
    }
    if (spitze > 0.0f) {
        for (float& wert : a.daten) wert *= 0.8f / spitze;
    }
    return a;
}

// Errechnet aus einer Gewehr-Aufnahme einen tieferen, wuchtigeren LMG-Schuss (M249).
Aufnahme vertiefeLmg(const Aufnahme& schuss) {
    Aufnahme a;
    a.kanaele = schuss.kanaele;
    const std::size_t kanaele = static_cast<std::size_t>(schuss.kanaele);
    const std::size_t quellFrames = schuss.daten.size() / kanaele;
    if (quellFrames == 0) return a;
    constexpr double FAKTOR = 0.82; // tiefer und voller als M4A1
    const std::size_t zielFrames = std::min<std::size_t>(static_cast<std::size_t>(static_cast<double>(quellFrames) / FAKTOR),
                                                         static_cast<std::size_t>(0.75 * RATE));
    a.daten.resize(zielFrames * kanaele);
    float spitze = 0.0f;
    for (std::size_t i = 0; i < zielFrames; ++i) {
        const double q = static_cast<double>(i) * FAKTOR;
        const std::size_t j = std::min(static_cast<std::size_t>(q), quellFrames - 1);
        const std::size_t j1 = std::min(j + 1, quellFrames - 1);
        const float f = static_cast<float>(q - static_cast<double>(j));
        const double t = static_cast<double>(i) / RATE;
        const float druck = static_cast<float>(0.22 * std::exp(-t * 22.0) * std::sin(ZWEI_PI * (92.0 - 28.0 * t) * t));
        for (std::size_t k = 0; k < kanaele; ++k) {
            const float x = schuss.daten[j * kanaele + k] * (1.0f - f) + schuss.daten[j1 * kanaele + k] * f;
            const float y = std::tanh(1.20f * (x + druck));
            a.daten[i * kanaele + k] = y;
            spitze = std::max(spitze, std::fabs(y));
        }
    }
    if (spitze > 0.0f) {
        for (float& wert : a.daten) wert *= 0.90f / spitze;
    }
    return a;
}

// Errechnet aus einer Gewehr-Aufnahme einen knackigen, druckvollen 7,62-mm-DMR-Schuss (SKS).
Aufnahme formeDmr(const Aufnahme& schuss) {
    Aufnahme a;
    a.kanaele = schuss.kanaele;
    const std::size_t kanaele = static_cast<std::size_t>(schuss.kanaele);
    const std::size_t quellFrames = schuss.daten.size() / kanaele;
    if (quellFrames == 0) return a;
    constexpr double FAKTOR = 0.88; // etwas tiefer & voller als 5,56 mm, straffer als LMG
    const std::size_t zielFrames = std::min<std::size_t>(static_cast<std::size_t>(static_cast<double>(quellFrames) / FAKTOR),
                                                         static_cast<std::size_t>(0.68 * RATE));
    a.daten.resize(zielFrames * kanaele);
    float spitze = 0.0f;
    for (std::size_t i = 0; i < zielFrames; ++i) {
        const double q = static_cast<double>(i) * FAKTOR;
        const std::size_t j = std::min(static_cast<std::size_t>(q), quellFrames - 1);
        const std::size_t j1 = std::min(j + 1, quellFrames - 1);
        const float f = static_cast<float>(q - static_cast<double>(j));
        const double t = static_cast<double>(i) / RATE;
        const float druck = static_cast<float>(0.26 * std::exp(-t * 28.0) * std::sin(ZWEI_PI * (125.0 - 40.0 * t) * t));
        const float knack = static_cast<float>(0.16 * std::exp(-t * 140.0) * std::sin(ZWEI_PI * 1650.0 * t));
        for (std::size_t k = 0; k < kanaele; ++k) {
            const float x = schuss.daten[j * kanaele + k] * (1.0f - f) + schuss.daten[j1 * kanaele + k] * f;
            const float y = std::tanh(1.24f * (x + druck + knack));
            a.daten[i * kanaele + k] = y;
            spitze = std::max(spitze, std::fabs(y));
        }
    }
    if (spitze > 0.0f) {
        for (float& wert : a.daten) wert *= 0.90f / spitze;
    }
    return a;
}

// Errechnet aus einer Gewehr-Aufnahme den engen, leisen Integralschalldämpfer der AS VAL (9x39 mm Unterschall).
Aufnahme formeVal(const Aufnahme& schuss) {
    Aufnahme a;
    a.kanaele = schuss.kanaele;
    const std::size_t kanaele = static_cast<std::size_t>(schuss.kanaele);
    const std::size_t laenge = std::min<std::size_t>(schuss.daten.size() / kanaele, static_cast<std::size_t>(0.26 * RATE));
    a.daten.resize(laenge * kanaele);
    const float anteil = 1.0f - std::exp(-6.2831853f * 1150.0f / RATE);
    Rauschen rauschen;
    float spitze = 0.0f;
    for (std::size_t k = 0; k < kanaele; ++k) {
        float stufe1 = 0.0f, stufe2 = 0.0f, zischen = 0.0f;
        for (std::size_t i = 0; i < laenge; ++i) {
            const float t = static_cast<float>(i) / RATE;
            stufe1 += anteil * (schuss.daten[i * kanaele + k] - stufe1);
            stufe2 += anteil * (stufe1 - stufe2);
            const float r = rauschen.naechstes();
            zischen += 0.45f * (r - zischen);
            const float huelle = std::exp(-t * 18.0f) * (t > 0.21f ? (0.26f - t) / 0.05f : 1.0f);
            // Trockener Verschluss-Klack + enges Unterschall-Zischen (charakteristisch für AS VAL / VSS)
            const float verschluss =
                static_cast<float>(0.18 * std::exp(-t * 190.0) * std::sin(ZWEI_PI * 2450.0 * t) +
                                   0.10 * std::exp(-std::max(t - 0.018f, 0.0f) * 210.0) * (t > 0.018f ? 1.0 : 0.0) *
                                       std::sin(ZWEI_PI * 1920.0 * t));
            const float wert = stufe2 * huelle * 0.90f + 0.08f * (r - zischen) * std::exp(-t * 65.0f) + verschluss;
            a.daten[i * kanaele + k] = wert;
            spitze = std::max(spitze, std::fabs(wert));
        }
    }
    if (spitze > 0.0f) {
        for (float& wert : a.daten) wert *= 0.80f / spitze;
    }
    return a;
}

// Formt aus einer vorhandenen Aufnahme einen wuchtigen, tiefen oder hochfrequenten Waffenschuss (6er-Paket).
Aufnahme formeSchussVariante(const Aufnahme& schuss, double faktor, double maxDauer, float druckFreq, float druckStark,
                             float knackFreq, float knackStark, float drive) {
    Aufnahme a;
    a.kanaele = schuss.kanaele;
    const std::size_t kanaele = static_cast<std::size_t>(schuss.kanaele);
    const std::size_t quellFrames = schuss.daten.size() / kanaele;
    if (quellFrames == 0) return a;
    const std::size_t zielFrames = std::min<std::size_t>(static_cast<std::size_t>(static_cast<double>(quellFrames) / faktor),
                                                         static_cast<std::size_t>(maxDauer * RATE));
    a.daten.resize(zielFrames * kanaele);
    float spitze = 0.0f;
    for (std::size_t i = 0; i < zielFrames; ++i) {
        const double q = static_cast<double>(i) * faktor;
        const std::size_t j = std::min(static_cast<std::size_t>(q), quellFrames - 1);
        const std::size_t j1 = std::min(j + 1, quellFrames - 1);
        const float f = static_cast<float>(q - static_cast<double>(j));
        const double t = static_cast<double>(i) / RATE;
        const float druck =
            druckStark * static_cast<float>(std::exp(-t * 24.0) * std::sin(ZWEI_PI * (druckFreq - 35.0 * t) * t));
        const float knack = knackStark * static_cast<float>(std::exp(-t * 165.0) * std::sin(ZWEI_PI * knackFreq * t));
        for (std::size_t k = 0; k < kanaele; ++k) {
            const float x = schuss.daten[j * kanaele + k] * (1.0f - f) + schuss.daten[j1 * kanaele + k] * f;
            const float y = std::tanh(drive * (x + druck + knack));
            a.daten[i * kanaele + k] = y;
            spitze = std::max(spitze, std::fabs(y));
        }
    }
    if (spitze > 0.0f) {
        for (float& wert : a.daten) wert *= 0.90f / spitze;
    }
    return a;
}

// Verleiht dem geladenen Kopfschuss-Kill-Sample einen extra knackigen Sub-Bass-Druck & metallischen Glanz (Sniper-Feeling).
void verstaerkeKopfschussKill(Aufnahme& a) {
    const std::size_t kanaele = static_cast<std::size_t>(std::max(a.kanaele, 1));
    const std::size_t frames = a.daten.size() / kanaele;
    if (frames == 0) return;
    Bandpass bpSnap(3400.0, 1.6);
    Rauschen rauschen{424242u};
    float spitze = 0.0f;
    for (std::size_t i = 0; i < frames; ++i) {
        const double t = static_cast<double>(i) / RATE;
        const double anstieg = t < 0.0012 ? t / 0.0012 : 1.0;
        const double sub = 0.32 * anstieg * std::exp(-t * 17.0) * std::sin(ZWEI_PI * (68.0 * t - 32.0 * t * t));
        const double snap = 0.18 * std::exp(-t * 260.0) * bpSnap.verarbeite(rauschen.naechstes());
        const double ping =
            t > 0.012 ? 0.14 * std::exp(-(t - 0.012) * 18.0) *
                            (std::sin(ZWEI_PI * 2640.0 * t) + 0.55 * std::sin(ZWEI_PI * 3960.0 * t))
                      : 0.0;
        const float zusatz = static_cast<float>(sub + snap + ping);
        for (std::size_t c = 0; c < kanaele; ++c) {
            const float y = std::tanh(1.12f * (a.daten[i * kanaele + c] + zusatz));
            a.daten[i * kanaele + c] = y;
            spitze = std::max(spitze, std::fabs(y));
        }
    }
    if (spitze > 0.94f) {
        const float skal = 0.94f / spitze;
        for (float& wert : a.daten) wert *= skal;
    }
}

} // namespace milly
