// Kleine Rechen-Helfer, die alle Teile der Spielregeln (spiel*.cpp) gemeinsam
// benutzen. Nur für den Kern; die Darstellung braucht sie nicht.
#pragma once

#include "kern/mathe.h"
#include "kern/takt.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace milly::spielhilfe {

inline constexpr float DT = static_cast<float>(TAKT_DAUER);
inline constexpr float MAX_NEIGUNG = 1.5f;       // knapp unter senkrecht
inline constexpr float KUGEL_STOSS = 160.0f;     // Stoß auf einen umfallenden Körper
inline constexpr float SCHROT_WURF = 2.2f;       // Schrot wirft den Körper so viel stärker (M5a)
inline constexpr float SOLDAT_AUGENHOEHE = 1.6f;
inline constexpr float SCHRITT_ZYKLUS = 1.6f;    // Meter pro Doppelschritt eines Soldaten

inline Vec3 waagerecht(Vec3 v) {
    return {v.x, 0.0f, v.z};
}

// Nähert einen Vektor dem Ziel an, höchstens um `schritt`.
inline Vec3 naehere(Vec3 wert, Vec3 ziel, float schritt) {
    const Vec3 d = ziel - wert;
    const float l = laenge(d);
    if (l <= schritt || l < 1.0e-6f) return ziel;
    return wert + d * (schritt / l);
}

inline bool neuGedrueckt(std::uint32_t jetzt, std::uint32_t vorher, std::uint32_t taste) {
    return (jetzt & taste) && !(vorher & taste);
}

// Koop-Skalierung: 1 + faktor × (Spieler − 1), z. B. 0,50 -> 2 Spieler 1,5×, 4 Spieler 2,5×.
inline float koopSkala(float faktorProSpieler, int spieler) {
    return 1.0f + std::max(faktorProSpieler, 0.0f) * static_cast<float>(std::max(spieler - 1, 0));
}

} // namespace milly::spielhilfe
