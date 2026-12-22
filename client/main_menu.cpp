// Main menu, pause menu, and confirmation prompts (M5d, step 14; PLAN.md, decision 14).
// Belongs to class Menu (menu.h); kept in its own file so menu.cpp does not grow further.
#include "client/menu.h"

#include "client/hud.h"
#include "client/menu_helpers.h"
#include "client/menu_kit.h"
#include "client/menu_nav.h"
#include "client/profile_card.h"
#include "client/style.h"
#include "client/text.h"
#include "client/update_start.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace milly {

namespace {

// Number with thousands dot, e.g. 12.345
std::string withThousandsDots(long long value) {
    std::string digits = std::to_string(value < 0 ? -value : value);
    std::string text;
    for (std::size_t i = 0; i < digits.size(); ++i) {
        if (i > 0 && (digits.size() - i) % 3 == 0) text += '.';
        text += digits[i];
    }
    return value < 0 ? "-" + text : text;
}


// Narrow bar with fill (XP, challenges).
void bar(ImDrawList* d, ImVec2 a, float width, float height, float ratio, const ImVec4& color) {
    const Style& s = style();
    d->AddRectFilled(a, ImVec2(a.x + width, a.y + height), styleColor(s.surface));
    const float filled = width * std::clamp(ratio, 0.0f, 1.0f);
    if (filled > 0.5f) d->AddRectFilled(a, ImVec2(a.x + filled, a.y + height), styleColor(color));
}

// Small box with checkmark (completed challenge) or empty.
void checkbox(ImDrawList* d, ImVec2 a, float size, bool done) {
    const Style& s = style();
    d->AddRect(a, ImVec2(a.x + size, a.y + size), styleColor(done ? s.good : s.line), 0.0f, 0, std::max(1.0f, s.scale));
    if (done) {
        const float thickness = std::max(1.5f, 2.0f * s.scale);
        d->AddLine(ImVec2(a.x + 0.22f * size, a.y + 0.52f * size), ImVec2(a.x + 0.43f * size, a.y + 0.74f * size), styleColor(s.good), thickness);
        d->AddLine(ImVec2(a.x + 0.43f * size, a.y + 0.74f * size), ImVec2(a.x + 0.80f * size, a.y + 0.26f * size), styleColor(s.good), thickness);
    }
}

} // namespace

// ---------------------------------------------------------------------------
// Confirmation prompt ("Really quit?"). 1 = yes, -1 = no, 0 = still open.
// ---------------------------------------------------------------------------
int Menu::drawPrompt(const char* title, const char* text, const char* yes, const char* no) {
    const Style& s = style();
    const float m = s.scale;
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float windowWidth = std::round(520.0f * m);
    const float padding = std::round(26.0f * m);
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(windowWidth, 0.0f));
    ImGui::SetNextWindowFocus();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(padding, std::round(22.0f * m)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("##prompt", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysAutoResize);
    // Content first (layer 1), then behind it (layer 0) the full-screen dimming and panel:
    // this way the panel fits tightly around the content.
    ImDrawList* d = ImGui::GetWindowDrawList();
    d->ChannelsSplit(2);
    d->ChannelsSetCurrent(1);
    int answer = 0;
    styleHeading(title, 1.35f);
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(s.muted, "%s", text);
    ImGui::PopTextWrapPos();
    ImGui::Dummy(ImVec2(0.0f, 10.0f * m));
    const float width = std::floor(0.5f * (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x));
    if (styleButton(yes, ImVec2(width, std::round(44.0f * m)), true)) answer = 1;
    ImGui::SameLine();
    if (styleButton(no, ImVec2(width, std::round(44.0f * m)))) answer = -1;
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) answer = -1;
    if (menuEnterPressed()) answer = 1;

    const ImVec2 a = ImGui::GetWindowPos();
    const ImVec2 b(a.x + windowWidth, ImGui::GetItemRectMax().y + std::round(22.0f * m));
    d->ChannelsSetCurrent(0);
    d->PushClipRectFullScreen();
    d->AddRectFilled(vp->Pos, ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y), IM_COL32(0, 0, 0, 130));
    stylePanel(d, a, b, 1.06f);
    d->PopClipRect();
    d->ChannelsMerge();
    ImGui::End();
    ImGui::PopStyleVar(2);
    return answer;
}

// ---------------------------------------------------------------------------
// Main menu
// ---------------------------------------------------------------------------
MenuAction Menu::drawMainMenu(const MainMenuData& data) {
    MenuAction action = MenuAction::None;
    if (!ready_) return action;
    const Style& s = style();
    const float m = s.scale;

    const MenuScreen menuScreen = beginMenuScreen("##main_menu", 3.5f, data.skipFadeIn);
    const ImVec2 screen = menuScreen.size;
    ImDrawList* d = menuScreen.draw;
    const float fadeIn = menuScreen.fade;

    // Dim the background on the left (where the menu sits) and slightly at the top and bottom.
    const ImU32 dark = IM_COL32(4, 6, 9, static_cast<int>(215.0f * fadeIn));
    const ImU32 clear = IM_COL32(4, 6, 9, 0);
    d->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(0.56f * screen.x, screen.y), dark, clear, clear, dark);
    const ImU32 edgeDark = IM_COL32(4, 6, 9, static_cast<int>(150.0f * fadeIn));
    d->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(screen.x, 0.16f * screen.y), edgeDark, edgeDark, clear, clear);
    d->AddRectFilledMultiColor(ImVec2(0.0f, 0.80f * screen.y), ImVec2(screen.x, screen.y), clear, clear, edgeDark, edgeDark);

    const float left = std::round(0.062f * screen.x);
    const bool locked = prompt_ != 0; // while a prompt is open, the menu behind it does not react

    // --- Top update banner if a new version was released while the game is running ---
    const BackgroundUpdateStatus upd = backgroundUpdateStatus();
    if (upd.available || upd.downloading || upd.readyToRestart) {
        const float bannerH = std::round(48.0f * m);
        const float bannerW = std::min(screen.x - 2.0f * left, std::round(980.0f * m));
        const ImVec2 ba(left, std::round(0.022f * screen.y));
        const ImVec2 bb(ba.x + bannerW, ba.y + bannerH);
        const bool hasError = !upd.error.empty() && !upd.downloading;
        const ImU32 accentCol = upd.readyToRestart
                                    ? IM_COL32(72, 214, 128, 255)
                                    : (hasError ? IM_COL32(238, 86, 74, 255) : IM_COL32(255, 168, 52, 255));
        const ImU32 bgCol = upd.readyToRestart
                                ? IM_COL32(14, 42, 24, 238)
                                : (hasError ? IM_COL32(54, 18, 18, 238) : IM_COL32(48, 22, 10, 236));
        d->AddRectFilled(ba, bb, bgCol, 3.0f * m);
        d->AddRect(ba, bb, accentCol, 3.0f * m, 0, std::max(1.5f, 1.8f * m));
        d->AddRectFilled(ba, ImVec2(ba.x + std::round(5.0f * m), bb.y), accentCol);
        const float iconH = std::round(22.0f * m);
        menuIconAt(d, "warning", ba.x + 14.0f * m, ba.y + 0.5f * (bannerH - iconH), iconH, accentCol);

        auto formatMb = [](std::uint64_t bytes) {
            char buf[32];
            std::snprintf(buf, sizeof buf, "%.1f", static_cast<double>(bytes) / (1024.0 * 1024.0));
            for (char& c : buf) {
                if (c == '.') c = ',';
            }
            return std::string(buf);
        };
        const std::string versionLabel = !upd.newVersion.empty() ? upd.newVersion
                                                                 : (upd.newRevision > 0 ? std::to_string(upd.newRevision) : std::string());
        std::string bannerText;
        float loadRatio = -1.0f;
        if (upd.downloading) {
            if (upd.totalBytes > 0) {
                loadRatio = std::clamp(static_cast<float>(static_cast<double>(upd.downloadedBytes) / static_cast<double>(upd.totalBytes)), 0.0f, 1.0f);
                bannerText = Tf("startup.downloading_update_mb", "Downloading update … {0} %  ({1} / {2} MB)",
                                {std::to_string(static_cast<int>(loadRatio * 100.0f)), formatMb(upd.downloadedBytes),
                                 formatMb(upd.totalBytes)});
            } else {
                bannerText = T("startup.preparing_update", "Preparing update …");
            }
        } else if (upd.readyToRestart) {
            bannerText = !versionLabel.empty()
                             ? Tf("startup.update_ready_restart_to_install", "Update ready ({0}) – restart to install it right away!", {versionLabel})
                             : std::string(T("startup.update_ready_restart_to_install_2", "Update ready – restart to install it right away!"));
        } else if (hasError) {
            bannerText = Tf("startup.update_error", "Update error: {0}", {Tw(upd.error)});
        } else {
            bannerText = !versionLabel.empty()
                             ? Tf("startup.new_update_available_version_update", "New update available (version {0}) – update now!", {versionLabel})
                             : std::string(T("startup.new_update_available_update_now", "New update available – update now!"));
        }

        const float buttonH = std::round(34.0f * m);
        const float buttonY = ba.y + 0.5f * (bannerH - buttonH);
        const float rightPad = 8.0f * m;
        float buttonLeftX = bb.x - rightPad;
        ImGui::BeginDisabled(locked);
        if (upd.downloading) {
            const float cancelW = std::round(150.0f * m);
            buttonLeftX = bb.x - cancelW - rightPad;
            ImGui::SetCursorScreenPos(ImVec2(buttonLeftX, buttonY));
            if (styleButton(T("startup.cancel", "CANCEL"), ImVec2(cancelW, buttonH), false) && !data.locked) {
                cancelInMenuUpdateDownload();
            }
        } else if (upd.readyToRestart) {
            const float restartW = std::round(270.0f * m);
            buttonLeftX = bb.x - restartW - rightPad;
            ImGui::SetCursorScreenPos(ImVec2(buttonLeftX, buttonY));
            if (styleButton(T("startup.restart_install", "RESTART & INSTALL"), ImVec2(restartW, buttonH), true) &&
                !data.locked) {
                requestUpdateRestart();
            }
        } else if (hasError) {
            const float restartW = std::round(156.0f * m);
            const float retryW = std::round(188.0f * m);
            const float restartX = bb.x - restartW - rightPad;
            const float retryX = restartX - retryW - 8.0f * m;
            buttonLeftX = retryX;
            ImGui::SetCursorScreenPos(ImVec2(retryX, buttonY));
            if (styleButton(T("startup.try_again", "TRY AGAIN"), ImVec2(retryW, buttonH), true) && !data.locked) {
                startInMenuUpdateDownload();
            }
            ImGui::SetCursorScreenPos(ImVec2(restartX, buttonY));
            if (styleButton(T("startup.restart", "RESTART"), ImVec2(restartW, buttonH), false) && !data.locked) {
                requestUpdateRestart();
            }
        } else {
            const float updW = std::round(220.0f * m);
            buttonLeftX = bb.x - updW - rightPad;
            ImGui::SetCursorScreenPos(ImVec2(buttonLeftX, buttonY));
            if (styleButton(T("startup.update_now", "UPDATE NOW"), ImVec2(updW, buttonH), true) && !data.locked) {
                startInMenuUpdateDownload();
            }
        }
        ImGui::EndDisabled();

        const float tx = ba.x + 14.0f * m + iconH + 10.0f * m;
        const float textRight = buttonLeftX - 14.0f * m;
        const float fontSize = menuTextSize(TextRole::Body);
        const float textY = upd.downloading && loadRatio >= 0.0f ? (ba.y + 7.0f * m) : (ba.y + 0.5f * (bannerH - fontSize));
        d->PushClipRect(ImVec2(tx, ba.y), ImVec2(std::max(tx, textRight), bb.y), true);
        d->AddText(s.bold, fontSize, ImVec2(tx, textY), IM_COL32(255, 236, 198, 255), bannerText.c_str());
        d->PopClipRect();
        if (upd.downloading && loadRatio >= 0.0f && textRight > tx + 40.0f * m) {
            bar(d, ImVec2(tx, bb.y - 11.0f * m), textRight - tx, std::round(5.0f * m), loadRatio,
                ImVec4(1.0f, 0.68f, 0.22f, 1.0f));
        }
    }

    // --- Title ---------------------------------------------------------------
    const float lineY = menuTitle(d, ImVec2(left, std::round(0.115f * screen.y)), std::round(118.0f * m), "MILLY");
    // Enemy faction name lives in one place (client/hud.h, decision 16).
    const std::string subtitle = Tf("main_menu.subtitle", "Hold the site against the {0}.", {Tw(ENEMY_FACTION)});
    d->AddText(s.regular, std::round(22.0f * m), ImVec2(left, lineY + 16.0f * m), styleColor(s.muted), subtitle.c_str());

    // --- Menu entries ----------------------------------------------------------
    struct Entry {
        const char* text;
        const char* hint;
        MenuAction action;
        bool highlighted;
    };
    // None = spacer; Resume = open the "Play" page (client/play_menu.cpp).
    const Entry mainList[] = {
        {T("main_menu.play", "PLAY"), T("main_menu.play_hint", "Solo, Co-op, Operation Fortress, PvP 1v1, Shooting Range or Sandbox"), MenuAction::Resume, true},
        {T("main_menu.workbench", "WORKBENCH"), T("main_menu.workbench_hint", "Modify weapons and choose your Loadout"), MenuAction::Workbench, false},
        {T("main_menu.progress", "PROGRESSION"), T("main_menu.progress_hint", "Level, Camo, Challenges and Stats"), MenuAction::Progress, false},
        {T("main_menu.settings", "SETTINGS"), T("main_menu.settings_hint", "Controls, Display and Audio"), MenuAction::Settings, false},
        {nullptr, nullptr, MenuAction::None, false},
        {T("main_menu.quit", "QUIT"), T("common.back_to_windows", "Back to Windows"), MenuAction::Quit, false},
    };
    const bool onPlayPage = mainPage_ == 1;
    const float listY = std::round(lineY + 78.0f * m);
    int nextMainPage = -1;
    if (onPlayPage) {
        d->AddText(s.regular, menuTextSize(TextRole::Small), ImVec2(left, listY - 4.0f * m), styleColor(s.accent), T("main_menu.play", "PLAY"));
        // Keep clear of the profile and challenge column on the right.
        const float columnW = data.progress && data.values ? std::round(430.0f * m) + std::round(24.0f * m) : 0.0f;
        ImGui::BeginDisabled(locked);
        const PlayPageResult play = drawPlayPage(data, left, listY + std::round(26.0f * m), screen.x - left - columnW);
        ImGui::EndDisabled();
        if (play.back) nextMainPage = 0;
        action = play.action;
    } else {
        ImGui::SetCursorScreenPos(ImVec2(left, listY));
        ImGui::PushID("main");
        ImGui::BeginGroup();
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, std::round(2.0f * m)));
        ImGui::BeginDisabled(locked);
        for (const Entry& e : mainList) {
            if (!e.text) {
                ImGui::Dummy(ImVec2(0.0f, 12.0f * m));
                continue;
            }
            if (!styleMenuRow(e.text, e.hint, std::round(520.0f * m), e.highlighted)) continue;
            if (e.action == MenuAction::Resume) nextMainPage = 1;
            else action = e.action;
        }
        ImGui::EndDisabled();
        ImGui::PopStyleVar();
        ImGui::EndGroup();
        ImGui::PopID();
    }
    bool escConsumed = false;
    if (onPlayPage && !locked && !data.locked && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        nextMainPage = 0;
        escConsumed = true;
    }
    if (nextMainPage >= 0 && !data.locked) mainPage_ = nextMainPage;

    // --- Top right: Account status, player level, and today's challenges ------------------
    if (data.progress && data.values) {
        const Progress& f = *data.progress;
        const LevelInfo level = playerLevel(data.values->progress, f.playerXp);
        const float width = std::round(430.0f * m);
        const float padding = std::round(22.0f * m);
        const float lineH = std::round(s.fontSize * 1.28f);
        const float accountH = profileCardHeight(m);
        const float accountGap = std::round(10.0f * m);
        const ImVec2 ka(screen.x - left - width, std::round(0.115f * screen.y));
        const ImVec2 kb(ka.x + width, ka.y + accountH);
        // Player profile (30.11.2026): profile card with picture and banner instead of the narrow account bar.
        // Clicking opens the profile page. Offline, the LOG IN button also sits on the card (logging in should not
        // be hidden); account settings are reachable online via the profile page.
        const float buttonW = std::round(118.0f * m);
        const float buttonH = std::round(30.0f * m);
        ImGui::BeginDisabled(locked);
        bool loginClicked = false;
        if (!data.online) {
            ImGui::SetCursorScreenPos(ImVec2(kb.x - buttonW - std::round(10.0f * m), ka.y + std::round(10.0f * m)));
            d->ChannelsSplit(2);
            d->ChannelsSetCurrent(1); // the button sits above the card
            loginClicked = styleButton(T("account.log_in", "LOG IN"), ImVec2(buttonW, buttonH), true);
            d->ChannelsSetCurrent(0);
        }
        const bool buttonHovered = !data.online && ImGui::IsItemHovered();
        ImGui::SetCursorScreenPos(ka);
        ImGui::SetNextItemAllowOverlap();
        const bool cardClicked = menuHotspot("##profile_card", ImVec2(width, accountH)) && !buttonHovered;
        const bool cardHovered = ImGui::IsItemHovered() && !buttonHovered;
        const float cardT = styleSmooth(ImGui::GetItemID(), cardHovered ? 1.0f : 0.0f);
        ProfileCard card;
        card.values = data.values;
        if (data.appearance) card.appearance = *data.appearance;
        card.textures = data.profileTextures;
        card.name = data.online ? data.accountName : std::string(T("profile.player", "Player"));
        card.status = data.online ? T("account.online", "Online") : T("account.offline_save", "Offline Save");
        card.statusGood = data.online;
        card.level = level.level;
        card.rightMargin = data.online ? 0.0f : buttonW + std::round(10.0f * m);
        drawProfileCard(d, ka, kb, card, cardT);
        if (!data.online) d->ChannelsMerge();
        if (cardHovered) ImGui::SetTooltip("%s", T("profile.open_profile_picture_banner_skin", "Open profile: picture, banner, skin and accessories"));
        ImGui::EndDisabled();
        if (loginClicked) action = MenuAction::Account;
        else if (cardClicked) action = MenuAction::Profile;

        const int challenges = static_cast<int>(std::min<std::size_t>(f.daily.size(), 4));
        const float height = padding * 2.0f + 96.0f * m + (challenges > 0 ? 50.0f * m + static_cast<float>(challenges) * (lineH + 16.0f * m) : 0.0f) +
                             (f.stats.bestWave > 0 ? lineH + 8.0f * m : 0.0f);
        const ImVec2 a(screen.x - left - width, kb.y + accountGap);
        const ImVec2 b(a.x + width, a.y + height);
        stylePanel(d, a, b, 0.86f);
        float x = a.x + padding + 4.0f * m, y = a.y + padding;
        const float innerW = width - 2.0f * padding - 4.0f * m;

        d->AddText(s.regular, menuTextSize(TextRole::Small), ImVec2(x, y), styleColor(s.muted), T("main_menu.player_level", "PLAYER LEVEL"));
        const std::string levelText = std::to_string(level.level);
        d->AddText(s.bold, std::round(54.0f * m), ImVec2(x, y + 16.0f * m), styleColor(s.accent), levelText.c_str());
        const std::string xpText = level.maxed ? std::string(T("common.max_level", "max level"))
                                               : withThousandsDots(level.xpInLevel) + " / " + withThousandsDots(level.xpForLevel) + " XP";
        const ImVec2 xpSize = s.regular->CalcTextSizeA(menuTextSize(TextRole::Small), 10000.0f, 0.0f, xpText.c_str());
        d->AddText(s.regular, menuTextSize(TextRole::Small), ImVec2(x + innerW - xpSize.x, y + 46.0f * m), styleColor(s.text), xpText.c_str());
        const float ratio = level.maxed || level.xpForLevel <= 0
                                ? 1.0f
                                : static_cast<float>(level.xpInLevel) / static_cast<float>(level.xpForLevel);
        bar(d, ImVec2(x, y + 78.0f * m), innerW, std::round(7.0f * m), ratio, s.accent);
        y += 96.0f * m;

        if (f.stats.bestWave > 0) {
            const std::string best = Tf("main_menu.best_wave_kills", "Best wave {0}   ·   {1} Kills",
                                        {std::to_string(f.stats.bestWave), withThousandsDots(f.stats.kills)});
            d->AddText(s.regular, menuTextSize(TextRole::Small), ImVec2(x, y + 4.0f * m), styleColor(s.muted), best.c_str());
            y += lineH + 8.0f * m;
        }

        if (challenges > 0) {
            y += 14.0f * m;
            d->AddLine(ImVec2(x, y), ImVec2(x + innerW, y), styleColor(s.line));
            y += 12.0f * m;
            d->AddText(s.regular, menuTextSize(TextRole::Small), ImVec2(x, y), styleColor(s.muted), T("main_menu.today_s_challenges", "TODAY'S CHALLENGES"));
            y += 24.0f * m;
            for (int i = 0; i < challenges; ++i) {
                const ChallengeState& ch = f.daily[static_cast<std::size_t>(i)];
                const float boxSize = std::round(0.78f * s.fontSize);
                checkbox(d, ImVec2(x, y + 0.5f * (lineH - boxSize)), boxSize, ch.completed);
                const std::string text = Tw(challengeText(ch, *data.values));
                const std::string status = ch.completed ? std::string(T("common.done", "done"))
                                                        : std::to_string(ch.progress) + " / " + std::to_string(ch.templateData.target);
                const ImVec2 statusSize = s.regular->CalcTextSizeA(menuTextSize(TextRole::Small), 10000.0f, 0.0f, status.c_str());
                const float textX = x + boxSize + 10.0f * m;
                ImGui::PushClipRect(ImVec2(textX, y), ImVec2(x + innerW - statusSize.x - 10.0f * m, y + lineH), true);
                d->AddText(s.regular, menuTextSize(TextRole::Body), ImVec2(textX, y + 0.5f * (lineH - menuTextSize(TextRole::Body))),
                           styleColor(ch.completed ? s.muted : s.text), text.c_str());
                ImGui::PopClipRect();
                d->AddText(s.regular, menuTextSize(TextRole::Small), ImVec2(x + innerW - statusSize.x, y + 0.5f * (lineH - menuTextSize(TextRole::Small))),
                           styleColor(ch.completed ? s.good : s.muted), status.c_str());
                const float chRatio =
                    ch.completed ? 1.0f : static_cast<float>(ch.progress) / static_cast<float>(std::max(ch.templateData.target, 1));
                bar(d, ImVec2(textX, y + lineH + 2.0f * m), innerW - boxSize - 10.0f * m, std::round(3.0f * m), chRatio,
                    ch.completed ? s.good : s.accent);
                y += lineH + 16.0f * m;
            }
        }
    }

    // --- Bottom right: the rotating weapon in the viewport --------------------------
    if (!data.weapon.empty()) {
        const std::string weaponLabel = Tw(data.weapon);
        const float big = std::round(34.0f * m);
        const ImVec2 size = s.bold->CalcTextSizeA(big, 10000.0f, 0.0f, weaponLabel.c_str());
        const float x = screen.x - left - size.x;
        const float y = screen.y - std::round(0.105f * screen.y) - big;
        d->AddText(s.bold, big, ImVec2(x, y), styleColor(s.text), weaponLabel.c_str());
        const std::string sub = data.weaponLevel > 0
                                    ? Tf("main_menu.your_weapon_weapon_level", "YOUR WEAPON   ·   WEAPON LEVEL {0}", {std::to_string(data.weaponLevel)})
                                    : std::string(T("main_menu.your_weapon", "YOUR WEAPON"));
        const ImVec2 subSize = s.regular->CalcTextSizeA(menuTextSize(TextRole::Small), 10000.0f, 0.0f, sub.c_str());
        d->AddText(s.regular, menuTextSize(TextRole::Small), ImVec2(screen.x - left - subSize.x, y - 22.0f * m), styleColor(s.muted),
                   sub.c_str());
        d->AddRectFilled(ImVec2(screen.x - left - 44.0f * m, y + big + 8.0f * m),
                         ImVec2(screen.x - left, y + big + 8.0f * m + std::round(3.0f * m)), styleColor(s.accent));
    }

    // --- Bottom left: version + manual update check button (only in friend package) ------
    if (!data.versionText.empty()) {
        const float verFontSize = menuTextSize(TextRole::Small);
        const float verY = screen.y - std::round(0.052f * screen.y);
        d->AddText(s.regular, verFontSize, ImVec2(left, verY), styleColor(s.muted, 0.8f), data.versionText.c_str());
        if (upd.isPackage && !upd.downloading) {
            const ImVec2 verSize = s.regular->CalcTextSizeA(verFontSize, 10000.0f, 0.0f, data.versionText.c_str());
            const float btnX = left + verSize.x + 18.0f * m;
            const float btnH = std::round(30.0f * m);
            const float btnY = verY + 0.5f * (verFontSize - btnH);
            const char* btnLabel = upd.checking ? T("startup.checking", "Checking …")
                                                : T("startup.check_for_updates", "Check for updates");
            const ImVec2 lblSize = s.bold->CalcTextSizeA(s.fontSize, 10000.0f, 0.0f, btnLabel);
            const float btnW = std::max(std::round(168.0f * m), lblSize.x + 28.0f * m);
            ImGui::BeginDisabled(locked || upd.checking);
            ImGui::SetCursorScreenPos(ImVec2(btnX, btnY));
            if (styleButton(btnLabel, ImVec2(btnW, btnH), false) && !data.locked) {
                requestUpdateCheck(true);
            }
            ImGui::EndDisabled();
            if (!upd.checking && !upd.available && upd.hasChecked) {
                const char* infoTxt = upd.lastCheckOk ? T("startup.up_to_date", "Up to date")
                                                      : T("startup.server_unreachable", "Server unreachable");
                const ImVec4 infoCol = upd.lastCheckOk ? s.good : s.warning;
                d->AddText(s.regular, verFontSize, ImVec2(btnX + btnW + 12.0f * m, verY), styleColor(infoCol, 0.85f), infoTxt);
            }
        }
    }

    endMenuScreen();

    if (data.locked) return MenuAction::None;

    // --- Quit: ask for confirmation first ----------------------------------------------------
    if (action == MenuAction::Quit) {
        prompt_ = 1;
        action = MenuAction::None;
    } else if (!locked && !escConsumed && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        prompt_ = 1;
    } else if (prompt_ == 1) {
        const int answer = drawPrompt(T("main_menu.quit_game", "Quit game?"),
                                        T("main_menu.your_progress_has_been_saved", "Your progress has been saved."),
                                        T("common.quit", "Quit"), T("common.cancel", "Cancel"));
        if (answer != 0) prompt_ = 0;
        if (answer == 1) action = MenuAction::Quit;
    }
    return action;
}

// ---------------------------------------------------------------------------
// Pause menu (Esc in-game)
// ---------------------------------------------------------------------------
MenuAction Menu::drawPause(const PauseData& data) {
    MenuAction action = MenuAction::None;
    if (!ready_) return action;
    const Style& s = style();
    const float m = s.scale;

    const MenuScreen menuScreen = beginMenuScreen("##pause", 9.0f);
    const ImVec2 screen = menuScreen.size;
    ImDrawList* d = menuScreen.draw;
    const float fadeIn = menuScreen.fade;
    const ImU32 dark = IM_COL32(4, 6, 9, static_cast<int>(225.0f * fadeIn));
    const ImU32 half = IM_COL32(4, 6, 9, static_cast<int>(110.0f * fadeIn));
    d->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(screen.x, screen.y), dark, half, half, dark);

    const float left = std::round(0.062f * screen.x);
    const bool locked = prompt_ != 0;
    const float lineY = menuTitle(d, ImVec2(left, std::round(0.17f * screen.y)), std::round(76.0f * m), T("pause.paused", "PAUSED"));
    if (!data.location.empty()) {
        d->AddText(s.regular, std::round(21.0f * m), ImVec2(left, lineY + 14.0f * m), styleColor(s.muted), Tw(data.location).c_str());
    }

    ImGui::SetCursorScreenPos(ImVec2(left, std::round(lineY + 70.0f * m)));
    ImGui::BeginGroup();
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, std::round(2.0f * m)));
    ImGui::BeginDisabled(locked);
    const float width = std::round(520.0f * m);
    if (styleMenuRow(T("common.next", "RESUME"), T("pause.back_to_game_esc", "Back to game (Esc)"), width, true)) action = MenuAction::Resume;
    if (data.sandbox) {
        if (styleMenuRow(T("pause.sandbox_menu", "SANDBOX MENU"),
                         T("pause.set_waves_spawn_enemies_and", "Set waves, spawn enemies and refill gear (F4)"),
                         width)) {
            action = MenuAction::SandboxMenu;
        }
    }
    // Progression has been its own menu since 24.11.2026; in a match it can be reached from here.
    if (styleMenuRow(T("main_menu.progress", "PROGRESSION"),
                     T("pause.progress_hint", "Level, Challenges, Camo and Stats"), width)) {
        action = MenuAction::Progress;
    }
    if (styleMenuRow(T("main_menu.settings", "SETTINGS"),
                     T("main_menu.settings_hint", "Controls, Display and Audio"), width)) {
        action = MenuAction::Settings;
    }
    ImGui::Dummy(ImVec2(0.0f, 12.0f * m));
    const char* roundHint = data.coop
                                ? T("pause.disconnects_from_the_co_op", "Disconnects from the co-op server")
                                : (data.roundRunning
                                       ? T("pause.the_match_ends_now_and", "The match ends now and results are shown")
                                       : T("pause.leaves_the_match_and_returns", "Leaves the match and returns to the Main Menu"));
    if (styleMenuRow(T("pause.end_match", "END MATCH"), roundHint, width)) {
        if (data.roundRunning || data.coop) prompt_ = 3;
        else action = MenuAction::EndRound;
    }
    if (styleMenuRow(T("pause.quit_game", "QUIT GAME"), T("common.back_to_windows", "Back to Windows"), width)) prompt_ = 1;
    ImGui::EndDisabled();
    ImGui::PopStyleVar();
    ImGui::EndGroup();

    if (data.coop) {
        // Clear red notice (Ammar, 24.11.2026): in Co-op, pausing does not stop time.
        const char* notice = T("pause.co_op_the_match_keeps", "CO-OP: THE MATCH KEEPS GOING  ·  You can be hit while this menu is open.");
        const float fontSize = std::round(menuTextSize(TextRole::Body));
        const ImVec2 hm = s.bold->CalcTextSizeA(fontSize, 10000.0f, 0.0f, notice);
        const ImVec2 ha(left, std::round(0.085f * screen.y));
        d->AddRectFilled(ImVec2(ha.x - 12.0f * m, ha.y - 8.0f * m), ImVec2(ha.x + hm.x + 14.0f * m, ha.y + hm.y + 8.0f * m),
                         styleColor(ImVec4(0.42f, 0.07f, 0.06f, 0.92f)));
        d->AddRectFilled(ImVec2(ha.x - 12.0f * m, ha.y - 8.0f * m), ImVec2(ha.x - 12.0f * m + std::round(4.0f * m), ha.y + hm.y + 8.0f * m),
                         styleColor(s.bad));
        d->AddText(s.bold, fontSize, ha, styleColor(ImVec4(1.0f, 0.86f, 0.84f, 1.0f)), notice);
    }
    if (const BackgroundUpdateStatus upd = backgroundUpdateStatus(); upd.available) {
        const char* updNotice = T("startup.new_update_available_restart_after", "New update available – restart after the match");
        const float ug = std::round(menuTextSize(TextRole::Small));
        const float iconH = std::round(18.0f * m);
        const ImVec2 um = s.bold->CalcTextSizeA(ug, 10000.0f, 0.0f, updNotice);
        const float padX = std::round(12.0f * m);
        const float chipH = std::round(34.0f * m);
        const ImVec2 ua(left, screen.y - std::round(0.075f * screen.y));
        const ImVec2 ub(ua.x + padX * 2.0f + iconH + 8.0f * m + um.x + 4.0f * m, ua.y + chipH);
        d->AddRectFilled(ua, ub, IM_COL32(42, 22, 10, 220), 3.0f * m);
        d->AddRectFilled(ua, ImVec2(ua.x + std::round(4.0f * m), ub.y), IM_COL32(255, 172, 56, 255));
        d->AddRect(ua, ub, IM_COL32(255, 172, 56, 170), 3.0f * m);
        menuIconAt(d, "warning", ua.x + padX + 2.0f * m, ua.y + 0.5f * (chipH - iconH), iconH, IM_COL32(255, 204, 82, 255));
        d->AddText(s.bold, ug, ImVec2(ua.x + padX + 2.0f * m + iconH + 8.0f * m, ua.y + 0.5f * (chipH - ug)),
                   IM_COL32(255, 232, 188, 255), updNotice);
    }
    endMenuScreen();

    if (prompt_ != 0 && locked) {
        const char* savedText = data.roundRunning
                                    ? T("pause.the_current_match_ends_what", "The current match ends. What you've earned so far will be saved.")
                                    : T("pause.your_progress_has_been_saved", "Your progress has been saved.");
        int answer = 0;
        if (prompt_ == 1) {
            answer = drawPrompt(T("main_menu.quit_game", "Quit game?"), savedText, T("common.quit", "Quit"),
                                T("common.cancel", "Cancel"));
        } else {
            answer = drawPrompt(T("pause.end_match_2", "End match?"),
                                data.coop ? T("pause.you_are_leaving_the_co", "You are leaving the co-op match and disconnecting.")
                                          : T("pause.the_match_ends_now_and_2", "The match ends now and results are shown."),
                                T("pause.end_match_3", "End match"), T("common.cancel", "Cancel"));
        }
        if (answer == 1) {
            action = prompt_ == 1 ? MenuAction::Quit : MenuAction::EndRound;
        }
        if (answer != 0) prompt_ = 0;
    }
    return action;
}

// ---------------------------------------------------------------------------
// Sandbox experiment menu (F4 or from the pause menu) — 4-tab compact layout
// ---------------------------------------------------------------------------
void Menu::setSandboxTab(int tab) { sandboxTab_ = std::clamp(tab, 0, 3); }

SandboxResult Menu::drawSandbox(const SandboxData& data) {
    SandboxResult res;
    if (!ready_) return res;
    const Style& s = style();
    const float m = s.scale;
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float windowW = std::round(std::min(460.0f * m, vp->Size.x * 0.44f));
    const float margin = std::round(20.0f * m);
    const float padX = std::round(16.0f * m);
    const float padY = std::round(14.0f * m);
    const float gap = std::round(6.0f * m);

    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + margin, vp->Pos.y + std::round(22.0f * m)), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(windowW, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(padX, padY));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(gap, std::round(5.0f * m)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("##sandbox_menu", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysAutoResize);

    ImDrawList* d = ImGui::GetWindowDrawList();
    d->ChannelsSplit(2);
    d->ChannelsSetCurrent(1);

    const float innerW = windowW - 2.0f * padX;
    const float buttonH = std::round(31.0f * m);
    const float smallH = std::round(28.0f * m);
    const float halfW = std::floor(0.5f * (innerW - gap));
    ImFont* fNormal = s.regular ? s.regular : ImGui::GetFont();
    ImFont* fBold = s.bold ? s.bold : ImGui::GetFont();

    // --- Pinned Header ---
    {
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float iconH = std::round(20.0f * m);
        menuIconAt(d, "menu_sandbox", p.x, p.y + 2.0f * m, iconH, styleColor(s.accent));
        d->AddText(fBold, std::round(menuTextSize(TextRole::Heading)), ImVec2(p.x + iconH + 9.0f * m, p.y), styleColor(s.text),
                   T("sandbox.sandbox", "SANDBOX"));
        const char* closeHint = T("sandbox.f4_esc", "F4 / Esc");
        const float hg = menuTextSize(TextRole::Caption);
        const ImVec2 hm = fNormal->CalcTextSizeA(hg, 10000.0f, 0.0f, closeHint);
        d->AddText(fNormal, hg, ImVec2(p.x + innerW - hm.x, p.y + 4.0f * m), styleColor(s.muted), closeHint);
        const float lineY = p.y + std::round(s.fontSize * 1.30f) + 3.0f * m;
        d->AddRectFilled(ImVec2(p.x, lineY), ImVec2(p.x + 64.0f * m, lineY + std::round(2.5f * m)), styleColor(s.accent));
        ImGui::Dummy(ImVec2(innerW, std::round(s.fontSize * 1.30f) + 8.0f * m));
    }

    // --- Pinned Live Status Line ---
    {
        std::string phaseText;
        if (data.wavesPaused) phaseText = T("sandbox.waves_stopped", "Waves stopped");
        else if (data.phase == WavePhase::Prep) phaseText = T("sandbox.preparation", "Preparation");
        else if (data.phase == WavePhase::Break) phaseText = T("sandbox.wave_break", "Wave Break");
        else if (data.phase == WavePhase::Combat) phaseText = T("sandbox.combat", "Combat");
        else phaseText = T("sandbox.inactive", "Inactive");
        const std::string status = Tf("sandbox.wave_enemies_active", "Wave {0}  ·  {1}  ·  {2} enemies active",
                                      {std::to_string(data.currentWave), phaseText, std::to_string(data.enemiesAlive)});
        ImGui::PushFont(fNormal, menuTextSize(TextRole::Small));
        ImGui::TextColored(data.wavesPaused ? s.warning : s.muted, "%s", status.c_str());
        ImGui::PopFont();
        ImGui::Dummy(ImVec2(0.0f, 2.0f * m));
    }

    // --- Pinned 4-Tab Bar (Waves | Enemies | Player | Overdrive or Fortress) ---
    sandboxTab_ = std::clamp(sandboxTab_, 0, 3);
    {
        struct TabLabel {
            const char* key;
            const char* fallback;
        };
        const TabLabel TABS[4] = {
            {"sandbox.tab_waves", "Waves"},
            {"sandbox.tab_enemies", "Enemies"},
            {"sandbox.tab_player", "Player"},
            data.fortressMode ? TabLabel{"sandbox.tab_fortress", "Fortress"}
                              : TabLabel{"sandbox.tab_overdrive", "Overdrive"},
        };
        const float tabGap = std::round(4.0f * m);
        const float tabH = std::round(32.0f * m);
        const float tabW = std::floor((innerW - 3.0f * tabGap) / 4.0f);
        const float tabFont = menuTextSize(TextRole::Small);
        for (int tIdx = 0; tIdx < 4; ++tIdx) {
            if (tIdx > 0) ImGui::SameLine(0.0f, tabGap);
            const float w = (tIdx == 3) ? (innerW - 3.0f * (tabW + tabGap)) : tabW;
            const ImVec2 a = ImGui::GetCursorScreenPos();
            const ImVec2 b(a.x + w, a.y + tabH);
            const std::string id = std::string("##sk_tab_") + std::to_string(tIdx);
            const bool clicked = menuHotspot(id.c_str(), ImVec2(w, tabH));
            const bool active = sandboxTab_ == tIdx;
            const bool hovered = ImGui::IsItemHovered();
            const float anim = styleSmooth(ImGui::GetItemID(), active ? 1.0f : (hovered ? 0.45f : 0.0f));
            const ImVec4 bg = active
                                  ? ImVec4(s.surface.x + (s.accent.x - s.surface.x) * 0.20f,
                                           s.surface.y + (s.accent.y - s.surface.y) * 0.20f,
                                           s.surface.z + (s.accent.z - s.surface.z) * 0.20f, 0.96f)
                                  : ImVec4(s.surface.x, s.surface.y, s.surface.z, 0.62f + 0.28f * anim);
            d->AddRectFilled(a, b, styleColor(bg));
            d->AddRect(a, b, styleColor(active ? s.accent : s.line, active ? 0.85f : 0.50f + 0.25f * anim));
            if (anim > 0.01f) {
                d->AddRectFilled(ImVec2(a.x, b.y - std::round(3.0f * m)), b,
                                 styleColor(s.accent, active ? 1.0f : 0.55f * anim));
            }
            const char* label = T(TABS[tIdx].key, TABS[tIdx].fallback);
            ImFont* tf = active ? fBold : fNormal;
            const ImVec2 tm = tf->CalcTextSizeA(tabFont, 10000.0f, 0.0f, label);
            d->AddText(tf, tabFont, ImVec2(std::round(a.x + 0.5f * (w - tm.x)), std::round(a.y + 0.5f * (tabH - tm.y) - 1.0f * m)),
                       styleColor(active ? s.text : (hovered ? s.text : s.muted)), label);
            if (clicked) sandboxTab_ = tIdx;
        }
        const ImVec2 p = ImGui::GetCursorScreenPos();
        d->AddLine(ImVec2(p.x, p.y + 2.0f * m), ImVec2(p.x + innerW, p.y + 2.0f * m), styleColor(s.line, 0.65f));
        ImGui::Dummy(ImVec2(0.0f, 6.0f * m));
    }

    auto subHeader = [&](const char* title, bool topDivider) {
        if (topDivider) {
            ImGui::Dummy(ImVec2(0.0f, 2.0f * m));
            const ImVec2 p = ImGui::GetCursorScreenPos();
            d->AddLine(ImVec2(p.x, p.y), ImVec2(p.x + innerW, p.y), styleColor(s.line, 0.55f));
            ImGui::Dummy(ImVec2(0.0f, 4.0f * m));
        }
        styleBold(title, 0.80f, &s.muted);
        ImGui::Dummy(ImVec2(0.0f, 1.0f * m));
    };

    // =========================================================================
    // Tab 0: WAVES
    // =========================================================================
    if (sandboxTab_ == 0) {
        subHeader(T("sandbox.wave_control", "WAVE CONTROL"), false);
        sandboxWave_ = std::clamp(sandboxWave_, 1, 99);
        const float stepW = std::round(44.0f * m);
        const float centerW = innerW - 2.0f * stepW - 2.0f * gap;
        if (styleButton("-##sk_w_minus", ImVec2(stepW, buttonH))) sandboxWave_ = std::max(1, sandboxWave_ - 1);
        ImGui::SameLine(0.0f, gap);
        {
            const ImVec2 a = ImGui::GetCursorScreenPos();
            const ImVec2 b(a.x + centerW, a.y + buttonH);
            d->AddRectFilled(a, b, styleColor(s.surface, 0.88f));
            d->AddRect(a, b, styleColor(s.line, 0.75f));
            const std::string label = Tf("sandbox.wave", "Wave {0}", {std::to_string(sandboxWave_)});
            const float fontSize = menuTextSize(TextRole::Body);
            const ImVec2 tm = fBold->CalcTextSizeA(fontSize, 10000.0f, 0.0f, label.c_str());
            d->AddText(fBold, fontSize,
                       ImVec2(std::round(a.x + 0.5f * (centerW - tm.x)), std::round(a.y + 0.5f * (buttonH - tm.y))),
                       styleColor(s.text), label.c_str());
            ImGui::Dummy(ImVec2(centerW, buttonH));
        }
        ImGui::SameLine(0.0f, gap);
        if (styleButton("+##sk_w_plus", ImVec2(stepW, buttonH))) sandboxWave_ = std::min(99, sandboxWave_ + 1);

        // Quick-select waves: 1, 5, 10, 15, 20
        static const int QUICK_WAVES[] = {1, 5, 10, 15, 20};
        const float quickW = std::floor((innerW - 4.0f * gap) / 5.0f);
        for (int i = 0; i < 5; ++i) {
            if (i > 0) ImGui::SameLine(0.0f, gap);
            const float qw = (i == 4) ? (innerW - 4.0f * (quickW + gap)) : quickW;
            const std::string lbl = std::to_string(QUICK_WAVES[i]) + "##sk_q" + std::to_string(QUICK_WAVES[i]);
            if (styleButton(lbl.c_str(), ImVec2(qw, std::round(26.0f * m)), sandboxWave_ == QUICK_WAVES[i])) {
                sandboxWave_ = QUICK_WAVES[i];
            }
        }

        ImGui::Dummy(ImVec2(0.0f, 2.0f * m));
        const std::string startText = Tf("sandbox.start_wave", "Start wave {0}", {std::to_string(sandboxWave_)});
        if (styleButton(startText.c_str(), ImVec2(halfW, buttonH), true)) res.startWave = sandboxWave_;
        ImGui::SameLine(0.0f, gap);
        if (styleButton(T("sandbox.next_wave", "Next Wave"), ImVec2(halfW, buttonH))) res.nextWave = true;

        const char* pauseLabel = data.wavesPaused ? T("sandbox.resume_waves", "Resume waves")
                                                  : T("sandbox.stop_waves", "Stop waves");
        if (styleButton(pauseLabel, ImVec2(innerW, buttonH), data.wavesPaused)) res.toggleWavesPause = true;
    }

    // =========================================================================
    // Tab 1: ENEMIES (1x / 3x / 5x selector + 2-column grid + Remove All)
    // =========================================================================
    else if (sandboxTab_ == 1) {
        if (sandboxSpawnCount_ != 1 && sandboxSpawnCount_ != 3 && sandboxSpawnCount_ != 5) sandboxSpawnCount_ = 1;

        // Spawn count pill bar at top of tab
        {
            const float pillH = std::round(26.0f * m);
            const float pillW = std::round(50.0f * m);
            const float pillGap = std::round(4.0f * m);
            const float pillsTotalW = 3.0f * pillW + 2.0f * pillGap;
            const ImVec2 rowStart = ImGui::GetCursorScreenPos();
            const char* countLabel = T("sandbox.spawn_count", "Spawn count");
            const float lblFont = menuTextSize(TextRole::Small);
            d->AddText(fBold, lblFont, ImVec2(rowStart.x, std::round(rowStart.y + 0.5f * (pillH - lblFont))),
                       styleColor(s.muted), countLabel);

            static const int COUNTS[3] = {1, 3, 5};
            const float startX = rowStart.x + innerW - pillsTotalW;
            for (int c = 0; c < 3; ++c) {
                ImGui::SetCursorScreenPos(ImVec2(startX + static_cast<float>(c) * (pillW + pillGap), rowStart.y));
                const bool active = sandboxSpawnCount_ == COUNTS[c];
                const std::string lbl = std::to_string(COUNTS[c]) + "x##sk_cnt_" + std::to_string(COUNTS[c]);
                if (styleButton(lbl.c_str(), ImVec2(pillW, pillH), active)) {
                    sandboxSpawnCount_ = COUNTS[c];
                }
            }
            ImGui::SetCursorScreenPos(ImVec2(rowStart.x, rowStart.y + pillH + std::round(5.0f * m)));
        }

        // Clean EnemyButton table (adding a new enemy type like K9 Dog is a 1-line entry here)
        struct EnemyButton {
            EnemyType type;
            const char* symbol;
            const char* key;
            const char* fallback;
        };
        static const EnemyButton TYPES[ENEMY_TYPE_COUNT] = {
            {EnemyType::Soldier, "enemy_soldier", "sandbox.mercenary", "Mercenary"},
            {EnemyType::Rusher, "enemy_rusher", "sandbox.rusher", "Rusher"},
            {EnemyType::Armored, "enemy_heavy", "sandbox.heavy", "Heavy"},
            {EnemyType::Juggernaut, "enemy_juggernaut", "sandbox.juggernaut", "Juggernaut"},
            {EnemyType::Infiltrator, "enemy_infiltrator", "sandbox.infiltrator", "Infiltrator"},
            {EnemyType::Grenadier, "enemy_grenadier", "sandbox.grenadier", "Grenadier"},
            {EnemyType::Sniper, "enemy_sniper", "sandbox.sniper", "Sniper"},
            {EnemyType::Bomber, "enemy_bomber", "sandbox.bomber", "Bomber"},
            {EnemyType::Shieldbearer, "enemy_shieldbearer", "sandbox.shieldbearer", "Shieldbearer"},
            {EnemyType::Pyro, "enemy_pyro", "sandbox.pyro", "Pyro"},
            {EnemyType::Phantom, "enemy_phantom", "sandbox.phantom", "Phantom"},
            {EnemyType::Technician, "enemy_technician", "sandbox.technician", "Technician"},
            {EnemyType::K9, "enemy_k9", "sandbox.k9", "K9 Dog"},
            {EnemyType::CommanderVex, "enemy_vex", "vex.commander_vex_boss", "Commander VEX (Boss)"},
        };
        static_assert(std::size(TYPES) == ENEMY_TYPE_COUNT, "Sandbox enemy list incomplete");

        const float rowH = std::round(29.0f * m);
        const float symH = std::round(17.0f * m);
        int gridCol = 0;
        for (int i = 0; i < ENEMY_TYPE_COUNT; ++i) {
            const EnemyButton& eb = TYPES[i];
            const bool isFinal = isFinalBoss(eb.type);
            const bool isBoss = isBossEnemy(eb.type);
            if (!isFinal && gridCol == 1) ImGui::SameLine(0.0f, gap);
            const float btnW = isFinal ? innerW : halfW;
            const float btnH = isFinal ? std::round(33.0f * m) : rowH;
            const float iconH = isFinal ? std::round(19.0f * m) : symH;
            const ImVec2 a = ImGui::GetCursorScreenPos();
            const ImVec2 b(a.x + btnW, a.y + btnH);
            const std::string id = std::string("##sk_sp_") + std::to_string(i);
            const bool clicked = menuHotspot(id.c_str(), ImVec2(btnW, btnH));
            const bool hovered = ImGui::IsItemHovered();
            const float t = styleSmooth(ImGui::GetItemID(), hovered ? 1.0f : 0.0f);
            if (isFinal) {
                const ImVec4 vexRed(0.95f, 0.28f, 0.22f, 1.0f);
                d->AddRectFilled(a, b, styleColor(ImVec4(0.24f, 0.08f, 0.09f, 0.86f + 0.14f * t)));
                d->AddRectFilled(a, ImVec2(a.x + std::max(3.5f, 4.0f * m), b.y), styleColor(vexRed, 0.85f + 0.15f * t));
                d->AddRect(a, b, styleColor(hovered ? s.accentLight : vexRed, 0.72f + 0.28f * t));
                menuIconAt(d, eb.symbol, a.x + 12.0f * m, a.y + 0.5f * (btnH - iconH), iconH,
                           styleColor(hovered ? s.accentLight : vexRed));
                const char* name = T(eb.key, eb.fallback);
                const float fontSize = menuTextSize(TextRole::Body);
                d->AddText(fBold, fontSize,
                           ImVec2(a.x + 12.0f * m + iconH + 10.0f * m, std::round(a.y + 0.5f * (btnH - fontSize))),
                           styleColor(hovered ? s.accentLight : ImVec4(1.0f, 0.90f, 0.86f, 1.0f)), name);
                gridCol = 0;
            } else {
                d->AddRectFilled(a, b, styleColor(s.surface, 0.85f + 0.15f * t));
                if (isBoss) {
                    d->AddRectFilled(a, ImVec2(a.x + std::max(2.5f, 3.0f * m), b.y),
                                     styleColor(s.accent, 0.78f + 0.22f * t));
                }
                d->AddRect(a, b,
                           styleColor(hovered ? s.accent : (isBoss ? s.accent : s.line),
                                      (hovered ? 1.0f : (isBoss ? 0.55f : 0.65f)) + 0.35f * t));
                menuIconAt(d, eb.symbol, a.x + 9.0f * m, a.y + 0.5f * (btnH - iconH), iconH,
                           styleColor(hovered ? s.accentLight : (isBoss ? s.accent : s.text)));
                const char* name = T(eb.key, eb.fallback);
                const float fontSize = menuTextSize(TextRole::Small);
                d->AddText(fNormal, fontSize,
                           ImVec2(a.x + 9.0f * m + iconH + 7.0f * m, std::round(a.y + 0.5f * (btnH - fontSize))),
                           styleColor(hovered ? s.accentLight : s.text), name);
                if (sandboxSpawnCount_ > 1) {
                    const std::string badge = std::to_string(sandboxSpawnCount_) + "x";
                    const float badgeSize = menuTextSize(TextRole::Caption);
                    const ImVec2 bm = fBold->CalcTextSizeA(badgeSize, 10000.0f, 0.0f, badge.c_str());
                    d->AddText(fBold, badgeSize,
                               ImVec2(b.x - bm.x - 8.0f * m, std::round(a.y + 0.5f * (btnH - badgeSize))),
                               styleColor(hovered ? s.accentLight : s.accent, 0.9f), badge.c_str());
                }
                gridCol = 1 - gridCol;
            }
            if (clicked) {
                res.spawnEnemy = static_cast<int>(eb.type);
                res.spawnCount = isFinal ? 1 : sandboxSpawnCount_;
            }
        }

        ImGui::Dummy(ImVec2(0.0f, 3.0f * m));
        // Remove all enemies (red tinted)
        {
            const ImVec2 a = ImGui::GetCursorScreenPos();
            const ImVec2 b(a.x + innerW, a.y + buttonH);
            const bool clicked = menuHotspot("##sk_clear", ImVec2(innerW, buttonH));
            const bool hovered = ImGui::IsItemHovered();
            const float t = styleSmooth(ImGui::GetItemID(), hovered ? 1.0f : 0.0f);
            d->AddRectFilled(a, b, styleColor(ImVec4(0.36f, 0.09f, 0.08f, 0.72f + 0.23f * t)));
            d->AddRect(a, b, styleColor(s.bad, 0.65f + 0.35f * t));
            const char* lbl = T("sandbox.remove_all_enemies", "Remove all enemies");
            const float fontSize = menuTextSize(TextRole::Small);
            const ImVec2 tm = fBold->CalcTextSizeA(fontSize, 10000.0f, 0.0f, lbl);
            d->AddText(fBold, fontSize,
                       ImVec2(std::round(a.x + 0.5f * (innerW - tm.x)), std::round(a.y + 0.5f * (buttonH - tm.y))),
                       styleColor(ImVec4(1.0f, 0.86f, 0.84f, 1.0f)), lbl);
            if (clicked) res.clearAllEnemies = true;
        }
    }

    // =========================================================================
    // Tab 2: PLAYER (Godmode, Heal & Plates, Ammo & Grenades, Killstreaks, Workbench)
    // =========================================================================
    else if (sandboxTab_ == 2) {
        subHeader(T("sandbox.player_gear", "PLAYER & GEAR"), false);
        const std::string godLabel =
            data.invulnerable ? std::string(T("sandbox.invulnerability_godmode_on", "Invulnerability (Godmode): ON"))
                              : std::string(T("sandbox.invulnerability_godmode_off", "Invulnerability (Godmode): OFF"));
        if (styleButton(godLabel.c_str(), ImVec2(innerW, buttonH), data.invulnerable)) res.toggleInvulnerable = true;

        if (styleButton(T("sandbox.heal_plates", "Heal & Plates"), ImVec2(halfW, buttonH))) res.healAndPlates = true;
        ImGui::SameLine(0.0f, gap);
        if (styleButton(T("sandbox.ammo_grenades", "Ammo & Grenades"), ImVec2(halfW, buttonH))) {
            res.ammoAndGrenades = true;
        }
        if (!data.fortressMode) {
            if (styleButton(T("sandbox.all_killstreaks", "All Killstreaks"), ImVec2(innerW, buttonH))) {
                res.allKillstreaks = true;
            }
        }

        ImGui::Dummy(ImVec2(0.0f, 4.0f * m));
        const ImVec2 p = ImGui::GetCursorScreenPos();
        d->AddLine(ImVec2(p.x, p.y), ImVec2(p.x + innerW, p.y), styleColor(s.line, 0.55f));
        ImGui::Dummy(ImVec2(0.0f, 5.0f * m));
        if (styleButton(T("sandbox.open_workbench_b", "Open Workbench (B)"), ImVec2(innerW, buttonH))) {
            res.openWorkbench = true;
        }
    }

    // =========================================================================
    // Tab 3: FORTRESS (in Operation Fortress) or OVERDRIVE (in Classic Waves)
    // =========================================================================
    else if (data.fortressMode) {
        subHeader(T("sandbox.operation_fortress", "OPERATION FORTRESS"), false);
        {
            const std::string fStatus = Tf("sandbox.fortress_status", "Cash: ${0}  ·  Sectors: {1}/4",
                                           {formatThousands(data.fortressCash),
                                            std::to_string(data.fortressSectorsUnlocked)});
            ImGui::PushFont(fNormal, menuTextSize(TextRole::Small));
            ImGui::TextColored(s.muted, "%s", fStatus.c_str());
            ImGui::PopFont();
            ImGui::Dummy(ImVec2(0.0f, 2.0f * m));
        }
        if (styleButton((std::string(T("sandbox.fortress_add_cash", "+$5,000 Cash")) + "##sk_ft_cash").c_str(),
                        ImVec2(halfW, buttonH))) {
            res.fortressAddCash = true;
        }
        ImGui::SameLine(0.0f, gap);
        const bool allSectorsOpen = data.fortressSectorsUnlocked >= FORTRESS_SECTOR_COUNT;
        if (styleButton((std::string(T("sandbox.fortress_open_sectors", "Open All Sectors")) + "##sk_ft_sectors").c_str(),
                        ImVec2(halfW, buttonH), allSectorsOpen)) {
            res.fortressUnlockAllSectors = true;
        }
        const std::string repairLbl =
            data.fortressDamagedPads > 0
                ? Tf("sandbox.fortress_repair_all_count", "Repair All Structures ({0} damaged)",
                     {std::to_string(data.fortressDamagedPads)})
                : std::string(T("sandbox.fortress_repair_all", "Repair All Structures"));
        if (styleButton((repairLbl + "##sk_ft_repair").c_str(), ImVec2(innerW, buttonH))) {
            res.fortressRepairAllPads = true;
        }
        const std::string baseLbl = data.fortressBaseInvulnerable
                                        ? T("sandbox.fortress_base_invulnerable_on", "Invulnerable Base: ON")
                                        : T("sandbox.fortress_base_invulnerable_off", "Invulnerable Base: OFF");
        if (styleButton((baseLbl + "##sk_ft_base_inv").c_str(), ImVec2(innerW, buttonH), data.fortressBaseInvulnerable)) {
            res.fortressToggleBaseInvulnerable = true;
        }
        ImGui::Dummy(ImVec2(0.0f, 2.0f * m));
        ImGui::PushFont(fNormal, menuTextSize(TextRole::Caption));
        ImGui::TextColored(s.muted, "%s",
                           T("sandbox.fortress_shop_hint", "Tip: Press [N] anytime to open the Fortress Shop & Base-Command HQ."));
        ImGui::PopFont();
    } else {
        // 1) State & Mutators
        subHeader(T("sandbox.overdrive_state_mutators", "STATE & MUTATORS"), false);
        const std::string odLabel = data.overdriveActive ? std::string(T("sandbox.overdrive_on", "Overdrive: ON"))
                                                         : std::string(T("sandbox.overdrive_off", "Overdrive: OFF"));
        if (styleButton((odLabel + "##sk_od_toggle").c_str(), ImVec2(halfW, smallH), data.overdriveActive)) {
            res.toggleOverdrive = true;
        }
        ImGui::SameLine(0.0f, gap);
        if (styleButton((std::string(T("sandbox.overdrive_reset", "Reset Overdrive")) + "##sk_od_reset").c_str(),
                        ImVec2(halfW, smallH))) {
            res.resetOverdrive = true;
        }

        const std::string m1Label =
            Tf("sandbox.overdrive_mutator_1", "Mutator 1: {0}", {chaosMutatorName(data.overdriveMutator1)});
        const std::string m2Label =
            Tf("sandbox.overdrive_mutator_2", "Mutator 2: {0}", {chaosMutatorName(data.overdriveMutator2)});
        if (styleButton((m1Label + "##sk_od_m1").c_str(), ImVec2(halfW, smallH),
                        data.overdriveMutator1 != ChaosMutator::None)) {
            res.cycleMutator1 = true;
        }
        ImGui::SameLine(0.0f, gap);
        if (styleButton((m2Label + "##sk_od_m2").c_str(), ImVec2(halfW, smallH),
                        data.overdriveMutator2 != ChaosMutator::None)) {
            res.cycleMutator2 = true;
        }

        // 2) Events & Upgrades
        subHeader(T("sandbox.overdrive_events_upgrades", "EVENTS & UPGRADES"), true);
        const std::string evLabel =
            Tf("sandbox.overdrive_mid_event", "Event: {0}", {midWaveEventName(data.overdriveMidEvent)});
        const std::string upgLabel =
            Tf("sandbox.overdrive_grant_upgrade", "Grant Upgrade ({0})", {std::to_string(data.overdriveUpgradeTiers)});
        if (styleButton((evLabel + "##sk_od_ev").c_str(), ImVec2(halfW, smallH),
                        data.overdriveMidEvent != MidWaveEvent::None)) {
            res.cycleMidEvent = true;
        }
        ImGui::SameLine(0.0f, gap);
        if (styleButton((upgLabel + "##sk_od_upg").c_str(), ImVec2(halfW, smallH), data.overdriveUpgradeTiers > 0)) {
            res.grantNextUpgrade = true;
        }

        if (styleButton((std::string(T("sandbox.overdrive_upgrade_draft", "Open Upgrade Draft")) + "##sk_od_draft").c_str(),
                        ImVec2(halfW, smallH))) {
            res.triggerUpgradeDraft = true;
        }
        ImGui::SameLine(0.0f, gap);
        if (styleButton((std::string(T("sandbox.overdrive_evac_vote", "Trigger Vote (W7)")) + "##sk_od_vote").c_str(),
                        ImVec2(halfW, smallH))) {
            res.triggerEvacVote = true;
        }
        if (styleButton((std::string(T("sandbox.overdrive_start_evac", "Start Evacuation")) + "##sk_od_evac").c_str(),
                        ImVec2(innerW, smallH))) {
            res.startEvac = true;
        }

        // 3) Crates & Modes
        subHeader(T("sandbox.overdrive_crates_modes", "CRATES & MODES"), true);
        if (styleButton((std::string(T("sandbox.overdrive_crate_spawn", "Mystery Crate")) + "##sk_od_crate").c_str(),
                        ImVec2(halfW, smallH))) {
            res.spawnMysteryCrate = true;
            res.spawnMysteryForce = 0;
        }
        ImGui::SameLine(0.0f, gap);
        if (styleButton((std::string(T("sandbox.overdrive_crate_treat", "Crate (Treat)")) + "##sk_od_treat").c_str(),
                        ImVec2(halfW, smallH))) {
            res.spawnMysteryCrate = true;
            res.spawnMysteryForce = 1;
        }

        if (styleButton((std::string(T("sandbox.overdrive_crate_trick", "Crate (Trick)")) + "##sk_od_trick").c_str(),
                        ImVec2(halfW, smallH))) {
            res.spawnMysteryCrate = true;
            res.spawnMysteryForce = 2;
        }
        ImGui::SameLine(0.0f, gap);
        if (styleButton((std::string(T("sandbox.overdrive_start_duel", "Start 30s Duel")) + "##sk_od_duel").c_str(),
                        ImVec2(halfW, smallH))) {
            res.startDuel = true;
        }

        if (styleButton((std::string(T("sandbox.overdrive_grant_crown", "+1 Crown")) + "##sk_od_crown").c_str(),
                        ImVec2(halfW, smallH))) {
            res.grantCrown = true;
        }
        ImGui::SameLine(0.0f, gap);
        if (styleButton((std::string(T("sandbox.overdrive_arm_nuke", "Arm Tactical Nuke")) + "##sk_od_nuke").c_str(),
                        ImVec2(halfW, smallH))) {
            res.armNuke = true;
        }

        if (styleButton((std::string(T("sandbox.overdrive_vex_mode", "VEX Cannon Mode")) + "##sk_od_vex").c_str(),
                        ImVec2(halfW, smallH))) {
            res.triggerVexMode = true;
        }
        ImGui::SameLine(0.0f, gap);
        if (styleButton((std::string(T("sandbox.overdrive_dictator", "Dictator Choice")) + "##sk_od_dict").c_str(),
                        ImVec2(halfW, smallH))) {
            res.triggerDictator = true;
        }
    }

    // --- Pinned Bottom Bar ---
    {
        ImGui::Dummy(ImVec2(0.0f, 4.0f * m));
        const ImVec2 p = ImGui::GetCursorScreenPos();
        d->AddLine(ImVec2(p.x, p.y), ImVec2(p.x + innerW, p.y), styleColor(s.line, 0.65f));
        ImGui::Dummy(ImVec2(0.0f, 5.0f * m));
        if (styleButton(T("sandbox.back_to_game_f4_esc", "Back to game (F4 / Esc)"), ImVec2(innerW, smallH))) {
            res.close = true;
        }
    }

    // Draw background panel tightly around the content (layer 0).
    const ImVec2 wa = ImGui::GetWindowPos();
    const ImVec2 wb(wa.x + windowW, ImGui::GetItemRectMax().y + padY);
    d->ChannelsSetCurrent(0);
    d->PushClipRectFullScreen();
    stylePanel(d, wa, wb, 0.94f, true);
    d->PopClipRect();
    d->ChannelsMerge();

    ImGui::End();
    ImGui::PopStyleVar(3);
    return res;
}

} // namespace milly
