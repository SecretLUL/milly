// Interne Hilfen der Effekte, die mehrere Dateien brauchen (darstellung/effekte*.cpp).
// Eigener Namensraum milly::effekte_intern, damit keine dieser kleinen Funktionen still mit einer
// gleichnamigen in milly zusammenstößt. Nur in den .cpp-Dateien der Effekte einbinden.
#pragma once

#include "darstellung/effekte.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace milly::effekte_intern {

inline constexpr float SCHWERE = 9.81f;
inline constexpr float LOCH_VERBLASSEN = 0.6f;   // Sekunden, in denen ein altes Loch verschwindet
inline constexpr float HUELSE_AUSBLENDEN = 0.5f; // Sekunden, in denen eine liegende Hülse verschwindet

// Die drei Achsen eines Quaders der Map (ohne Größe).
inline void achsenVon(const Block& b, Vec3 achse[3]) {
    const Mat4 m = b.ortUndDrehung();
    achse[0] = {m.m[0], m.m[1], m.m[2]};
    achse[1] = {m.m[4], m.m[5], m.m[6]};
    achse[2] = {m.m[8], m.m[9], m.m[10]};
}

// Der Quader der Map, in dem der Punkt liegt (liegen mehrere übereinander, der kleinste,
// z. B. eine Markierung auf dem Boden). Sonst nullptr.
inline const Block* blockAn(const std::vector<Block>& bloecke, Vec3 p) {
    constexpr float RAND = 0.004f;
    const Block* bester = nullptr;
    float kleinstes = 1.0e30f;
    for (const Block& b : bloecke) {
        const Vec3 d = p - b.mitte;
        // Schnelle Vorauswahl über die halbe Raumdiagonale.
        const float radius = 0.5f * laenge(b.groesse) + RAND;
        if (skalar(d, d) > radius * radius) continue;
        Vec3 achse[3];
        achsenVon(b, achse);
        if (std::fabs(skalar(d, achse[0])) > 0.5f * b.groesse.x + RAND) continue;
        if (std::fabs(skalar(d, achse[1])) > 0.5f * b.groesse.y + RAND) continue;
        if (std::fabs(skalar(d, achse[2])) > 0.5f * b.groesse.z + RAND) continue;
        const float raum = b.groesse.x * b.groesse.y * b.groesse.z;
        if (raum < kleinstes) {
            kleinstes = raum;
            bester = &b;
        }
    }
    return bester;
}

// Höhe der nächsten Oberseite unter einem Punkt. false: kein Boden in Reichweite.
inline bool bodenUnter(const std::vector<Block>& bloecke, Vec3 p, float* hoehe) {
    float naechste = 60.0f;
    bool gefunden = false;
    for (const Block& b : bloecke) {
        const Vec3 d = p - b.mitte;
        const float halbBreite = 0.5f * std::max(b.groesse.x, b.groesse.z) + 0.5f * b.groesse.y;
        if (std::fabs(d.x) > halbBreite + 0.1f || std::fabs(d.z) > halbBreite + 0.1f) continue; // liegt nicht darunter
        const float abstand = strahlTrifftQuader(p, {0.0f, -1.0f, 0.0f}, b.lage());
        if (abstand >= 0.0f && abstand < naechste) {
            naechste = abstand;
            gefunden = true;
        }
    }
    if (gefunden) *hoehe = p.y - naechste;
    return gefunden;
}

// Ort und Tempo eines Teilchens nach der Zeit a (geschlossene Formel: Schwerkraft und Luftwiderstand).
inline Vec3 teilchenOrt(const Effekte::Teilchen& t, float a, Vec3* tempo) {
    const Vec3 g{0.0f, -t.schwere, 0.0f};
    Vec3 p, v;
    if (t.bremse > 1.0e-4f) {
        const float k = t.bremse;
        const float e = std::exp(-k * a);
        const Vec3 grenz = g * (1.0f / k); // Endgeschwindigkeit
        v = grenz + (t.tempo - grenz) * e;
        p = t.ort + grenz * a + (t.tempo - grenz) * ((1.0f - e) / k);
    } else {
        v = t.tempo + g * a;
        p = t.ort + t.tempo * a + g * (0.5f * a * a);
    }
    if (p.y < t.bodenY) p.y = t.bodenY;
    if (tempo) *tempo = v;
    return p;
}

} // namespace milly::effekte_intern
