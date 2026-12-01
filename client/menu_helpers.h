// Kleine Helfer, die mehrere Menü-Dateien brauchen (Werkbank, Auswertung, Fortschritt-Menü): Zahlen als Text,
// Level-Balken, Farbe und Erklärung der Medaillen und ein paar Bausteine mit Symbolen (M5d, Schritt 16).
#pragma once

#include "client/style.h"
#include "client/icons.h"
#include "client/text.h"
#include "core/progress.h"
#include "core/game_state.h"
#include "core/values.h"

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
    if (l.hoechstes) return T("common.max_level", "max level");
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
    case MedaillenStufe::Bronze: return T("progress.bronze", "Bronze");
    case MedaillenStufe::Silber: return T("progress.silver", "Silver");
    case MedaillenStufe::Gold: return T("progress.gold", "Gold");
    }
    return "";
}

// Wofür es die Medaille gibt (ein Satz, für die Medaillen-Vitrine).
inline const char* medaillenErklaerung(Medaille m) {
    switch (m) {
    case Medaille::Kollateral: return T("progress.one_shot_two_or_more", "One shot, two or more kills.");
    case Medaille::Weitschuss: return T("progress.kill_from_long_range_50", "Kill from long range (50 m+).");
    case Medaille::Wandkill: return T("progress.kill_through_a_wall", "Kill through a wall.");
    case Medaille::Kopfjaeger: return T("progress.three_headshot_kills_in_a", "Three headshot kills in a row.");
    case Medaille::Lautlos: return T("progress.knife_kill_from_behind_before", "Knife kill from behind before the enemy spots you.");
    case Medaille::Feuerwerk: return T("progress.two_or_more_kills_with", "Two or more kills with one explosive barrel.");
    case Medaille::Volltreffer: return T("progress.two_or_more_kills_with_2", "Two or more kills with one grenade.");
    case Medaille::MessersSchneide: return T("progress.kill_with_less_than_20", "Kill with less than 20 health.");
    case Medaille::InBewegung: return T("progress.kill_while_sliding_or_jumping", "Kill while sliding or jumping.");
    case Medaille::Dosenoeffner: return T("progress.killed_a_heavy_with_a", "Killed a Heavy with a headshot.");
    case Medaille::LetztePatrone: return T("progress.kill_with_the_very_last", "Kill with the very last round in the magazine.");
    case Medaille::EinSchussWunder: return T("progress.killed_a_full_health_enemy", "Killed a full-health enemy with a single hit.");
    case Medaille::Blitzschuss: return T("progress.sniper_kill_shortly_after_aiming", "Sniper kill shortly after aiming.");
    case Medaille::Schnellzieher: return T("progress.kill_shortly_after_switching_weapons", "Kill shortly after switching weapons.");
    case Medaille::Rauchgeist: return T("progress.kill_through_thick_smoke", "Kill through thick smoke.");
    case Medaille::UnterlaufAss: return T("progress.kill_with_the_underbarrel_shotgun", "Kill with the Underbarrel Shotgun or Underbarrel Grenade Launcher.");
    case Medaille::Entschaerft: return T("progress.shot_a_bomber_point_blank", "Shot a Bomber point-blank before it detonated.");
    case Medaille::Kettenreaktion: return T("progress.a_bomber_s_death_or", "A Bomber's death or an explosive-barrel chain takes out more enemies.");
    case Medaille::DurchsVisier: return T("progress.killed_a_shieldbearer_with_a", "Killed a Shieldbearer with a headshot through the shattered visor.");
    case Medaille::Gegensniper: return T("progress.took_out_an_enemy_sniper", "Took out an enemy Sniper while it was aiming.");
    case Medaille::TankKnacker: return T("progress.set_off_the_pyro_s", "Set off the Pyro's backpack tank in an explosion.");
    case Medaille::Kurzschluss: return T("progress.shot_down_the_technician_s", "Shot down the Technician's protection drone.");
    case Medaille::Demontiert: return T("progress.blew_off_a_destructible_module", "Blew off a destructible module on Commander VEX.");
    case Medaille::TodVonOben: return T("progress.kill_from_an_elevated_position", "Kill from an elevated position (over 3 m above the enemy).");
    case Medaille::Parkour: return T("progress.kill_shortly_after_climbing_up", "Kill shortly after climbing up.");
    case Medaille::Geblendet: return T("progress.killed_a_blinded_enemy", "Killed a blinded enemy.");
    case Medaille::Falle: return T("progress.kill_with_a_claymore_or", "Kill with a Claymore or remotely detonated C4.");
    case Medaille::Feuerteufel: return T("progress.two_or_more_fire_kills", "Two or more fire kills in quick succession.");
    case Medaille::Unantastbar: return T("progress.survived_an_entire_wave_without", "Survived an entire wave without taking damage.");
    case Medaille::Nachtjaeger: return T("progress.k_5_kills_during_a_blackout", "5 kills during a blackout.");
    case Medaille::RisikoSieger: return T("progress.survived_an_accepted_wave_risk", "Survived an accepted Wave Risk wave.");
    case Medaille::Schutzengel: return T("progress.revived_a_downed_teammate_in", "Revived a downed teammate in Co-op.");
    case Medaille::LetzterAtemzug: return T("progress.killed_an_enemy_while_downed", "Killed an enemy while downed with the Last Stand pistol.");
    }
    return "";
}

inline std::string medaillenSymbolName(Medaille m) {
    return std::string("medal_") + medaillenKennung(m);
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

// Symbol einer Waffe: `waffe_<kennung>.svg`, vom Waffenmodell abgezeichnet (tools\icons_from_model.py).
inline const char* waffenSymbolName(WaffenKlasse k) {
    static std::string namen[WAFFEN_ANZAHL];
    std::string& name = namen[static_cast<std::size_t>(k)];
    if (name.empty()) name = std::string("weapon_") + waffenKennung(k);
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
