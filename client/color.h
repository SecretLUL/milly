// Kleine Rechen-Hilfen für Farben im Format 0xRRGGBB (Refactoring Phase 3, 29.11.2026). Vorher hatten Szenen,
// Effekte und Waffen je eine eigene Kopie. Bewusst ohne raylib: Die Waffen-Bibliothek (milly_waffenmodell) wird
// auch für milly_tests ohne Grafik gebaut.
#pragma once

#include <algorithm>
#include <cmath>

namespace milly {

// Jeden Farbkanal mit `faktor` malnehmen; Nachkommastellen werden abgeschnitten.
inline unsigned int skaliereRgb(unsigned int hex, float faktor) {
    auto k = [faktor](unsigned int c) -> unsigned int {
        return static_cast<unsigned int>(std::clamp(static_cast<float>(c) * faktor, 0.0f, 255.0f)) & 0xFFu;
    };
    return (k((hex >> 16) & 0xFFu) << 16) | (k((hex >> 8) & 0xFFu) << 8) | k(hex & 0xFFu);
}

// Wie skaliereRgb, aber kaufmännisch gerundet (so rechnen Events, Feld-Ausrüstung und Luftschlag seit jeher;
// abschneiden statt runden würde ihre Farben um bis zu 1/255 verschieben).
inline unsigned int skaliereRgbGerundet(unsigned int hex, float faktor) {
    auto k = [faktor](unsigned int c) -> unsigned int {
        return static_cast<unsigned int>(std::lround(std::clamp(static_cast<float>(c) * faktor, 0.0f, 255.0f)));
    };
    return (k((hex >> 16) & 0xFFu) << 16) | (k((hex >> 8) & 0xFFu) << 8) | k(hex & 0xFFu);
}

// Dunkelt eine Farbe ab (faktor < 1). Für getarnte Waffen-Grundfarben stattdessen Bauer::ton(...) benutzen!
inline unsigned int dunkler(unsigned int farbe, float faktor) {
    return skaliereRgb(farbe, faktor);
}

// Mischt eine Farbe in Richtung Weiß (anteil 0 = unverändert, 1 = weiß), z. B. für das Aufblitzen bei Treffern.
inline unsigned int helleAuf(unsigned int farbe, float anteil) {
    auto kanal = [&](int verschiebe) {
        const float wert = static_cast<float>((farbe >> verschiebe) & 0xFFu);
        return static_cast<unsigned int>(std::clamp(wert + (255.0f - wert) * anteil, 0.0f, 255.0f)) & 0xFFu;
    };
    return (kanal(16) << 16) | (kanal(8) << 8) | kanal(0);
}

// Mischt zwei Farben (anteil 0 = a, 1 = b).
inline unsigned int mischeFarbe(unsigned int a, unsigned int b, float anteil) {
    auto kanal = [&](int verschiebe) {
        const float wa = static_cast<float>((a >> verschiebe) & 0xFFu);
        const float wb = static_cast<float>((b >> verschiebe) & 0xFFu);
        return static_cast<unsigned int>(std::clamp(wa + (wb - wa) * anteil, 0.0f, 255.0f)) & 0xFFu;
    };
    return (kanal(16) << 16) | (kanal(8) << 8) | kanal(0);
}

// Ein sRGB-Kanal (0..255) als linearer Wert 0..1 für die Shader.
inline float linearKanal(unsigned int kanal) {
    return std::pow(static_cast<float>(kanal) / 255.0f, 2.2f);
}

// Farbe wie 0xRRGGBB in lineare Werte 0..1 umrechnen (Instanzen, weiche Teilchen).
inline void linearAus(unsigned int farbeRGB, float aus[3]) {
    aus[0] = linearKanal((farbeRGB >> 16) & 0xFFu);
    aus[1] = linearKanal((farbeRGB >> 8) & 0xFFu);
    aus[2] = linearKanal(farbeRGB & 0xFFu);
}

} // namespace milly
