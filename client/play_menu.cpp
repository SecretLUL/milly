// "Play" page of the main menu: mode list on the left, details and options of the selected mode on the right.
// Three separate questions, always in the same order: WHAT (mode), WITH WHOM (party), WHICH RULES (Hardcore).
// The selection lives in Settings (play_mode / play_party), so the last choice is preselected.
#include "client/menu.h"

#include "client/icons.h"
#include "client/menu_kit.h"
#include "client/settings.h"
#include "client/style.h"
#include "client/text.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <string>

namespace milly {

namespace {

struct ModeInfo {
    const char* icon;
    const char* name;
    const char* tagline;     // always visible on the mode card
    const char* description; // detail panel
};

ModeInfo modeInfo(int mode) {
    switch (mode) {
    case PLAY_MODE_FORTRESS:
        return {"fortress_crest", T("fortress.menu_entry", "OPERATION FORTRESS"),
                T("play.fortress_tagline", "Build and defend a base"),
                T("play.fortress_description", "Earn cash, build turrets and open up four outer sectors. Killstreaks and Overdrive are disabled.")};
    case PLAY_MODE_PVP:
        return {"medal_duel_champion", T("pvp.menu_entry", "PVP · 1V1 DUEL"),
                T("play.pvp_tagline", "One opponent, equal terms"),
                T("play.pvp_description", "Duel another player in the Killhouse. Choose an official room or your own server on the next screen.")};
    case PLAY_MODE_RANGE:
        return {"menu_shooting_range", T("main_menu.shooting_range", "SHOOTING RANGE"),
                T("play.range_tagline", "Practice without pressure"),
                T("main_menu.try_out_weapons_and_parts", "Try out weapons and parts at your own pace")};
    default:
        return {"wave", T("play.waves", "CLASSIC WAVES"),
                T("play.waves_tagline", "Survive wave after wave"),
                T("play.waves_description", "Hold the industrial site against ever stronger waves, with Killstreaks and Overdrive from wave 11.")};
    }
}

const char* partyHint(int party, bool online) {
    switch (party) {
    case PLAY_PARTY_COOP: return T("play.coop_hint", "Up to ten players. Choose or create a room on the next screen.");
    case PLAY_PARTY_SANDBOX: return T("play.sandbox_hint", "Everything unlocked, tools with F4. Nothing is saved.");
    default:
        return online ? T("play.solo_online_hint", "Alone on the server. Progress is saved to your account.")
                      : T("play.solo_offline_hint", "Alone and offline. Progress is saved on this PC.");
    }
}

void drawHardcoreToggle(ImVec2 a, float width, float height, bool& on) {
    const Style& s = style();
    const float m = s.scale;
    ImDrawList* d = ImGui::GetWindowDrawList();
    ImGui::SetCursorScreenPos(a);
    if (menuHotspot("##hardcore_toggle", ImVec2(width, height))) on = !on;
    const bool hovered = ImGui::IsItemHovered();
    const float t = styleSmooth(ImGui::GetItemID(), hovered ? 1.0f : 0.0f);
    const ImVec2 b(a.x + width, a.y + height);
    const ImU32 red = IM_COL32(235, 76, 62, 255);
    d->AddRectFilled(a, b, on ? IM_COL32(82, 20, 18, 230) : styleColor(s.surface, 0.68f + 0.2f * t));
    d->AddRect(a, b, on ? red : styleColor(s.line, 0.6f + 0.4f * t), 0.0f, 0, std::max(1.0f, m));
    const float iconH = std::round(24.0f * m);
    menuIconAt(d, "hardcore", a.x + 14.0f * m, a.y + 0.5f * (height - iconH), iconH,
               on ? IM_COL32(255, 110, 92, 255) : styleColor(s.muted));
    const float tx = a.x + 50.0f * m;
    d->PushClipRect(ImVec2(tx, a.y), ImVec2(b.x - 8.0f * m, b.y), true);
    d->AddText(s.bold, menuTextSize(TextRole::Body), ImVec2(tx, a.y + 8.0f * m), styleColor(s.text),
               on ? T("hardcore.hardcore_on", "HARDCORE: ON") : T("hardcore.off", "HARDCORE: OFF"));
    d->AddText(s.regular, menuTextSize(TextRole::Caption), ImVec2(tx, a.y + 32.0f * m), styleColor(on ? s.text : s.muted),
               T("hardcore.half_hp_armor_no_regen", "Half HP & Armor · No Regen · Friendly Fire · Minimal HUD · +200 % XP"));
    d->PopClipRect();
    if (hovered) {
        ImGui::SetTooltip("%s", T("hardcore.hardcore_rules_50_health_and", "Hardcore Rules:\n• 50 % Health and Armor\n• No automatic health regeneration\n• Friendly Fire active in Co-op (team fire damages teammates)\n• All weapons and enemies deal significantly more damage\n• Minimal HUD (no crosshair, reduced compass)\n• Reward: +200 % Player and Weapon XP (3× XP)"));
    }
}

MenuAction startAction(int mode, int party) {
    const bool fortress = mode == PLAY_MODE_FORTRESS;
    if (mode == PLAY_MODE_PVP) return MenuAction::Pvp;
    if (mode == PLAY_MODE_RANGE) return MenuAction::Range;
    if (party == PLAY_PARTY_COOP) return fortress ? MenuAction::FortressCoop : MenuAction::Coop;
    if (party == PLAY_PARTY_SANDBOX) return fortress ? MenuAction::FortressSandbox : MenuAction::Sandbox;
    return fortress ? MenuAction::FortressPlay : MenuAction::Play;
}

} // namespace

PlayPageResult drawPlayPage(const MainMenuData& data, float left, float top, float right) {
    PlayPageResult result;
    const Style& s = style();
    const float m = s.scale;
    ImDrawList* d = ImGui::GetWindowDrawList();
    int fallbackMode = PLAY_MODE_WAVES, fallbackParty = PLAY_PARTY_SOLO;
    int& mode = data.playMode ? *data.playMode : fallbackMode;
    int& party = data.playParty ? *data.playParty : fallbackParty;

    // --- Left: what do I want to play? ---
    const float gap = std::round(20.0f * m);
    const float available = right - left - gap;
    const float listW = std::round(std::min(400.0f * m, 0.42f * available));
    const float cardH = std::round(88.0f * m);
    const float cardGap = std::round(8.0f * m);
    float y = top;
    for (int i = 0; i < PLAY_MODE_COUNT; ++i) {
        const ModeInfo info = modeInfo(i);
        const ImVec2 a(left, y);
        ImGui::PushID(i);
        if (menuSelectable("##mode", a, ImVec2(listW, cardH), i == mode)) mode = i;
        ImGui::PopID();
        if (i == mode) d->AddRectFilled(a, ImVec2(a.x + std::round(5.0f * m), a.y + cardH), styleColor(s.accent));
        menuIconCentered(d, info.icon, a.x + 42.0f * m, a.y + 0.5f * cardH, 34.0f * m,
                         styleColor(i == mode ? s.accent : s.muted));
        const float tx = a.x + 78.0f * m;
        d->PushClipRect(ImVec2(tx, a.y), ImVec2(a.x + listW - 8.0f * m, a.y + cardH), true);
        d->AddText(s.bold, menuTextSize(TextRole::Heading), ImVec2(tx, a.y + 18.0f * m), styleColor(s.text), info.name);
        d->AddText(s.regular, menuTextSize(TextRole::Small), ImVec2(tx, a.y + 49.0f * m), styleColor(s.muted), info.tagline);
        d->PopClipRect();
        y += cardH + cardGap;
    }
    // Bottom edge in line with the detail panel.
    if (menuBackButton(ImVec2(left, top + std::round(456.0f * m) - std::round(MENU_BUTTON_HEIGHT * m)))) result.back = true;

    // --- Right: details, party, rules, START ---
    const ModeInfo info = modeInfo(mode);
    const ImVec2 pa(left + listW + gap, top);
    const float panelW = std::round(std::min(620.0f * m, available - listW));
    const float panelH = std::round(456.0f * m);
    const ImVec2 pb(pa.x + panelW, pa.y + panelH);
    stylePanel(d, pa, pb, 0.90f, false);
    const float pad = std::round(24.0f * m);
    const float x = pa.x + pad, innerW = panelW - 2.0f * pad;
    d->PushClipRect(pa, pb, true);
    d->AddText(s.bold, s.fontSize * 1.55f, ImVec2(x, pa.y + 20.0f * m), styleColor(s.text), info.name);
    d->AddText(s.regular, menuTextSize(TextRole::Body), ImVec2(x, pa.y + 62.0f * m), styleColor(s.muted), info.description, nullptr, innerW);

    const bool hasParty = mode == PLAY_MODE_WAVES || mode == PLAY_MODE_FORTRESS;
    if (hasParty) {
        const char* names[PLAY_PARTY_COUNT] = {T("main_menu.solo", "SOLO"), T("play.coop", "CO-OP"),
                                               T("main_menu.sandbox", "SANDBOX")};
        const float segGap = std::round(8.0f * m);
        const float segW = std::floor((innerW - 2.0f * segGap) / 3.0f);
        const float segH = std::round(46.0f * m);
        const float segY = pa.y + std::round(148.0f * m);
        for (int i = 0; i < PLAY_PARTY_COUNT; ++i) {
            const ImVec2 a(x + static_cast<float>(i) * (segW + segGap), segY);
            ImGui::PushID(100 + i);
            if (menuSelectable("##party", a, ImVec2(segW, segH), i == party)) party = i;
            ImGui::PopID();
            const ImVec2 ts = s.bold->CalcTextSizeA(s.fontSize, 10000.0f, 0.0f, names[i]);
            d->AddText(s.bold, s.fontSize, ImVec2(std::round(a.x + 0.5f * (segW - ts.x)), std::round(a.y + 0.5f * (segH - ts.y))),
                       styleColor(i == party ? s.accentLight : s.text), names[i]);
        }
        d->AddText(s.regular, menuTextSize(TextRole::Small), ImVec2(x, segY + segH + 10.0f * m), styleColor(s.muted),
                   partyHint(party, data.online), nullptr, innerW);

        // Hardcore is only offered where this switch really applies: co-op rooms carry their own switch,
        // and the sandbox ignores Hardcore.
        const float ruleY = segY + segH + std::round(58.0f * m);
        if (party == PLAY_PARTY_SOLO && data.hardcore) {
            drawHardcoreToggle(ImVec2(x, ruleY), innerW, std::round(60.0f * m), *data.hardcore);
        } else if (party == PLAY_PARTY_COOP) {
            d->AddText(s.regular, menuTextSize(TextRole::Small), ImVec2(x, ruleY), styleColor(s.muted),
                       T("play.hardcore_in_room", "Hardcore is set per room."), nullptr, innerW);
        }
    }
    d->PopClipRect();

    // Co-op and PvP first lead to the room selection, so the button does not promise an immediate start.
    const MenuAction next = startAction(mode, party);
    const bool roomFirst = next == MenuAction::Pvp || next == MenuAction::Coop || next == MenuAction::FortressCoop;
    const float startH = std::round(60.0f * m);
    ImGui::SetCursorScreenPos(ImVec2(x, pb.y - pad - startH));
    ImGui::PushID("start");
    if (styleButton(roomFirst ? T("play.choose_room", "CHOOSE ROOM") : T("play.start", "START"), ImVec2(innerW, startH), true)) {
        result.action = next;
    }
    ImGui::PopID();
    return result;
}

} // namespace milly
