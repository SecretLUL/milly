// First-run setup step: configure sensitivity and field of view before the main menu appears.
// Shown only when no settings.toml exists yet. Belongs to Menu (menu.h).
#include "client/menu.h"

#include "client/style.h"
#include "client/text.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>

namespace milly {

FirstRunResult Menu::drawFirstRun(Settings& s) {
    FirstRunResult result;
    if (!ready_) return result;
    const Style& st = style();
    const float m = st.scale;

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const ImVec2 screen = vp->Size;
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(screen);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("##first_run", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoBringToFrontOnFocus |
                     ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar(2);
    ImDrawList* d = ImGui::GetWindowDrawList();
    if (ImGui::IsWindowAppearing()) ImGui::GetStateStorage()->SetFloat(ImGui::GetID("fade_in"), 0.0f);
    const float fadeIn = styleSmooth(ImGui::GetID("fade_in"), 1.0f, 5.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, fadeIn);
    d->AddRectFilled(vp->Pos, ImVec2(vp->Pos.x + screen.x, vp->Pos.y + screen.y),
                     IM_COL32(4, 6, 9, static_cast<int>(170.0f * fadeIn)));

    // Centered panel; all dimensions scale with window height so it fits any aspect ratio.
    const float margin = std::round(34.0f * m);
    const float panelW = std::round(std::min(720.0f * m, screen.x * 0.92f));
    const float panelH = std::round(std::min(490.0f * m, screen.y * 0.94f));
    const ImVec2 pa(std::round(0.5f * (screen.x - panelW)), std::round(0.5f * (screen.y - panelH)));
    const ImVec2 pb(pa.x + panelW, pa.y + panelH);
    stylePanel(d, pa, pb, 0.97f);
    const float innerW = panelW - 2.0f * margin;

    const float smallSz = st.fontSize * 0.86f;
    d->AddText(st.regular, smallSz, ImVec2(pa.x + margin, pa.y + std::round(24.0f * m)), styleColor(st.accent),
               T("first_run.welcome_to", "WELCOME TO"));
    const float titleSz = std::round(64.0f * m);
    const float titleY = pa.y + std::round(24.0f * m) + smallSz * 1.05f;
    d->AddText(st.bold, titleSz, ImVec2(pa.x + margin - 0.03f * titleSz, titleY), styleColor(st.text), "MILLY");
    const float barY = titleY + titleSz * 1.02f;
    d->AddRectFilled(ImVec2(pa.x + margin, barY), ImVec2(pa.x + margin + 86.0f * m, barY + std::round(4.0f * m)),
                     styleColor(st.accent));

    ImGui::SetCursorScreenPos(ImVec2(pa.x + margin, barY + std::round(20.0f * m)));
    ImGui::BeginChild("##first_run_content", ImVec2(innerW, pb.y - (barY + std::round(20.0f * m)) - std::round(24.0f * m)),
                      false, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(st.muted, "%s",
                       T("first_run.before_you_start_quickly_set",
                         "Before you start, quickly set your mouse and field of view. You can change everything here later in Settings."));
    ImGui::PopTextWrapPos();
    ImGui::Dummy(ImVec2(0.0f, 14.0f * m));

    const float sliderW = std::round(innerW * 0.52f);
    auto row = [&](const char* title, const char* hint) {
        styleBold(title);
        ImGui::PushTextWrapPos(0.0f);
        ImGui::PushFont(st.regular, st.fontSize * 0.88f);
        ImGui::TextColored(st.muted, "%s", hint);
        ImGui::PopFont();
        ImGui::PopTextWrapPos();
        ImGui::PushItemWidth(sliderW);
    };

    row(T("first_run.mouse_sensitivity", "MOUSE SENSITIVITY"),
        T("first_run.how_fast_you_look_around", "How fast you look around. 1.00 is the default; with a high-DPI mouse, go lower."));
    result.changed |= ImGui::SliderFloat("##sensitivity", &s.mouseSensitivity, 0.10f, 5.00f, "%.2f");
    ImGui::PopItemWidth();
    ImGui::Dummy(ImVec2(0.0f, 12.0f * m));

    row(T("first_run.field_of_view", "FIELD OF VIEW"),
        T("first_run.how_much_you_see_to", "How much you see to the left and right. 90 ° is common; higher shows more but makes targets smaller."));
    result.changed |= ImGui::SliderFloat("##fov", &s.fov, 90.0f, 140.0f, "%.0f °");
    ImGui::PopItemWidth();

    // Button at bottom-right of the panel.
    const float btnW = std::round(240.0f * m);
    const float btnH = std::round(48.0f * m);
    ImGui::SetCursorScreenPos(ImVec2(pb.x - margin - btnW, pb.y - std::round(24.0f * m) - btnH));
    const bool typing = ImGui::IsAnyItemActive() && ImGui::GetIO().WantTextInput;
    if (styleButton(T("first_run.let_s_go", "LET'S GO"), ImVec2(btnW, btnH), true)) result.done = true;
    if (!typing && (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false))) {
        result.done = true;
    }
    ImGui::EndChild();

    ImGui::PopStyleVar();
    ImGui::End();
    if (result.changed || result.done) {
        if (s.playerName.empty() && result.done) s.playerName = "Player";
    }
    return result;
}

} // namespace milly
