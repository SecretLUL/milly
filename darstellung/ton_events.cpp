// Track B (Events & Killstreaks): Prozedurale Klänge (44,1 kHz) & Ereignis-Dispatch
// für Stromausfall / StromAn, UAV-Start & Radar-Puls, Mörser-Pfeifen, seltene Beute,
// Mini-Aufträge (Start / Erfolg) und Kampf-Overdrive.
#include "darstellung/ton_extras.h"

#include "kern/spielzustand.h"
#include "kern/welt.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace milly {

namespace {

constexpr double PI_D = 3.14159265358979323846;

struct TaktSperre {
    bool hat = false;
    std::uint64_t takt = 0;

    bool bereit(std::uint64_t jetzt, std::uint64_t abstand) {
        if (hat && jetzt < takt) hat = false;
        return !hat || (jetzt - takt) >= abstand;
    }
    void markiere(std::uint64_t jetzt) {
        hat = true;
        takt = jetzt;
    }
};

bool hatLebendenBossNahe(const Welt& welt, GegnerTyp typ, Vec3 ort, float maxAbstand) {
    if (!hatSpielregeln(welt.szene())) return false;
    for (const SoldatZustand& g : welt.zustand().spiel.soldaten) {
        if (!g.lebt || g.puppe || g.typ != typ) continue;
        if (laenge((g.figur.pos + Vec3{0.0f, 1.0f, 0.0f}) - ort) < maxAbstand) return true;
    }
    return false;
}

} // namespace

bool erzeugeTrackKlangEvents(Klang klang, TonPcm& aus) {
    constexpr double RATE = static_cast<double>(TON_EXTRA_RATE);
    aus.kanaele = 1;
    LcgRauschen rausch(0x51A7BEEFu);

    switch (klang) {
    case Klang::Stromausfall: {
        // Dramatischer Industrie-Blackout: schwerer Trennschalter-Klack + abfallendes Turbinen-/Trafo-Brummen + Funken.
        constexpr double DAUER = 1.45;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        double phase = 0.0;
        double phase2 = 0.0;
        double tiefpass = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double freq = 225.0 * std::exp(-t * 2.15) + 28.0;
            phase += 2.0 * PI_D * freq / RATE;
            phase2 += 2.0 * PI_D * (freq * 1.995) / RATE;
            const double brumm = (0.65 * std::sin(phase) + 0.30 * std::sin(phase2) + 0.14 * std::sin(3.0 * phase)) *
                                 std::exp(-t * 1.45);
            // Schwerer Hauptschalter-Schlag bei t=0
            const double r = rausch.naechstesF();
            tiefpass += 0.12 * (r - tiefpass);
            const double schalter = 0.95 * std::exp(-t * 42.0) * std::sin(2.0 * PI_D * 82.0 * t) +
                                    0.55 * std::exp(-t * 85.0) * tiefpass;
            // Elektrische Lichtbogen-Funken bei 0.06 s und 0.24 s
            const double funke1 = (t > 0.05 && t < 0.14) ? 0.38 * std::exp(-(t - 0.05) * 38.0) * r : 0.0;
            const double funke2 = (t > 0.22 && t < 0.32) ? 0.25 * std::exp(-(t - 0.22) * 45.0) * r : 0.0;
            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.15 * (brumm + schalter + funke1 + funke2)) * einAus(t, DAUER, 0.002, 0.18));
        }
        normalisiere(aus.daten, 0.90f);
        return true;
    }

    case Klang::StromAn: {
        // Hochfahrender Generator + Relais-Klack + heller Wiederherstellungs-Akkord.
        constexpr double DAUER = 1.10;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        double phase = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double freq = 52.0 + 185.0 * (1.0 - std::exp(-t * 3.4));
            phase += 2.0 * PI_D * freq / RATE;
            const double hochfahren = (0.48 * std::sin(phase) + 0.22 * std::sin(2.0 * phase)) *
                                      std::min(t / 0.12, 1.0) * std::exp(-std::max(0.0, t - 0.45) * 3.2);
            const double relais = (t > 0.34 && t < 0.42) ? 0.45 * std::exp(-(t - 0.34) * 90.0) * rausch.naechstesF() : 0.0;
            double klangHell = 0.0;
            if (t >= 0.36) {
                const double tc = t - 0.36;
                klangHell = (0.42 * std::sin(2.0 * PI_D * 523.25 * tc) + 0.34 * std::sin(2.0 * PI_D * 659.25 * tc) +
                             0.28 * std::sin(2.0 * PI_D * 783.99 * tc)) *
                            std::exp(-tc * 4.2);
            }
            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.1 * (hochfahren + relais + klangHell)) * einAus(t, DAUER, 0.005, 0.12));
        }
        normalisiere(aus.daten, 0.85f);
        return true;
    }

    case Klang::UavStart: {
        // Funk-Bestätigung + aufheulende Drohnen-Turbine + klarer Doppel-Sonar-Piep.
        constexpr double DAUER = 0.92;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        double phase = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double turbF = 340.0 + 620.0 * (1.0 - std::exp(-t * 3.8));
            phase += 2.0 * PI_D * turbF / RATE;
            const double turbine = 0.28 * std::sin(phase) * std::exp(-std::max(0.0, t - 0.35) * 3.5);
            const double funk = (t < 0.07) ? 0.32 * std::exp(-t * 48.0) * rausch.naechstesF() : 0.0;
            double piep = 0.0;
            if (t >= 0.14 && t < 0.30) {
                const double tp = t - 0.14;
                piep += 0.62 * std::sin(2.0 * PI_D * 1046.5 * tp) * std::exp(-tp * 18.0);
            }
            if (t >= 0.32 && t < 0.56) {
                const double tp = t - 0.32;
                piep += 0.72 * std::sin(2.0 * PI_D * 1396.9 * tp) * std::exp(-tp * 14.0);
            }
            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.05 * (turbine + funk + piep)) * einAus(t, DAUER, 0.003, 0.08));
        }
        normalisiere(aus.daten, 0.82f);
        return true;
    }

    case Klang::UavPuls: {
        // Dezenter, sauberer Radar-Ping.
        constexpr double DAUER = 0.28;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double w = (0.76 * std::sin(2.0 * PI_D * 1318.5 * t) + 0.24 * std::sin(2.0 * PI_D * 2637.0 * t)) *
                             std::exp(-t * 14.5);
            aus.daten[static_cast<std::size_t>(i)] = static_cast<float>(w * einAus(t, DAUER, 0.004, 0.04));
        }
        normalisiere(aus.daten, 0.68f);
        return true;
    }

    case Klang::MoerserPfeifen: {
        // Klassisches abfallendes Artillerie-/Mörser-Anflugpfeifen + Luftzug.
        constexpr double DAUER = 0.95;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        double phase = 0.0;
        double lp = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double u = t / DAUER;
            const double freq = 1480.0 * std::pow(0.28, u);
            phase += 2.0 * PI_D * freq / RATE;
            const double huelle = std::sin(PI_D * std::pow(u, 0.72));
            const double r = rausch.naechstesF();
            lp += 0.09 * (r - lp);
            const double pfeife = (0.65 * std::sin(phase) + 0.22 * std::sin(2.0 * phase)) * huelle;
            const double wind = 0.42 * lp * (0.35 + 0.65 * u);
            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.15 * (pfeife + wind)) * einAus(t, DAUER, 0.02, 0.04));
        }
        normalisiere(aus.daten, 0.88f);
        return true;
    }

    case Klang::BeuteDrop: {
        // Kristalliner Beute-Schimmer + kurzer metallischer Kisten-Impuls.
        constexpr double DAUER = 0.62;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double schlag = 0.55 * std::sin(2.0 * PI_D * 140.0 * t) * std::exp(-t * 36.0);
            const double ton1 = 0.50 * std::sin(2.0 * PI_D * 880.0 * t) * std::exp(-t * 8.5);
            const double ton2 = (t > 0.06) ? 0.48 * std::sin(2.0 * PI_D * 1108.73 * (t - 0.06)) * std::exp(-(t - 0.06) * 7.5) : 0.0;
            const double ton3 = (t > 0.12) ? 0.52 * std::sin(2.0 * PI_D * 1318.51 * (t - 0.12)) * std::exp(-(t - 0.12) * 6.5) : 0.0;
            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.05 * (schlag + ton1 + ton2 + ton3)) * einAus(t, DAUER, 0.002, 0.06));
        }
        normalisiere(aus.daten, 0.82f);
        return true;
    }

    case Klang::AuftragStart: {
        // Taktischer Militär-Funkruf (prägnante Doppel-Fanfare).
        constexpr double DAUER = 0.68;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double funk = (t < 0.05) ? 0.25 * std::exp(-t * 55.0) * rausch.naechstesF() : 0.0;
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
            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.1 * (funk + melodie)) * einAus(t, DAUER, 0.002, 0.06));
        }
        normalisiere(aus.daten, 0.84f);
        return true;
    }

    case Klang::AuftragErfolg: {
        // Triumphaler 3-Ton-Auftragsabschluss mit warmem Metall-Glanz.
        constexpr double DAUER = 0.88;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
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
            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.1 * summe) * einAus(t, DAUER, 0.002, 0.08));
        }
        normalisiere(aus.daten, 0.88f);
        return true;
    }

    case Klang::OverdriveAktiv: {
        // Elektrisierender Energieschub: Sub-Bass-Punch + aufsteigender Synth-Sweep + elektrischer Oberton.
        constexpr double DAUER = 0.95;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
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
            const double knister = 0.18 * rausch.naechstesF() * std::exp(-t * 8.0);
            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.22 * (sweep + sub + knister)) * einAus(t, DAUER, 0.003, 0.10));
        }
        normalisiere(aus.daten, 0.88f);
        return true;
    }

    // --- Phase 2 BIG BOSS: Kommandant VEX (15 prozedurale 44,1-kHz-Boss-Klänge) ---
    case Klang::VexAnkuendigung: {
        // Bedrohliches tiefes Boss-Kriegshorn mit dissonanter Tritonus-Blech-Schicht & Sub-Grollen.
        constexpr double DAUER = 1.75;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        double p1 = 0.0, p2 = 0.0, pTri = 0.0, lp = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double u = t / DAUER;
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
            const double r = rausch.naechstesF();
            lp += 0.045 * (r - lp);
            const double w = env * std::tanh(1.85 * (horn + 0.32 * lp)) + klaxon;
            aus.daten[static_cast<std::size_t>(i)] = static_cast<float>(std::tanh(1.15 * w) * einAus(t, DAUER, 0.015, 0.18));
        }
        normalisiere(aus.daten, 0.92f);
        return true;
    }

    case Klang::VexDuesen: {
        // Raketendüsen-Abstieg-Rauschen: heulende Schubdüsen-Turbine + schwerer Düsenstrahl mit Doppler-Abfall.
        constexpr double DAUER = 1.65;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        double pTurb = 0.0, pJet = 0.0, lp1 = 0.0, lp2 = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double u = t / DAUER;
            const double r = rausch.naechstesF();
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
            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.35 * huelle * (strahl + turbine + druecken)) * einAus(t, DAUER, 0.02, 0.14));
        }
        normalisiere(aus.daten, 0.88f);
        return true;
    }

    case Klang::VexLandung: {
        // Wuchtiger seismischer Aufschlag + Metall-Krachen + tiefer Sub-Bass-Druckstoß.
        constexpr double DAUER = 1.35;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        double pSub = 0.0, lp = 0.0, mid = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double r = rausch.naechstesF();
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
            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.55 * (sub + krach + metall + nach)) * einAus(t, DAUER, 0.001, 0.16));
        }
        normalisiere(aus.daten, 0.94f);
        return true;
    }

    case Klang::VexPhaseWechsel: {
        // Phase 2: Panzerungs-Abspreng-Krachen (3 Sprengbolzen + Druckluft + fallende Stahlplatten).
        constexpr double DAUER = 1.25;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        double lp = 0.0, hp = 0.0;
        constexpr double BOLZEN[3] = {0.0, 0.085, 0.175};
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double r = rausch.naechstesF();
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
            // Druckluft-Ausstoß nach Absprengen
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
            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.38 * sum) * einAus(t, DAUER, 0.002, 0.14));
        }
        normalisiere(aus.daten, 0.92f);
        return true;
    }

    case Klang::VexOverdrive: {
        // Phase 3: Aggressives Reaktor-Overdrive-Hochfahren (aufsteigende Doppel-Turbine + Alarm-Puls + Lichtbögen).
        constexpr double DAUER = 1.40;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        double p1 = 0.0, p2 = 0.0, pSub = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double u = t / DAUER;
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
            const double r = rausch.naechstesF();
            const double funke = (std::fabs(r) > 0.92 ? r * 1.4 : 0.15 * r) * (0.25 + 0.75 * u);
            double peak = 0.0;
            if (t >= 0.92) {
                const double tp = t - 0.92;
                peak = 0.85 * std::exp(-tp * 5.2) *
                       (std::sin(2.0 * PI_D * 82.0 * tp) + 0.5 * std::sin(2.0 * PI_D * 880.0 * tp));
            }
            const double env = std::min(t / 0.06, 1.0) * std::exp(-std::max(0.0, t - 1.0) * 4.5);
            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.42 * (env * (reaktor + sub + funke) + peak)) * einAus(t, DAUER, 0.004, 0.12));
        }
        normalisiere(aus.daten, 0.92f);
        return true;
    }

    case Klang::VexLaser: {
        // Ansteigendes Hochspannungs-Laser-Aufladen (0..1,05 s) + schwerer Energie-Durchschuss (1,05..1,45 s).
        constexpr double DAUER = 1.45;
        constexpr double SCHUSS = 1.04;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        double pCharge = 0.0, pBeam = 0.0, lp = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double r = rausch.naechstesF();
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
            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.38 * w) * einAus(t, DAUER, 0.003, 0.08));
        }
        normalisiere(aus.daten, 0.92f);
        return true;
    }

    case Klang::VexFackel: {
        // Rote Signalfackel: hohler Zünd-Plopp + helles Magnesium-Zischen mit Knisterfunken.
        constexpr double DAUER = 1.15;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        double pPlopp = 0.0, lp = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double r = rausch.naechstesF();
            lp += 0.34 * (r - lp);
            const double hoch = r - lp;
            // Zünd-Plopp (0..0,10 s)
            const double ploppF = 110.0 + 180.0 * std::exp(-t * 36.0);
            pPlopp += 2.0 * PI_D * ploppF / RATE;
            const double plopp = 0.95 * std::exp(-t * 28.0) * std::sin(pPlopp) +
                                 0.38 * std::exp(-t * 52.0) * std::sin(2.0 * PI_D * 740.0 * t);
            // Fackel-Zischen + scharfe Funken-Knisterer
            const double zischEnv = std::min(std::max(t - 0.025, 0.0) / 0.04, 1.0) * std::exp(-t * 1.45);
            const double knister = (std::fabs(r) > 0.95 ? r * 2.2 : 0.0);
            const double zisch = zischEnv * (0.72 * hoch + 0.25 * knister);
            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.22 * (plopp + zisch)) * einAus(t, DAUER, 0.002, 0.14));
        }
        normalisiere(aus.daten, 0.86f);
        return true;
    }

    case Klang::VexRaketen: {
        // 3er-Lock-On-Piep (aufsteigend) + 3 gestaffelte Schulter-Raketen-Salven.
        constexpr double DAUER = 1.38;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        constexpr double PIEP_START[3] = {0.00, 0.13, 0.26};
        constexpr double PIEP_HZ[3] = {1480.0, 1760.0, 2217.5};
        constexpr double RAK_START[3] = {0.42, 0.62, 0.82};
        double lp = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double r = rausch.naechstesF();
            lp += 0.18 * (r - lp);
            double sum = 0.0;
            // 3 Lock-On-Pieptöne
            for (int k = 0; k < 3; ++k) {
                const double tp = t - PIEP_START[k];
                if (tp >= 0.0 && tp < 0.085) {
                    const double env = std::min(tp / 0.004, 1.0) * std::min((0.085 - tp) / 0.010, 1.0);
                    sum += 0.65 * env * (std::sin(2.0 * PI_D * PIEP_HZ[k] * tp) + 0.30 * std::sin(2.0 * PI_D * 2.0 * PIEP_HZ[k] * tp));
                }
            }
            // 3 gestaffelte Raketen-Starts (Zünd-Wumms + Zischen + abfallender Pfeif-Schweif)
            for (int k = 0; k < 3; ++k) {
                const double tr = t - RAK_START[k];
                if (tr >= 0.0 && tr < 0.48) {
                    const double zuend = 0.82 * std::exp(-tr * 26.0) * std::sin(2.0 * PI_D * (135.0 - 70.0 * tr) * tr);
                    const double schub = 0.88 * std::min(tr / 0.015, 1.0) * std::exp(-tr * 5.6) * (0.65 * lp + 0.45 * (r - lp));
                    const double pfeif = 0.24 * std::exp(-tr * 6.5) * std::sin(2.0 * PI_D * (920.0 - 520.0 * tr) * tr);
                    sum += zuend + schub + pfeif;
                }
            }
            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.28 * sum) * einAus(t, DAUER, 0.002, 0.10));
        }
        normalisiere(aus.daten, 0.92f);
        return true;
    }

    case Klang::VexStromausfallHack: {
        // Digitaler Cyber-Hack-Glitch (0..0,48 s) + schwerer Blackout-Netz-Abfall (0,42..1,55 s).
        constexpr double DAUER = 1.55;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        double pDrop = 0.0, lp = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double r = rausch.naechstesF();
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
            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.25 * (glitch + blackout)) * einAus(t, DAUER, 0.002, 0.16));
        }
        normalisiere(aus.daten, 0.92f);
        return true;
    }

    case Klang::VexSchildUeberladung: {
        // Resonanter Energie-Schild-Aufbau: schimmernder harmonischer Sweep + kristallines Einrasten.
        constexpr double DAUER = 1.05;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        double p1 = 0.0, p2 = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double u = t / DAUER;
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
            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.18 * (feld + rast + sub)) * einAus(t, DAUER, 0.004, 0.10));
        }
        normalisiere(aus.daten, 0.88f);
        return true;
    }

    case Klang::VexSchildBruch: {
        // Elektrisches Schild-Splittern + abfallender Feld-Kollaps + Entladungs-Knall.
        constexpr double DAUER = 0.90;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        double pKollaps = 0.0, lp = 0.0;
        constexpr double SPLITTER[4] = {0.00, 0.032, 0.075, 0.130};
        constexpr double SPL_HZ[4] = {2840.0, 3920.0, 2310.0, 4760.0};
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double r = rausch.naechstesF();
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
            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.35 * (knall + kollaps + split)) * einAus(t, DAUER, 0.001, 0.10));
        }
        normalisiere(aus.daten, 0.92f);
        return true;
    }

    case Klang::VexModulZerstoert: {
        // Metallische Modul-Explosion + scherende Stahl-Obertöne + Kurzschluss-Funken.
        constexpr double DAUER = 1.15;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        double lp = 0.0, mid = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double r = rausch.naechstesF();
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
            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.42 * (blast + stahl + funken)) * einAus(t, DAUER, 0.001, 0.12));
        }
        normalisiere(aus.daten, 0.94f);
        return true;
    }

    case Klang::VexExoSprung: {
        // Hydraulischer Schubdüsen-Stoß + schwerer Schockwellen-Wumms.
        constexpr double DAUER = 0.95;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        double pSub = 0.0, pJet = 0.0, lp = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double r = rausch.naechstesF();
            lp += 0.14 * (r - lp);
            const double subF = 28.0 + 68.0 * std::exp(-t * 8.5);
            pSub += 2.0 * PI_D * subF / RATE;
            const double jetF = 380.0 - 240.0 * std::min(t / 0.45, 1.0);
            pJet += 2.0 * PI_D * jetF / RATE;
            const double wumms = 1.20 * std::sin(pSub) * std::exp(-t * 4.2);
            const double schub = 0.85 * std::exp(-t * 5.5) * (0.75 * lp + 0.45 * (r - lp)) +
                                 0.34 * std::sin(pJet) * std::exp(-t * 7.0);
            const double servo = 0.36 * std::exp(-t * 22.0) * (std::sin(2.0 * PI_D * 520.0 * t) + 0.5 * std::sin(2.0 * PI_D * 1090.0 * t));
            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.40 * (wumms + schub + servo)) * einAus(t, DAUER, 0.002, 0.12));
        }
        normalisiere(aus.daten, 0.92f);
        return true;
    }

    case Klang::VexLeibwaechterRuf: {
        // Taktische Alarm-Sirene + Funk-Befehl-Bestätigung für Leibwache.
        constexpr double DAUER = 1.20;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        double pSir = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double r = rausch.naechstesF();
            // Funk-Squelch am Start
            const double funk = (t < 0.07) ? 0.42 * std::exp(-t * 42.0) * r : 0.0;
            // Zwei drängende taktische Sirenen-Impulse (0,06..0,82 s)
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
            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.18 * (funk + sirene + piep)) * einAus(t, DAUER, 0.003, 0.08));
        }
        normalisiere(aus.daten, 0.88f);
        return true;
    }

    case Klang::VexBesiegt: {
        // Kraftvolle Sieg-/Buff-Fanfare: tiefer Triumph-Impact + strahlende D-Dur-Blech/Synth-Fanfare.
        constexpr double DAUER = 1.85;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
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
            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.18 * (impact + fanfare)) * einAus(t, DAUER, 0.003, 0.20));
        }
        normalisiere(aus.daten, 0.90f);
        return true;
    }

    case Klang::PhantomShurikenWurf: {
        // Knackiger Einzelwurf eines Shurikens (scharfer Luft-Zisch-Whoosh + feines Stahl-Zirpen für die 3er-Salve).
        constexpr double DAUER = 0.22;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        double hpPrev = 0.0;
        double hpVal = 0.0;
        double bpVal = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double r = static_cast<double>(rausch.naechstesF());
            hpVal = 0.86 * (hpVal + r - hpPrev);
            hpPrev = r;
            bpVal += 0.26 * (hpVal - bpVal);

            const double zisch = std::min(t / 0.005, 1.0) * std::exp(-t * 28.0) * (0.88 * hpVal + 0.58 * bpVal);
            const double f1 = 3550.0 - 1250.0 * std::min(t / 0.12, 1.0);
            const double f2 = f1 * 1.56;
            const double stahl = std::exp(-t * 36.0) * (0.32 * std::sin(2.0 * PI_D * f1 * t) +
                                                        0.18 * std::sin(2.0 * PI_D * f2 * t));
            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.25 * (zisch + stahl)) * einAus(t, DAUER, 0.002, 0.04));
        }
        normalisiere(aus.daten, 0.88f);
        return true;
    }

    case Klang::EmpKnistern: {
        // Elektrisches Störknistern + kurzes 120-Hz-Brummen während aktiver EMP-Störung.
        constexpr double DAUER = 0.34;
        const int n = static_cast<int>(DAUER * RATE);
        aus.daten.resize(static_cast<std::size_t>(n));
        double hpPrev = 0.0;
        double hpVal = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double r = static_cast<double>(rausch.naechstesF());
            hpVal = 0.88 * (hpVal + r - hpPrev);
            hpPrev = r;
            const double knister = (std::fabs(r) > 0.72 ? 1.45 : 0.28) * hpVal;
            const double brumm = 0.24 * std::sin(2.0 * PI_D * 120.0 * t) + 0.14 * std::sin(2.0 * PI_D * 240.0 * t);
            aus.daten[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.15 * (knister + brumm)) * einAus(t, DAUER, 0.015, 0.08));
        }
        normalisiere(aus.daten, 0.62f);
        return true;
    }

    default:
        return false;
    }
}

namespace {

bool vexTaktBereit(bool& hat, std::uint64_t& gemerkt, std::uint64_t jetzt, std::uint64_t abstand) {
    if (hat && jetzt < gemerkt) hat = false;
    return !hat || (jetzt - gemerkt) >= abstand;
}

} // namespace

bool pruefeVexStimme(const Ereignis& e, const Welt& welt, VexStimmeTaktSperre& sperre, VexStimmeTreffer& aus) {
    const std::uint64_t takt = welt.zustand().takt;
    auto nimm = [&](Klang k, int linie, float verzoegerung, float dauer, std::uint64_t minAbstand) -> bool {
        if (minAbstand > 0u && !vexTaktBereit(sperre.hatStimme, sperre.letzterStimmeTakt, takt, minAbstand)) {
            return false;
        }
        sperre.hatStimme = true;
        sperre.letzterStimmeTakt = takt;
        aus = {k, linie, verzoegerung, dauer};
        return true;
    };

    switch (e.art) {
    case EreignisArt::VexLandung:
        return nimm(Klang::BossVexLandung, 1, e.verzoegerung + 0.45f, 3.85f, 0u);
    case EreignisArt::VexPhaseWechsel:
        if (e.wert >= 3) return nimm(Klang::BossVexPhase3, 3, e.verzoegerung + 0.35f, 4.70f, 0u);
        return nimm(Klang::BossVexPhase2, 2, e.verzoegerung + 0.35f, 5.30f, 0u);
    case EreignisArt::VexLaserWarnung:
        return nimm(Klang::BossVexLaser, 4, e.verzoegerung + 0.05f, 3.40f, 210u);
    case EreignisArt::VexRaketenFaecher:
        return nimm(Klang::BossVexRaketen, 5, e.verzoegerung + 0.15f, 2.60f, 210u);
    case EreignisArt::VexStromausfallHack:
        return nimm(Klang::BossVexStromausfall, 6, e.verzoegerung + 0.35f, 4.20f, 180u);
    case EreignisArt::VexSchildUeberladung:
        return nimm(Klang::BossVexSchild, 7, e.verzoegerung + 0.15f, 2.70f, 210u);
    case EreignisArt::VexSchildBruch:
    case EreignisArt::VexModulZerstoert:
        if (!welt.zustand().spiel.vex.aktiv) return false;
        if (!vexTaktBereit(sperre.hatModul, sperre.letzterModulTakt, takt, 360u)) return false;
        if (!vexTaktBereit(sperre.hatStimme, sperre.letzterStimmeTakt, takt, 150u)) return false;
        sperre.hatModul = true;
        sperre.letzterModulTakt = takt;
        return nimm(Klang::BossVexModul, 8, e.verzoegerung + 0.22f, 4.30f, 0u);
    case EreignisArt::VexLeibwaechterRuf:
        return nimm(Klang::BossVexLeibwaechter, 9, e.verzoegerung + 0.30f, 3.75f, 180u);
    case EreignisArt::VexBesiegt:
        return nimm(Klang::BossVexTod, 10, e.verzoegerung + 0.05f, 6.75f, 0u);
    default:
        return false;
    }
}

bool spieleTrackEreignisEvents(const Ereignis& e, const TonEreignisKontext& ctx) {
    const std::uint64_t takt = ctx.welt.zustand().takt;
    static TaktSperre sPyroFlammeRuf;
    static TaktSperre sPhantomTeleport;
    static TaktSperre sPhantomKatanaRuf;
    static TaktSperre sPhantomShurikenRuf;
    static TaktSperre sSentryRuf;

    switch (e.art) {
    case EreignisArt::SpezialWelleAnkuendigung: {
        const auto art = static_cast<SpezialWelle>(e.wert);
        if (art == SpezialWelle::Stromausfall) {
            if (e.staerke < 0.0f) {
                ctx.ton.spiele(Klang::StromAn, nullptr, 0.92f, 1.0f);
            } else if (e.staerke > 0.5f) {
                ctx.ton.spiele(Klang::Stromausfall, nullptr, 1.0f, 1.0f);
            } else {
                ctx.ton.spiele(Klang::AuftragStart, nullptr, 0.82f, 0.86f);
            }
        } else if (art == SpezialWelle::JuggernautEinsatz && e.staerke > 0.5f) {
            ctx.ton.spiele(Klang::JuggernautHorn, nullptr, 0.95f, 0.92f);
        } else {
            ctx.ton.spiele(Klang::AuftragStart, nullptr, e.staerke > 0.5f ? 0.95f : 0.78f,
                           e.staerke > 0.5f ? 1.05f : 0.92f);
        }
        return true;
    }
    case EreignisArt::AuftragStart:
        ctx.ton.spiele(Klang::AuftragStart, nullptr, 0.88f, e.wert == static_cast<int>(MiniAuftragArt::Hvt) ? 1.0f : 1.08f);
        return true;
    case EreignisArt::AuftragErledigt:
        ctx.ton.spiele(Klang::AuftragErfolg, nullptr, 0.95f, 1.0f);
        return true;
    case EreignisArt::AuftragGescheitert:
        ctx.ton.spiele(Klang::AuftragStart, nullptr, 0.72f, 0.68f);
        return true;
    case EreignisArt::BeuteSelten: {
        const auto stufe = static_cast<BeuteSeltenheit>(e.wert);
        const float hoehe = stufe == BeuteSeltenheit::Legendaer ? 1.22f
                            : (stufe == BeuteSeltenheit::Episch ? 1.08f : 0.96f);
        if (e.staerke > 0.5f) {
            // Aufgehoben: direkt beim Spieler
            ctx.ton.spiele(Klang::BeuteDrop, nullptr, 0.90f, hoehe);
        } else {
            // Gefallen: räumlich in der Welt
            ctx.ton.spiele(Klang::BeuteDrop, &e.ort, 0.82f, hoehe, 0.0f, ctx.verdeckt(e.ort));
        }
        return true;
    }
    case EreignisArt::KillstreakBereit: {
        const float hoehe = e.wert >= 3 ? 1.18f : (e.wert == 2 ? 1.08f : 0.98f);
        ctx.ton.spiele(Klang::AuftragErfolg, nullptr, 0.86f, hoehe);
        return true;
    }
    case EreignisArt::UavAktiv: {
        const bool eigener = ctx.eigenerPlatz < 0 || e.spieler < 0 || e.spieler == ctx.eigenerPlatz;
        if (eigener) {
            ctx.ton.spiele(Klang::UavStart, nullptr, 0.90f, 1.0f);
            ctx.ton.spiele(Klang::UavPuls, nullptr, 0.65f, 1.0f, 0.75f);
        } else {
            // Mitspieler-UAV: dezenter Funk-Hinweis statt eigenem Aktivierungs-Signal
            ctx.ton.spiele(Klang::UavStart, nullptr, 0.44f, 1.08f);
        }
        return true;
    }
    case EreignisArt::MoerserAnflug:
        ctx.ton.spiele(Klang::MoerserPfeifen, &e.ort, 0.92f, ctx.tonhoehe(0.06f), 0.0f, ctx.verdeckt(e.ort));
        return true;
    case EreignisArt::MoerserEinschlag:
        ctx.ton.spiele(Klang::Explosion, &e.ort, 1.0f, 0.82f * ctx.tonhoehe(0.05f), 0.0f, ctx.verdeckt(e.ort));
        return true;
    case EreignisArt::OverdriveAktiv: {
        const bool eigener = ctx.eigenerPlatz < 0 || e.spieler < 0 || e.spieler == ctx.eigenerPlatz;
        if (eigener) {
            ctx.ton.spiele(Klang::OverdriveAktiv, nullptr, 0.95f, 1.0f);
        } else {
            // Mitspieler-Overdrive: nur räumlich beim Mitspieler hörbar (kein 2D-Eigen-Effekt)
            ctx.ton.spiele(Klang::OverdriveAktiv, &e.ort, 0.50f, 1.05f, 0.0f, ctx.verdeckt(e.ort));
        }
        return true;
    }
    // --- Boss-Offensive Phase 1 (Pyromane, Phantom, Techniker/Pionier) ---
    case EreignisArt::PyroFlamme: {
        // Begrenzung auf ~4,3 Auslösungen/s (alle 14 Takte), falls der Flammenstrahl taktweise emittiert wird:
        // die 0,58-s-Aufnahme überlappt so organisch als satter Dauer-Strahl ohne Stimmen-Stottern.
        static TaktSperre sPyroFlammeTon;
        if (sPyroFlammeTon.bereit(takt, 14u)) {
            ctx.ton.spiele(Klang::PyroFlamme, &e.ort, 0.94f, ctx.tonhoehe(0.06f), e.verzoegerung, ctx.verdeckt(e.ort));
            sPyroFlammeTon.markiere(takt);
        }
        if (sPyroFlammeRuf.bereit(takt, 540u)) {
            ctx.ton.spiele(Klang::BossPyroFlamme, &e.ort, 1.0f, 1.0f, e.verzoegerung + 0.08f, ctx.verdeckt(e.ort));
            sPyroFlammeRuf.markiere(takt);
        }
        return true;
    }
    case EreignisArt::PyroTankExplosion:
        ctx.ton.spiele(Klang::PyroTankExplosion, &e.ort, 1.0f, ctx.tonhoehe(0.04f), e.verzoegerung, ctx.verdeckt(e.ort));
        ctx.ton.spiele(Klang::FeuerKnistern, &e.ort, 0.78f, ctx.tonhoehe(0.07f), e.verzoegerung + 0.35f,
                       ctx.verdeckt(e.ort));
        if (hatLebendenBossNahe(ctx.welt, GegnerTyp::Pyromane, e.ort, 4.0f)) {
            ctx.ton.spiele(Klang::BossPyroTank, &e.ort, 1.0f, 1.0f, e.verzoegerung + 0.28f, ctx.verdeckt(e.ort));
        }
        return true;
    case EreignisArt::GegnerDmr:
        ctx.ton.spiele(Klang::SchussDmrGedaempft, &e.ort, 0.96f, ctx.tonhoehe(0.05f) * 0.96f, e.verzoegerung,
                       ctx.verdeckt(e.ort));
        return true;
    case EreignisArt::PhantomTeleport: {
        // Im Nahbereich (< 6 m, z. B. direkt hinter dem Spieler) nicht dumpf dämpfen, damit der Teleport sofort lesbar ist.
        const bool nah = laenge(e.ort - ctx.hoererOrt) < 6.0f;
        ctx.ton.spiele(Klang::PhantomTeleport, &e.ort, 1.0f, ctx.tonhoehe(0.04f), e.verzoegerung,
                       nah ? false : ctx.verdeckt(e.ort));
        ctx.ton.spiele(Klang::BossPhantomTeleport, &e.ort, 1.0f, 1.0f, e.verzoegerung + 0.08f, false);
        sPhantomTeleport.markiere(takt);
        return true;
    }
    case EreignisArt::PhantomKatanaZiehen: {
        const bool nah = laenge(e.ort - ctx.hoererOrt) < 5.0f;
        ctx.ton.spiele(Klang::PhantomKatanaZiehen, &e.ort, 1.0f, ctx.tonhoehe(0.03f), e.verzoegerung,
                       nah ? false : ctx.verdeckt(e.ort));
        return true;
    }
    case EreignisArt::PhantomKatanaHieb: {
        const float dist = laenge(e.ort - ctx.hoererOrt);
        const bool nah = dist < 5.0f;
        ctx.ton.spiele(Klang::PhantomKatanaHieb, &e.ort, 1.0f, ctx.tonhoehe(0.04f), e.verzoegerung,
                       nah ? false : ctx.verdeckt(e.ort));
        if (sPhantomTeleport.bereit(takt, 90u) && sPhantomKatanaRuf.bereit(takt, 180u)) {
            ctx.ton.spiele(Klang::BossPhantomKatana, &e.ort, 1.0f, 1.0f, e.verzoegerung, false);
            sPhantomKatanaRuf.markiere(takt);
        }
        if (e.wert == 1) {
            ctx.ton.spiele(Klang::MesserTreffer, dist < 2.8f ? nullptr : &e.ort, 0.78f, ctx.tonhoehe(0.05f),
                           e.verzoegerung + 0.05f, nah ? false : ctx.verdeckt(e.ort));
        }
        return true;
    }
    case EreignisArt::PhantomShurikenWurf: {
        const bool nah = laenge(e.ort - ctx.hoererOrt) < 6.0f;
        ctx.ton.spiele(Klang::PhantomShurikenWurf, &e.ort, 0.96f, ctx.tonhoehe(0.05f), e.verzoegerung,
                       nah ? false : ctx.verdeckt(e.ort));
        if (sPhantomTeleport.bereit(takt, 180u) && sPhantomShurikenRuf.bereit(takt, 600u)) {
            ctx.ton.spiele(Klang::BossPhantomKampf, &e.ort, 1.0f, 1.0f, e.verzoegerung + 0.06f,
                           nah ? false : ctx.verdeckt(e.ort));
            sPhantomShurikenRuf.markiere(takt);
        }
        return true;
    }
    case EreignisArt::SentryAufbau:
        ctx.ton.spiele(Klang::SentryAufbau, &e.ort, 0.95f, ctx.tonhoehe(0.04f), e.verzoegerung, ctx.verdeckt(e.ort));
        if (sSentryRuf.bereit(takt, 420u)) {
            ctx.ton.spiele(Klang::BossTechnikerSentry, &e.ort, 1.0f, 1.0f, e.verzoegerung + 0.15f, ctx.verdeckt(e.ort));
            sSentryRuf.markiere(takt);
        }
        return true;
    case EreignisArt::SentryZiel: {
        const bool prioAggro = e.wert == 1;
        const float laut = prioAggro ? 1.0f : 0.82f;
        const float hoehe = prioAggro ? (1.14f * ctx.tonhoehe(0.03f)) : ctx.tonhoehe(0.04f);
        ctx.ton.spiele(Klang::SentryZiel, &e.ort, laut, hoehe, e.verzoegerung,
                       prioAggro ? false : ctx.verdeckt(e.ort));
        return true;
    }
    case EreignisArt::SentrySchuss:
        ctx.ton.spiele(Klang::SentrySchuss, &e.ort, 0.94f, ctx.tonhoehe(0.05f), e.verzoegerung, ctx.verdeckt(e.ort));
        return true;
    case EreignisArt::DrohneExplosion: {
        ctx.ton.spiele(Klang::DrohneExplosion, &e.ort, 1.0f, ctx.tonhoehe(0.04f), e.verzoegerung, ctx.verdeckt(e.ort));
        if (e.wert >= 0 && hatLebendenBossNahe(ctx.welt, GegnerTyp::Techniker, e.ort, 4.0f)) {
            ctx.ton.spiele(Klang::BossTechnikerDrohne, &e.ort, 1.0f, 1.0f, e.verzoegerung + 0.25f, ctx.verdeckt(e.ort));
        }
        const bool eigenerAbschuss = ctx.eigenerPlatz < 0 || e.wert == ctx.eigenerPlatz;
        if (eigenerAbschuss) {
            ctx.ton.spiele(Klang::HitmarkerPanzer, nullptr, 0.85f, 1.18f);
        }
        return true;
    }
    case EreignisArt::EmpExplosion: {
        ctx.ton.spiele(Klang::EmpExplosion, &e.ort, 1.0f, ctx.tonhoehe(0.03f), e.verzoegerung, false);
        if (e.staerke > 0.0f && laenge(e.ort - ctx.hoererOrt) <= e.staerke) {
            ctx.ton.spiele(Klang::EmpExplosion, nullptr, 0.48f, 0.94f, e.verzoegerung + 0.03f);
        }
        return true;
    }
    // --- Boss-Offensive Phase 2: BIG BOSS Kommandant VEX ---
    // VEX-Voice-Lines + HUD-Untertitel laufen zentral über pruefeVexStimme(...) in haupt_takt.cpp.
    case EreignisArt::VexAnkuendigung:
        ctx.ton.spiele(Klang::VexAnkuendigung, nullptr, 1.0f, 1.0f, e.verzoegerung);
        ctx.ton.spiele(Klang::VexDuesen, &e.ort, 0.95f, ctx.tonhoehe(0.03f), e.verzoegerung + 0.12f, false);
        return true;
    case EreignisArt::VexLandung:
        ctx.ton.spiele(Klang::VexLandung, &e.ort, 1.0f, ctx.tonhoehe(0.03f), e.verzoegerung, false);
        ctx.ton.spiele(Klang::VexLandung, nullptr, 0.55f, 0.88f, e.verzoegerung);
        return true;
    case EreignisArt::VexPhaseWechsel:
        if (e.wert >= 3) {
            ctx.ton.spiele(Klang::VexPhaseWechsel, &e.ort, 0.90f, 0.92f, e.verzoegerung, false);
            ctx.ton.spiele(Klang::VexOverdrive, nullptr, 0.96f, 1.0f, e.verzoegerung + 0.14f);
        } else {
            ctx.ton.spiele(Klang::VexPhaseWechsel, &e.ort, 1.0f, ctx.tonhoehe(0.03f), e.verzoegerung, false);
            ctx.ton.spiele(Klang::VexPhaseWechsel, nullptr, 0.45f, 0.94f, e.verzoegerung);
        }
        return true;
    case EreignisArt::VexLaserWarnung:
        ctx.ton.spiele(Klang::VexLaser, &e.ort, 1.0f, ctx.tonhoehe(0.02f), e.verzoegerung, false);
        ctx.ton.spiele(Klang::VexLaser, nullptr, 0.36f, 1.0f, e.verzoegerung);
        return true;
    case EreignisArt::VexFackel:
        ctx.ton.spiele(Klang::VexFackel, &e.ort, 0.96f, ctx.tonhoehe(0.05f), e.verzoegerung, ctx.verdeckt(e.ort));
        return true;
    case EreignisArt::VexRaketenFaecher:
        ctx.ton.spiele(Klang::VexRaketen, &e.ort, 1.0f, ctx.tonhoehe(0.03f), e.verzoegerung, false);
        ctx.ton.spiele(Klang::VexRaketen, nullptr, 0.36f, 1.0f, e.verzoegerung);
        return true;
    case EreignisArt::VexStromausfallHack:
        ctx.ton.spiele(Klang::VexStromausfallHack, nullptr, 1.0f, 1.0f, e.verzoegerung);
        return true;
    case EreignisArt::VexSchildUeberladung:
        ctx.ton.spiele(Klang::VexSchildUeberladung, &e.ort, 1.0f, ctx.tonhoehe(0.03f), e.verzoegerung, false);
        return true;
    case EreignisArt::VexSchildBruch:
        ctx.ton.spiele(Klang::VexSchildBruch, &e.ort, 1.0f, ctx.tonhoehe(0.03f), e.verzoegerung, false);
        ctx.ton.spiele(Klang::HitmarkerPanzer, nullptr, 0.84f, 1.22f, e.verzoegerung);
        return true;
    case EreignisArt::VexModulZerstoert:
        ctx.ton.spiele(Klang::VexModulZerstoert, &e.ort, 1.0f, ctx.tonhoehe(0.04f), e.verzoegerung, false);
        ctx.ton.spiele(Klang::PanzerungBruch, nullptr, 0.72f, 0.88f, e.verzoegerung);
        return true;
    case EreignisArt::VexExoSprung:
        ctx.ton.spiele(Klang::VexExoSprung, &e.ort, 1.0f, ctx.tonhoehe(0.04f), e.verzoegerung, false);
        return true;
    case EreignisArt::VexLeibwaechterRuf:
        ctx.ton.spiele(Klang::VexLeibwaechterRuf, nullptr, 0.96f, 1.0f, e.verzoegerung);
        return true;
    case EreignisArt::VexBesiegt:
        ctx.ton.spiele(Klang::VexBesiegt, nullptr, 1.0f, 1.0f, e.verzoegerung);
        return true;
    default:
        return false;
    }
}

} // namespace milly
