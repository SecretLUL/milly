// Interne Konstanten und Koop-Anti-Camp-Helfer für core/game_enemies.cpp und core/game_enemies_specialists.cpp.
#pragma once

#include "core/game_helpers.h"
#include "core/game_state.h"
#include "core/map.h"
#include "core/navigation.h"
#include "core/random.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <vector>

namespace milly::gegner_intern {

using namespace spielhilfe;

inline constexpr float GEGNER_AUGE_GEDUCKT = 1.0f;

// Koop Anti-Camp-Schutz für am Boden liegende Spieler (solange mindestens ein Mitspieler steht).
inline constexpr float DOWNED_STEHEND_NAH = 5.0f;      // Stehender Mitspieler direkt beim Downed-Spieler (z. B. beim Aufheben)
inline constexpr float DOWNED_KAMPF_NAH = 9.5f;        // Gegner kämpft aktiv auf kurze Distanz gegen einen stehenden Spieler
inline constexpr float DOWNED_MEIDE_RADIUS = 8.5f;     // Wegpunkte / Geräusche in diesem Radius um isolierten Downed-Spieler meiden
inline constexpr float DOWNED_ANTI_CAMP_RADIUS = 8.0f; // Gegner in diesem Radius um isolierten Downed-Spieler aktiv abrücken lassen
inline constexpr float DOWNED_HALT_MIN = 9.5f;         // Nicht näher als so weit an einem isolierten Downed-Spieler stehen bleiben
inline constexpr float DOWNED_DECKUNG_MIN = 10.5f;     // Deckungen, Suchpunkte, Granatziele & Sniper-Plätze mindestens so weit weg
inline constexpr float DOWNED_AUSWEICH_ZIEL = 12.5f;   // Zielabstand beim aktiven Abrücken vom Downed-Spieler
inline constexpr float DOWNED_HOEHEN_TOLERANZ = 3.5f;  // Höhenunterschied für gleiches Stockwerk

struct KoopBodenLage {
    std::array<Vec3, MAX_KOOP_SPIELER> stehend{};
    int anzahlStehend = 0;
    std::array<Vec3, MAX_KOOP_SPIELER> isoliertBoden{};
    int anzahlIsoliert = 0;

    bool hatStehende() const { return anzahlStehend > 0; }
    bool hatIsolierte() const { return anzahlStehend > 0 && anzahlIsoliert > 0; }

    bool stehenderNahAn(Vec3 ort, float radius, float hoehenToleranz = DOWNED_HOEHEN_TOLERANZ) const {
        for (int i = 0; i < anzahlStehend; ++i) {
            if (std::fabs(ort.y - stehend[static_cast<std::size_t>(i)].y) > hoehenToleranz) continue;
            if (abstandWaagerecht(ort, stehend[static_cast<std::size_t>(i)]) < radius) return true;
        }
        return false;
    }

    int nahAnIsoliertemBoden(Vec3 ort, float radius) const {
        int bester = -1;
        float bestD = radius;
        for (int i = 0; i < anzahlIsoliert; ++i) {
            const Vec3& bo = isoliertBoden[static_cast<std::size_t>(i)];
            if (std::fabs(ort.y - bo.y) > DOWNED_HOEHEN_TOLERANZ) continue;
            const float d = abstandWaagerecht(ort, bo);
            if (d < bestD) {
                bestD = d;
                bester = i;
            }
        }
        return bester;
    }

    float minAbstandZuIsoliertemBoden(Vec3 ort) const {
        float best = 1.0e9f;
        for (int i = 0; i < anzahlIsoliert; ++i) {
            const Vec3& bo = isoliertBoden[static_cast<std::size_t>(i)];
            if (std::fabs(ort.y - bo.y) > DOWNED_HOEHEN_TOLERANZ) continue;
            best = std::min(best, abstandWaagerecht(ort, bo));
        }
        return best;
    }
};

template <typename Slots>
inline KoopBodenLage leseKoopBodenLage(bool koopAktiv, const Slots& slots) {
    KoopBodenLage lage;
    if (!koopAktiv) return lage;
    std::array<Vec3, MAX_KOOP_SPIELER> alleBoden{};
    int anzahlBoden = 0;
    for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
        const auto& sl = slots[static_cast<std::size_t>(p)];
        if (!sl.belegt || sl.spieler.tot || sl.spieler.ausgeblutet) continue;
        if (sl.spieler.amBodenLiegt) {
            alleBoden[static_cast<std::size_t>(anzahlBoden++)] = sl.spieler.ort;
        } else {
            lage.stehend[static_cast<std::size_t>(lage.anzahlStehend++)] = sl.spieler.ort;
        }
    }
    if (lage.anzahlStehend == 0) return lage;
    for (int b = 0; b < anzahlBoden; ++b) {
        const Vec3& bo = alleBoden[static_cast<std::size_t>(b)];
        if (!lage.stehenderNahAn(bo, DOWNED_STEHEND_NAH)) {
            lage.isoliertBoden[static_cast<std::size_t>(lage.anzahlIsoliert++)] = bo;
        }
    }
    return lage;
}

inline bool laeuftVomBodenWeg(Vec3 gegnerOrt, Vec3 tempo, Vec3 bodenOrt) {
    const Vec3 v = waagerecht(tempo);
    const float speed = laenge(v);
    if (speed < 0.45f) return false;
    const Vec3 weg = waagerecht(gegnerOrt - bodenOrt);
    const float dist = laenge(weg);
    if (dist < 0.15f) return true;
    return skalar(v * (1.0f / speed), weg * (1.0f / dist)) > 0.15f;
}

inline bool laeuftAufBodenZu(Vec3 gegnerOrt, Vec3 tempo, Vec3 bodenOrt) {
    const Vec3 v = waagerecht(tempo);
    const float speed = laenge(v);
    if (speed < 0.4f) return false;
    const Vec3 zuBoden = waagerecht(bodenOrt - gegnerOrt);
    const float dist = laenge(zuBoden);
    if (dist < 0.2f) return false;
    return skalar(v * (1.0f / speed), zuBoden * (1.0f / dist)) > 0.35f;
}

// Sucht deterministisch einen begehbaren Punkt außerhalb des Anti-Camp-Radius aller isolierten Downed-Spieler
// (bevorzugt in Richtung des stehenden Ziel-Spielers `stehOrt`, für Sniper draußen auf Abstand).
inline std::optional<Vec3> findeAusweichZielVonBoden(const Navigation& nav, const KoopBodenLage& lage,
                                                     Vec3 gegnerOrt, Vec3 stehOrt, Vec3 bodenOrt,
                                                     bool meideGebaeude, float minAbstandStehend,
                                                     const std::vector<Gebaeude>& gebaeude,
                                                     const std::vector<Vec3>& eingaenge,
                                                     Zufall& zufall, std::size_t nummer) {
    auto imGeb = [&](Vec3 p) {
        for (const Gebaeude& geb : gebaeude) {
            if (geb.enthaelt(p)) return true;
        }
        return false;
    };
    auto imTor = [&](Vec3 p) {
        for (const Vec3& tor : eingaenge) {
            if (abstandWaagerecht(p, tor) < 6.0f) return true;
        }
        return false;
    };
    auto taugt = [&](Vec3 p) {
        if (lage.nahAnIsoliertemBoden(p, DOWNED_DECKUNG_MIN) >= 0) return false;
        if (meideGebaeude && (imGeb(p) || imTor(p))) return false;
        return true;
    };

    // 1. Direkt zum stehenden Mitspieler vorrücken, wenn dieser selbst weit genug vom Downed-Spieler weg ist
    //    (nicht für Sniper/Grenadier mit Mindestabstand).
    if (!meideGebaeude && minAbstandStehend <= 0.0f &&
        lage.nahAnIsoliertemBoden(stehOrt, DOWNED_DECKUNG_MIN) < 0) {
        if (const auto p = nav.naechsterPunkt(stehOrt, 3.0f, false, meideGebaeude); p && taugt(*p)) {
            const Vec3 zuSteh = waagerecht(*p - gegnerOrt);
            const Vec3 zuDown = waagerecht(bodenOrt - gegnerOrt);
            const float lSteh = laenge(zuSteh);
            const float lDown = laenge(zuDown);
            const bool genauDazwischen =
                lSteh > 2.0f && lDown > 0.3f && lDown < lSteh &&
                skalar(zuSteh * (1.0f / lSteh), zuDown * (1.0f / lDown)) > 0.80f;
            if (!genauDazwischen) return *p;
        }
    }

    // 2. Gezielt Punkte rund um den Downed-Spieler in >= 12,5 m Abstand prüfen (bevorzugt Richtung stehender Spieler).
    Vec3 basis = waagerecht(stehOrt - bodenOrt);
    if (laenge(basis) < 0.25f) basis = waagerecht(gegnerOrt - bodenOrt);
    if (laenge(basis) < 0.25f) {
        const float w = static_cast<float>(nummer % 8) * (0.25f * PI);
        basis = {std::sin(w), 0.0f, std::cos(w)};
    } else {
        basis = normiert(basis);
    }
    const float basisWinkel = std::atan2(basis.x, basis.z);
    const float seitVorzeichen = (nummer & 1u) == 0u ? 1.0f : -1.0f;
    const float winkelVersatz[8] = {
        0.0f,
        0.55f * seitVorzeichen,
        -0.55f * seitVorzeichen,
        1.15f * seitVorzeichen,
        -1.15f * seitVorzeichen,
        1.85f * seitVorzeichen,
        -1.85f * seitVorzeichen,
        PI,
    };
    const float radien[2] = {DOWNED_AUSWEICH_ZIEL, DOWNED_AUSWEICH_ZIEL + 4.0f};

    std::optional<Vec3> bestes;
    float besterWert = -1.0e9f;
    for (float r : radien) {
        for (float dv : winkelVersatz) {
            const float w = basisWinkel + dv;
            const Vec3 wunsch{bodenOrt.x + std::sin(w) * r, gegnerOrt.y, bodenOrt.z + std::cos(w) * r};
            const auto p = nav.naechsterPunkt(wunsch, 3.5f, false, meideGebaeude);
            if (!p || !taugt(*p)) continue;
            const float zuSteh = abstandWaagerecht(*p, stehOrt);
            const float zuGegner = abstandWaagerecht(*p, gegnerOrt);
            float wert = -0.35f * zuGegner;
            if (minAbstandStehend > 0.0f) {
                wert += zuSteh >= minAbstandStehend ? 20.0f : -(minAbstandStehend - zuSteh) * 3.0f;
            } else {
                wert -= 0.85f * zuSteh;
            }
            if (wert > besterWert) {
                besterWert = wert;
                bestes = *p;
            }
        }
        if (bestes) return bestes;
    }

    // 3. Fallback: zufällige Punkte auf der Map außerhalb des Anti-Camp-Radius (oder größter Abstand).
    std::optional<Vec3> notfall;
    float notfallAbstand = -1.0f;
    for (int versuch = 0; versuch < 8; ++versuch) {
        const auto p = nav.zufallsPunktAufKarte(zufall, meideGebaeude);
        if (!p) break;
        if (taugt(*p)) return *p;
        const float d = lage.minAbstandZuIsoliertemBoden(*p);
        if (d > notfallAbstand) {
            notfallAbstand = d;
            notfall = *p;
        }
    }
    return notfall;
}

} // namespace milly::gegner_intern
