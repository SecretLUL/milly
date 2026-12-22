// Shared building blocks for all menu screens (see menu_kit.h for the rules).
#include "client/menu_kit.h"

#include "client/menu_nav.h"
#include "client/text.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace milly {

namespace {

constexpr ImGuiWindowFlags SCREEN_FLAGS = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                          ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
                                          ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse;

ImVec4 accentTint(float amount, float alpha) {
    const Style& s = style();
    return ImVec4(s.surface.x + (s.accent.x - s.surface.x) * amount, s.surface.y + (s.accent.y - s.surface.y) * amount,
                  s.surface.z + (s.accent.z - s.surface.z) * amount, alpha);
}

} // namespace

float menuTextSize(TextRole role) {
    const float base = style().fontSize;
    switch (role) {
    case TextRole::Caption: return base * 0.78f;
    case TextRole::Small: return base * 0.86f;
    case TextRole::Body: return base * 0.95f;
    case TextRole::Heading: return base * 1.20f;
    case TextRole::Title: return std::round(40.0f * style().scale);
    }
    return base;
}

MenuScreen beginMenuScreen(const char* id, float fadeSpeed, bool skipFade) {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(vp->Size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin(id, nullptr, SCREEN_FLAGS);
    ImGui::PopStyleVar(2);

    MenuScreen screen;
    screen.pos = vp->Pos;
    screen.size = vp->Size;
    screen.draw = ImGui::GetWindowDrawList();
    const ImGuiID fadeId = ImGui::GetID("fadeIn");
    if (ImGui::IsWindowAppearing()) ImGui::GetStateStorage()->SetFloat(fadeId, skipFade ? 1.0f : 0.0f);
    screen.fade = skipFade ? 1.0f : styleSmooth(fadeId, 1.0f, fadeSpeed);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, screen.fade);
    return screen;
}

void endMenuScreen() {
    ImGui::PopStyleVar();
    ImGui::End();
}

float menuTitle(ImDrawList* d, ImVec2 pos, float size, const char* text) {
    const Style& s = style();
    // Large letters have visible side bearing; shift them so they line up with the underline.
    d->AddText(s.bold, size, ImVec2(pos.x - 0.035f * size, pos.y), styleColor(s.text), text);
    const float lineY = pos.y + size * 1.04f;
    const float lineW = std::max(86.0f * s.scale, 1.27f * size);
    d->AddRectFilled(ImVec2(pos.x, lineY), ImVec2(pos.x + lineW, lineY + std::round(4.0f * s.scale)), styleColor(s.accent));
    return lineY;
}

MenuPanel menuPanel(const MenuScreen& screen, float width, float height, const char* title, const char* note, bool noteIsWarning) {
    const Style& s = style();
    const float m = s.scale;
    ImDrawList* d = screen.draw;
    // Dim the background so the panel remains easy to read.
    d->AddRectFilled(screen.pos, ImVec2(screen.pos.x + screen.size.x, screen.pos.y + screen.size.y),
                     IM_COL32(4, 6, 9, static_cast<int>(188.0f * screen.fade)));

    MenuPanel p;
    const float w = std::round(std::min(width * m, screen.size.x * 0.94f));
    const float h = std::round(std::min(height * m, screen.size.y * 0.90f));
    p.min = ImVec2(std::round(screen.pos.x + 0.5f * (screen.size.x - w)), std::round(screen.pos.y + 0.5f * (screen.size.y - h)));
    p.max = ImVec2(p.min.x + w, p.min.y + h);
    stylePanel(d, p.min, p.max, 0.95f);

    const float margin = std::round(28.0f * m);
    p.left = p.min.x + margin;
    p.right = p.max.x - margin;
    const float lineY = menuTitle(d, ImVec2(p.left, p.min.y + std::round(20.0f * m)), menuTextSize(TextRole::Title), title);
    p.top = lineY + std::round(18.0f * m);
    if (note && note[0] != '\0') {
        ImFont* font = noteIsWarning ? s.bold : s.regular;
        const float size = menuTextSize(TextRole::Small);
        const ImVec2 ts = font->CalcTextSizeA(size, 10000.0f, 0.0f, note);
        d->AddText(font, size, ImVec2(p.right - ts.x, p.min.y + std::round(32.0f * m)), styleColor(noteIsWarning ? s.bad : s.muted), note);
    }

    const float footerLine = p.max.y - std::round(64.0f * m);
    d->AddLine(ImVec2(p.left, footerLine), ImVec2(p.right, footerLine), styleColor(s.line, 0.8f), std::max(1.0f, m));
    p.bottom = footerLine - std::round(12.0f * m);
    p.footerY = footerLine + std::round(12.0f * m);
    p.footerH = std::round(MENU_BUTTON_HEIGHT * m);
    return p;
}

bool menuTabs(ImDrawList* d, ImVec2 pos, float width, const char* const* names, int count, int& current, const bool* dots) {
    const Style& s = style();
    const float m = s.scale;
    const float gap = std::round(8.0f * m);
    const float h = std::round(MENU_TAB_HEIGHT * m);
    const float w = std::floor((width - static_cast<float>(count - 1) * gap) / static_cast<float>(count));
    const int before = current;
    static bool followTab = false; // LB/RB switched the tab: the highlight moves to it in the next frame
    for (int i = 0; i < count; ++i) {
        const ImVec2 a(pos.x + static_cast<float>(i) * (w + gap), pos.y);
        const ImVec2 b(a.x + w, a.y + h);
        ImGui::SetCursorScreenPos(a);
        ImGui::PushID(i);
        const bool clicked = menuHotspot("##tab", ImVec2(w, h));
        const bool active = before == i;
        if (active && followTab) {
            menuFocusLastItem();
            followTab = false;
        }
        const bool hovered = ImGui::IsItemHovered();
        const float t = styleSmooth(ImGui::GetItemID(), active ? 1.0f : (hovered ? 0.45f : 0.0f));
        ImGui::PopID();
        d->AddRectFilled(a, b, styleColor(active ? accentTint(0.18f, 0.96f) : accentTint(0.0f, 0.65f + 0.25f * t)));
        if (t > 0.01f) d->AddRectFilled(ImVec2(a.x, b.y - std::round(3.0f * m)), b, styleColor(s.accent, active ? 1.0f : 0.55f * t));
        const float size = menuTextSize(TextRole::Body);
        const ImVec2 ts = s.bold->CalcTextSizeA(size, 10000.0f, 0.0f, names[i]);
        d->AddText(s.bold, size, ImVec2(std::round(a.x + 0.5f * (w - ts.x)), std::round(a.y + 0.5f * (h - ts.y))),
                   styleColor(active ? s.accentLight : (hovered ? s.text : s.muted)), names[i]);
        if (dots && dots[i] && !active) {
            d->AddCircleFilled(ImVec2(b.x - 12.0f * m, a.y + 12.0f * m), std::round(4.5f * m), styleColor(s.accent));
        }
        if (clicked) current = i;
    }
    if (const int step = menuTabStep(); step != 0) {
        current = (before + step + count) % count;
        followTab = true;
    }
    return current != before;
}

bool menuBackButton(ImVec2 pos) {
    const float m = style().scale;
    ImGui::SetCursorScreenPos(pos);
    return styleButton(T("common.back", "BACK"), ImVec2(std::round(MENU_BACK_WIDTH * m), std::round(MENU_BUTTON_HEIGHT * m)));
}

float menuCardMargin() {
    return std::round(18.0f * style().scale);
}

float menuCard(ImDrawList* d, ImVec2 a, ImVec2 b, const char* title, const std::string& right) {
    const Style& s = style();
    const float m = s.scale;
    d->AddRectFilled(a, b, styleColor(s.surface, 0.55f));
    d->AddRect(a, b, styleColor(s.line, 0.55f));
    const float size = menuTextSize(TextRole::Small);
    const float y = std::round(a.y + 12.0f * m);
    d->AddText(s.bold, size, ImVec2(std::round(a.x + menuCardMargin()), y), styleColor(s.muted), title);
    if (!right.empty()) {
        const float w = s.regular->CalcTextSizeA(size, 10000.0f, 0.0f, right.c_str()).x;
        d->AddText(s.regular, size, ImVec2(std::round(b.x - menuCardMargin() - w), y), styleColor(s.muted), right.c_str());
    }
    return std::round(a.y + 12.0f * m + size + 11.0f * m);
}

bool menuSelectable(const char* id, ImVec2 pos, ImVec2 size, bool selected) {
    const Style& s = style();
    ImGui::SetCursorScreenPos(pos);
    const bool clicked = menuHotspot(id, size);
    const float t = styleSmooth(ImGui::GetItemID(), selected ? 1.0f : (ImGui::IsItemHovered() ? 0.45f : 0.0f));
    ImDrawList* d = ImGui::GetWindowDrawList();
    const ImVec2 b(pos.x + size.x, pos.y + size.y);
    d->AddRectFilled(pos, b, styleColor(accentTint(0.22f * t, 0.90f)));
    d->AddRect(pos, b, styleColor(selected ? s.accent : s.line, selected ? 0.9f : 0.6f + 0.4f * t), 0.0f, 0, std::max(1.0f, s.scale));
    return clicked;
}

int menuPrevious(const char* key, int value) {
    static std::map<std::string, int> last;
    const auto [it, isNew] = last.try_emplace(key, value);
    const int before = it->second;
    it->second = value;
    return isNew ? value : before;
}

} // namespace milly
