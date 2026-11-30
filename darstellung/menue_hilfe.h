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
    case Medaille::LetztePatrone: return 0xB87333;
    case Medaille::EinSchussWunder: return 0xC86446;
    case Medaille::Blitzschuss: return 0x56B4E9;
    case Medaille::Schnellzieher: return 0x9E7854;
    case Medaille::Rauchgeist: return 0x6488AA;
    case Medaille::UnterlaufAss: return 0x789852;
    case Medaille::Entschaerft: return 0x4EA88A;
    case Medaille::Kettenreaktion: return 0xE67828;
    case Medaille::DurchsVisier: return 0x5A7CC2;
    case Medaille::Gegensniper: return 0x4890B8;
    case Medaille::TankKnacker: return 0xE85828;
    case Medaille::Kurzschluss: return 0x3CB8B0;
    case Medaille::Demontiert: return 0xD89A28;
    case Medaille::TodVonOben: return 0x8A6446;
    case Medaille::Parkour: return 0x469896;
    case Medaille::Geblendet: return 0xC8A838;
    case Medaille::Falle: return 0x986844;
    case Medaille::Feuerteufel: return 0xD84C28;
    case Medaille::Unantastbar: return 0x3888D8;
    case Medaille::Nachtjaeger: return 0x6250B8;
    case Medaille::RisikoSieger: return 0xC84678;
    case Medaille::Schutzengel: return 0x48B068;
    case Medaille::LetzterAtemzug: return 0xB83248;
    }
    return 0xF5F5F5;
}

inline unsigned int stufenRahmenRgb(MedaillenStufe stufe) {
    switch (stufe) {
    case MedaillenStufe::Bronze: return 0xD69454;
    case MedaillenStufe::Silber: return 0xDCE6F2;
    case MedaillenStufe::Gold: return 0xFFD44D;
    }
    return 0xFFFFFF;
}

inline const char* medaillenStufeName(Medaille m) {
    switch (medaillenStufe(m)) {
    case MedaillenStufe::Bronze: return T("fortschritt.stufe_bronze", "Bronze");
    case MedaillenStufe::Silber: return T("fortschritt.stufe_silber", "Silber");
    case MedaillenStufe::Gold: return T("fortschritt.stufe_gold", "Gold");
    }
    return "";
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
    case Medaille::LetztePatrone: return T("fortschritt.medaille_letzte_patrone", "Kill mit der allerletzten Kugel im Magazin.");
    case Medaille::EinSchussWunder: return T("fortschritt.medaille_ein_schuss_wunder", "Vollen Gegner mit einem einzigen Treffer erledigt.");
    case Medaille::Blitzschuss: return T("fortschritt.medaille_blitzschuss", "Sniper-Kill kurz nach dem Anvisieren.");
    case Medaille::Schnellzieher: return T("fortschritt.medaille_schnellzieher", "Kill kurz nach dem Waffenwechsel.");
    case Medaille::Rauchgeist: return T("fortschritt.medaille_rauchgeist", "Kill durch dichten Rauch hindurch.");
    case Medaille::UnterlaufAss: return T("fortschritt.medaille_unterlauf_ass", "Kill mit der Unterlauf-Schrotflinte oder dem Unterlauf-Granatwerfer.");
    case Medaille::Entschaerft: return T("fortschritt.medaille_entschaerft", "Einen Bomber aus nächster Nähe vor dem Zünden erschossen.");
    case Medaille::Kettenreaktion: return T("fortschritt.medaille_kettenreaktion", "Bomber-Tod oder Fass-Kette reißt weitere Gegner mit.");
    case Medaille::DurchsVisier: return T("fortschritt.medaille_durchs_visier", "Einen Schildträger per Kopfschuss durch das zerschossene Visier erledigt.");
    case Medaille::Gegensniper: return T("fortschritt.medaille_gegensniper", "Einen feindlichen Sniper im Anschlag ausgeschaltet.");
    case Medaille::TankKnacker: return T("fortschritt.medaille_tank_knacker", "Den Rückentank des Pyromanen zur Explosion gebracht.");
    case Medaille::Kurzschluss: return T("fortschritt.medaille_kurzschluss", "Die Schutz-Drohne des Technikers abgeschossen.");
    case Medaille::Demontiert: return T("fortschritt.medaille_demontiert", "Ein zerstörbares Modul von Kommandant VEX abgesprengt.");
    case Medaille::TodVonOben: return T("fortschritt.medaille_tod_von_oben", "Kill aus erhöhter Position (über 3 m über dem Gegner).");
    case Medaille::Parkour: return T("fortschritt.medaille_parkour", "Kill kurz nach dem Hochklettern.");
    case Medaille::Geblendet: return T("fortschritt.medaille_geblendet", "Einen geblendeten Gegner getötet.");
    case Medaille::Falle: return T("fortschritt.medaille_falle", "Kill mit einer Claymore oder ferngezündetem C4.");
    case Medaille::Feuerteufel: return T("fortschritt.medaille_feuerteufel", "Zwei oder mehr Feuer-Kills in kurzer Folge.");
    case Medaille::Unantastbar: return T("fortschritt.medaille_unantastbar", "Eine komplette Welle ohne eigenen Schaden überstanden.");
    case Medaille::Nachtjaeger: return T("fortschritt.medaille_nachtjaeger", "5 Kills während eines Stromausfalls.");
    case Medaille::RisikoSieger: return T("fortschritt.medaille_risiko_sieger", "Eine angenommene Wellenrisiko-Welle überlebt.");
    case Medaille::Schutzengel: return T("fortschritt.medaille_schutzengel", "Einen am Boden liegenden Mitspieler im Koop aufgehoben.");
    case Medaille::LetzterAtemzug: return T("fortschritt.medaille_letzter_atemzug", "Am Boden mit der Last-Stand-Pistole einen Gegner erledigt.");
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
    const float rahmenFaktor = medaillenStufe(m) == MedaillenStufe::Gold ? 0.115f : 0.085f;
    d->AddPolyline(ecken, 6,
                   grau ? IM_COL32(120, 128, 138, static_cast<int>(150.0f * deckkraft))
                        : rgbZuImU32(stufenRahmenRgb(medaillenStufe(m)), 0.96f * deckkraft),
                   ImDrawFlags_Closed, std::max(1.5f, radius * rahmenFaktor));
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
