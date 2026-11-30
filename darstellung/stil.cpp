#include "darstellung/stil.h"

#include "darstellung/schrift.h"

#include <imgui_internal.h> // FindRenderedTextEnd

#include <algorithm>
#include <cmath>
#include <string>

namespace milly {

namespace {

Stil g_stil;

ImVec4 rgb(unsigned int hex, float a = 1.0f) {
    return ImVec4(static_cast<float>((hex >> 16) & 0xFF) / 255.0f, static_cast<float>((hex >> 8) & 0xFF) / 255.0f,
                  static_cast<float>(hex & 0xFF) / 255.0f, a);
}

ImVec4 mitAlpha(ImVec4 f, float a) {
    f.w = a;
    return f;
}

ImVec4 mischeFarbe(const ImVec4& a, const ImVec4& b, float t) {
    return ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t);
}

struct Akzent {
    unsigned int farbe, hell, dunkel;
};
const Akzent AKZENTE[AKZENT_ANZAHL] = {
    {0xF2A93B, 0xFFD27A, 0x8A5A12}, // Bernstein
    {0x4FC3E8, 0x9FE4FA, 0x1D6480}, // Eisblau
    {0xF0603A, 0xFFA07E, 0x8A2C14}, // Signalrot
};

// Rechteck mit abgeschrägter Ecke unten rechts (das Erkennungszeichen der Menüs).
void pfadMitEcke(ImDrawList* d, ImVec2 a, ImVec2 b, float ecke) {
    d->PathClear();
    d->PathLineTo(a);
    d->PathLineTo(ImVec2(b.x, a.y));
    d->PathLineTo(ImVec2(b.x, b.y - ecke));
    d->PathLineTo(ImVec2(b.x - ecke, b.y));
    d->PathLineTo(ImVec2(a.x, b.y));
}

} // namespace

unsigned int akzentRgb(int akzent) {
    return AKZENTE[std::clamp(akzent, 0, AKZENT_ANZAHL - 1)].farbe;
}

const Stil& stil() {
    return g_stil;
}

ImU32 stilFarbe(const ImVec4& farbe, float deckkraft) {
    ImVec4 f = farbe;
    f.w *= deckkraft * ImGui::GetStyle().Alpha;
    return ImGui::ColorConvertFloat4ToU32(f);
}

void ladeStilSchriften(int schriftKandidat, float mass) {
    ImGuiIO& io = ImGui::GetIO();
    const SchriftFamilie& familie = schriftFamilie(schriftKandidat);
    const float groesse = std::round(21.0f * mass * familie.ausgleich);
    g_stil.mass = mass;
    g_stil.schrift = groesse;
    g_stil.normal = nullptr;
    g_stil.fett = nullptr;
    const std::string normal = schriftDatei(schriftKandidat, false);
    const std::string fett = schriftDatei(schriftKandidat, true);
    if (!normal.empty()) g_stil.normal = io.Fonts->AddFontFromFileTTF(normal.c_str(), groesse);
    if (!fett.empty()) g_stil.fett = io.Fonts->AddFontFromFileTTF(fett.c_str(), groesse);
    if (!g_stil.fett) g_stil.fett = g_stil.normal;
    if (g_stil.normal) {
        io.FontDefault = g_stil.normal;
        ImGui::GetStyle().FontSizeBase = groesse;
    }
}

void wendeStilAn(int akzentNummer, float mass) {
    const Akzent& a = AKZENTE[std::clamp(akzentNummer, 0, AKZENT_ANZAHL - 1)];
    Stil& s = g_stil;
    s.mass = mass;
    s.akzent = rgb(a.farbe);
    s.akzentHell = rgb(a.hell);
    s.akzentDunkel = rgb(a.dunkel);
    s.grund = rgb(0x0C1014, 0.93f);
    s.flaeche = rgb(0x1A2129);
    s.linie = rgb(0x39434F);
    s.text = rgb(0xE9ECEF);
    s.blass = rgb(0x8E99A6);
    s.gut = rgb(0x6ED778);
    s.schlecht = rgb(0xEB5F55);
    s.warnung = rgb(0xFFD75A);

    ImGuiStyle& st = ImGui::GetStyle();
    const float schriftBasis = st.FontSizeBase;
    st = ImGuiStyle();
    st.FontSizeBase = schriftBasis;
    ImGui::StyleColorsDark(&st);

    st.WindowPadding = ImVec2(18.0f, 16.0f);
    st.FramePadding = ImVec2(10.0f, 6.0f);
    st.ItemSpacing = ImVec2(10.0f, 8.0f);
    st.ItemInnerSpacing = ImVec2(8.0f, 6.0f);
    st.CellPadding = ImVec2(8.0f, 5.0f);
    st.ScrollbarSize = 13.0f;
    st.GrabMinSize = 14.0f;
    st.WindowBorderSize = 1.0f;
    st.ChildBorderSize = 1.0f;
    st.PopupBorderSize = 1.0f;
    st.FrameBorderSize = 0.0f;
    st.TabBarBorderSize = 2.0f;
    st.WindowRounding = 2.0f;
    st.ChildRounding = 2.0f;
    st.FrameRounding = 2.0f;
    st.PopupRounding = 2.0f;
    st.ScrollbarRounding = 2.0f;
    st.GrabRounding = 1.0f;
    st.TabRounding = 1.0f;
    st.WindowTitleAlign = ImVec2(0.02f, 0.5f);
    st.SeparatorTextBorderSize = 1.0f;
    st.SeparatorTextAlign = ImVec2(0.0f, 0.5f);
    st.SeparatorTextPadding = ImVec2(0.0f, 6.0f);
    st.ScaleAllSizes(mass);

    ImVec4* c = st.Colors;
    const ImVec4 flaecheHell = mischeFarbe(s.flaeche, s.text, 0.10f);
    const ImVec4 flaecheAktiv = mischeFarbe(s.flaeche, s.akzent, 0.38f);
    c[ImGuiCol_Text] = s.text;
    c[ImGuiCol_TextDisabled] = s.blass;
    c[ImGuiCol_WindowBg] = s.grund;
    c[ImGuiCol_ChildBg] = rgb(0x000000, 0.0f);
    c[ImGuiCol_PopupBg] = rgb(0x10151A, 0.98f);
    c[ImGuiCol_Border] = mitAlpha(s.linie, 0.85f);
    c[ImGuiCol_BorderShadow] = rgb(0x000000, 0.0f);
    c[ImGuiCol_FrameBg] = s.flaeche;
    c[ImGuiCol_FrameBgHovered] = flaecheHell;
    c[ImGuiCol_FrameBgActive] = flaecheAktiv;
    c[ImGuiCol_TitleBg] = rgb(0x0A0D10);
    c[ImGuiCol_TitleBgActive] = rgb(0x12171C);
    c[ImGuiCol_TitleBgCollapsed] = rgb(0x0A0D10, 0.8f);
    c[ImGuiCol_MenuBarBg] = rgb(0x12171C);
    c[ImGuiCol_ScrollbarBg] = rgb(0x000000, 0.25f);
    c[ImGuiCol_ScrollbarGrab] = s.linie;
    c[ImGuiCol_ScrollbarGrabHovered] = mischeFarbe(s.linie, s.text, 0.25f);
    c[ImGuiCol_ScrollbarGrabActive] = s.akzent;
    c[ImGuiCol_CheckMark] = s.akzent;
    c[ImGuiCol_SliderGrab] = s.akzent;
    c[ImGuiCol_SliderGrabActive] = s.akzentHell;
    c[ImGuiCol_Button] = mischeFarbe(s.flaeche, s.text, 0.05f);
    c[ImGuiCol_ButtonHovered] = mischeFarbe(s.flaeche, s.akzent, 0.30f);
    c[ImGuiCol_ButtonActive] = mischeFarbe(s.flaeche, s.akzent, 0.55f);
    c[ImGuiCol_Header] = mischeFarbe(s.flaeche, s.akzent, 0.28f);
    c[ImGuiCol_HeaderHovered] = mischeFarbe(s.flaeche, s.akzent, 0.20f);
    c[ImGuiCol_HeaderActive] = mischeFarbe(s.flaeche, s.akzent, 0.48f);
    c[ImGuiCol_Separator] = mitAlpha(s.linie, 0.9f);
    c[ImGuiCol_SeparatorHovered] = s.akzent;
    c[ImGuiCol_SeparatorActive] = s.akzentHell;
    c[ImGuiCol_ResizeGrip] = rgb(0x000000, 0.0f);
    c[ImGuiCol_ResizeGripHovered] = s.akzent;
    c[ImGuiCol_ResizeGripActive] = s.akzentHell;
    c[ImGuiCol_Tab] = rgb(0x151B21);
    c[ImGuiCol_TabHovered] = mischeFarbe(s.flaeche, s.akzent, 0.35f);
    c[ImGuiCol_TabSelected] = mischeFarbe(s.flaeche, s.akzent, 0.22f);
    c[ImGuiCol_TabSelectedOverline] = s.akzent;
    c[ImGuiCol_TabDimmed] = rgb(0x12171C);
    c[ImGuiCol_TabDimmedSelected] = rgb(0x1A2129);
    c[ImGuiCol_PlotLines] = s.akzent;
    c[ImGuiCol_PlotHistogram] = s.akzent;
    c[ImGuiCol_PlotHistogramHovered] = s.akzentHell;
    c[ImGuiCol_TableHeaderBg] = rgb(0x151B21);
    c[ImGuiCol_TableBorderStrong] = s.linie;
    c[ImGuiCol_TableBorderLight] = mitAlpha(s.linie, 0.5f);
    c[ImGuiCol_TableRowBg] = rgb(0x000000, 0.0f);
    c[ImGuiCol_TableRowBgAlt] = rgb(0xFFFFFF, 0.025f);
    c[ImGuiCol_TextSelectedBg] = mitAlpha(s.akzent, 0.35f);
    c[ImGuiCol_NavCursor] = s.akzent;
    c[ImGuiCol_ModalWindowDimBg] = rgb(0x000000, 0.55f);
}

float stilWeich(ImGuiID kennung, float ziel, float tempo) {
    float* wert = ImGui::GetStateStorage()->GetFloatRef(kennung, ziel);
    const float schritt = std::min(1.0f, ImGui::GetIO().DeltaTime * tempo);
    *wert += (ziel - *wert) * schritt;
    if (std::fabs(ziel - *wert) < 0.002f) *wert = ziel;
    return *wert;
}

void stilFett(const char* text, float faktor, const ImVec4* farbe) {
    const Stil& s = g_stil;
    ImGui::PushFont(s.fett, ImGui::GetStyle().FontSizeBase * faktor);
    if (farbe) ImGui::TextColored(*farbe, "%s", text);
    else ImGui::TextUnformatted(text);
    ImGui::PopFont();
}

void stilUeberschrift(const char* text, float faktor, bool strich) {
    const Stil& s = g_stil;
    stilFett(text, faktor);
    if (strich) {
        const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
        const float dicke = std::max(2.0f, std::round(3.0f * s.mass));
        ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(a.x, b.y + 2.0f * s.mass),
                                                  ImVec2(a.x + 44.0f * s.mass, b.y + 2.0f * s.mass + dicke), stilFarbe(s.akzent));
        ImGui::Dummy(ImVec2(0.0f, 6.0f * s.mass));
    }
}

bool stilKnopf(const char* text, ImVec2 groesse, bool betont) {
    const Stil& s = g_stil;
    const ImGuiStyle& st = ImGui::GetStyle();
    ImGui::PushFont(s.fett, 0.0f);
    // Der Text bis zu einem „##“ wird gezeigt (wie bei ImGui üblich).
    const char* textEnde = ImGui::FindRenderedTextEnd(text);
    const ImVec2 textMass = ImGui::CalcTextSize(text, textEnde);
    ImVec2 g = groesse;
    if (g.x <= 0.0f) g.x = textMass.x + 2.0f * (st.FramePadding.x + 8.0f * s.mass);
    if (g.y <= 0.0f) g.y = textMass.y + 2.0f * (st.FramePadding.y + 2.0f * s.mass);

    const ImVec2 a = ImGui::GetCursorScreenPos();
    const ImVec2 b(a.x + g.x, a.y + g.y);
    const bool gedrueckt = ImGui::InvisibleButton(text, g);
    const bool ueber = ImGui::IsItemHovered();
    const bool aktiv = ImGui::IsItemActive();
    const float t = stilWeich(ImGui::GetItemID(), ueber ? 1.0f : 0.0f);

    ImDrawList* d = ImGui::GetWindowDrawList();
    const float ecke = std::min(9.0f * s.mass, 0.4f * g.y);
    ImVec4 flaeche = betont ? mischeFarbe(s.akzentDunkel, s.akzent, 0.55f + 0.45f * t)
                            : mischeFarbe(mischeFarbe(s.flaeche, s.text, 0.05f), mischeFarbe(s.flaeche, s.akzent, 0.34f), t);
    if (aktiv) flaeche = mischeFarbe(flaeche, s.akzentHell, 0.25f);
    pfadMitEcke(d, a, b, ecke);
    d->PathFillConvex(stilFarbe(flaeche));
    pfadMitEcke(d, a, b, ecke);
    d->PathStroke(stilFarbe(betont ? s.akzentHell : mischeFarbe(s.linie, s.akzent, t), betont ? 0.9f : 1.0f), ImDrawFlags_Closed,
                  std::max(1.0f, s.mass));
    const ImVec4 textFarbe = betont ? rgb(0x14100A) : mischeFarbe(s.text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f), t);
    d->AddText(ImVec2(std::round(a.x + 0.5f * (g.x - textMass.x)), std::round(a.y + 0.5f * (g.y - textMass.y))),
               stilFarbe(textFarbe), text, textEnde);
    ImGui::PopFont();
    return gedrueckt;
}

bool stilMenueZeile(const char* text, const char* hinweis, float breite, bool betont) {
    const Stil& s = g_stil;
    const float gross = ImGui::GetStyle().FontSizeBase * 1.55f;
    const float klein = ImGui::GetStyle().FontSizeBase * 0.86f;
    const float hoehe = std::round(gross * 1.62f);
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const bool gedrueckt = ImGui::InvisibleButton(text, ImVec2(breite, hoehe));
    const bool ueber = ImGui::IsItemHovered();
    const bool aktiv = ImGui::IsItemActive();
    const float t = stilWeich(ImGui::GetItemID(), ueber ? 1.0f : 0.0f, 16.0f);

    ImDrawList* d = ImGui::GetWindowDrawList();
    const ImVec2 b(a.x + breite, a.y + hoehe);
    // Hintergrund: läuft nach rechts aus, damit die Zeile nicht wie ein Kasten wirkt.
    if (t > 0.01f) {
        const ImU32 links = stilFarbe(mischeFarbe(s.flaeche, s.akzent, aktiv ? 0.45f : 0.25f), 0.92f * t);
        const ImU32 rechts = stilFarbe(s.flaeche, 0.0f);
        d->AddRectFilledMultiColor(a, b, links, rechts, rechts, links);
    }
    // Akzentbalken links: wächst beim Überfahren.
    const float balken = std::round((3.0f + 3.0f * t) * s.mass);
    const float balkenHoehe = hoehe * (0.34f + 0.66f * t);
    const float mitteY = 0.5f * (a.y + b.y);
    d->AddRectFilled(ImVec2(a.x, mitteY - 0.5f * balkenHoehe), ImVec2(a.x + balken, mitteY + 0.5f * balkenHoehe),
                     stilFarbe(betont || t > 0.01f ? s.akzent : s.linie, betont ? 1.0f : 0.55f + 0.45f * t));

    const float einzug = std::round((18.0f + 10.0f * t) * s.mass);
    const ImVec4 farbe = betont ? mischeFarbe(s.akzent, s.akzentHell, t) : mischeFarbe(s.text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f), t);
    const char* textEnde = ImGui::FindRenderedTextEnd(text);
    const bool zweizeilig = hinweis && hinweis[0] != '\0' && t > 0.05f;
    const float textY = zweizeilig ? a.y + 0.5f * (hoehe - gross - 0.9f * klein * t) - 0.06f * gross
                                   : a.y + 0.5f * (hoehe - gross) - 0.06f * gross;
    d->AddText(s.fett, gross, ImVec2(a.x + einzug, std::round(textY)), stilFarbe(farbe), text, textEnde);
    if (zweizeilig) {
        d->AddText(s.normal, klein, ImVec2(a.x + einzug + 2.0f * s.mass, std::round(textY + gross * 1.02f)),
                   stilFarbe(s.blass, t), hinweis);
    }
    return gedrueckt;
}

void stilTafel(ImDrawList* d, ImVec2 a, ImVec2 b, float deckkraft, bool akzentKante) {
    const Stil& s = g_stil;
    const float ecke = 14.0f * s.mass;
    pfadMitEcke(d, a, b, ecke);
    d->PathFillConvex(stilFarbe(s.grund, deckkraft));
    pfadMitEcke(d, a, b, ecke);
    d->PathStroke(stilFarbe(s.linie, 0.9f * deckkraft), ImDrawFlags_Closed, std::max(1.0f, s.mass));
    if (akzentKante) {
        d->AddRectFilled(a, ImVec2(a.x + std::round(3.0f * s.mass), b.y), stilFarbe(s.akzent, deckkraft));
    }
}

} // namespace milly
