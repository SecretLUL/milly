// Track C (Koop-Ping): Prozeduraler Sonar-/Radar-Ping & Ereignis-Auswertung für Pings.
#include "darstellung/ton_extras.h"

#include "kern/spielzustand.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace milly {

namespace {

// darstellung/ton.cpp spielt erzeugte Aufnahmen mit 48000 Hz ab.
constexpr double ABTASTRATE = 48000.0;
constexpr double ZWEI_PI = 6.283185307179586;

double sinus(double hz, double t) {
    return std::sin(ZWEI_PI * hz * t);
}

void normalisiere(TonPcm& pcm, float zielSpitze) {
    float spitze = 0.0f;
    for (float s : pcm.daten) spitze = std::max(spitze, std::fabs(s));
    if (spitze > 1.0e-6f) {
        const float skal = zielSpitze / spitze;
        for (float& s : pcm.daten) s *= skal;
    }
}

// Knackiger taktischer Sonar-/Radar-Ping (0,24 s) mit feinem Klick-Transienten & harmonischem Nachklang.
void erzeugePingSignal(TonPcm& aus) {
    constexpr double DAUER = 0.24;
    const int laenge = static_cast<int>(DAUER * ABTASTRATE);
    aus.kanaele = 1;
    aus.daten.resize(static_cast<std::size_t>(laenge));

    for (int i = 0; i < laenge; ++i) {
        const double t = static_cast<double>(i) / ABTASTRATE;
        const double anstieg = t < 0.0018 ? t / 0.0018 : 1.0;
        const double ende = (DAUER - t) < 0.010 ? (DAUER - t) / 0.010 : 1.0;

        // 1. Feiner taktischer UI-Klick am Anfang
        const double klick = 0.42 * std::exp(-t * 280.0) * (sinus(3100.0, t) + 0.5 * sinus(4650.0, t));
        // 2. Sauberer Primär-Sonar-Ton (1180 Hz + Oktave + dezente Quinte)
        const double hauptEnv = std::exp(-t * 20.0);
        const double haupt = hauptEnv * (0.85 * sinus(1180.0, t) + 0.28 * sinus(2360.0, t) + 0.14 * sinus(1770.0, t));
        // 3. Kurzer gläserner Bestätigungs-Oberton nach 48 ms
        double bestaetigung = 0.0;
        if (t > 0.048) {
            const double u = t - 0.048;
            const double on = u < 0.002 ? u / 0.002 : 1.0;
            bestaetigung = on * std::exp(-u * 18.0) * (0.34 * sinus(1575.0, u) + 0.16 * sinus(3150.0, u));
        }

        const double wert = (klick + haupt + bestaetigung) * anstieg * ende;
        aus.daten[static_cast<std::size_t>(i)] = static_cast<float>(std::tanh(1.15 * wert));
    }
    normalisiere(aus, 0.86f);
}

} // namespace

bool erzeugeTrackKlangKoopPing(Klang klang, TonPcm& aus) {
    if (klang == Klang::PingSignal) {
        erzeugePingSignal(aus);
        return true;
    }
    return false;
}

bool spieleTrackEreignisKoopPing(const Ereignis& e, const TonEreignisKontext& ctx) {
    if (e.art != EreignisArt::Ping) return false;

    const PingArt art = static_cast<PingArt>(e.wert);
    switch (art) {
    case PingArt::Gegner:
        // Dringender Doppel-Chirp für Gegner-Markierung
        ctx.ton.spiele(Klang::PingSignal, nullptr, 0.95f, 1.28f, 0.0f);
        ctx.ton.spiele(Klang::PingSignal, nullptr, 0.90f, 1.44f, 0.095f);
        return true;
    case PingArt::Fass:
        // Warnender Doppel-Chirp für explosives Fass
        ctx.ton.spiele(Klang::PingSignal, nullptr, 0.90f, 1.14f, 0.0f);
        ctx.ton.spiele(Klang::PingSignal, nullptr, 0.85f, 1.26f, 0.105f);
        return true;
    case PingArt::Kiste:
        ctx.ton.spiele(Klang::PingSignal, nullptr, 0.82f, 1.04f);
        return true;
    case PingArt::Beute:
        ctx.ton.spiele(Klang::PingSignal, nullptr, 0.86f, 1.18f);
        return true;
    case PingArt::Ort:
    default:
        ctx.ton.spiele(Klang::PingSignal, nullptr, 0.78f, 0.94f);
        return true;
    }
}

} // namespace milly
