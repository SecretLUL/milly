#include "client/style.h"

#include "client/menu_nav.h"

#include "client/font.h"

#include <imgui_internal.h> // FindRenderedTextEnd

#include <algorithm>
#include <cmath>
#include <string>

namespace milly {

namespace {

Style g_style;

ImVec4 rgb(unsigned int hex, float a = 1.0f) {
    return ImVec4(static_cast<float>((hex >> 16) & 0xFF) / 255.0f, static_cast<float>((hex >> 8) & 0xFF) / 255.0f,
                  static_cast<float>(hex & 0xFF) / 255.0f, a);
}

ImVec4 withAlpha(ImVec4 c, float a) {
    c.w = a;
    return c;
}

ImVec4 lerpColor(const ImVec4& a, const ImVec4& b, float t) {
    return ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t);
}

struct Accent {
    unsigned int color, light, dark;
};
const Accent ACCENTS[ACCENT_COUNT] = {
    {0xF2A93B, 0xFFD27A, 0x8A5A12}, // Amber
    {0x4FC3E8, 0x9FE4FA, 0x1D6480}, // Ice Blue
    {0xF0603A, 0xFFA07E, 0x8A2C14}, // Signal Red
};

// Rectangle with chamfered bottom-right corner (signature look of all menus).
void pathWithChamfer(ImDrawList* d, ImVec2 a, ImVec2 b, float chamfer) {
    d->PathClear();
    d->PathLineTo(a);
    d->PathLineTo(ImVec2(b.x, a.y));
    d->PathLineTo(ImVec2(b.x, b.y - chamfer));
    d->PathLineTo(ImVec2(b.x - chamfer, b.y));
    d->PathLineTo(ImVec2(a.x, b.y));
}

} // namespace

unsigned int accentRgb(int accent) {
    return ACCENTS[std::clamp(accent, 0, ACCENT_COUNT - 1)].color;
}

const Style& style() {
    return g_style;
}

ImU32 styleColor(const ImVec4& color, float alpha) {
    ImVec4 c = color;
    c.w *= alpha * ImGui::GetStyle().Alpha;
    return ImGui::ColorConvertFloat4ToU32(c);
}

void loadStyleFonts(int fontCandidate, float scale) {
    ImGuiIO& io = ImGui::GetIO();
    const FontFamily& family = fontFamily(fontCandidate);
    const float size = std::round(21.0f * scale * family.scale);
    g_style.scale = scale;
    g_style.fontSize = size;
    g_style.regular = nullptr;
    g_style.bold = nullptr;
    const std::string regular = fontFile(fontCandidate, false);
    const std::string bold = fontFile(fontCandidate, true);
    if (!regular.empty()) g_style.regular = io.Fonts->AddFontFromFileTTF(regular.c_str(), size);
    if (!bold.empty()) g_style.bold = io.Fonts->AddFontFromFileTTF(bold.c_str(), size);
    if (!g_style.bold) g_style.bold = g_style.regular;
    if (g_style.regular) {
        io.FontDefault = g_style.regular;
        ImGui::GetStyle().FontSizeBase = size;
    }
}

void applyStyle(int accent, float scale) {
    const Accent& a = ACCENTS[std::clamp(accent, 0, ACCENT_COUNT - 1)];
    Style& s = g_style;
    s.scale = scale;
    s.accent = rgb(a.color);
    s.accentLight = rgb(a.light);
    s.accentDark = rgb(a.dark);
    s.bg = rgb(0x0C1014, 0.93f);
    s.surface = rgb(0x1A2129);
    s.line = rgb(0x39434F);
    s.text = rgb(0xE9ECEF);
    s.muted = rgb(0x8E99A6);
    s.good = rgb(0x6ED778);
    s.bad = rgb(0xEB5F55);
    s.warning = rgb(0xFFD75A);

    ImGuiStyle& st = ImGui::GetStyle();
    const float fontBase = st.FontSizeBase;
    st = ImGuiStyle();
    st.FontSizeBase = fontBase;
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
    st.ScaleAllSizes(scale);

    ImVec4* c = st.Colors;
    const ImVec4 surfaceLight = lerpColor(s.surface, s.text, 0.10f);
    const ImVec4 surfaceActive = lerpColor(s.surface, s.accent, 0.38f);
    c[ImGuiCol_Text] = s.text;
    c[ImGuiCol_TextDisabled] = s.muted;
    c[ImGuiCol_WindowBg] = s.bg;
    c[ImGuiCol_ChildBg] = rgb(0x000000, 0.0f);
    c[ImGuiCol_PopupBg] = rgb(0x10151A, 0.98f);
    c[ImGuiCol_Border] = withAlpha(s.line, 0.85f);
    c[ImGuiCol_BorderShadow] = rgb(0x000000, 0.0f);
    c[ImGuiCol_FrameBg] = s.surface;
    c[ImGuiCol_FrameBgHovered] = surfaceLight;
    c[ImGuiCol_FrameBgActive] = surfaceActive;
    c[ImGuiCol_TitleBg] = rgb(0x0A0D10);
    c[ImGuiCol_TitleBgActive] = rgb(0x12171C);
    c[ImGuiCol_TitleBgCollapsed] = rgb(0x0A0D10, 0.8f);
    c[ImGuiCol_MenuBarBg] = rgb(0x12171C);
    c[ImGuiCol_ScrollbarBg] = rgb(0x000000, 0.25f);
    c[ImGuiCol_ScrollbarGrab] = s.line;
    c[ImGuiCol_ScrollbarGrabHovered] = lerpColor(s.line, s.text, 0.25f);
    c[ImGuiCol_ScrollbarGrabActive] = s.accent;
    c[ImGuiCol_CheckMark] = s.accent;
    c[ImGuiCol_SliderGrab] = s.accent;
    c[ImGuiCol_SliderGrabActive] = s.accentLight;
    c[ImGuiCol_Button] = lerpColor(s.surface, s.text, 0.05f);
    c[ImGuiCol_ButtonHovered] = lerpColor(s.surface, s.accent, 0.30f);
    c[ImGuiCol_ButtonActive] = lerpColor(s.surface, s.accent, 0.55f);
    c[ImGuiCol_Header] = lerpColor(s.surface, s.accent, 0.28f);
    c[ImGuiCol_HeaderHovered] = lerpColor(s.surface, s.accent, 0.20f);
    c[ImGuiCol_HeaderActive] = lerpColor(s.surface, s.accent, 0.48f);
    c[ImGuiCol_Separator] = withAlpha(s.line, 0.9f);
    c[ImGuiCol_SeparatorHovered] = s.accent;
    c[ImGuiCol_SeparatorActive] = s.accentLight;
    c[ImGuiCol_ResizeGrip] = rgb(0x000000, 0.0f);
    c[ImGuiCol_ResizeGripHovered] = s.accent;
    c[ImGuiCol_ResizeGripActive] = s.accentLight;
    c[ImGuiCol_Tab] = rgb(0x151B21);
    c[ImGuiCol_TabHovered] = lerpColor(s.surface, s.accent, 0.35f);
    c[ImGuiCol_TabSelected] = lerpColor(s.surface, s.accent, 0.22f);
    c[ImGuiCol_TabSelectedOverline] = s.accent;
    c[ImGuiCol_TabDimmed] = rgb(0x12171C);
    c[ImGuiCol_TabDimmedSelected] = rgb(0x1A2129);
    c[ImGuiCol_PlotLines] = s.accent;
    c[ImGuiCol_PlotHistogram] = s.accent;
    c[ImGuiCol_PlotHistogramHovered] = s.accentLight;
    c[ImGuiCol_TableHeaderBg] = rgb(0x151B21);
    c[ImGuiCol_TableBorderStrong] = s.line;
    c[ImGuiCol_TableBorderLight] = withAlpha(s.line, 0.5f);
    c[ImGuiCol_TableRowBg] = rgb(0x000000, 0.0f);
    c[ImGuiCol_TableRowBgAlt] = rgb(0xFFFFFF, 0.025f);
    c[ImGuiCol_TextSelectedBg] = withAlpha(s.accent, 0.35f);
    c[ImGuiCol_NavCursor] = s.accent;
    c[ImGuiCol_ModalWindowDimBg] = rgb(0x000000, 0.55f);
}

float styleSmooth(ImGuiID id, float target, float speed) {
    float* value = ImGui::GetStateStorage()->GetFloatRef(id, target);
    const float step = std::min(1.0f, ImGui::GetIO().DeltaTime * speed);
    *value += (target - *value) * step;
    if (std::fabs(target - *value) < 0.002f) *value = target;
    return *value;
}

void styleBold(const char* text, float factor, const ImVec4* color) {
    const Style& s = g_style;
    ImGui::PushFont(s.bold, ImGui::GetStyle().FontSizeBase * factor);
    if (color) ImGui::TextColored(*color, "%s", text);
    else ImGui::TextUnformatted(text);
    ImGui::PopFont();
}

void styleHeading(const char* text, float factor, bool underline) {
    const Style& s = g_style;
    styleBold(text, factor);
    if (underline) {
        const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
        const float thickness = std::max(2.0f, std::round(3.0f * s.scale));
        ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(a.x, b.y + 2.0f * s.scale),
                                                  ImVec2(a.x + 44.0f * s.scale, b.y + 2.0f * s.scale + thickness), styleColor(s.accent));
        ImGui::Dummy(ImVec2(0.0f, 6.0f * s.scale));
    }
}

bool styleButton(const char* text, ImVec2 size, bool emphasized) {
    const Style& s = g_style;
    const ImGuiStyle& st = ImGui::GetStyle();
    ImGui::PushFont(s.bold, 0.0f);
    // Text up to "##" is displayed (standard ImGui behavior).
    const char* textEnd = ImGui::FindRenderedTextEnd(text);
    const ImVec2 textSize = ImGui::CalcTextSize(text, textEnd);
    ImVec2 sz = size;
    if (sz.x <= 0.0f) sz.x = textSize.x + 2.0f * (st.FramePadding.x + 8.0f * s.scale);
    if (sz.y <= 0.0f) sz.y = textSize.y + 2.0f * (st.FramePadding.y + 2.0f * s.scale);

    const ImVec2 a = ImGui::GetCursorScreenPos();
    const ImVec2 b(a.x + sz.x, a.y + sz.y);
    const bool pressed = menuHotspot(text, sz);
    const bool hovered = ImGui::IsItemHovered();
    const bool active = ImGui::IsItemActive();
    const float t = styleSmooth(ImGui::GetItemID(), hovered ? 1.0f : 0.0f);

    ImDrawList* d = ImGui::GetWindowDrawList();
    const float chamfer = std::min(9.0f * s.scale, 0.4f * sz.y);
    ImVec4 fill = emphasized ? lerpColor(s.accentDark, s.accent, 0.55f + 0.45f * t)
                             : lerpColor(lerpColor(s.surface, s.text, 0.05f), lerpColor(s.surface, s.accent, 0.34f), t);
    if (active) fill = lerpColor(fill, s.accentLight, 0.25f);
    pathWithChamfer(d, a, b, chamfer);
    d->PathFillConvex(styleColor(fill));
    pathWithChamfer(d, a, b, chamfer);
    d->PathStroke(styleColor(emphasized ? s.accentLight : lerpColor(s.line, s.accent, t), emphasized ? 0.9f : 1.0f), ImDrawFlags_Closed,
                  std::max(1.0f, s.scale));
    const ImVec4 textColor = emphasized ? rgb(0x14100A) : lerpColor(s.text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f), t);
    d->AddText(ImVec2(std::round(a.x + 0.5f * (sz.x - textSize.x)), std::round(a.y + 0.5f * (sz.y - textSize.y))),
               styleColor(textColor), text, textEnd);
    ImGui::PopFont();
    return pressed;
}

bool menuHotspot(const char* id, const ImVec2& size) {
    const bool pressed = ImGui::InvisibleButton(id, size, ImGuiButtonFlags_EnableNav);
    menuNavRegister();
    return pressed;
}

bool styleMenuRow(const char* text, const char* hint, float width, bool emphasized) {
    const Style& s = g_style;
    const float largeSize = ImGui::GetStyle().FontSizeBase * 1.55f;
    const float smallSize = ImGui::GetStyle().FontSizeBase * 0.86f;
    const float height = std::round(largeSize * 1.62f);
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const bool pressed = menuHotspot(text, ImVec2(width, height));
    const bool hovered = ImGui::IsItemHovered();
    const bool active = ImGui::IsItemActive();
    const float t = styleSmooth(ImGui::GetItemID(), hovered ? 1.0f : 0.0f, 16.0f);

    ImDrawList* d = ImGui::GetWindowDrawList();
    const ImVec2 b(a.x + width, a.y + height);
    // Background: fades out to the right so the row doesn't look like a box.
    if (t > 0.01f) {
        const ImU32 left = styleColor(lerpColor(s.surface, s.accent, active ? 0.45f : 0.25f), 0.92f * t);
        const ImU32 right = styleColor(s.surface, 0.0f);
        d->AddRectFilledMultiColor(a, b, left, right, right, left);
    }
    // Left accent bar: grows on hover.
    const float bar = std::round((3.0f + 3.0f * t) * s.scale);
    const float barHeight = height * (0.34f + 0.66f * t);
    const float midY = 0.5f * (a.y + b.y);
    d->AddRectFilled(ImVec2(a.x, midY - 0.5f * barHeight), ImVec2(a.x + bar, midY + 0.5f * barHeight),
                     styleColor(emphasized || t > 0.01f ? s.accent : s.line, emphasized ? 1.0f : 0.55f + 0.45f * t));

    const float indent = std::round((18.0f + 10.0f * t) * s.scale);
    const ImVec4 color = emphasized ? lerpColor(s.accent, s.accentLight, t) : lerpColor(s.text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f), t);
    const char* textEnd = ImGui::FindRenderedTextEnd(text);
    const bool twoLine = hint && hint[0] != '\0' && t > 0.05f;
    const float textY = twoLine ? a.y + 0.5f * (height - largeSize - 0.9f * smallSize * t) - 0.06f * largeSize
                                : a.y + 0.5f * (height - largeSize) - 0.06f * largeSize;
    d->AddText(s.bold, largeSize, ImVec2(a.x + indent, std::round(textY)), styleColor(color), text, textEnd);
    if (twoLine) {
        d->AddText(s.regular, smallSize, ImVec2(a.x + indent + 2.0f * s.scale, std::round(textY + largeSize * 1.02f)),
                   styleColor(s.muted, t), hint);
    }
    return pressed;
}

void stylePanel(ImDrawList* d, ImVec2 a, ImVec2 b, float alpha, bool accentEdge) {
    const Style& s = g_style;
    const float chamfer = 14.0f * s.scale;
    pathWithChamfer(d, a, b, chamfer);
    d->PathFillConvex(styleColor(s.bg, alpha));
    pathWithChamfer(d, a, b, chamfer);
    d->PathStroke(styleColor(s.line, 0.9f * alpha), ImDrawFlags_Closed, std::max(1.0f, s.scale));
    if (accentEdge) {
        d->AddRectFilled(a, ImVec2(a.x + std::round(3.0f * s.scale), b.y), styleColor(s.accent, alpha));
    }
}

} // namespace milly
