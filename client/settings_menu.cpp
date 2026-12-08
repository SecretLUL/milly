// Settings menu with four tabs (M5d, step 15):
//   0: Steuerung (Empfindlichkeit, Halten/Umschalten, Maus umkehren, freie Tastenbelegung mit Konflikt-Warnung)
//   1: Video (window mode, resolution with 15s confirmation, FPS limit, Vsync, FOV, brightness, graphics presets)
//   2: Audio (5 sliders, mute in background, output device, sound test)
//   3: Anzeige (Fadenkreuz mit Live-Vorschau auf hellem Himmel & dunkler Halle, HUD-Schalter, Leistungs-Anzeige)
// Belongs to class Menue (menu.h); kept in its own file so menu.cpp stays clear.
#include "client/menu.h"

#include "client/style.h"
#include "client/keys.h"
#include "client/text.h"
#include "core/account.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

namespace milly {

namespace {

constexpr ImGuiWindowFlags VOLLFLAECHE = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
                                         ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse;

constexpr int FPS_SLIDER_MIN = 30;
constexpr int FPS_SLIDER_MAX = 500;
constexpr int FPS_SLIDER_UNBEGRENZT = FPS_SLIDER_MAX + 1;

const char* einstellungenReiterName(int r) {
    switch (r) {
    case 0: return T("settings.controls", "CONTROLS");
    case 1: return T("settings.video", "VIDEO");
    case 2: return T("settings.audio", "AUDIO");
    case 3: return T("settings.display", "DISPLAY");
    default: return T("settings.account", "ACCOUNT");
    }
}

const char* einstellungenReiterKlartext(int r) {
    switch (r) {
    case 0: return T("settings.controls_2", "Controls");
    case 1: return T("settings.video_2", "Video");
    case 2: return T("settings.audio_2", "Audio");
    case 3: return T("settings.display_2", "Display");
    default: return T("settings.account_2", "Account");
    }
}

struct AufloesungWahl {
    int breite = 0;
    int hoehe = 0;
    std::string text;
};

std::vector<AufloesungWahl> baueAufloesungen(int monB, int monH, int aktuellB, int aktuellH) {
    std::vector<AufloesungWahl> liste;
    const int mb = monB > 0 ? monB : 1920;
    const int mh = monH > 0 ? monH : 1080;
    liste.push_back({0, 0, Tf("settings.monitor", "Monitor ({0} × {1})", {std::to_string(mb), std::to_string(mh)})});

    static constexpr int KANDIDATEN[][2] = {
        {3840, 2160}, {3440, 1440}, {2560, 1440}, {2560, 1080}, {1920, 1200}, {1920, 1080},
        {1680, 1050}, {1600, 900},  {1440, 900},  {1280, 960},  {1280, 800},  {1280, 720},
    };
    auto schonDrin = [&](int b, int h) {
        for (const auto& a : liste) {
            if (a.breite == b && a.hoehe == h) return true;
        }
        return false;
    };
    for (const auto& k : KANDIDATEN) {
        if (k[0] <= mb && k[1] <= mh && !schonDrin(k[0], k[1])) {
            liste.push_back({k[0], k[1], std::to_string(k[0]) + " × " + std::to_string(k[1])});
        }
    }
    if (aktuellB > 0 && aktuellH > 0 && !schonDrin(aktuellB, aktuellH)) {
        liste.push_back({aktuellB, aktuellH, std::to_string(aktuellB) + " × " + std::to_string(aktuellH)});
    }
    return liste;
}

std::vector<int> sammleZoomStufen(const Values* werte, const Settings& e) {
    std::set<int> stufen;
    stufen.insert(10); // 1x (Kimme & Korn / Rotpunkt / Holo)
    if (werte != nullptr) {
        for (int i = 0; i < WEAPON_COUNT; ++i) {
            const WeaponValues& w = werte->baseWeapon(static_cast<WeaponClass>(i));
            if (w.zoom > 1.05f) stufen.insert(zoomToKey(w.zoom));
        }
        for (const AttachmentValues& a : werte->attachments) {
            if (a.zoom > 1.05f) stufen.insert(zoomToKey(a.zoom));
        }
    } else {
        for (int z : {20, 25, 30, 40, 50, 80}) stufen.insert(z);
    }
    for (const auto& [schluessel, faktor] : e.zoomSensitivity) {
        (void)faktor;
        if (schluessel >= 10 && schluessel <= 400) stufen.insert(schluessel);
    }
    return std::vector<int>(stufen.begin(), stufen.end());
}

// Small heading for a section inside a tab.
void abschnitt(const char* titel) {
    const Style& s = style();
    const float m = s.scale;
    ImGui::Dummy(ImVec2(0.0f, 4.0f * m));
    ImGui::PushFont(s.bold, s.fontSize * 0.90f);
    ImGui::TextColored(s.accent, "%s", titel);
    ImGui::PopFont();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float breite = ImGui::GetContentRegionAvail().x;
    ImGui::GetWindowDrawList()->AddLine(ImVec2(p.x, p.y - 2.0f * m), ImVec2(p.x + breite, p.y - 2.0f * m),
                                        styleColor(s.line, 0.7f), std::max(1.0f, m));
    ImGui::Dummy(ImVec2(0.0f, 4.0f * m));
}

// Compact "Hold | Toggle" row for an option.
bool haltenOderUmschalten(const char* label, bool& umschalten, float breite) {
    const Style& s = style();
    const float m = s.scale;
    bool geaendert = false;
    ImGui::PushID(label);
    const float h = ImGui::GetFrameHeight();
    const float knopfB = std::round(112.0f * m);
    const float luecke = std::round(6.0f * m);
    const float startX = ImGui::GetCursorPosX();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    ImGui::SameLine();
    ImGui::SetCursorPosX(startX + breite - 2.0f * knopfB - luecke);
    if (styleButton(T("settings.hold", "Hold"), ImVec2(knopfB, h), !umschalten)) {
        if (umschalten) {
            umschalten = false;
            geaendert = true;
        }
    }
    ImGui::SameLine(0.0f, luecke);
    if (styleButton(T("settings.toggle", "Toggle"), ImVec2(knopfB, h), umschalten)) {
        if (!umschalten) {
            umschalten = true;
            geaendert = true;
        }
    }
    ImGui::PopID();
    return geaendert;
}

ImU32 rgbZuU32(unsigned int hex, float alpha = 1.0f) {
    return IM_COL32((hex >> 16) & 0xFF, (hex >> 8) & 0xFF, hex & 0xFF, static_cast<int>(std::clamp(alpha, 0.0f, 1.0f) * 255.0f));
}

// Live-Vorschau des Fadenkreuzes auf geteiltem Testfeld: links heller Himmel, rechts dunkle Halle (Ammar, 24.11.).
void zeichneFadenkreuzVorschau(const Settings& e, float breite, float hoehe) {
    const Style& s = style();
    const float m = s.scale;
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const ImVec2 b(a.x + breite, a.y + hoehe);
    const float mitteX = std::round(0.5f * (a.x + b.x));
    const float mitteY = std::round(0.5f * (a.y + b.y));
    ImDrawList* d = ImGui::GetWindowDrawList();
    d->PushClipRect(a, b, true);

    // Left half: bright afternoon sky (gradient + subtle cloud hint + horizon).
    d->AddRectFilledMultiColor(a, ImVec2(mitteX, b.y), IM_COL32(138, 182, 224, 255), IM_COL32(158, 198, 232, 255),
                               IM_COL32(238, 214, 178, 255), IM_COL32(242, 220, 186, 255));
    d->AddCircleFilled(ImVec2(a.x + 0.22f * breite, a.y + 0.28f * hoehe), 24.0f * m, IM_COL32(252, 248, 240, 155), 32);
    d->AddCircleFilled(ImVec2(a.x + 0.30f * breite, a.y + 0.32f * hoehe), 20.0f * m, IM_COL32(252, 248, 240, 145), 32);
    d->AddCircleFilled(ImVec2(a.x + 0.16f * breite, a.y + 0.33f * hoehe), 18.0f * m, IM_COL32(252, 248, 240, 135), 32);

    // Right half: dark industrial hall (concrete wall, steel beams, dark floor).
    d->AddRectFilledMultiColor(ImVec2(mitteX, a.y), b, IM_COL32(26, 31, 39, 255), IM_COL32(18, 22, 28, 255),
                               IM_COL32(14, 17, 22, 255), IM_COL32(20, 24, 30, 255));
    // Subtle steel beam struts in the hall.
    d->AddRectFilled(ImVec2(mitteX + 0.20f * breite, a.y), ImVec2(mitteX + 0.23f * breite, b.y), IM_COL32(34, 40, 50, 220));
    d->AddLine(ImVec2(mitteX, a.y + 0.68f * hoehe), ImVec2(b.x, a.y + 0.68f * hoehe), IM_COL32(42, 48, 58, 190), std::max(1.0f, m));
    // Thin divider line in the middle.
    d->AddLine(ImVec2(mitteX, a.y), ImVec2(mitteX, b.y), IM_COL32(0, 0, 0, 90), 1.0f);

    // Kleine Beschriftungen unten in den Ecken.
    const float gKlein = s.fontSize * 0.72f;
    d->AddText(s.regular, gKlein, ImVec2(a.x + 8.0f * m, b.y - gKlein - 6.0f * m), IM_COL32(30, 38, 48, 210),
               T("settings.bright_sky", "Bright sky"));
    const char* rechtsText = T("settings.dark_hall", "Dark hall");
    const float rb = s.regular->CalcTextSizeA(gKlein, 1000.0f, 0.0f, rechtsText).x;
    d->AddText(s.regular, gKlein, ImVec2(b.x - rb - 8.0f * m, b.y - gKlein - 6.0f * m), IM_COL32(175, 185, 196, 200), rechtsText);

    // Draw crosshair using the exact same rules as hud_combat.cpp.
    // Gently breathe the gap so the always-active dynamic spread behavior is immediately visible.
    const float puls = 0.5f + 0.5f * std::sin(static_cast<float>(ImGui::GetTime()) * 2.8f);
    const float luecke = (6.5f + 7.5f * puls) * m;
    const float laenge = 11.0f * m * e.crosshairSize;
    const float dicke = std::max(2.0f, std::round(2.2f * m * (0.65f + 0.35f * e.crosshairSize)));
    const float umriss = e.crosshairOutline ? std::clamp(e.crosshairOutlineThickness, 0.5f, 3.0f) : 0.0f;
    const ImU32 farbe = rgbZuU32(crosshairColorRgb(e.crosshairColor), 0.94f);
    const ImU32 dunkel = IM_COL32(0, 0, 0, 185);
    auto balken = [&](float x, float y, float w, float h) {
        if (umriss > 0.0f) d->AddRectFilled(ImVec2(x - umriss, y - umriss), ImVec2(x + w + umriss, y + h + umriss), dunkel);
        d->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), farbe);
    };
    if (e.crosshairShape == CROSSHAIR_CROSS || e.crosshairShape == CROSSHAIR_T_SHAPE) {
        balken(mitteX - luecke - laenge, mitteY - 0.5f * dicke, laenge, dicke);
        balken(mitteX + luecke, mitteY - 0.5f * dicke, laenge, dicke);
        if (e.crosshairShape == CROSSHAIR_CROSS) balken(mitteX - 0.5f * dicke, mitteY - luecke - laenge, dicke, laenge);
        balken(mitteX - 0.5f * dicke, mitteY + luecke, dicke, laenge);
        if (e.crosshairDot) balken(mitteX - 0.5f * dicke, mitteY - 0.5f * dicke, dicke, dicke);
    } else if (e.crosshairShape == CROSSHAIR_DOT) {
        const float punkt = std::max(3.0f, std::round(3.2f * m * e.crosshairSize));
        balken(mitteX - 0.5f * punkt, mitteY - 0.5f * punkt, punkt, punkt);
    } else if (e.crosshairShape == CROSSHAIR_CIRCLE) {
        const float r = std::max(4.0f * m, luecke + 0.35f * laenge);
        if (umriss > 0.0f) d->AddCircle(ImVec2(mitteX, mitteY), r, dunkel, 64, dicke + 2.0f * umriss);
        d->AddCircle(ImVec2(mitteX, mitteY), r, farbe, 64, dicke);
        if (e.crosshairDot) balken(mitteX - 0.5f * dicke, mitteY - 0.5f * dicke, dicke, dicke);
    }

    d->PopClipRect();
    d->AddRect(a, b, styleColor(s.line), 2.0f * m, 0, std::max(1.0f, 1.5f * m));
    ImGui::Dummy(ImVec2(breite, hoehe));
}

struct TastenBindungZustand {
    int& wartet;
    int& ueberspringen;
    int& konfliktZiel;
    int& konfliktAndere;
    int& konfliktCode;
};

struct BildBestaetigungStart {
    bool gestartet = false;
    int modus = 0;
    int breite = 0;
    int hoehe = 0;
};

void zeichneReiterSteuerung(Settings& e, const SettingsData& daten, MenuResult& ergebnis,
                            bool modalOffen, TastenBindungZustand& tasten) {
    const Style& s = style();
    const float m = s.scale;
    const float spaltenAbstand = std::round(28.0f * m);
    const float spalteB = std::floor(0.5f * (ImGui::GetContentRegionAvail().x - spaltenAbstand - 8.0f * m));

    // Oben: Maus links, Halten/Umschalten rechts.
    ImGui::BeginGroup();
    ImGui::PushItemWidth(spalteB);
    abschnitt(T("settings.mouse", "MOUSE"));
    ImGui::PushItemWidth(std::round(spalteB * 0.56f));
    ergebnis.changed |= ImGui::SliderFloat(T("settings.sensitivity", "Sensitivity"), &e.mouseSensitivity, 0.10f, 5.00f, "%.2f");
    ergebnis.changed |= ImGui::SliderFloat(T("settings.while_aiming", "While aiming"), &e.adsSensitivity, 0.10f, 3.00f, "%.2f");
    ImGui::PopItemWidth();
    ergebnis.changed |= ImGui::Checkbox(T("settings.invert_mouse_vertically", "Invert mouse vertically"), &e.invertMouse);
    ImGui::PopItemWidth();
    ImGui::EndGroup();

    ImGui::SameLine(spalteB + spaltenAbstand);
    ImGui::BeginGroup();
    abschnitt(T("settings.hold_or_toggle", "HOLD OR TOGGLE"));
    ergebnis.changed |= haltenOderUmschalten(T("settings.aim", "Aim"), e.toggleAds, spalteB);
    ergebnis.changed |= haltenOderUmschalten(T("settings.crouch", "Crouch"), e.toggleCrouch, spalteB);
    ergebnis.changed |= haltenOderUmschalten(T("settings.sprint", "Sprint"), e.toggleSprint, spalteB);
    ImGui::EndGroup();

    // Middle: Uniform aiming (Monitor Distance coefficient) + per-zoom sensitivity multipliers.
    ImGui::Dummy(ImVec2(0.0f, 8.0f * m));
    abschnitt(T("settings.zoom_sensitivity", "ZOOM SENSITIVITY"));
    ImGui::PushFont(s.regular, s.fontSize * 0.82f);
    ImGui::TextColored(s.muted, "%s",
                       T("settings.uniform_aiming_hint",
                         "Uniform aiming scales mouse speed across all sights and scopes (0% = center, 133% = CS2 / BF, 178% = Valorant)."));
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(0.0f, 4.0f * m));

    const float reglerB = std::round(spalteB * 0.56f);
    {
        float coeffPct = std::round(e.adsMonitorCoeff * 100.0f);
        ImGui::BeginGroup();
        ImGui::PushItemWidth(reglerB);
        if (ImGui::SliderFloat(T("settings.uniform_aiming", "Uniform aiming"), &coeffPct, 0.0f, 200.0f, "%.0f %%")) {
            e.adsMonitorCoeff = std::clamp(coeffPct * 0.01f, MIN_ADS_MONITOR_COEFF, MAX_ADS_MONITOR_COEFF);
            ergebnis.changed = true;
        }
        ImGui::PopItemWidth();
        ImGui::EndGroup();

        ImGui::SameLine(spalteB + spaltenAbstand);
        ImGui::BeginGroup();
        const float h = ImGui::GetFrameHeight();
        const float gap = std::round(6.0f * m);
        const float presetW = std::floor((spalteB - 2.0f * gap) / 3.0f);
        auto presetBtn = [&](const char* label, float targetCoeff) {
            const bool active = std::abs(e.adsMonitorCoeff - targetCoeff) < 0.015f;
            if (styleButton(label, ImVec2(presetW, h), active)) {
                if (std::abs(e.adsMonitorCoeff - targetCoeff) > 0.001f) {
                    e.adsMonitorCoeff = targetCoeff;
                    ergebnis.changed = true;
                }
            }
        };
        presetBtn(T("settings.preset_center", "0% Center"), 0.0f);
        ImGui::SameLine(0.0f, gap);
        presetBtn(T("settings.preset_cs2_bf", "133% CS2 / BF"), 1.33f);
        ImGui::SameLine(0.0f, gap);
        presetBtn(T("settings.preset_valorant", "178% Valorant"), 1.78f);
        ImGui::EndGroup();
    }

    ImGui::Dummy(ImVec2(0.0f, 6.0f * m));
    ImGui::PushFont(s.regular, s.fontSize * 0.82f);
    ImGui::TextColored(s.muted, "%s",
                       T("settings.separate_factor_per_zoom_level", "Separate factor per zoom level (applies on top of “While aiming”, 1.00 = default)."));
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(0.0f, 4.0f * m));

    const std::vector<int> zoomStufen = sammleZoomStufen(daten.values, e);
    const std::size_t linksAnzahl = (zoomStufen.size() + 1) / 2;
    auto zeichneZoomSlider = [&](int schluessel) {
        ImGui::PushID(schluessel);
        float wert = e.zoomFactorKey(schluessel);
        const std::string label =
            schluessel == 10
                ? std::string(T("settings.k_1x_no_zoom", "1x (No Zoom)"))
                : Tf("settings.zoom", "{0} Zoom", {zoomKeyToText(schluessel)});
        if (ImGui::SliderFloat(label.c_str(), &wert, 0.10f, 3.00f, "%.2f")) {
            e.setZoomFactorKey(schluessel, wert);
            ergebnis.changed = true;
        }
        ImGui::PopID();
    };

    ImGui::BeginGroup();
    ImGui::PushItemWidth(reglerB);
    for (std::size_t i = 0; i < linksAnzahl; ++i) {
        zeichneZoomSlider(zoomStufen[i]);
    }
    ImGui::PopItemWidth();
    ImGui::EndGroup();

    ImGui::SameLine(spalteB + spaltenAbstand);
    ImGui::BeginGroup();
    ImGui::PushItemWidth(reglerB);
    for (std::size_t i = linksAnzahl; i < zoomStufen.size(); ++i) {
        zeichneZoomSlider(zoomStufen[i]);
    }
    ImGui::PopItemWidth();
    bool alleStandard = true;
    for (const auto& [schluessel, faktor] : e.zoomSensitivity) {
        (void)schluessel;
        if (std::abs(faktor - 1.0f) > 0.005f) {
            alleStandard = false;
            break;
        }
    }
    ImGui::Dummy(ImVec2(0.0f, 2.0f * m));
    ImGui::BeginDisabled(alleStandard);
    if (styleButton(T("settings.reset_zoom_levels_to_1", "Reset zoom levels to 1.00"),
                  ImVec2(std::round(240.0f * m), std::round(34.0f * m)))) {
        e.zoomSensitivity.clear();
        ergebnis.changed = true;
    }
    ImGui::EndDisabled();
    ImGui::EndGroup();

    // Unten: Tastenbelegung (zwei Spalten, sauber nach Gruppen).
    ImGui::Dummy(ImVec2(0.0f, 8.0f * m));
    abschnitt(T("settings.key_bindings_click_then_press", "KEY BINDINGS  ·  Click, then press a new key or mouse button (Esc cancels)"));

    // Wenn gerade auf eine neue Taste gewartet wird, Eingabe abfragen.
    if (tasten.wartet >= 0 && !modalOffen) {
        if (tasten.ueberspringen > 0) {
            --tasten.ueberspringen;
        } else {
            const int neu = captureNewKey();
            if (neu < 0) {
                tasten.wartet = -1; // Esc = Abbrechen
            } else if (neu > 0) {
                const KeyAction ziel = static_cast<KeyAction>(tasten.wartet);
                const int alt = e.keys[static_cast<std::size_t>(tasten.wartet)];
                tasten.wartet = -1;
                if (neu != alt) {
                    const int konflikt = findKeyConflict(e.keys, ziel, neu);
                    if (konflikt >= 0) {
                        tasten.konfliktZiel = static_cast<int>(ziel);
                        tasten.konfliktAndere = konflikt;
                        tasten.konfliktCode = neu;
                    } else {
                        e.keys[static_cast<std::size_t>(ziel)] = neu;
                        ergebnis.changed = true;
                    }
                }
            }
        }
    }

    auto zeichneGruppe = [&](const char* gruppeId, const char* titel, float breite) {
        ImGui::PushFont(s.bold, s.fontSize * 0.84f);
        ImGui::TextColored(s.muted, "%s", titel);
        ImGui::PopFont();
        const float knopfB = std::round(168.0f * m);
        const float zeilenH = std::round(34.0f * m);
        for (int i = 0; i < KEY_ACTION_COUNT; ++i) {
            const KeyAction ak = static_cast<KeyAction>(i);
            if (std::string(actionGroup(ak)) != gruppeId) continue;
            ImGui::PushID(i);
            const float startX = ImGui::GetCursorPosX();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(actionName(ak));
            ImGui::SameLine();
            ImGui::SetCursorPosX(startX + breite - knopfB);
            const bool wartet = tasten.wartet == i;
            const std::string knopfText = wartet ? std::string(T("settings.press_a_key", "Press a key …"))
                                                 : keyDisplayName(e.keys[static_cast<std::size_t>(i)]);
            if (styleButton(knopfText.c_str(), ImVec2(knopfB, zeilenH), wartet)) {
                tasten.wartet = wartet ? -1 : i;
                tasten.ueberspringen = 1; // den Klick auf diesen Knopf nicht als neue Taste fangen
            }
            ImGui::PopID();
        }
        ImGui::Dummy(ImVec2(0.0f, 6.0f * m));
    };

    const float spalte2B = std::floor(0.5f * (ImGui::GetContentRegionAvail().x - spaltenAbstand - 8.0f * m));
    ImGui::BeginGroup();
    zeichneGruppe("Movement", T("keys.movement", "Movement"), spalte2B);
    zeichneGruppe("Equipment", T("keys.equipment", "Equipment"), spalte2B);
    ImGui::EndGroup();

    ImGui::SameLine(spalte2B + spaltenAbstand);
    ImGui::BeginGroup();
    zeichneGruppe("Combat", T("keys.combat", "Combat"), spalte2B);
    zeichneGruppe("Menus", T("keys.menus", "Menus"), spalte2B);
    ImGui::EndGroup();
}

void zeichneReiterBild(Settings& e, const SettingsData& daten, MenuResult& ergebnis,
                       BildBestaetigungStart& bestaetigung) {
    const Style& s = style();
    const float m = s.scale;
    const float spaltenAbstand = std::round(28.0f * m);
    const float spalteB = std::floor(0.5f * (ImGui::GetContentRegionAvail().x - spaltenAbstand - 8.0f * m));
    const float feldB = std::round(spalteB * 0.56f);

    // Left column: window, resolution, frame rate, FOV, brightness.
    ImGui::BeginGroup();
    abschnitt(T("settings.display_window", "DISPLAY & WINDOW"));
    ImGui::PushItemWidth(feldB);

    const int alterModus = e.windowMode;
    const int alteBreite = e.resolutionWidth;
    const int alteHoehe = e.resolutionHeight;

    const char* modusNamen[] = {windowModeName(0), windowModeName(1), windowModeName(2)};
    if (ImGui::Combo(T("settings.window_mode", "Window mode"), &e.windowMode, modusNamen, 3)) {
        if (e.windowMode != alterModus) {
            bestaetigung = {true, alterModus, alteBreite, alteHoehe};
            ergebnis.displayChanged = true;
            ergebnis.changed = true;
        }
    }

    const std::vector<AufloesungWahl> aufloesungen =
        baueAufloesungen(daten.monitorWidth, daten.monitorHeight, e.resolutionWidth, e.resolutionHeight);
    int aufIdx = 0;
    for (int i = 0; i < static_cast<int>(aufloesungen.size()); ++i) {
        if (aufloesungen[static_cast<std::size_t>(i)].breite == e.resolutionWidth &&
            aufloesungen[static_cast<std::size_t>(i)].hoehe == e.resolutionHeight) {
            aufIdx = i;
            break;
        }
    }
    if (ImGui::BeginCombo(T("settings.resolution", "Resolution"), aufloesungen[static_cast<std::size_t>(aufIdx)].text.c_str())) {
        for (int i = 0; i < static_cast<int>(aufloesungen.size()); ++i) {
            const bool gewaehlt = i == aufIdx;
            if (ImGui::Selectable(aufloesungen[static_cast<std::size_t>(i)].text.c_str(), gewaehlt)) {
                const int nb = aufloesungen[static_cast<std::size_t>(i)].breite;
                const int nh = aufloesungen[static_cast<std::size_t>(i)].hoehe;
                if (nb != alteBreite || nh != alteHoehe) {
                    e.resolutionWidth = nb;
                    e.resolutionHeight = nh;
                    bestaetigung = {true, alterModus, alteBreite, alteHoehe};
                    ergebnis.displayChanged = true;
                    ergebnis.changed = true;
                }
            }
            if (gewaehlt) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    ImGui::PushFont(s.regular, s.fontSize * 0.80f);
    ImGui::TextColored(s.muted, "%s", T("settings.after_changing_it_the_game", "After changing it, the game asks for confirmation for 15 s."));
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(0.0f, 4.0f * m));

    int fpsWert = (e.fpsLimit <= 0 || e.fpsLimit > FPS_SLIDER_MAX)
                      ? FPS_SLIDER_UNBEGRENZT
                      : std::clamp(e.fpsLimit, FPS_SLIDER_MIN, FPS_SLIDER_MAX);
    const char* fpsFormat = fpsWert >= FPS_SLIDER_UNBEGRENZT ? T("settings.unlimited", "Unlimited") : "%d FPS";
    if (ImGui::SliderInt(T("settings.fps_limit", "FPS limit"), &fpsWert, FPS_SLIDER_MIN, FPS_SLIDER_UNBEGRENZT,
                         fpsFormat)) {
        e.fpsLimit = fpsWert >= FPS_SLIDER_UNBEGRENZT ? 0 : fpsWert;
        ergebnis.changed = true;
    }
    ergebnis.changed |= ImGui::Checkbox(T("settings.v_sync", "V-Sync"), &e.vsync);
    ergebnis.changed |= ImGui::SliderFloat(T("settings.field_of_view", "Field of view"), &e.fov, 90.0f, 140.0f, "%.0f °");
    float helligkeitProz = e.brightness * 100.0f;
    if (ImGui::SliderFloat(T("settings.brightness", "Brightness"), &helligkeitProz, 50.0f, 150.0f, "%.0f %%")) {
        e.brightness = helligkeitProz / 100.0f;
        ergebnis.changed = true;
    }
    ImGui::PopItemWidth();
    ImGui::EndGroup();

    // Rechte Spalte: Grafikstufe und Einzelschalter.
    ImGui::SameLine(spalteB + spaltenAbstand);
    ImGui::BeginGroup();
    abschnitt(T("settings.graphics_quality", "GRAPHICS QUALITY"));
    ImGui::PushItemWidth(feldB);

    const char* stufenNamen[] = {graphicsQualityName(0), graphicsQualityName(1), graphicsQualityName(2), graphicsQualityName(3), graphicsQualityName(4)};
    int gStufe = e.graphicsQuality;
    if (ImGui::Combo(T("settings.graphics_preset", "Graphics preset"), &gStufe, stufenNamen, 5)) {
        if (gStufe <= GRAPHICS_ULTRA) applyGraphicsQuality(e, gStufe);
        ergebnis.changed = true;
    }
    const int schattenValues[] = {1024, 2048, 4096};
    const char* schattenNamen[] = {T("settings.low_1024", "Low (1024)"),
                                   T("settings.high_2048", "High (2048)"),
                                   T("settings.ultra_4096", "Ultra (4096)")};
    int sIdx = e.shadowResolution >= 4096 ? 2 : (e.shadowResolution >= 2048 ? 1 : 0);
    if (ImGui::Combo(T("settings.shadows", "Shadows"), &sIdx, schattenNamen, 3)) {
        e.shadowResolution = schattenValues[sIdx];
        ergebnis.changed = true;
    }
    ergebnis.changed |= ImGui::Checkbox(T("settings.shadows_at_distance", "Shadows at distance"), &e.distantShadows);
    const int msaaValues[] = {1, 2, 4};
    const char* msaaNamen[] = {T("common.off", "Off"), "2x", "4x"};
    int mIdx = e.msaa >= 4 ? 2 : (e.msaa >= 2 ? 1 : 0);
    if (ImGui::Combo(T("settings.anti_aliasing", "Anti-aliasing"), &mIdx, msaaNamen, 3)) {
        e.msaa = msaaValues[mIdx];
        ergebnis.changed = true;
    }
    const char* effektNamen[] = {T("settings.low", "Low"),
                                 T("settings.medium", "Medium"),
                                 T("settings.full", "Full")};
    ergebnis.changed |= ImGui::Combo(T("settings.effect_amount", "Effect amount"), &e.effectDensity, effektNamen, 3);
    ergebnis.changed |= ImGui::Checkbox(T("settings.visual_effects_glow_flashes", "Visual effects (glow & flashes)"), &e.postEffects);
    ergebnis.changed |= ImGui::Checkbox(T("settings.corner_shadows_depth_in_corners", "Corner shadows (depth in corners)"), &e.ssao);
    ergebnis.changed |= ImGui::SliderInt(T("settings.k_3d_render_scale", "3D render scale"), &e.renderScalePercent, 50, 100, "%d %%");
    ImGui::PopItemWidth();
    ImGui::EndGroup();
}

void zeichneReiterTon(Settings& e, const SettingsData& daten, MenuResult& ergebnis) {
    const Style& s = style();
    const float m = s.scale;
    const float spaltenAbstand = std::round(32.0f * m);
    const float spalteB = std::floor(0.5f * (ImGui::GetContentRegionAvail().x - spaltenAbstand));

    // Left column: the five volume sliders.
    ImGui::BeginGroup();
    abschnitt(T("settings.volume", "VOLUME"));
    auto tonRegler = [&](const char* titel, const char* untertitel, float& wert) {
        ImGui::PushID(titel);
        ImGui::TextUnformatted(titel);
        ImGui::PushFont(s.regular, s.fontSize * 0.78f);
        ImGui::TextColored(s.muted, "%s", untertitel);
        ImGui::PopFont();
        ImGui::SetNextItemWidth(spalteB);
        float prozent = wert * 100.0f;
        if (ImGui::SliderFloat("##regler", &prozent, 0.0f, 100.0f, "%.0f %%")) {
            wert = prozent / 100.0f;
            ergebnis.changed = true;
        }
        ImGui::Dummy(ImVec2(0.0f, 4.0f * m));
        ImGui::PopID();
    };
    tonRegler(T("settings.master_volume", "Master volume"), T("settings.controls_all_sounds_together", "Controls all sounds together"), e.masterVolume);
    tonRegler(T("settings.effects", "Effects"), T("settings.weapons_explosions_footsteps_environment", "Weapons, explosions, footsteps, environment"), e.sfxVolume);
    tonRegler(T("settings.hit_sounds", "Hit sounds"), T("settings.hitmarkers_armor_headshot_kill_streaks", "Hitmarkers, armor, headshot, kill, streaks"), e.hitVolume);
    tonRegler(T("settings.music", "Music"), T("settings.menu_workbench_and_short_match", "Menu, workbench and short match accents"), e.musicVolume);
    tonRegler(T("settings.menu_announcements", "Menu & announcements"), T("settings.clicks_wave_signals_level_up", "Clicks, wave signals, level-up, warnings"), e.menuVolume);
    ImGui::EndGroup();

    // Right column: comfort, output device, sound test.
    ImGui::SameLine(spalteB + spaltenAbstand);
    ImGui::BeginGroup();
    abschnitt(T("settings.comfort_output_device", "COMFORT & OUTPUT DEVICE"));
    ergebnis.changed |= ImGui::Checkbox(T("settings.mute_in_background_after_alt", "Mute in background (after Alt-Tab)"), &e.muteInBackground);
    ergebnis.changed |= ImGui::Checkbox(T("settings.subtitles_for_boss_voices", "Subtitles for boss voices"), &e.subtitles);
    ergebnis.changed |= ImGui::Checkbox(T("settings.overdrive_combat_music", "Combat music (Boss & Overdrive)"), &e.overdriveMusic);
    ImGui::Dummy(ImVec2(0.0f, 8.0f * m));

    ImGui::TextUnformatted(T("settings.output_device_headphones_or_speakers", "Output device (headphones or speakers)"));
    const float neuKnopfB = std::round(118.0f * m);
    const float luecke = std::round(8.0f * m);
    const char* sysStd = T("settings.system_default", "System default");
    const std::string aktuell = e.audioDevice.empty() ? std::string(sysStd) : e.audioDevice;
    ImGui::SetNextItemWidth(spalteB - neuKnopfB - luecke);
    if (ImGui::BeginCombo("##tongeraet", aktuell.c_str())) {
        const bool istStandard = e.audioDevice.empty();
        if (ImGui::Selectable(sysStd, istStandard)) {
            if (!e.audioDevice.empty()) {
                e.audioDevice.clear();
                ergebnis.audioDeviceChanged = true;
                ergebnis.changed = true;
            }
        }
        if (istStandard) ImGui::SetItemDefaultFocus();
        for (const std::string& g : daten.audioDevices) {
            const bool gewaehlt = e.audioDevice == g;
            if (ImGui::Selectable(g.c_str(), gewaehlt)) {
                if (e.audioDevice != g) {
                    e.audioDevice = g;
                    ergebnis.audioDeviceChanged = true;
                    ergebnis.changed = true;
                }
            }
            if (gewaehlt) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine(0.0f, luecke);
    if (styleButton(T("settings.search_again", "Search again"), ImVec2(neuKnopfB, ImGui::GetFrameHeight()))) ergebnis.refreshAudioDevices = true;
    if (!daten.activeAudioDevice.empty()) {
        ImGui::PushFont(s.regular, s.fontSize * 0.80f);
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + spalteB);
        ImGui::TextColored(s.muted, "%s", Tf("settings.active", "Active: {0}", {daten.activeAudioDevice}).c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopFont();
    }

    ImGui::Dummy(ImVec2(0.0f, 18.0f * m));
    abschnitt(T("settings.sound_test", "SOUND TEST"));
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + spalteB);
    ImGui::TextColored(s.muted, "%s",
                       T("settings.listen_to_each_weapon_hit", "Listen to each weapon, hit, room and ambient sound individually and compare old vs. new."));
    ImGui::PopTextWrapPos();
    ImGui::Dummy(ImVec2(0.0f, 10.0f * m));
    if (styleButton(T("settings.open_sound_test", "OPEN SOUND TEST"), ImVec2(spalteB, std::round(46.0f * m)), true)) {
        ergebnis.soundTest = true;
    }
    ImGui::EndGroup();
}

void zeichneReiterAnzeige(Settings& e, MenuResult& ergebnis) {
    const Style& s = style();
    const float m = s.scale;
    const float spaltenAbstand = std::round(28.0f * m);
    const float spalteB = std::floor(0.5f * (ImGui::GetContentRegionAvail().x - spaltenAbstand - 8.0f * m));
    const float feldB = std::round(spalteB * 0.56f);

    // Linke Spalte: Fadenkreuz + Live-Vorschau.
    ImGui::BeginGroup();
    abschnitt(T("settings.crosshair", "CROSSHAIR"));
    zeichneFadenkreuzVorschau(e, spalteB, std::round(148.0f * m));
    ImGui::Dummy(ImVec2(0.0f, 6.0f * m));

    ImGui::PushItemWidth(feldB);
    const char* formen[] = {crosshairShapeName(0), crosshairShapeName(1), crosshairShapeName(2), crosshairShapeName(3)};
    ergebnis.changed |= ImGui::Combo(T("settings.shape", "Shape"), &e.crosshairShape, formen, CROSSHAIR_SHAPES);

    // Farb-Wahl mit kleinem Farbfeld (12 Farben).
    const ImVec2 farbStart = ImGui::GetCursorScreenPos();
    if (ImGui::BeginCombo(T("settings.color", "Color"), crosshairColorName(e.crosshairColor))) {
        for (int f = 0; f < CROSSHAIR_COLORS; ++f) {
            ImGui::PushID(f);
            const bool gewaehlt = e.crosshairColor == f;
            if (ImGui::Selectable(crosshairColorName(f), gewaehlt)) {
                e.crosshairColor = f;
                ergebnis.changed = true;
            }
            const ImVec2 pMax = ImGui::GetItemRectMax();
            const ImVec2 pMin = ImGui::GetItemRectMin();
            const float q = pMax.y - pMin.y - 4.0f;
            const ImVec2 qa(pMax.x - q - 4.0f, pMin.y + 2.0f);
            const ImVec2 qb(pMax.x - 4.0f, pMax.y - 2.0f);
            ImGui::GetWindowDrawList()->AddRectFilled(qa, qb, rgbZuU32(crosshairColorRgb(f)));
            ImGui::GetWindowDrawList()->AddRect(qa, qb, IM_COL32(255, 255, 255, 90));
            if (gewaehlt) ImGui::SetItemDefaultFocus();
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    {
        // Farbfeld auch im geschlossenen Dropdown direkt links neben dem Pfeil zeigen.
        const float fh = ImGui::GetFrameHeight();
        const float q = fh - 10.0f * m;
        const ImVec2 qa(farbStart.x + feldB - fh - q - 4.0f * m, farbStart.y + 5.0f * m);
        const ImVec2 qb(qa.x + q, qa.y + q);
        ImGui::GetWindowDrawList()->AddRectFilled(qa, qb, rgbZuU32(crosshairColorRgb(e.crosshairColor)));
        ImGui::GetWindowDrawList()->AddRect(qa, qb, IM_COL32(255, 255, 255, 110));
    }

    float fkGroesse = e.crosshairSize * 100.0f;
    if (ImGui::SliderFloat(T("settings.size", "Size"), &fkGroesse, 50.0f, 200.0f, "%.0f %%")) {
        e.crosshairSize = fkGroesse / 100.0f;
        ergebnis.changed = true;
    }
    const bool nurPunkt = e.crosshairShape == CROSSHAIR_DOT;
    ImGui::BeginDisabled(nurPunkt);
    ergebnis.changed |= ImGui::Checkbox(T("settings.show_center_dot", "Show center dot"), &e.crosshairDot);
    ImGui::EndDisabled();
    ergebnis.changed |= ImGui::Checkbox(T("settings.black_outline", "Black outline"), &e.crosshairOutline);
    ImGui::BeginDisabled(!e.crosshairOutline);
    ergebnis.changed |= ImGui::SliderFloat(T("settings.outline_thickness", "Outline thickness"), &e.crosshairOutlineThickness, 0.5f, 3.0f, "%.1f px");
    ImGui::EndDisabled();
    ImGui::PopItemWidth();
    ImGui::EndGroup();

    // Right column: combat HUD, camera shake, size, performance display.
    ImGui::SameLine(spalteB + spaltenAbstand);
    ImGui::BeginGroup();
    abschnitt(T("settings.combat_display", "COMBAT DISPLAY"));
    ergebnis.changed |= ImGui::Checkbox(T("settings.hitmarkers", "Hitmarkers"), &e.hitmarkerEnabled);
    ergebnis.changed |= ImGui::Checkbox(T("settings.damage_numbers_in_wave_mode", "Damage numbers in Wave Mode"), &e.damageNumbers);
    ImGui::PushFont(s.regular, s.fontSize * 0.78f);
    ImGui::TextColored(s.muted, "%s", T("settings.damage_numbers_always_stay_on", "    Damage numbers always stay on at the Shooting Range."));
    ImGui::PopFont();
    ergebnis.changed |= ImGui::Checkbox(T("settings.kill_feed_top_right", "Kill feed top right"), &e.killFeedEnabled);
    ergebnis.changed |= ImGui::Checkbox(T("settings.compass_bar", "Compass bar"), &e.compassEnabled);
    ergebnis.changed |= ImGui::Checkbox(T("settings.progress_ring_at_crosshair", "Progress ring at crosshair"), &e.progressRing);
    {
        // M5e: Blut in drei Stufen (ersetzt den Schalter „Trefferwolke“).
        const char* blutNamen[] = {T("settings.off", "Off"), T("settings.few", "Few"),
                                   T("settings.many", "Many")};
        ImGui::PushItemWidth(feldB);
        ergebnis.changed |= ImGui::Combo(T("settings.blood", "Blood"), &e.blood, blutNamen, 3);
        ImGui::PopItemWidth();
    }

    ImGui::Dummy(ImVec2(0.0f, 6.0f * m));
    ImGui::PushItemWidth(feldB);
    {
        static constexpr float WACKEL_WERTE[] = {0.0f, 0.25f, 0.50f, 0.75f, 1.00f, 1.25f, 1.50f};
        const char* wackelNamen[] = {T("settings.k_0_off", "0 % (Off)"), "25 %", "50 %", "75 %", "100 %", "125 %", "150 %"};
        int wIdx = std::clamp(static_cast<int>(std::lround(e.cameraShake * 4.0f)), 0, 6);
        if (ImGui::Combo(T("settings.camera_shake", "Camera shake"), &wIdx, wackelNamen, 7)) {
            e.cameraShake = WACKEL_WERTE[wIdx];
            ergebnis.changed = true;
        }
    }
    {
        static constexpr float HUD_WERTE[] = {0.75f, 1.00f, 1.25f, 1.50f};
        static const char* const HUD_NAMEN[] = {"75 %", "100 %", "125 %", "150 %"};
        int hIdx = std::clamp(static_cast<int>(std::lround((e.hudScale - 0.75f) * 4.0f)), 0, 3);
        if (ImGui::Combo(T("settings.display_scale", "Display scale"), &hIdx, HUD_NAMEN, 4)) {
            e.hudScale = HUD_WERTE[hIdx];
            ergebnis.changed = true;
        }
    }

    ImGui::Dummy(ImVec2(0.0f, 6.0f * m));
    abschnitt(T("settings.language", "LANGUAGE"));
    {
        static const char* const SPRACH_NAMEN[] = {"English", "Deutsch"};
        int sIdx = e.language == "de" ? 1 : 0;
        if (ImGui::Combo(T("settings.language_2", "Language"), &sIdx, SPRACH_NAMEN, 2)) {
            e.language = sIdx == 1 ? "de" : "en";
            ergebnis.changed = true;
        }
    }

    ImGui::Dummy(ImVec2(0.0f, 6.0f * m));
    abschnitt(T("settings.performance_overlay", "PERFORMANCE OVERLAY"));
    const char* leistungNamen[] = {perfOverlayName(0), perfOverlayName(1), perfOverlayName(2)};
    ergebnis.changed |= ImGui::Combo(T("settings.in_the_corner", "In the corner"), &e.perfOverlay, leistungNamen, 3);
    ImGui::PushFont(s.regular, s.fontSize * 0.78f);
    ImGui::TextColored(s.muted, "%s", T("settings.the_large_debug_display_stays", "The large debug display stays on F3."));
    ImGui::PopFont();
    ImGui::PopItemWidth();
    ImGui::EndGroup();
}

void zeichneReiterKonto(Settings& e, const SettingsData& daten, MenuResult& ergebnis,
                        char* kontoNameBuf, std::size_t kontoNameBufGr, std::string& kontoNameZuletzt,
                        std::string& kontoFehler) {
    const Style& s = style();
    const float m = s.scale;
    const float bereichB = ImGui::GetContentRegionAvail().x;
    abschnitt(T("settings.online_account_player_name", "ONLINE ACCOUNT & PLAYER NAME"));
    if (daten.online) {
        const float feldB = std::round(std::min(460.0f * m, bereichB * 0.65f));
        if (kontoNameZuletzt != daten.accountName) {
            std::snprintf(kontoNameBuf, kontoNameBufGr, "%s", daten.accountName.c_str());
            kontoNameZuletzt = daten.accountName;
            kontoFehler.clear();
        }
        ImGui::TextColored(s.good, "%s", Tf("settings.signed_in_as_server_save", "Signed in as {0}  ·  Server save data active", {daten.accountName}).c_str());
        ImGui::Dummy(ImVec2(0.0f, 12.0f * m));

        abschnitt(T("settings.change_username", "CHANGE USERNAME"));
        ImGui::PushTextWrapPos(bereichB);
        ImGui::TextColored(s.muted, "%s",
                           T("settings.changes_your_username_for_your", "Changes your username for your entire account (sign-in, lobby, scoreboard and kill feed). In the Co-op menu, the name is therefore tied to your account."));
        ImGui::PopTextWrapPos();
        ImGui::Dummy(ImVec2(0.0f, 10.0f * m));

        const bool gesperrt = daten.changingName || daten.inLobbyOrGame;
        ImGui::BeginDisabled(gesperrt);
        ImGui::PushItemWidth(feldB);
        const bool enter = ImGui::InputText("##konto_neuer_name", kontoNameBuf, kontoNameBufGr,
                                            ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::PopItemWidth();
        ImGui::SameLine();
        const bool speichern = styleButton(daten.changingName ? T("settings.saving", "SAVING …")
                                                           : T("settings.save_name", "SAVE NAME"),
                                         ImVec2(std::round(210.0f * m), ImGui::GetFrameHeight()), true) ||
                               enter;
        ImGui::EndDisabled();

        if (speichern && !gesperrt) {
            const std::string neu = kontoNameBuf;
            std::string f;
            if (neu == daten.accountName) {
                kontoFehler = T("settings.this_is_already_your_current", "This is already your current name.");
            } else if (!isUsernameValid(neu, &f)) {
                kontoFehler = f;
            } else {
                kontoFehler.clear();
                ergebnis.changeName = true;
                ergebnis.newName = neu;
            }
        }

        if (daten.inLobbyOrGame) {
            ImGui::TextColored(s.warning, "%s", T("settings.you_can_only_change_your", "You can only change your account name in the Main Menu (outside a match or lobby)."));
        } else if (!kontoFehler.empty()) {
            ImGui::TextColored(s.bad, "%s", Tw(kontoFehler).c_str());
        } else if (!daten.nameError.empty()) {
            ImGui::TextColored(s.bad, "%s", Tw(daten.nameError).c_str());
        } else if (!daten.nameSuccess.empty()) {
            ImGui::TextColored(s.good, "%s", Tw(daten.nameSuccess).c_str());
        } else {
            ImGui::PushFont(s.regular, s.fontSize * 0.84f);
            ImGui::TextColored(s.muted, "%s", T("account.k_3_20_characters_letters_digits", "3–20 characters (letters, digits, _ or -), password at least 8 characters."));
            ImGui::PopFont();
        }

        if (!daten.inLobbyOrGame) {
            ImGui::Dummy(ImVec2(0.0f, 22.0f * m));
            abschnitt(T("settings.session", "SESSION"));
            if (styleButton(T("account.logout", "LOG OUT"), ImVec2(std::round(220.0f * m), std::round(42.0f * m)))) {
                ergebnis.logout = true;
            }
        }
    } else {
        ImGui::TextColored(s.muted, "%s", T("settings.offline_save_data_active_not", "Offline save data active (not signed in to an online account)."));
        ImGui::Dummy(ImVec2(0.0f, 10.0f * m));
        ImGui::PushTextWrapPos(bereichB);
        ImGui::PushFont(s.regular, s.fontSize * 0.88f);
        ImGui::TextColored(s.muted, "%s",
                           T("settings.in_offline_mode_you_can", "In offline mode you can't set your own player name. For a custom name, online progression and online co-op, sign in to an online account in the Main Menu."));
        ImGui::PopFont();
        ImGui::PopTextWrapPos();
    }

    ImGui::Dummy(ImVec2(0.0f, 22.0f * m));
    abschnitt(T("settings.error_reports", "ERROR REPORTS"));
    ergebnis.changed |= ImGui::Checkbox(
        T("settings.send_anonymous_crash_freeze_reports", "Send anonymous crash & freeze reports"), &e.diagnosticsReports);
    ImGui::PushTextWrapPos(bereichB);
    ImGui::PushFont(s.regular, s.fontSize * 0.84f);
    ImGui::TextColored(
        s.muted, "%s",
        T("settings.when_crashes_or_freezes_occur", "When crashes or freezes occur, only technical data is sent (call chain, graphics card, game phase) – no account name, username or IP."));
    ImGui::PopFont();
    ImGui::PopTextWrapPos();
}

void zeichneBildBestaetigungModal(Settings& e, const SettingsData& daten, const ImGuiViewport* vp,
                                  MenuResult& ergebnis, bool& offen, double restSek,
                                  int vorherModus, int vorherBreite, int vorherHoehe) {
    const Style& s = style();
    const float m = s.scale;
    const int sek = std::max(1, static_cast<int>(std::ceil(restSek)));
    const std::string neuAufl =
        (e.resolutionWidth > 0 && e.resolutionHeight > 0)
            ? (std::to_string(e.resolutionWidth) + " × " + std::to_string(e.resolutionHeight))
            : Tf("settings.monitor", "Monitor ({0} × {1})",
                 {std::to_string(daten.monitorWidth), std::to_string(daten.monitorHeight)});
    const std::string text =
        sek == 1
            ? Tf("settings.reverts_automatically_in_second", "{0}  ·  {1}\nReverts automatically in {2} second.",
                 {windowModeName(e.windowMode), neuAufl, std::to_string(sek)})
            : Tf("settings.reverts_automatically_in_seconds", "{0}  ·  {1}\nReverts automatically in {2} seconds.",
                 {windowModeName(e.windowMode), neuAufl, std::to_string(sek)});

    const float breiteFenster = std::round(540.0f * m);
    const float pad = std::round(26.0f * m);
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(breiteFenster, 0.0f));
    ImGui::SetNextWindowFocus();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(pad, std::round(22.0f * m)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("##bild_bestaetigung", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysAutoResize);
    ImDrawList* bd = ImGui::GetWindowDrawList();
    bd->ChannelsSplit(2);
    bd->ChannelsSetCurrent(1);
    styleHeading(T("settings.keep_display_settings", "Keep display settings?"), 1.35f);
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(s.text, "%s", text.c_str());
    ImGui::PopTextWrapPos();
    ImGui::Dummy(ImVec2(0.0f, 8.0f * m));

    // Countdown-Balken (leert sich in 15 Sekunden).
    const float balkenB = ImGui::GetContentRegionAvail().x;
    const float balkenH = std::round(7.0f * m);
    const ImVec2 bp = ImGui::GetCursorScreenPos();
    bd->AddRectFilled(bp, ImVec2(bp.x + balkenB, bp.y + balkenH), styleColor(s.surface));
    const float anteil = static_cast<float>(std::clamp(restSek / 15.0, 0.0, 1.0));
    if (anteil > 0.005f) {
        bd->AddRectFilled(bp, ImVec2(bp.x + balkenB * anteil, bp.y + balkenH), styleColor(s.accent));
    }
    ImGui::Dummy(ImVec2(balkenB, balkenH + 10.0f * m));

    int antwort = 0;
    const float kb = std::floor(0.5f * (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x));
    if (styleButton(T("settings.keep", "KEEP"), ImVec2(kb, std::round(44.0f * m)), true)) antwort = 1;
    ImGui::SameLine();
    if (styleButton(T("settings.revert", "REVERT"), ImVec2(kb, std::round(44.0f * m)))) antwort = -1;
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) antwort = -1;
    if (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false)) antwort = 1;

    const ImVec2 ba = ImGui::GetWindowPos();
    const ImVec2 bb(ba.x + breiteFenster, ImGui::GetItemRectMax().y + std::round(22.0f * m));
    bd->ChannelsSetCurrent(0);
    bd->PushClipRectFullScreen();
    bd->AddRectFilled(vp->Pos, ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y), IM_COL32(0, 0, 0, 145));
    stylePanel(bd, ba, bb, 1.06f);
    bd->PopClipRect();
    bd->ChannelsMerge();
    ImGui::End();
    ImGui::PopStyleVar(2);

    if (antwort == 1) {
        offen = false;
        ergebnis.changed = true;
    } else if (antwort == -1) {
        e.windowMode = vorherModus;
        e.resolutionWidth = vorherBreite;
        e.resolutionHeight = vorherHoehe;
        offen = false;
        ergebnis.displayReverted = true;
        ergebnis.changed = true;
    }
}

} // namespace

void Menu::startDisplayConfirm(int alterModus, int alteBreite, int alteHoehe) {
    displayOldMode_ = alterModus;
    displayOldWidth_ = alteBreite;
    displayOldHeight_ = alteHoehe;
    displayConfirmRem_ = 15.0;
    displayConfirmOpen_ = true;
}

void Menu::clearSettingsState() {
    waitingKey_ = -1;
    waitingKeySkip_ = 0;
    conflictTarget_ = -1;
    conflictOther_ = -1;
    conflictCode_ = 0;
    settingsResetPrompt_ = false;
    displayConfirmOpen_ = false;
    displayConfirmRem_ = 0.0;
}

void Menu::openTestKeyConflict() {
    settingsTab_ = 0;
    conflictTarget_ = static_cast<int>(KeyAction::Plate);
    conflictOther_ = static_cast<int>(KeyAction::Reload);
    conflictCode_ = defaultKey(KeyAction::Reload);
}

void Menu::openTestResetPrompt() {
    settingsTab_ = 0;
    settingsResetPrompt_ = true;
}

MenuResult Menu::drawSettings(Settings& e, const SettingsData& daten) {
    MenuResult ergebnis;
    if (!ready_) return ergebnis;
    const Style& s = style();
    const float m = s.scale;

    // Count down the 15-second display confirmation timer (regardless of active tab).
    if (displayConfirmOpen_) {
        displayConfirmRem_ = std::max(0.0, displayConfirmRem_ - std::clamp(daten.deltaSec, 0.0, 0.25));
        if (displayConfirmRem_ <= 0.0) {
            e.windowMode = displayOldMode_;
            e.resolutionWidth = displayOldWidth_;
            e.resolutionHeight = displayOldHeight_;
            displayConfirmOpen_ = false;
            ergebnis.displayReverted = true;
            ergebnis.changed = true;
        }
    }

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const ImVec2 bild = vp->Size;
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(bild);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("##einstellungen_voll", nullptr, VOLLFLAECHE);
    ImGui::PopStyleVar(2);

    ImDrawList* d = ImGui::GetWindowDrawList();
    if (ImGui::IsWindowAppearing()) ImGui::GetStateStorage()->SetFloat(ImGui::GetID("einblenden"), 0.0f);
    const float einblenden = styleSmooth(ImGui::GetID("einblenden"), 1.0f, 8.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, einblenden);

    // Hintergrund leicht abdunkeln, damit die Tafel ruhig lesbar bleibt.
    d->AddRectFilled(vp->Pos, ImVec2(vp->Pos.x + bild.x, vp->Pos.y + bild.y),
                     IM_COL32(4, 6, 9, static_cast<int>(185.0f * einblenden)));

    const bool modalOffen = conflictTarget_ >= 0 || settingsResetPrompt_ || displayConfirmOpen_;

    // Haupttafel zentriert, passt sauber bei 1280x720 bis 2560x1440.
    const float tafelB = std::round(std::min(1040.0f * m, bild.x * 0.92f));
    const float tafelH = std::round(std::min(800.0f * m, bild.y * 0.88f));
    const ImVec2 ta(std::round(0.5f * (bild.x - tafelB)), std::round(0.5f * (bild.y - tafelH)));
    const ImVec2 tb(ta.x + tafelB, ta.y + tafelH);
    stylePanel(d, ta, tb, 0.95f);

    const float rand = std::round(28.0f * m);
    const float innenB = tafelB - 2.0f * rand;

    // --- Kopfzeile: Titel + Hinweis rechts ---
    const float titelG = std::round(40.0f * m);
    d->AddText(s.bold, titelG, ImVec2(ta.x + rand, ta.y + std::round(20.0f * m)), styleColor(s.text),
               T("settings.settings", "SETTINGS"));
    const float strichY = ta.y + std::round(20.0f * m) + titelG * 1.04f;
    d->AddRectFilled(ImVec2(ta.x + rand, strichY), ImVec2(ta.x + rand + 86.0f * m, strichY + std::round(4.0f * m)),
                     styleColor(s.accent));
    const char* hinweis = daten.inCoop ? T("common.coop_warning_short", "CO-OP: THE MATCH KEEPS GOING")
                                       : T("settings.changes_apply_immediately_esc_closes", "Changes apply immediately  ·  Esc closes");
    const ImVec4 hinweisFarbe = daten.inCoop ? s.bad : s.muted;
    const ImVec2 hm = s.regular->CalcTextSizeA(s.fontSize * 0.88f, 10000.0f, 0.0f, hinweis);
    d->AddText(daten.inCoop ? s.bold : s.regular, s.fontSize * 0.88f,
               ImVec2(tb.x - rand - hm.x, ta.y + std::round(32.0f * m)), styleColor(hinweisFarbe), hinweis);

    // --- Five tab buttons (Controls, Video, Audio, HUD, Account) ---
    const float reiterY = strichY + std::round(18.0f * m);
    const float reiterH = std::round(42.0f * m);
    const float reiterLuecke = std::round(8.0f * m);
    constexpr int REITER_ANZAHL = 5;
    const float reiterB = std::floor((innenB - static_cast<float>(REITER_ANZAHL - 1) * reiterLuecke) / static_cast<float>(REITER_ANZAHL));
    ImGui::BeginDisabled(modalOffen);
    for (int r = 0; r < REITER_ANZAHL; ++r) {
        const ImVec2 ra(ta.x + rand + static_cast<float>(r) * (reiterB + reiterLuecke), reiterY);
        const ImVec2 rb(ra.x + reiterB, ra.y + reiterH);
        ImGui::SetCursorScreenPos(ra);
        ImGui::PushID(r);
        const bool klick = ImGui::InvisibleButton("##reiter", ImVec2(reiterB, reiterH));
        const bool aktiv = settingsTab_ == r;
        const bool ueber = ImGui::IsItemHovered();
        const float t = styleSmooth(ImGui::GetItemID(), aktiv ? 1.0f : (ueber ? 0.45f : 0.0f));
        ImVec4 bg = aktiv ? ImVec4(s.surface.x + (s.accent.x - s.surface.x) * 0.18f,
                                   s.surface.y + (s.accent.y - s.surface.y) * 0.18f,
                                   s.surface.z + (s.accent.z - s.surface.z) * 0.18f, 0.96f)
                          : ImVec4(s.surface.x, s.surface.y, s.surface.z, 0.65f + 0.25f * t);
        d->AddRectFilled(ra, rb, styleColor(bg));
        if (t > 0.01f) {
            d->AddRectFilled(ImVec2(ra.x, rb.y - std::round(3.0f * m)), rb, styleColor(s.accent, aktiv ? 1.0f : 0.55f * t));
        }
        const char* reiterText = einstellungenReiterName(r);
        const ImVec2 tm = s.bold->CalcTextSizeA(s.fontSize * 0.96f, 10000.0f, 0.0f, reiterText);
        d->AddText(s.bold, s.fontSize * 0.96f,
                   ImVec2(std::round(ra.x + 0.5f * (reiterB - tm.x)), std::round(ra.y + 0.5f * (reiterH - tm.y))),
                   styleColor(aktiv ? s.accentLight : (ueber ? s.text : s.muted)), reiterText);
        if (klick) {
            settingsTab_ = r;
            waitingKey_ = -1;
        }
        ImGui::PopID();
    }

    // --- Scrollbarer Inhaltsbereich ---
    const float fussH = std::round(64.0f * m);
    const float inhaltY = reiterY + reiterH + std::round(14.0f * m);
    const float inhaltH = std::max(120.0f, (tb.y - fussH) - inhaltY - std::round(10.0f * m));
    ImGui::SetCursorScreenPos(ImVec2(ta.x + rand, inhaltY));
    ImGui::BeginChild("##einst_inhalt", ImVec2(innenB, inhaltH), false);

    if (settingsTab_ == 0) {
        TastenBindungZustand tasten{waitingKey_, waitingKeySkip_, conflictTarget_, conflictOther_, conflictCode_};
        zeichneReiterSteuerung(e, daten, ergebnis, modalOffen, tasten);
    } else if (settingsTab_ == 1) {
        BildBestaetigungStart bestaetigung;
        zeichneReiterBild(e, daten, ergebnis, bestaetigung);
        if (bestaetigung.gestartet) startDisplayConfirm(bestaetigung.modus, bestaetigung.breite, bestaetigung.hoehe);
    } else if (settingsTab_ == 2) {
        zeichneReiterTon(e, daten, ergebnis);
    } else if (settingsTab_ == 3) {
        zeichneReiterAnzeige(e, ergebnis);
    } else {
        zeichneReiterKonto(e, daten, ergebnis, settingsAccountName_, sizeof settingsAccountName_, settingsAccountNameLast_,
                           settingsAccountError_);
    }

    ImGui::EndChild();

    // --- Footer: divider, "Reset to defaults" (not in Account tab), "Back" ---
    const float fussY = tb.y - fussH;
    d->AddLine(ImVec2(ta.x + rand, fussY), ImVec2(tb.x - rand, fussY), styleColor(s.line, 0.8f), std::max(1.0f, m));
    const float knopfY = fussY + std::round(12.0f * m);
    const float knopfH = std::round(40.0f * m);
    if (settingsTab_ < 4) {
        ImGui::SetCursorScreenPos(ImVec2(ta.x + rand, knopfY));
        const std::string resetText = Tf("settings.to_default", "{0} to default", {einstellungenReiterKlartext(settingsTab_)});
        if (styleButton(resetText.c_str(), ImVec2(std::round(240.0f * m), knopfH))) settingsResetPrompt_ = true;
    }

    const float zurueckB = std::round(180.0f * m);
    ImGui::SetCursorScreenPos(ImVec2(tb.x - rand - zurueckB, knopfY));
    if (styleButton(T("common.back", "BACK"), ImVec2(zurueckB, knopfH), true)) ergebnis.close = true;

    ImGui::EndDisabled();
    ImGui::PopStyleVar();
    ImGui::End();

    // --- Modal prompt 1: Key conflict ("R is already Reload - swap?") ---
    if (conflictTarget_ >= 0 && conflictOther_ >= 0) {
        const std::string text = Tf("settings.is_already_swap", "“{0}” is already “{1}” – swap?",
                                    {keyDisplayName(conflictCode_), actionName(static_cast<KeyAction>(conflictOther_))});
        const int antwort = drawPrompt(T("settings.key_conflict", "Key conflict"), text.c_str(),
                                       T("settings.swap", "Swap"), T("common.cancel", "Cancel"));
        if (antwort == 1) {
            setOrSwapKey(e.keys, static_cast<KeyAction>(conflictTarget_), conflictCode_);
            ergebnis.changed = true;
        }
        if (antwort != 0) {
            conflictTarget_ = -1;
            conflictOther_ = -1;
            conflictCode_ = 0;
        }
    }
    // --- Modal prompt 2: Reset tab to defaults ---
    else if (settingsResetPrompt_) {
        const std::string reiterKlar = einstellungenReiterKlartext(settingsTab_);
        const std::string titel = Tf("settings.reset", "Reset {0}?", {reiterKlar});
        const std::string text = Tf("settings.all_settings_in_the_tab", "All settings in the “{0}” tab will be reset to their defaults.", {reiterKlar});
        const int antwort = drawPrompt(titel.c_str(), text.c_str(), T("settings.reset_2", "Reset"),
                                       T("common.cancel", "Cancel"));
        if (antwort == 1) {
            const int altModus = e.windowMode, altB = e.resolutionWidth, altH = e.resolutionHeight;
            const std::string altGeraet = e.audioDevice;
            if (settingsTab_ == 0) resetDefaultControls(e);
            else if (settingsTab_ == 1) resetDefaultVideo(e);
            else if (settingsTab_ == 2) resetDefaultAudio(e);
            else if (settingsTab_ == 3) resetDefaultDisplay(e);
            ergebnis.changed = true;
            if (settingsTab_ == 1 && (e.windowMode != altModus || e.resolutionWidth != altB || e.resolutionHeight != altH)) {
                ergebnis.displayChanged = true;
            }
            if (settingsTab_ == 2 && e.audioDevice != altGeraet) ergebnis.audioDeviceChanged = true;
        }
        if (antwort != 0) settingsResetPrompt_ = false;
    }
    // --- Modal prompt 3: 15-second confirmation for resolution / window mode ---
    else if (displayConfirmOpen_) {
        zeichneBildBestaetigungModal(e, daten, vp, ergebnis, displayConfirmOpen_, displayConfirmRem_,
                                     displayOldMode_, displayOldWidth_, displayOldHeight_);
    }

    e.clamp();
    return ergebnis;
}

} // namespace milly
