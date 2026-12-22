// End-of-match results screen (M5d, step 16.5). Lifetime stats live in the Progression menu (progress_menu.cpp).
//
// Results: large stat tiles with icons, medals earned in the match, 2-3 highlight cards, XP bars
// that visibly fill (a level-up plays a sound and flashes), "New best wave!", and the
// "Almost done!" box showing the goal closest to completion.
#include "client/menu.h"

#include "client/hud_internal.h"
#include "client/menu_helpers.h"
#include "client/profile_graphics.h"
#include "core/game_state.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace milly {

namespace {

ImFont* boldFont() {
    return style().bold ? style().bold : ImGui::GetFont();
}

ImFont* regularFont() {
    return style().regular ? style().regular : ImGui::GetFont();
}

float smooth01(float x) {
    const float t = std::clamp(x, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

ImU32 streakTierImColor(int kills, const Style& s) {
    const Color accent{
        static_cast<unsigned char>(std::clamp(s.accent.x * 255.0f, 0.0f, 255.0f)),
        static_cast<unsigned char>(std::clamp(s.accent.y * 255.0f, 0.0f, 255.0f)),
        static_cast<unsigned char>(std::clamp(s.accent.z * 255.0f, 0.0f, 255.0f)),
        255,
    };
    const Color c = hud_internal::streakAccentColor(kills, GetTime(), accent);
    return IM_COL32(c.r, c.g, c.b, 255);
}

// Longest Streak stat tile: shares exact geometry with menuTile, adding tier-colored value and auto-fitted rank sub-label.
void streakStatTile(int bestStreak, float width, float height) {
    const Style& s = style();
    const float m = s.scale;
    const bool ranked = bestStreak >= 2;
    const ImU32 tierCol = ranked ? streakTierImColor(bestStreak, s) : styleColor(s.text);
    const char* icon = bestStreak >= 12 ? "profile_head_crown" : "streak";

    ImFont* bold = boldFont();
    ImFont* regular = regularFont();
    ImDrawList* d = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    d->AddRectFilled(p, ImVec2(p.x + width, p.y + height), styleColor(s.surface, 0.85f));
    d->AddRectFilled(p, ImVec2(p.x + width, p.y + std::max(2.0f, std::round(3.0f * m))),
                     ranked ? tierCol : styleColor(s.line, 0.9f));

    const float ih = std::round(0.25f * height);
    menuIconCentered(d, icon, p.x + 0.5f * width, p.y + 0.21f * height, ih, tierCol);

    const std::string valStr = std::to_string(bestStreak);
    const float sz = std::min(s.fontSize * 1.6f, height * 0.36f);
    const ImVec2 ts = bold->CalcTextSizeA(sz, 10000.0f, 0.0f, valStr.c_str());
    d->AddText(bold, sz, ImVec2(std::round(p.x + 0.5f * (width - ts.x)), std::round(p.y + 0.36f * height)),
               tierCol, valStr.c_str());

    const float padX = 8.0f * m;
    const float availW = std::max(24.0f, width - 2.0f * padX);
    const float baseSub = std::min(s.fontSize * 0.8f, height * 0.19f);
    d->PushClipRect(ImVec2(p.x + 4.0f * m, p.y), ImVec2(p.x + width - 4.0f * m, p.y + height), true);
    if (ranked) {
        const std::string prefix = std::string(T("results.longest_streak", "Longest Streak")) + " \xC2\xB7 ";
        const std::string rank = Tw(streakName(bestStreak));
        const std::string full = prefix + rank;
        float subSz = baseSub;
        const float fullW = regular->CalcTextSizeA(subSz, 10000.0f, 0.0f, full.c_str()).x;
        if (fullW > availW && fullW > 1.0f) {
            subSz = std::max(s.fontSize * 0.58f, subSz * (availW / fullW));
        }
        const float prefW = regular->CalcTextSizeA(subSz, 10000.0f, 0.0f, prefix.c_str()).x;
        const float rankW = bold->CalcTextSizeA(subSz, 10000.0f, 0.0f, rank.c_str()).x;
        const float totalW = prefW + rankW;
        if (totalW > availW && totalW > 1.0f) {
            subSz = std::max(s.fontSize * 0.56f, subSz * (availW / totalW));
        }
        const float pW = regular->CalcTextSizeA(subSz, 10000.0f, 0.0f, prefix.c_str()).x;
        const float rW = bold->CalcTextSizeA(subSz, 10000.0f, 0.0f, rank.c_str()).x;
        const float x0 = std::round(p.x + 0.5f * (width - (pW + rW)));
        const float y0 = std::round(p.y + height - subSz - 0.07f * height);
        d->AddText(regular, subSz, ImVec2(x0, y0), styleColor(s.muted), prefix.c_str());
        d->AddText(bold, subSz, ImVec2(x0 + pW, y0), tierCol, rank.c_str());
    } else {
        const char* label = T("results.longest_streak", "Longest Streak");
        const ImVec2 ts2 = regular->CalcTextSizeA(baseSub, 10000.0f, 0.0f, label);
        d->AddText(regular, baseSub,
                   ImVec2(std::round(p.x + 0.5f * (width - ts2.x)), std::round(p.y + height - ts2.y - 0.06f * height)),
                   styleColor(s.muted), label);
    }
    d->PopClipRect();
    ImGui::Dummy(ImVec2(width, height));
}

// "Highlight" card: icon on the left, title and value next to it.
void highlightCard(const char* icon, const std::string& title, const std::string& value, float width, float height,
                   ImU32 accentOverride = 0) {
    const Style& s = style();
    const float m = s.scale;
    ImDrawList* d = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    stylePanel(d, p, ImVec2(p.x + width, p.y + height), 0.95f, true);
    const float iconH = std::round(0.52f * height);
    const float iconCenterX = p.x + std::min(0.15f * width, 28.0f * m);
    menuIconCentered(d, icon, iconCenterX, p.y + 0.5f * height, iconH,
                     accentOverride != 0 ? accentOverride : styleColor(s.accent));
    const float x = p.x + std::min(0.28f * width, 56.0f * m);
    const float availW = std::max(24.0f, p.x + width - x - 10.0f * m);
    auto fitSize = [&](ImFont* font, float desired, const std::string& t) {
        const float tw = font->CalcTextSizeA(desired, 10000.0f, 0.0f, t.c_str()).x;
        if (tw <= availW || tw <= 1.0f) return desired;
        return std::max(s.fontSize * 0.72f, desired * (availW / tw));
    };
    const float titleSize = fitSize(regularFont(), s.fontSize * 0.82f, title);
    const float valueSize = fitSize(boldFont(), s.fontSize * 1.2f, value);
    d->PushClipRect(ImVec2(x, p.y), ImVec2(p.x + width - 6.0f * m, p.y + height), true);
    d->AddText(regularFont(), titleSize, ImVec2(x, p.y + 0.16f * height), styleColor(s.muted), title.c_str());
    d->AddText(boldFont(), valueSize, ImVec2(x, p.y + 0.44f * height + 0.5f * (s.fontSize * 1.2f - valueSize)),
               accentOverride != 0 ? accentOverride : styleColor(s.text), value.c_str());
    d->PopClipRect();
    ImGui::Dummy(ImVec2(width, height));
}

struct Highlight {
    const char* icon;
    std::string title, value;
    ImU32 accentCol = 0;
};

} // namespace

ResultsResult Menu::drawResults(const ResultsData& d) {
    ResultsResult result;
    if (!ready_) return result;
    const Style& s = style();
    const float m = s.scale;
    const ImVec2 screen = ImGui::GetIO().DisplaySize;

    // Animation (bars filling up) restarts whenever the results screen reappears after a pause.
    const int frameNo = ImGui::GetFrameCount();
    if (frameNo - resultsLastFrame_ > 2) {
        resultsStart_ = ImGui::GetTime();
        resultsLevel_.fill(-1);
    }
    resultsLastFrame_ = frameNo;
    const float elapsed = static_cast<float>(ImGui::GetTime() - resultsStart_);

    const float width = std::min(1500.0f * m, 0.94f * screen.x);
    ImGui::SetNextWindowPos(ImVec2(0.5f * screen.x, 0.5f * screen.y), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(width, 0.0f), ImVec2(width, 0.96f * screen.y));
    ImGui::SetNextWindowBgAlpha(0.95f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(26.0f * m, 20.0f * m));
    ImGui::Begin("##results", nullptr,
                 ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar |
                     ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar);
    ImDrawList* zl = ImGui::GetWindowDrawList();
    {
        // Accent bar across the entire top edge.
        const ImVec2 a = ImGui::GetWindowPos();
        const bool ftWin = !d.isPvp1v1 && d.fortressVictory && !d.fortressBaseDestroyed && !d.fortressEndless;
        const ImU32 topCol = (!d.isPvp1v1 && (d.evacVictory || ftWin))
                                 ? IM_COL32(62, 232, 138, 255)
                                 : ((!d.isPvp1v1 && d.fortressBaseDestroyed) ? IM_COL32(246, 68, 58, 255)
                                                                             : styleColor(s.accent));
        zl->AddRectFilled(a, ImVec2(a.x + ImGui::GetWindowWidth(), a.y + std::max(3.0f, std::round(4.0f * m))), topCol);
    }

    const bool hasProgress = d.values && d.before && d.after && d.values->progress.loaded;
    const bool newBestWave = !d.isPvp1v1 && hasProgress && d.wave > 0 && d.wave > d.before->stats.bestWave;
    float pveHeaderRightX = 0.0f;
    if (d.isPvp1v1) {
        const char* pvpHeadline = d.pvpCancelled ? T("pvp.results_cancelled", "MATCH CANCELLED")
                                                 : (d.pvpWon ? T("pvp.results_victory", "VICTORY")
                                                             : T("pvp.results_defeat", "DEFEAT"));
        styleHeading(pvpHeadline, 1.7f, true);
        const ImVec2 wp = ImGui::GetWindowPos();
        const float headW = boldFont()->CalcTextSizeA(s.fontSize * 1.7f, 10000.0f, 0.0f, pvpHeadline).x;
        const float bx = wp.x + 26.0f * m + headW + 22.0f * m;
        const float by = wp.y + 22.0f * m;
        const float bh = std::round(36.0f * m);
        const std::string scorePill =
            (d.ownName.empty() ? std::string(T("pvp.you", "YOU")) : d.ownName) + "  " +
            std::to_string(d.pvpOwnScore) + " – " + std::to_string(d.pvpEnemyScore) + "  " +
            (d.pvpOpponentName.empty() ? std::string(T("pvp.opponent", "OPPONENT")) : d.pvpOpponentName);
        const float g = s.fontSize * 1.05f;
        const ImVec2 ts = boldFont()->CalcTextSizeA(g, 10000.0f, 0.0f, scorePill.c_str());
        const float bw = ts.x + 28.0f * m;
        const ImU32 pillBg = d.pvpCancelled ? IM_COL32(82, 54, 16, 225)
                                            : (d.pvpWon ? IM_COL32(18, 86, 46, 225) : IM_COL32(128, 26, 24, 225));
        const ImU32 pillBar = d.pvpCancelled ? IM_COL32(245, 178, 56, 255)
                                             : (d.pvpWon ? IM_COL32(76, 232, 134, 255) : IM_COL32(245, 76, 66, 255));
        zl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + bw, by + bh), pillBg, 3.0f * m);
        zl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + std::round(4.0f * m), by + bh), pillBar);
        zl->AddText(boldFont(), g, ImVec2(bx + 14.0f * m, by + 0.5f * (bh - g)), IM_COL32(245, 248, 252, 255),
                    scorePill.c_str());
        if (d.pvpMirrorRandom) {
            const char* mt = T("pvp.mirror_badge", "MIRROR RANDOM WEAPON");
            const float mg = s.fontSize * 0.82f;
            const ImVec2 ms = boldFont()->CalcTextSizeA(mg, 10000.0f, 0.0f, mt);
            const float mx = bx + bw + 12.0f * m;
            zl->AddRectFilled(ImVec2(mx, by + 4.0f * m), ImVec2(mx + ms.x + 18.0f * m, by + bh - 4.0f * m),
                              IM_COL32(34, 42, 54, 225), 3.0f * m);
            zl->AddText(boldFont(), mg, ImVec2(mx + 9.0f * m, by + 0.5f * (bh - mg)), IM_COL32(255, 212, 92, 255), mt);
        }
        if (d.pvpCancelled) {
            ImGui::TextColored(s.warning, "%s",
                               T("pvp.results_cancelled_hint",
                                 "Opponent left the match – no win or loss counted, earned kill XP kept."));
        }
    } else {
        const bool ftCleanWin = d.fortressVictory && !d.fortressBaseDestroyed && !d.fortressEndless;
        const char* pveHeadline =
            d.evacVictory
                ? T("overdrive.results_victory", "EVACUATION VICTORY")
                : (ftCleanWin
                       ? T("results.fortress_victory_headline", "OPERATION FORTRESS — VICTORY!")
                       : (d.fortressBaseDestroyed
                              ? T("results.main_base_destroyed_headline", "MISSION FAILED — MAIN BASE DESTROYED")
                              : T("results.match_over", "MATCH OVER")));
        const bool compactHead = d.fortressBaseDestroyed || ftCleanWin;
        styleHeading(pveHeadline, compactHead ? 1.48f : 1.7f, true);
        const ImVec2 wp = ImGui::GetWindowPos();
        pveHeaderRightX =
            wp.x + 26.0f * m +
            boldFont()->CalcTextSizeA(s.fontSize * (compactHead ? 1.48f : 1.7f), 10000.0f, 0.0f, pveHeadline).x;
        if (ftCleanWin) {
            const std::string winTxt = T("results.fortress_victory_pill", "WAVE 20 · COMMANDER VEX DEFEATED");
            const float g = s.fontSize * 0.94f;
            const ImVec2 ts = boldFont()->CalcTextSizeA(g, 10000.0f, 0.0f, winTxt.c_str());
            const float bx = pveHeaderRightX + 18.0f * m;
            const float by = wp.y + 22.0f * m;
            const float bh = std::round(32.0f * m);
            const float bw = ts.x + 26.0f * m;
            zl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + bw, by + bh), IM_COL32(18, 86, 46, 232), 3.0f * m);
            zl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + std::round(4.0f * m), by + bh), IM_COL32(76, 232, 134, 255));
            zl->AddText(boldFont(), g, ImVec2(bx + 14.0f * m, by + 0.5f * (bh - g)), IM_COL32(232, 255, 240, 255),
                        winTxt.c_str());
            pveHeaderRightX = bx + bw;
        } else if (d.fortressBaseDestroyed) {
            const std::string lostTxt = T("results.main_base_lost_pill", "CENTRAL MAIN BASE LOST");
            const float g = s.fontSize * 0.94f;
            const ImVec2 ts = boldFont()->CalcTextSizeA(g, 10000.0f, 0.0f, lostTxt.c_str());
            const float bx = pveHeaderRightX + 18.0f * m;
            const float by = wp.y + 22.0f * m;
            const float bh = std::round(32.0f * m);
            const float bw = ts.x + 26.0f * m;
            zl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + bw, by + bh), IM_COL32(128, 22, 20, 232), 3.0f * m);
            zl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + std::round(4.0f * m), by + bh), IM_COL32(246, 68, 58, 255));
            zl->AddText(boldFont(), g, ImVec2(bx + 14.0f * m, by + 0.5f * (bh - g)), IM_COL32(255, 230, 224, 255),
                        lostTxt.c_str());
            pveHeaderRightX = bx + bw;
            if (d.fortressVictory) {
                const std::string endTxt = T("results.fortress_endless_pill", "WAVE 20 VICTORY ACHIEVED");
                const ImVec2 es = boldFont()->CalcTextSizeA(g, 10000.0f, 0.0f, endTxt.c_str());
                const float ex = pveHeaderRightX + 12.0f * m;
                const float ew = es.x + 24.0f * m;
                zl->AddRectFilled(ImVec2(ex, by), ImVec2(ex + ew, by + bh), IM_COL32(62, 48, 14, 232), 3.0f * m);
                zl->AddRectFilled(ImVec2(ex, by), ImVec2(ex + std::round(4.0f * m), by + bh), IM_COL32(246, 198, 62, 255));
                zl->AddText(boldFont(), g, ImVec2(ex + 12.0f * m, by + 0.5f * (bh - g)), IM_COL32(255, 240, 192, 255),
                            endTxt.c_str());
                pveHeaderRightX = ex + ew;
            }
        } else if (d.evacVictory) {
            const std::string bonusTxt =
                Tf("overdrive.results_bonus_pill", "EXTRACTED  ·  +{0} XP", {formatThousands(d.evacBonusXp)});
            const float g = s.fontSize * 0.96f;
            const ImVec2 ts = boldFont()->CalcTextSizeA(g, 10000.0f, 0.0f, bonusTxt.c_str());
            const float bx = pveHeaderRightX + 18.0f * m;
            const float by = wp.y + 24.0f * m;
            const float bh = std::round(32.0f * m);
            const float bw = ts.x + 26.0f * m;
            zl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + bw, by + bh), IM_COL32(18, 86, 46, 228), 3.0f * m);
            zl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + std::round(4.0f * m), by + bh), IM_COL32(76, 232, 134, 255));
            zl->AddText(boldFont(), g, ImVec2(bx + 14.0f * m, by + 0.5f * (bh - g)), IM_COL32(228, 255, 240, 255),
                        bonusTxt.c_str());
            pveHeaderRightX = bx + bw;
        }
    }
    if (d.hardcore && !d.isPvp1v1) {
        const ImVec2 wp = ImGui::GetWindowPos();
        const float g = s.fontSize * 0.96f;
        const float iconH = std::round(20.0f * m);
        const char* hcText = T("hardcore.hardcore_bonus_200_xp", "Hardcore Bonus (+200 % XP)");
        const ImVec2 ts = boldFont()->CalcTextSizeA(g, 10000.0f, 0.0f, hcText);
        const float bx = pveHeaderRightX + 16.0f * m;
        const float by = wp.y + 24.0f * m;
        const float bh = std::round(32.0f * m);
        const float bw = iconH + ts.x + 26.0f * m;
        zl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + bw, by + bh), IM_COL32(150, 28, 22, 225), 3.0f * m);
        zl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + std::round(4.0f * m), by + bh), IM_COL32(245, 78, 62, 255));
        menuIconAt(zl, "hardcore", bx + 10.0f * m, by + 0.5f * (bh - iconH), iconH, IM_COL32(255, 220, 210, 255));
        zl->AddText(boldFont(), g, ImVec2(bx + 16.0f * m + iconH, by + 0.5f * (bh - g)), IM_COL32(255, 236, 228, 255), hcText);
    }
    if (newBestWave) {
        // "New best wave!" to the right of the heading: trophy and text in accent color, gently pulsing.
        const float pulse = 0.82f + 0.18f * std::sin(elapsed * 5.0f);
        const std::string text = T("results.new_best_wave", "New best wave!");
        const float g = s.fontSize * 1.3f;
        const ImVec2 ts = boldFont()->CalcTextSizeA(g, 10000.0f, 0.0f, text.c_str());
        const ImVec2 wp = ImGui::GetWindowPos();
        const float x = wp.x + ImGui::GetWindowWidth() - 26.0f * m - ts.x;
        const float y = wp.y + 26.0f * m;
        menuIconAt(zl, "trophy_cup", x - 1.5f * g, y - 0.1f * g, 1.2f * g, styleColor(s.accent, pulse));
        zl->AddText(boldFont(), g, ImVec2(x, y), styleColor(s.accentLight, pulse), text.c_str());
    }

    const float colGap = 26.0f * m;
    const float avail = ImGui::GetContentRegionAvail().x;
    const float leftW = hasProgress ? std::floor(0.52f * (avail - colGap)) : avail;
    const float rightW = avail - leftW - colGap;

    // ===================== left: stats, medals, highlights =====================
    ImGui::BeginGroup();
    {
        const int minutes = static_cast<int>(d.time) / 60, seconds = static_cast<int>(d.time) % 60;
        const float accuracy = d.shots > 0 ? 100.0f * static_cast<float>(d.hits) / static_cast<float>(d.shots) : 0.0f;
        const float gap = 8.0f * m;
        const int perRow = 4;
        const float kb = std::floor((leftW - gap * static_cast<float>(perRow - 1)) / static_cast<float>(perRow));
        const float kh = std::round(112.0f * m);
        char timeBuf[24];
        std::snprintf(timeBuf, sizeof timeBuf, "%d:%02d", minutes, seconds);
        char accBuf[24];
        std::snprintf(accBuf, sizeof accBuf, "%.0f %%", static_cast<double>(accuracy));
        const ImU32 light = styleColor(s.text);
        const ImU32 accentCol = styleColor(s.accent);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(gap, gap));
        if (d.isPvp1v1) {
            const std::string scoreStr = std::to_string(d.pvpOwnScore) + " – " + std::to_string(d.pvpEnemyScore);
            const std::string kdStr = std::to_string(d.kills) + " / " + std::to_string(d.pvpDeaths);
            menuTile("trophy_cup", scoreStr, T("pvp.results_score", "Final Score"), kb, kh, accentCol, d.pvpWon && !d.pvpCancelled);
            ImGui::SameLine();
            menuTile("kill", kdStr, T("pvp.results_kd", "Kills / Deaths"), kb, kh, light);
            ImGui::SameLine();
            menuTile("headshot", std::to_string(d.headshots), T("results.headshots", "Headshots"), kb, kh, accentCol);
            ImGui::SameLine();
            menuTile("clock", timeBuf, T("results.time", "Time"), kb, kh, light);
            menuTile("target", accBuf, T("results.accuracy", "Accuracy"), kb, kh, light);
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s", Tf("results.of_shots_hit", "{0} of {1} shots hit",
                                           {std::to_string(d.hits), std::to_string(d.shots)})
                                            .c_str());
            }
            ImGui::SameLine();
            streakStatTile(d.bestStreak, kb, kh);
            ImGui::SameLine();
            menuTile("explosion", formatThousands(d.damage), T("results.damage", "Damage"), kb, kh, light);
            ImGui::SameLine();
            menuTile("xp", formatThousands(d.xp), T("results.xp", "XP"), kb, kh, IM_COL32(150, 205, 255, 255));
        } else {
            menuTile("wave", std::to_string(d.wave), T("results.wave_reached", "Wave reached"), kb, kh, accentCol, newBestWave);
            ImGui::SameLine();
            menuTile("clock", timeBuf, T("results.time", "Time"), kb, kh, light);
            ImGui::SameLine();
            menuTile("kill", std::to_string(d.kills), T("results.kills", "Kills"), kb, kh, light);
            ImGui::SameLine();
            menuTile("headshot", std::to_string(d.headshots), T("results.headshots", "Headshots"), kb, kh, accentCol);
            menuTile("target", accBuf, T("results.accuracy", "Accuracy"), kb, kh, light);
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s", Tf("results.of_shots_hit", "{0} of {1} shots hit",
                                           {std::to_string(d.hits), std::to_string(d.shots)})
                                            .c_str());
            }
            ImGui::SameLine();
            streakStatTile(d.bestStreak, kb, kh);
            ImGui::SameLine();
            menuTile("explosion", formatThousands(d.damage), T("results.damage", "Damage"), kb, kh, light);
            ImGui::SameLine();
            menuTile("xp", formatThousands(d.xp), T("results.xp", "XP"), kb, kh, IM_COL32(150, 205, 255, 255));
        }
        ImGui::PopStyleVar();

        // Medals from this match: badge with counter, name shown on hover.
        int medalTypes = 0;
        for (int i = 0; i < MEDAL_COUNT; ++i) medalTypes += d.medals[static_cast<std::size_t>(i)] > 0 ? 1 : 0;
        ImGui::Dummy(ImVec2(0.0f, 8.0f * m));
        styleBold(T("results.medals", "MEDALS"), 0.9f, &s.muted);
        if (medalTypes == 0) {
            ImGui::TextDisabled("%s", T("results.none_this_match", "None this match."));
        } else {
            // Medals stay in the left column (progression is on the right) and wrap there. With many
            // types (33 medals since protocol v16), they shrink stepwise (down to 75%) so it stays
            // within two rows if possible; only above that is a third row added.
            float scale = 1.0f;
            int medalsPerRow = 1;
            for (;; scale -= 0.05f) {
                medalsPerRow = std::max(1, static_cast<int>((leftW + 6.0f * m) / ((2.0f * 25.0f + 46.0f) * m * scale)));
                if (medalTypes <= 2 * medalsPerRow || scale <= 0.75f) break; // smaller makes the counter unreadable
            }
            const float r = 25.0f * m * scale;
            const float step = 2.0f * r + 46.0f * m * scale;
            const float rowHeight = 2.0f * r + 8.0f * m;
            const ImVec2 p = ImGui::GetCursorScreenPos();
            int n = 0;
            for (int i = 0; i < MEDAL_COUNT; ++i) {
                const int count = d.medals[static_cast<std::size_t>(i)];
                if (count <= 0) continue;
                const Medal md = static_cast<Medal>(i);
                // Each medal appears shortly after the previous one (small pop-in).
                const float t = elapsed - 0.25f - 0.12f * static_cast<float>(n);
                const float pop = 1.0f + 0.5f * (1.0f - smooth01(t / 0.2f));
                const float alpha = smooth01(t / 0.1f);
                const int col = n % medalsPerRow;
                const int row = n / medalsPerRow;
                const float mx = p.x + r + static_cast<float>(col) * step;
                const float my = p.y + r + 2.0f * m + static_cast<float>(row) * rowHeight;
                menuBadge(zl, md, mx, my, r * pop, false, alpha);
                const std::string mult = "×" + std::to_string(count);
                zl->AddText(boldFont(), s.fontSize * 1.05f * scale, ImVec2(mx + r + 7.0f * m * scale, my - 0.5f * s.fontSize * scale),
                            styleColor(s.text, alpha), mult.c_str());
                ImGui::SetCursorScreenPos(ImVec2(mx - r, my - r));
                ImGui::Dummy(ImVec2(step - 6.0f * m, 2.0f * r)); // hover-only area for the tooltip, not a button
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s (%s)\n%s", Tw(medalName(md)), medalTierName(md), medalDescription(md));
                }
                ++n;
            }
            const int rows = std::max(1, (n + medalsPerRow - 1) / medalsPerRow);
            ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + static_cast<float>(rows) * rowHeight));
            ImGui::Dummy(ImVec2(1.0f, 1.0f));
        }

        // End-of-match awards: 2-4 concise title cards from the actual match stats (Co-op & Solo).
        std::vector<Highlight> cards;
        {
            std::vector<RoundAwardPlayer> players;
            const std::string selfName = d.ownName.empty() ? std::string(T("results.you", "You"))
                                                           : Tf("results.you_2", "{0} (You)", {d.ownName});
            players.push_back({selfName, d.kills, d.headshots, d.ownRevives, d.ownAssists,
                               d.ownSaviorKills, d.ownExplosionKills, d.ownSpecialistKills, d.damage,
                               d.ownDamageTaken, d.wave, d.ownDuelWins, d.ownMysteryCrates, d.ownMaxCrownStacks,
                               d.ownFortressStructures, d.ownFortressKills, d.ownHeavyCannonKills});
            if (d.coop) {
                for (const TeammateState& mp : d.team) {
                    if (mp.active) {
                        const int sIdx = (mp.slot >= 0 && mp.slot < MAX_COOP_PLAYERS) ? mp.slot : -1;
                        const int tmStruct = sIdx >= 0 ? d.teamFortressStructures[static_cast<std::size_t>(sIdx)] : 0;
                        const int tmFk = sIdx >= 0 ? d.teamFortressKills[static_cast<std::size_t>(sIdx)] : 0;
                        const int tmHk = sIdx >= 0 ? d.teamHeavyCannonKills[static_cast<std::size_t>(sIdx)] : 0;
                        players.push_back({mp.name, mp.kills, mp.headshots, mp.revives, mp.assists,
                                           mp.saviorKills, mp.explosionKills, mp.specialistKills, mp.damage,
                                           mp.damageTaken, d.wave, mp.duelWins, mp.mysteryCrates, mp.maxCrownStacks,
                                           tmStruct, tmFk, tmHk});
                    }
                }
            }
            const std::vector<RoundAward> awards = computeRoundAwards(players, d.coop, 4);
            for (const RoundAward& a : awards) {
                switch (a.kind) {
                case RoundAwardKind::Medic:
                    cards.push_back({"revive", T("results.medic", "Medic"),
                                     Tf("results.revived_2", "{0}: {1}× revived",
                                        {a.playerName, std::to_string(a.value)})});
                    break;
                case RoundAwardKind::TeamPlayer:
                    cards.push_back({"menu_coop", T("results.teamplayer", "Teamplayer"),
                                     a.secondaryValue > 0
                                         ? Tf("results.assists_revives", "{0}: {1} assists · {2} revives",
                                              {a.playerName, std::to_string(a.value), std::to_string(a.secondaryValue)})
                                         : Tf("results.assists_2", "{0}: {1} assists",
                                              {a.playerName, std::to_string(a.value)})});
                    break;
                case RoundAwardKind::Headhunter:
                    cards.push_back({"headshot", T("results.headhunter", "Headhunter"),
                                     d.coop ? Tf("results.headshots_3", "{0}: {1} headshots",
                                                 {a.playerName, std::to_string(a.value)})
                                            : Tf("results.headshots_4", "{0} headshots",
                                                 {std::to_string(a.value)})});
                    break;
                case RoundAwardKind::Demolitionist:
                    cards.push_back({"grenade_frag", T("results.demolition_expert", "Demolition Expert"),
                                     d.coop ? Tf("results.explosive_kills", "{0}: {1} explosive kills",
                                                 {a.playerName, std::to_string(a.value)})
                                            : Tf("results.explosive_kills_2", "{0} explosive kills",
                                                 {std::to_string(a.value)})});
                    break;
                case RoundAwardKind::SpecialistHunter:
                    cards.push_back({"enemy_heavy", T("results.specialist_hunter", "Specialist Hunter"),
                                     d.coop ? Tf("results.specialists", "{0}: {1} specialists",
                                                 {a.playerName, std::to_string(a.value)})
                                            : Tf("results.specialists_2", "{0} specialists",
                                                 {std::to_string(a.value)})});
                    break;
                case RoundAwardKind::Unbreakable:
                    cards.push_back({"plate", T("results.unbreakable", "Unbreakable"),
                                     d.coop ? Tf("results.only_damage_taken", "{0}: only {1} damage taken",
                                                 {a.playerName, formatThousands(a.value)})
                                            : Tf("results.only_damage_taken_2", "Only {0} damage taken",
                                                 {formatThousands(a.value)})});
                    break;
                case RoundAwardKind::DamageLeader:
                    cards.push_back({"explosion", T("results.top_damage", "Top Damage"),
                                     d.coop ? Tf("results.damage_2", "{0}: {1} damage",
                                                 {a.playerName, formatThousands(a.value)})
                                            : Tf("results.damage_3", "{0} damage", {formatThousands(a.value)})});
                    break;
                case RoundAwardKind::DuelKing:
                    cards.push_back({"medal_duel_champion", T("results.duel_king", "Duel King"),
                                     d.coop ? Tf("results.duel_wins_coop", "{0}: {1} duel wins",
                                                 {a.playerName, std::to_string(a.value)})
                                            : (a.value == 1 ? std::string(T("results.duel_win_one", "1 duel won"))
                                                            : Tf("results.duel_wins_solo", "{0} duels won",
                                                                 {std::to_string(a.value)}))});
                    break;
                case RoundAwardKind::ChaosMagnet:
                    cards.push_back({"loot_crate", T("results.chaos_magnet", "Chaos Magnet"),
                                     d.coop ? Tf("results.mystery_crates_coop", "{0}: {1} crates opened",
                                                 {a.playerName, std::to_string(a.value)})
                                            : (a.value == 1 ? std::string(T("results.mystery_crate_one", "1 crate opened"))
                                                            : Tf("results.mystery_crates_solo", "{0} crates opened",
                                                                 {std::to_string(a.value)}))});
                    break;
                case RoundAwardKind::CrownBearer:
                    cards.push_back({"medal_crowned", T("results.crown_bearer", "Crown Bearer"),
                                     d.coop ? Tf("results.crown_stacks_coop", "{0}: Crown x{1}",
                                                 {a.playerName, std::to_string(a.value)})
                                            : Tf("results.crown_stacks_solo", "Crown x{0}",
                                                 {std::to_string(a.value)})});
                    break;
                case RoundAwardKind::MasterEngineer:
                    cards.push_back({"medal_fortress_architect", T("results.master_engineer", "Master Engineer"),
                                     d.coop ? Tf("results.fortress_structures_coop", "{0}: {1} fortifications",
                                                 {a.playerName, std::to_string(a.value)})
                                            : Tf("results.fortress_structures_solo", "{0} fortifications built",
                                                 {std::to_string(a.value)})});
                    break;
                case RoundAwardKind::FortressDefender:
                    cards.push_back({"medal_iron_bastion", T("results.fortress_defender", "Fortress Defender"),
                                     d.coop ? Tf("results.fortress_kills_coop", "{0}: {1} turret kills",
                                                 {a.playerName, std::to_string(a.value)})
                                            : Tf("results.fortress_kills_solo", "{0} turret kills",
                                                 {std::to_string(a.value)})});
                    break;
                case RoundAwardKind::HeavyGunner:
                    cards.push_back({"medal_heavy_ordnance", T("results.heavy_gunner", "Heavy Gunner"),
                                     d.coop ? Tf("results.heavy_cannon_kills_coop", "{0}: {1} heavy cannon kills",
                                                 {a.playerName, std::to_string(a.value)})
                                            : Tf("results.heavy_cannon_kills_solo", "{0} heavy cannon kills",
                                                 {std::to_string(a.value)})});
                    break;
                }
            }
        }
        // Add classic solo highlights if fewer than 3 cards are present.
        if (cards.size() < 3 && d.longestShot >= 1.0f) {
            cards.push_back({"medal_long_shot", T("results.longest_shot", "Longest Shot"),
                             std::to_string(static_cast<int>(std::lround(d.longestShot))) + " m"});
        }
        if (cards.size() < 3 && d.kills >= 4 && d.headshots * 4 >= d.kills) {
            const int pct = static_cast<int>(std::lround(100.0f * static_cast<float>(d.headshots) / static_cast<float>(d.kills)));
            cards.push_back({"headshot", T("results.sharpshooter", "Sharpshooter"),
                             Tf("results.headshots_2", "{0} % headshots", {std::to_string(pct)})});
        }
        if (cards.size() < 3 && d.shots >= 20 && accuracy >= 50.0f) {
            cards.push_back({"target", T("results.steady_hand", "Steady Hand"),
                             Tf("results.hits", "{0} % hits", {std::to_string(static_cast<int>(std::lround(accuracy)))})});
        }
        if (cards.size() < 3 && d.bestStreak >= 3) {
            const char* sIcon = d.bestStreak >= 12 ? "profile_head_crown" : "streak";
            const std::string sVal =
                std::to_string(d.bestStreak) + " kills \xC2\xB7 " + Tw(streakName(d.bestStreak));
            cards.push_back({sIcon, T("results.streak", "Streak"), sVal, streakTierImColor(d.bestStreak, s)});
        }
        if (cards.size() < 3 && d.kills > 0 && d.time > 30.0f) {
            cards.push_back({"clock", T("results.pace", "Pace"),
                             Tf("results.kills_per_minute", "{0} kills per minute", {formatNumber(static_cast<float>(d.kills) / (d.time / 60.0f), 1)})});
        }
        if (!cards.empty()) {
            ImGui::Dummy(ImVec2(0.0f, 4.0f * m));
            styleBold(T("results.awards", "AWARDS"), 0.9f, &s.muted);
            const std::size_t showCount = std::min<std::size_t>(cards.size(), 4);
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(gap, gap));
            if (showCount == 4) {
                const float hb = std::floor((leftW - gap) / 2.0f);
                const float hh = std::round(60.0f * m);
                for (std::size_t i = 0; i < 4; ++i) {
                    if (i % 2 == 1) ImGui::SameLine();
                    highlightCard(cards[i].icon, cards[i].title, cards[i].value, hb, hh, cards[i].accentCol);
                }
            } else {
                const int cols = std::max(2, static_cast<int>(showCount));
                const float hb = std::floor((leftW - gap * static_cast<float>(cols - 1)) / static_cast<float>(cols));
                const float hh = std::round(68.0f * m);
                for (std::size_t i = 0; i < showCount; ++i) {
                    if (i > 0) ImGui::SameLine();
                    highlightCard(cards[i].icon, cards[i].title, cards[i].value, hb, hh, cards[i].accentCol);
                }
            }
            ImGui::PopStyleVar();
        }

        if (d.coop && !d.isPvp1v1) {
            ImGui::Dummy(ImVec2(0.0f, 4.0f * m));
            styleBold(T("results.team", "TEAM"), 0.9f, &s.muted);
            int teamRows = 1;
            for (const TeammateState& mp : d.team) teamRows += mp.active ? 1 : 0;
            const bool scroll = teamRows > 4;
            const ImGuiTableFlags tabFlags = ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp |
                                             (scroll ? (ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg) : 0);
            const ImVec2 tabSize(leftW, scroll ? std::min(static_cast<float>(teamRows) * 28.0f * m + 34.0f * m, 185.0f * m) : 0.0f);
            if (ImGui::BeginTable("coop_team", 6, tabFlags, tabSize)) {
                ImGui::TableSetupColumn(T("results.player", "Player"), ImGuiTableColumnFlags_WidthStretch, 2.0f);
                ImGui::TableSetupColumn(T("results.kills", "Kills"), ImGuiTableColumnFlags_WidthStretch, 0.7f);
                ImGui::TableSetupColumn(T("results.assists", "Assists"), ImGuiTableColumnFlags_WidthStretch, 0.9f);
                ImGui::TableSetupColumn(T("results.headshots", "Headshots"), ImGuiTableColumnFlags_WidthStretch, 1.0f);
                ImGui::TableSetupColumn(T("results.revived", "Revived"), ImGuiTableColumnFlags_WidthStretch, 1.0f);
                ImGui::TableSetupColumn(T("results.damage", "Damage"), ImGuiTableColumnFlags_WidthStretch, 1.0f);
                ImGui::TableHeadersRow();
                auto rowFn = [&](const std::string& name, int kills, int assists, int headshots, int revives, int damage, bool isSelf,
                                 const Appearance& profile) {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    // Player profile (v15): small profile picture before the name.
                    if (d.values) {
                        const float bg = ImGui::GetTextLineHeight();
                        const ImVec2 bp = ImGui::GetCursorScreenPos();
                        menuProfilePicture(ImGui::GetWindowDrawList(), *d.values, profile.picture, bp.x, bp.y, bg);
                        ImGui::Dummy(ImVec2(bg, bg));
                        ImGui::SameLine(0.0f, 6.0f * m);
                    }
                    if (isSelf) ImGui::TextColored(s.accentLight, "%s", name.c_str());
                    else ImGui::TextUnformatted(name.c_str());
                    ImGui::TableNextColumn();
                    ImGui::Text("%d", kills);
                    ImGui::TableNextColumn();
                    ImGui::Text("%d", assists);
                    ImGui::TableNextColumn();
                    ImGui::Text("%d", headshots);
                    ImGui::TableNextColumn();
                    ImGui::Text("%d", revives);
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(formatThousands(damage).c_str());
                };
                rowFn(Tf("results.you_2", "{0} (You)", {d.ownName.empty() ? std::string(T("results.you", "You")) : d.ownName}),
                      d.kills, d.ownAssists, d.headshots, d.ownRevives, d.damage, true, d.ownProfile);
                for (const TeammateState& mp : d.team) {
                    if (!mp.active) continue;
                    const Appearance profile = mp.slot >= 0 && mp.slot < MAX_COOP_PLAYERS ? d.teamProfile[static_cast<std::size_t>(mp.slot)]
                                                                                      : Appearance{};
                    rowFn(mp.name, mp.kills, mp.assists, mp.headshots, mp.revives, mp.damage, false, profile);
                }
                ImGui::EndTable();
            }
        }
    }
    ImGui::EndGroup();

    // ===================== right: progression, new unlocks, "Almost there!" =====================
    if (hasProgress) {
        ImGui::SameLine(0.0f, colGap);
        ImGui::BeginGroup();
        const ProgressValues& fw = d.values->progress;
        styleBold(T("results.progress", "PROGRESS"), 0.9f, &s.muted);
        // Bars fill visibly: XP animates over 1.6 s from the pre-match state to the post-match state.
        const float anim = smooth01((elapsed - 0.35f) / 1.6f);
        int rowIdx = 0;
        auto xpRow = [&](const char* icon, const std::string& name, bool isWeapon, int xpBefore, int xpAfter) {
            const int gained = xpAfter - xpBefore;
            const int xpNow = xpBefore + static_cast<int>(std::lround(static_cast<float>(gained) * anim));
            const LevelInfo before = isWeapon ? weaponLevel(fw, xpBefore) : playerLevel(fw, xpBefore);
            const LevelInfo now = isWeapon ? weaponLevel(fw, xpNow) : playerLevel(fw, xpNow);
            const LevelInfo after = isWeapon ? weaponLevel(fw, xpAfter) : playerLevel(fw, xpAfter);
            // Level-up while bar is filling: sound (once per level) and brief flash.
            int& shown = resultsLevel_[static_cast<std::size_t>(std::min(rowIdx, static_cast<int>(resultsLevel_.size()) - 1))];
            if (shown < 0) shown = before.level;
            if (now.level > shown) {
                shown = now.level;
                result.levelSound = true;
                resultsLevelUpAt_[static_cast<std::size_t>(std::min(rowIdx, static_cast<int>(resultsLevelUpAt_.size()) - 1))] = ImGui::GetTime();
            }
            const float sinceLevelUp = static_cast<float>(
                ImGui::GetTime() - resultsLevelUpAt_[static_cast<std::size_t>(std::min(rowIdx, static_cast<int>(resultsLevelUpAt_.size()) - 1))]);
            const float flash = after.level > before.level ? 1.0f - smooth01(sinceLevelUp / 0.9f) : 0.0f;

            const ImVec2 p = ImGui::GetCursorScreenPos();
            const float rowH = std::round(46.0f * m);
            const float iconH = isWeapon ? std::round(18.0f * m) : std::round(24.0f * m);
            const float iconW = std::round(66.0f * m);
            menuIconAt(zl, icon, p.x + (isWeapon ? 0.0f : 0.5f * (iconW - iconH) - 12.0f * m), p.y + 0.5f * (rowH - iconH) - 6.0f * m, iconH,
                       styleColor(isWeapon ? s.text : s.accent));
            const float x = p.x + iconW;
            std::string title = name + "  ·  " + Tf("common.level_long", "Level {0}", {std::to_string(now.level)});
            zl->AddText(boldFont(), s.fontSize, ImVec2(x, p.y), styleColor(flash > 0.02f ? s.accentLight : s.text), title.c_str());
            if (after.level > before.level) {
                const std::string up = "  " + Tf("common.level_upper", "LEVEL {0}", {std::to_string(after.level)}) + "!";
                const ImVec2 tw = boldFont()->CalcTextSizeA(s.fontSize, 10000.0f, 0.0f, title.c_str());
                if (now.level == after.level) zl->AddText(boldFont(), s.fontSize, ImVec2(x + tw.x, p.y), styleColor(s.accent, 0.55f + 0.45f * flash), up.c_str());
            }
            const std::string plus = "+" + formatThousands(gained) + " XP";
            const ImVec2 pw = boldFont()->CalcTextSizeA(s.fontSize, 10000.0f, 0.0f, plus.c_str());
            zl->AddText(boldFont(), s.fontSize, ImVec2(p.x + rightW - pw.x, p.y), IM_COL32(150, 205, 255, 255), plus.c_str());
            const float by = p.y + s.fontSize + 7.0f * m, bh = std::round(9.0f * m);
            const float bw = rightW - iconW;
            menuBar(zl, ImVec2(x, by), bw, bh, levelRatio(now), styleColor(flash > 0.02f ? s.accentLight : s.accent));
            if (flash > 0.02f) zl->AddRect(ImVec2(x - 2.0f, by - 2.0f), ImVec2(x + bw + 2.0f, by + bh + 2.0f), styleColor(s.accentLight, flash), 2.0f, 0, 2.0f);
            ImGui::Dummy(ImVec2(rightW, rowH));
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", levelText(after).c_str());
            ++rowIdx;
        };
        xpRow("menu_progress", T("results.player_2", "Player"), false, d.before->playerXp, d.after->playerXp);
        for (int k = 0; k < WEAPON_COUNT; ++k) {
            const WeaponClass cls = static_cast<WeaponClass>(k);
            if (d.after->weapon(cls).xp - d.before->weapon(cls).xp <= 0) continue;
            xpRow(weaponIconName(cls), Tw(d.values->baseWeapon(cls).name), true, d.before->weapon(cls).xp, d.after->weapon(cls).xp);
        }

        if (!d.messages.empty()) {
            ImGui::Dummy(ImVec2(0.0f, 2.0f * m));
            styleBold(T("results.new_this_match", "NEW THIS MATCH"), 0.9f, &s.muted);
            const std::size_t showCount = std::min<std::size_t>(d.messages.size(), 5);
            for (std::size_t i = 0; i < showCount; ++i) {
                menuIcon("check", 0.8f * s.fontSize, styleColor(s.good));
                ImGui::SameLine(0.0f, 8.0f * m);
                ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + rightW - 30.0f * m);
                ImGui::TextUnformatted(Tw(d.messages[i]).c_str());
                ImGui::PopTextWrapPos();
            }
            if (d.messages.size() > showCount) {
                ImGui::TextDisabled("%s", Tf("results.and_more", "… and {0} more",
                                             {std::to_string(static_cast<int>(d.messages.size() - showCount))})
                                             .c_str());
            }
        }

        // "Almost there!": the goal closest to completion (and the second closest), with bars.
        if (!d.goals.empty()) {
            ImGui::Dummy(ImVec2(0.0f, 6.0f * m));
            const std::size_t showCount = std::min<std::size_t>(d.goals.size(), 2);
            const ImVec2 p = ImGui::GetCursorScreenPos();
            const float rowH = std::round(44.0f * m);
            const float boxH = std::round(40.0f * m) + static_cast<float>(showCount) * rowH + 8.0f * m;
            stylePanel(zl, p, ImVec2(p.x + rightW, p.y + boxH), 0.98f, true);
            zl->AddText(boldFont(), s.fontSize * 1.15f, ImVec2(p.x + 18.0f * m, p.y + 9.0f * m), styleColor(s.accentLight),
                        T("results.almost_there", "Almost there!"));
            for (std::size_t i = 0; i < showCount; ++i) {
                const NextGoal& z = d.goals[i];
                const float y = p.y + 40.0f * m + static_cast<float>(i) * rowH;
                const char* icon = z.kind == NextGoal::Kind::PlayerLevel ? "menu_progress"
                                   : z.kind == NextGoal::Kind::WeaponLevel ? "xp"
                                   : z.kind == NextGoal::Kind::Camo ? "slot_cosmetic"
                                                                    : "challenge";
                menuIconAt(zl, icon, p.x + 18.0f * m, y + 2.0f * m, std::round(22.0f * m), styleColor(s.accent));
                zl->PushClipRect(ImVec2(p.x + 50.0f * m, y - 2.0f * m), ImVec2(p.x + rightW - 12.0f * m, y + rowH), true);
                zl->AddText(regularFont(), s.fontSize * 0.95f, ImVec2(p.x + 50.0f * m, y), styleColor(s.text), Tw(z.text).c_str());
                zl->PopClipRect();
                menuBar(zl, ImVec2(p.x + 50.0f * m, y + s.fontSize + 5.0f * m), rightW - 68.0f * m, std::round(6.0f * m),
                        z.ratio * smooth01(elapsed - 0.5f), styleColor(s.accent));
            }
            ImGui::Dummy(ImVec2(rightW, boxH));
        }
        ImGui::EndGroup();
    }

    // ===================== Buttons =====================
    ImGui::Dummy(ImVec2(0.0f, 10.0f * m));
    const ImVec2 btnSize(std::round(210.0f * m), std::round(46.0f * m));
    if (d.isPvp1v1) {
        const bool canRematch = !d.pvpCancelled && d.pvpOpponentPresent;
        const int votes = (d.pvpOwnRematchVoted ? 1 : 0) + (d.pvpEnemyRematchVoted ? 1 : 0);
        const std::string rematchLabel =
            d.pvpOwnRematchVoted
                ? Tf("pvp.rematch_waiting", "REMATCH ({0}/2)", {std::to_string(votes)})
                : (votes > 0
                       ? Tf("pvp.rematch_accept", "REMATCH ({0}/2)", {std::to_string(votes)})
                       : std::string(T("pvp.rematch", "REMATCH")));
        ImGui::BeginDisabled(!canRematch || d.pvpOwnRematchVoted);
        if (styleButton(rematchLabel.c_str(), btnSize, !d.pvpOwnRematchVoted && canRematch)) result.rematch = true;
        ImGui::EndDisabled();
        ImGui::SameLine(0.0f, 12.0f * m);
        if (styleButton(T("results.back_to_lobby", "Back to Lobby"), btnSize, !canRematch)) result.returnToLobby = true;
    } else if (d.coop) {
        if (styleButton(T("results.back_to_lobby", "Back to Lobby"), btnSize, true)) result.returnToLobby = true;
    } else {
        if (styleButton(T("results.again", "Again"), btnSize, true)) result.again = true;
        ImGui::SameLine(0.0f, 12.0f * m);
        if (styleButton(T("results.workbench", "Workbench"), btnSize)) result.workbench = true;
    }
    ImGui::SameLine(0.0f, 12.0f * m);
    if (styleButton(d.toMainMenu ? T("results.main_menu", "Main Menu") : T("common.quit", "Quit"), btnSize)) {
        result.quit = true;
    }
    ImGui::End();
    ImGui::PopStyleVar();
    return result;
}

} // namespace milly
