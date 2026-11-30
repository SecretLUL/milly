// Kleine Helfer, die mehrere Menü-Dateien brauchen (Werkbank, Auswertung, Fortschritt-Menü): Zahlen als Text,
// Level-Balken, Farbe und Erklärung der Medaillen und ein paar Bausteine mit Symbolen (M5d, Schritt 16).
#pragma once

#include "darstellung/stil.h"
#include "darstellung/symbole.h"
#include "darstellung/text.h"
#include "kern/fortschritt.h"
#include "kern/spielzustand.h"
#include "kern/werte.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace milly {

// Zahl mit Tausenderpunkt, z. B. 12.345
inline std::string tausender(long long zahl) {
    const std::string ziffern = std::to_string(zahl < 0 ? -zahl : zahl);
    std::string text;
    for (std::size_t i = 0; i < ziffern.size(); ++i) {
        if (i > 0 && (ziffern.size() - i) % 3 == 0) text += '.';
        text += ziffern[i];
    }
    return zahl < 0 ? "-" + text : text;
}

// Kommazahl in deutscher Schreibweise, z. B. "2,5".
inline std::string zahlText(float wert, int stellen) {
    char text[48];
    std::snprintf(text, sizeof text, "%.*f", stellen, static_cast<double>(wert));
    std::string s = text;
    const std::size_t punkt = s.find('.');
    if (punkt != std::string::npos) s[punkt] = ',';
    return s;
}

inline std::string levelText(const LevelStand& l) {
    if (l.hoechstes) return T("allgemein.hoechstes_level", "höchstes Level");
    return tausender(l.xpImLevel) + " / " + tausender(l.xpFuersLevel) + " XP";
}

inline float levelAnteil(const LevelStand& l) {
    return l.hoechstes || l.xpFuersLevel <= 0 ? 1.0f : static_cast<float>(l.xpImLevel) / static_cast<float>(l.xpFuersLevel);
}

// --- Medaillen --------------------------------------------------------------------------------
// Farbe des Abzeichens (0xRRGGBB); das Symbol heißt medaille_<kennung>.svg.
inline unsigned int medaillenFarbeRgb(Medaille m) {
    switch (m) {
    case Medaille::Kollateral: return 0xEB8C32;
    case Medaille::Weitschuss: return 0x5096EB;
    case Medaille::Wandkill: return 0x80848E;
    case Medaille::Kopfjaeger: return 0xD6AC30;
    case Medaille::Lautlos: return 0x8C5AC8;
    case Medaille::Feuerwerk: return 0xDC3C32;
    case Medaille::Volltreffer: return 0x46A555;
    case Medaille::MessersSchneide: return 0xA0222E;
    case Medaille::InBewegung: return 0x30AAB6;
    case Medaille::Dosenoeffner: return 0x788696;
    }
    return 0xF5F5F5;
}

// Wofür es die Medaille gibt (ein Satz, für die Medaillen-Vitrine).
inline const char* medaillenErklaerung(Medaille m) {
    switch (m) {
    case Medaille::Kollateral: return T("fortschritt.medaille_kollateral", "Ein Schuss, zwei oder mehr Kills.");
    case Medaille::Weitschuss: return T("fortschritt.medaille_weitschuss", "Kill aus großer Entfernung (ab 50 m).");
    case Medaille::Wandkill: return T("fortschritt.medaille_wandkill", "Kill durch eine Wand.");
    case Medaille::Kopfjaeger: return T("fortschritt.medaille_kopfjaeger", "Drei Kopfschuss-Kills hintereinander.");
    case Medaille::Lautlos: return T("fortschritt.medaille_lautlos", "Messer-Kill von hinten, bevor der Gegner dich entdeckt hat.");
    case Medaille::Feuerwerk: return T("fortschritt.medaille_feuerwerk", "Zwei oder mehr Kills mit einem Fass.");
    case Medaille::Volltreffer: return T("fortschritt.medaille_volltreffer", "Zwei oder mehr Kills mit einer Granate.");
    case Medaille::MessersSchneide: return T("fortschritt.medaille_messers_schneide", "Kill mit weniger als 20 Gesundheit.");
    case Medaille::InBewegung: return T("fortschritt.medaille_in_bewegung", "Kill im Rutschen oder im Sprung.");
    case Medaille::Dosenoeffner: return T("fortschritt.medaille_dosenoeffner", "Einen Gepanzerten mit einem Kopfschuss getötet.");
    }
    return "";
}

inline std::string medaillenSymbolName(Medaille m) {
    return std::string("medaille_") + medaillenKennung(m);
}

inline ImU32 rgbZuImU32(unsigned int hex, float deckkraft = 1.0f) {
    return IM_COL32((hex >> 16) & 0xFF, (hex >> 8) & 0xFF, hex & 0xFF, static_cast<int>(std::clamp(deckkraft, 0.0f, 1.0f) * 255.0f));
}

// Sechseckiges Abzeichen mit Symbol um den Mittelpunkt (wie in der Anzeige in der Runde). grau: nie errungen.
inline void menueAbzeichen(ImDrawList* d, Medaille m, float mx, float my, float radius, bool grau = false, float deckkraft = 1.0f) {
    ImVec2 ecken[6], schatten[6];
    const float sr = radius + std::max(2.0f, radius * 0.11f);
    for (int i = 0; i < 6; ++i) {
        const float w = (30.0f + 60.0f * static_cast<float>(i)) * 3.14159265f / 180.0f;
        const float cw = std::cos(w), sw = std::sin(w);
        ecken[i] = ImVec2(mx + cw * radius, my + sw * radius);
        schatten[i] = ImVec2(mx + cw * sr, my + sw * sr + std::max(1.0f, radius * 0.05f));
    }
    if (!grau) d->AddConvexPolyFilled(schatten, 6, IM_COL32(0, 0, 0, static_cast<int>(115.0f * deckkraft)));
    const ImU32 flaeche = grau ? IM_COL32(44, 50, 58, static_cast<int>(255.0f * deckkraft)) : rgbZuImU32(medaillenFarbeRgb(m), 0.96f * deckkraft);
    d->AddConvexPolyFilled(ecken, 6, flaeche);
    d->AddPolyline(ecken, 6, grau ? IM_COL32(120, 128, 138, static_cast<int>(150.0f * deckkraft)) : IM_COL32(255, 255, 255, static_cast<int>(235.0f * deckkraft)),
                   ImDrawFlags_Closed, std::max(1.5f, radius * 0.085f));
    menueSymbolMitte(d, medaillenSymbolName(m).c_str(), mx, my, 1.12f * radius,
                     grau ? IM_COL32(128, 136, 146, static_cast<int>(200.0f * deckkraft)) : IM_COL32(255, 255, 255, static_cast<int>(255.0f * deckkraft)));
}

// Symbol einer Waffe: `waffe_<kennung>.svg`, vom Waffenmodell abgezeichnet (werkzeuge\symbole_aus_modell.py).
inline const char* waffenSymbolName(WaffenKlasse k) {
    static std::string namen[WAFFEN_ANZAHL];
    std::string& name = namen[static_cast<std::size_t>(k)];
    if (name.empty()) name = std::string("waffe_") + waffenKennung(k);
    return name.c_str();
}

// Schmaler Fortschritts-Balken mit Akzent-Füllung (ohne Text darin).
inline void menueBalken(ImDrawList* d, ImVec2 a, float breite, float hoehe, float anteil, ImU32 farbe) {
    d->AddRectFilled(a, ImVec2(a.x + breite, a.y + hoehe), IM_COL32(38, 44, 52, 255), 2.0f);
    const float b = breite * std::clamp(anteil, 0.0f, 1.0f);
    if (b > 0.5f) d->AddRectFilled(a, ImVec2(a.x + b, a.y + hoehe), farbe, 2.0f);
}

// Kachel mit Symbol, großer Zahl und kleinem Titel darunter (Auswertung und Fortschritt-Menü). Sie steht an der
// Stelle des Cursors und ist danach das letzte Element (für einen Hinweis beim Überfahren).
inline void menueKachel(const char* symbol, const std::string& wert, const char* titel, float breite, float hoehe, ImU32 symbolFarbe,
                        bool betont = false) {
    const Stil& s = stil();
    ImFont* fett = s.fett ? s.fett : ImGui::GetFont();
    ImFont* normal = s.normal ? s.normal : ImGui::GetFont();
    ImDrawList* d = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    d->AddRectFilled(p, ImVec2(p.x + breite, p.y + hoehe), stilFarbe(s.flaeche, 0.85f));
    d->AddRectFilled(p, ImVec2(p.x + breite, p.y + std::max(2.0f, std::round(3.0f * s.mass))),
                     stilFarbe(betont ? s.akzent : s.linie, betont ? 1.0f : 0.9f));
    const float sh = std::round(0.27f * hoehe);
    menueSymbolMitte(d, symbol, p.x + 0.5f * breite, p.y + 0.24f * hoehe, sh, symbolFarbe);
    const float g = s.schrift * 1.6f;
    const ImVec2 ts = fett->CalcTextSizeA(g, 10000.0f, 0.0f, wert.c_str());
    d->AddText(fett, g, ImVec2(std::round(p.x + 0.5f * (breite - ts.x)), std::round(p.y + 0.40f * hoehe)),
               stilFarbe(betont ? s.akzentHell : s.text), wert.c_str());
    const float g2 = s.schrift * 0.8f;
    const ImVec2 ts2 = normal->CalcTextSizeA(g2, 10000.0f, 0.0f, titel);
    d->AddText(normal, g2, ImVec2(std::round(p.x + 0.5f * (breite - ts2.x)), std::round(p.y + hoehe - ts2.y - 0.07f * hoehe)),
               stilFarbe(s.blass), titel);
    ImGui::Dummy(ImVec2(breite, hoehe));
}

} // namespace milly
