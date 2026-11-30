// Kleine Rechen-Bausteine für den Spielkern (Vektoren und 4x4-Matrizen).
// Eigener Code, damit der Kern keine Grafik-Bibliothek braucht.
//
// Koordinaten: X nach rechts, Y nach oben, Z nach vorn. Längen in Metern,
// Winkel im Bogenmaß.
#pragma once

#include <algorithm>
#include <cmath>

namespace milly {

inline constexpr float PI = 3.14159265358979323846f;

inline float gradZuBogen(float grad) { return grad * PI / 180.0f; }

// Sanfter Übergang 0..1 (Smoothstep). Eine Stelle für Kern, Darstellung und Waffen (Refactoring Phase 3).
inline float sanft(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

struct Vec3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

inline Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator-(Vec3 a) { return {-a.x, -a.y, -a.z}; }
inline Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline Vec3& operator+=(Vec3& a, Vec3 b) {
    a = a + b;
    return a;
}
inline float skalar(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 kreuz(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float laenge(Vec3 a) { return std::sqrt(skalar(a, a)); }
// Vektor der Länge 1 in dieselbe Richtung (Nullvektor bleibt Nullvektor).
inline Vec3 normiert(Vec3 a) {
    const float l = laenge(a);
    return l > 1.0e-8f ? a * (1.0f / l) : Vec3{};
}

inline float mische(float a, float b, float t) { return a + (b - a) * t; }
inline Vec3 mische(Vec3 a, Vec3 b, float t) {
    return {mische(a.x, b.x, t), mische(a.y, b.y, t), mische(a.z, b.z, t)};
}

// Nähert wert dem ziel an, höchstens um schritt.
inline float naehere(float wert, float ziel, float schritt) {
    if (wert < ziel) return std::min(wert + schritt, ziel);
    return std::max(wert - schritt, ziel);
}

// Kleinster Unterschied zwischen zwei Winkeln, Ergebnis in -PI..PI.
inline float winkelUnterschied(float von, float nach) {
    float d = std::fmod(nach - von, 2.0f * PI);
    if (d > PI) d -= 2.0f * PI;
    if (d < -PI) d += 2.0f * PI;
    return d;
}

// Blickrichtung aus Gier (Drehung um die Hochachse) und Neigung (hoch/runter).
// Gier 0 schaut nach +Z. Größere Gier dreht nach links, kleinere nach rechts.
inline Vec3 blickrichtung(float gier, float neigung) {
    const float cn = std::cos(neigung);
    return {std::sin(gier) * cn, std::sin(neigung), std::cos(gier) * cn};
}

// Gier, die von einem Punkt zu einem anderen zeigt (nur waagerecht).
inline float gierZu(Vec3 von, Vec3 nach) { return std::atan2(nach.x - von.x, nach.z - von.z); }

// Abstand in der Ebene (ohne Höhe).
inline float abstandWaagerecht(Vec3 a, Vec3 b) {
    return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z));
}

// 4x4-Matrix, spaltenweise gespeichert (so erwartet es auch die Grafikkarte):
// m[spalte * 4 + zeile].
struct Mat4 {
    float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
};

inline Mat4 operator*(const Mat4& a, const Mat4& b) {
    Mat4 r;
    for (int s = 0; s < 4; ++s) {
        for (int z = 0; z < 4; ++z) {
            float summe = 0.0f;
            for (int k = 0; k < 4; ++k) summe += a.m[k * 4 + z] * b.m[s * 4 + k];
            r.m[s * 4 + z] = summe;
        }
    }
    return r;
}

inline Mat4 verschiebung(Vec3 v) {
    Mat4 r;
    r.m[12] = v.x;
    r.m[13] = v.y;
    r.m[14] = v.z;
    return r;
}

inline Mat4 skalierung(Vec3 s) {
    Mat4 r;
    r.m[0] = s.x;
    r.m[5] = s.y;
    r.m[10] = s.z;
    return r;
}

inline Mat4 drehungX(float winkel) {
    const float c = std::cos(winkel), s = std::sin(winkel);
    Mat4 r;
    r.m[5] = c;
    r.m[6] = s;
    r.m[9] = -s;
    r.m[10] = c;
    return r;
}

inline Mat4 drehungY(float winkel) {
    const float c = std::cos(winkel), s = std::sin(winkel);
    Mat4 r;
    r.m[0] = c;
    r.m[2] = -s;
    r.m[8] = s;
    r.m[10] = c;
    return r;
}

inline Mat4 drehungZ(float winkel) {
    const float c = std::cos(winkel), s = std::sin(winkel);
    Mat4 r;
    r.m[0] = c;
    r.m[1] = s;
    r.m[4] = -s;
    r.m[5] = c;
    return r;
}

inline Vec3 transformierePunkt(const Mat4& a, Vec3 p) {
    return {a.m[0] * p.x + a.m[4] * p.y + a.m[8] * p.z + a.m[12],
            a.m[1] * p.x + a.m[5] * p.y + a.m[9] * p.z + a.m[13],
            a.m[2] * p.x + a.m[6] * p.y + a.m[10] * p.z + a.m[14]};
}

// Wie transformierePunkt, aber ohne Verschiebung (für Richtungen).
inline Vec3 transformiereRichtung(const Mat4& a, Vec3 r) {
    return {a.m[0] * r.x + a.m[4] * r.y + a.m[8] * r.z, a.m[1] * r.x + a.m[5] * r.y + a.m[9] * r.z,
            a.m[2] * r.x + a.m[6] * r.y + a.m[10] * r.z};
}

inline Vec3 ortVon(const Mat4& a) { return {a.m[12], a.m[13], a.m[14]}; }

// Kehrt eine Matrix aus Drehung, Größe und Verschiebung um (keine Perspektive).
// Liefert false, wenn die Matrix nicht umkehrbar ist (z. B. Größe 0).
inline bool kehreUm(const Mat4& a, Mat4* ergebnis) {
    const float a00 = a.m[0], a01 = a.m[4], a02 = a.m[8];
    const float a10 = a.m[1], a11 = a.m[5], a12 = a.m[9];
    const float a20 = a.m[2], a21 = a.m[6], a22 = a.m[10];
    const float det = a00 * (a11 * a22 - a12 * a21) - a01 * (a10 * a22 - a12 * a20) + a02 * (a10 * a21 - a11 * a20);
    if (std::fabs(det) < 1.0e-12f) return false;
    const float f = 1.0f / det;
    Mat4 r;
    r.m[0] = (a11 * a22 - a12 * a21) * f;
    r.m[4] = (a02 * a21 - a01 * a22) * f;
    r.m[8] = (a01 * a12 - a02 * a11) * f;
    r.m[1] = (a12 * a20 - a10 * a22) * f;
    r.m[5] = (a00 * a22 - a02 * a20) * f;
    r.m[9] = (a02 * a10 - a00 * a12) * f;
    r.m[2] = (a10 * a21 - a11 * a20) * f;
    r.m[6] = (a01 * a20 - a00 * a21) * f;
    r.m[10] = (a00 * a11 - a01 * a10) * f;
    const Vec3 t{a.m[12], a.m[13], a.m[14]};
    r.m[12] = -(r.m[0] * t.x + r.m[4] * t.y + r.m[8] * t.z);
    r.m[13] = -(r.m[1] * t.x + r.m[5] * t.y + r.m[9] * t.z);
    r.m[14] = -(r.m[2] * t.x + r.m[6] * t.y + r.m[10] * t.z);
    *ergebnis = r;
    return true;
}

// Zwischenstand zweier Matrizen, Wert für Wert. Reicht für kleine Schritte
// zwischen zwei Takten.
inline Mat4 mische(const Mat4& a, const Mat4& b, float t) {
    Mat4 r;
    for (int i = 0; i < 16; ++i) r.m[i] = mische(a.m[i], b.m[i], t);
    return r;
}

// Schneidet ein Strahl den Einheitswürfel (Kantenlänge 1, Mitte im Nullpunkt),
// den die Matrix `lage` in die Welt stellt? Liefert Eintritt und Austritt als
// Entfernung entlang des Strahls (in Vielfachen von `richtung`). Beginnt der
// Strahl im Quader, ist der Eintritt 0.
inline bool strahlDurchQuader(Vec3 start, Vec3 richtung, const Mat4& lage, float* eintritt, float* austritt) {
    Mat4 umgekehrt;
    if (!kehreUm(lage, &umgekehrt)) return false;
    const Vec3 s = transformierePunkt(umgekehrt, start);
    const Vec3 r = transformiereRichtung(umgekehrt, richtung);
    float nah = 0.0f, fern = 1.0e30f;
    const float sv[3] = {s.x, s.y, s.z};
    const float rv[3] = {r.x, r.y, r.z};
    for (int achse = 0; achse < 3; ++achse) {
        if (std::fabs(rv[achse]) < 1.0e-9f) {
            if (sv[achse] < -0.5f || sv[achse] > 0.5f) return false;
            continue;
        }
        float t1 = (-0.5f - sv[achse]) / rv[achse];
        float t2 = (0.5f - sv[achse]) / rv[achse];
        if (t1 > t2) std::swap(t1, t2);
        nah = std::max(nah, t1);
        fern = std::min(fern, t2);
        if (nah > fern) return false;
    }
    *eintritt = nah;
    *austritt = fern;
    return true;
}

// Trifft ein Strahl den Einheitswürfel (Kantenlänge 1, Mitte im Nullpunkt), den
// die Matrix `lage` in die Welt stellt? Liefert die Entfernung entlang des
// Strahls (in Vielfachen von `richtung`) oder einen negativen Wert bei Fehlschuss.
inline float strahlTrifftQuader(Vec3 start, Vec3 richtung, const Mat4& lage) {
    Mat4 umgekehrt;
    if (!kehreUm(lage, &umgekehrt)) return -1.0f;
    const Vec3 s = transformierePunkt(umgekehrt, start);
    const Vec3 r = transformiereRichtung(umgekehrt, richtung);
    float nah = 0.0f, fern = 1.0e30f;
    const float sv[3] = {s.x, s.y, s.z};
    const float rv[3] = {r.x, r.y, r.z};
    for (int achse = 0; achse < 3; ++achse) {
        if (std::fabs(rv[achse]) < 1.0e-9f) {
            if (sv[achse] < -0.5f || sv[achse] > 0.5f) return -1.0f;
            continue;
        }
        float t1 = (-0.5f - sv[achse]) / rv[achse];
        float t2 = (0.5f - sv[achse]) / rv[achse];
        if (t1 > t2) std::swap(t1, t2);
        nah = std::max(nah, t1);
        fern = std::min(fern, t2);
        if (nah > fern) return -1.0f;
    }
    return nah;
}

} // namespace milly
