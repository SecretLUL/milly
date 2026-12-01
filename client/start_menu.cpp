// Der Schritt beim ersten Start (M5d, Schritt 17.5): Empfindlichkeit und Sichtfeld einstellen, bevor das Hauptmenü
// kommt. Erscheint nur, wenn es noch keine settings.toml gibt. Gehört zur Klasse Menue (menu.h).
#include "client/menu.h"

#include "client/style.h"
#include "client/text.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>

namespace milly {

ErsterStartErgebnis Menue::zeichneErsterStart(Einstellungen& e) {
    ErsterStartErgebnis ergebnis;
    if (!bereit_) return ergebnis;
    const Stil& s = stil();
    const float m = s.mass;

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const ImVec2 bild = vp->Size;
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(bild);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("##erster_start", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoBringToFrontOnFocus |
                     ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar(2);
    ImDrawList* d = ImGui::GetWindowDrawList();
    if (ImGui::IsWindowAppearing()) ImGui::GetStateStorage()->SetFloat(ImGui::GetID("einblenden"), 0.0f);
    const float einblenden = stilWeich(ImGui::GetID("einblenden"), 1.0f, 5.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, einblenden);
    d->AddRectFilled(vp->Pos, ImVec2(vp->Pos.x + bild.x, vp->Pos.y + bild.y),
                     IM_COL32(4, 6, 9, static_cast<int>(170.0f * einblenden)));

    // Tafel in der Bildmitte; alle Maße hängen an der Fensterhöhe, deshalb passt sie in jedes Bildformat.
    const float rand = std::round(34.0f * m);
    const float tafelB = std::round(std::min(720.0f * m, bild.x * 0.92f));
    const float tafelH = std::round(std::min(490.0f * m, bild.y * 0.94f));
    const ImVec2 ta(std::round(0.5f * (bild.x - tafelB)), std::round(0.5f * (bild.y - tafelH)));
    const ImVec2 tb(ta.x + tafelB, ta.y + tafelH);
    stilTafel(d, ta, tb, 0.97f);
    const float innenB = tafelB - 2.0f * rand;

    const float kleinG = s.schrift * 0.86f;
    d->AddText(s.normal, kleinG, ImVec2(ta.x + rand, ta.y + std::round(24.0f * m)), stilFarbe(s.akzent),
               T("first_run.welcome_to", "WELCOME TO"));
    const float titelG = std::round(64.0f * m);
    const float titelY = ta.y + std::round(24.0f * m) + kleinG * 1.05f;
    d->AddText(s.fett, titelG, ImVec2(ta.x + rand - 0.03f * titelG, titelY), stilFarbe(s.text), "MILLY");
    const float strichY = titelY + titelG * 1.02f;
    d->AddRectFilled(ImVec2(ta.x + rand, strichY), ImVec2(ta.x + rand + 86.0f * m, strichY + std::round(4.0f * m)),
                     stilFarbe(s.akzent));

    ImGui::SetCursorScreenPos(ImVec2(ta.x + rand, strichY + std::round(20.0f * m)));
    ImGui::BeginChild("##erster_start_inhalt", ImVec2(innenB, tb.y - (strichY + std::round(20.0f * m)) - std::round(24.0f * m)),
                      false, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(s.blass, "%s",
                       T("first_run.before_you_start_quickly_set", "Before you start, quickly set your mouse and field of view. You can change everything here later in Settings."
                                                      "Alles hier kannst du später jederzeit in den Einstellungen ändern."));
    ImGui::PopTextWrapPos();
    ImGui::Dummy(ImVec2(0.0f, 14.0f * m));

    const float reglerB = std::round(innenB * 0.52f);
    auto zeile = [&](const char* titel, const char* hinweis) {
        stilFett(titel);
        ImGui::PushTextWrapPos(0.0f);
        ImGui::PushFont(s.normal, s.schrift * 0.88f);
        ImGui::TextColored(s.blass, "%s", hinweis);
        ImGui::PopFont();
        ImGui::PopTextWrapPos();
        ImGui::PushItemWidth(reglerB);
    };

    zeile(T("first_run.mouse_sensitivity", "MOUSE SENSITIVITY"),
          T("first_run.how_fast_you_look_around", "How fast you look around. 1.00 is the default; with a high-DPI mouse, go lower."));
    ergebnis.geaendert |= ImGui::SliderFloat("##empfindlichkeit", &e.mausEmpfindlichkeit, 0.10f, 5.00f, "%.2f");
    ImGui::PopItemWidth();
    ImGui::Dummy(ImVec2(0.0f, 12.0f * m));

    zeile(T("first_run.field_of_view", "FIELD OF VIEW"),
          T("first_run.how_much_you_see_to", "How much you see to the left and right. 90 ° is common; higher shows more but makes targets smaller."));
    ergebnis.geaendert |= ImGui::SliderFloat("##sichtfeld", &e.sichtfeld, 90.0f, 140.0f, "%.0f °");
    ImGui::PopItemWidth();

    // Der Knopf steht unten rechts in der Tafel.
    const float knopfB = std::round(240.0f * m);
    const float knopfH = std::round(48.0f * m);
    ImGui::SetCursorScreenPos(ImVec2(tb.x - rand - knopfB, tb.y - std::round(24.0f * m) - knopfH));
    const bool tipptText = ImGui::IsAnyItemActive() && ImGui::GetIO().WantTextInput;
    if (stilKnopf(T("first_run.let_s_go", "LET'S GO"), ImVec2(knopfB, knopfH), true)) ergebnis.fertig = true;
    if (!tipptText && (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false))) {
        ergebnis.fertig = true;
    }
    ImGui::EndChild();

    ImGui::PopStyleVar();
    ImGui::End();
    if (ergebnis.geaendert || ergebnis.fertig) {
        if (e.spielerName.empty() && ergebnis.fertig) e.spielerName = "Spieler";
    }
    return ergebnis;
}

} // namespace milly
