// Anmelde- & Konto-Fenster (M6): Anmelden, Konto frei erstellen, Offline spielen oder Abmelden.
// Im selben M5d-Style wie der Erster-Start-Schritt und die Werkbank-Reiter.
#include "client/menu.h"

#include "client/style.h"
#include "client/text.h"
#include "core/account.h"

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace milly {

void Menu::clearAccountPasswords() {
    std::memset(accountPassword_, 0, sizeof accountPassword_);
    std::memset(accountPassword2_, 0, sizeof accountPassword2_);
    accountLocalError_.clear();
}

AccountMenuResult Menu::drawAccount(const AccountMenuData& data) {
    AccountMenuResult result;
    if (!ready_) return result;
    const Style& s = style();
    const float m = s.scale;

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const ImVec2 screen = vp->Size;
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(screen);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("##account", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoBringToFrontOnFocus |
                     ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar(2);
    ImDrawList* d = ImGui::GetWindowDrawList();
    if (ImGui::IsWindowAppearing()) {
        ImGui::GetStateStorage()->SetFloat(ImGui::GetID("fadeIn"), 0.0f);
        accountLocalError_.clear();
        // Prefill server address from settings.
        std::snprintf(accountApi_, sizeof accountApi_, "%s", data.apiUrl.c_str());
    }
    const float fadeIn = styleSmooth(ImGui::GetID("fadeIn"), 1.0f, 5.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, fadeIn);
    d->AddRectFilled(vp->Pos, ImVec2(vp->Pos.x + screen.x, vp->Pos.y + screen.y),
                     IM_COL32(4, 6, 9, static_cast<int>(185.0f * fadeIn)));

    const float pad = std::round(34.0f * m);
    const float panelW = std::round(std::min(580.0f * m, screen.x * 0.92f));
    const float panelH = std::round(std::min((data.loggedIn ? 420.0f : (accountTab_ == 1 ? 735.0f : 660.0f)) * m, screen.y * 0.92f));
    const ImVec2 ta(std::round(0.5f * (screen.x - panelW)), std::round(0.5f * (screen.y - panelH)));
    const ImVec2 tb(ta.x + panelW, ta.y + panelH);
    stylePanel(d, ta, tb, 0.97f);
    const float innerW = panelW - 2.0f * pad;

    const float smallSize = s.fontSize * 0.86f;
    d->AddText(s.regular, smallSize, ImVec2(ta.x + pad, ta.y + std::round(24.0f * m)), styleColor(s.accent),
               T("account.online_account", "ONLINE ACCOUNT"));
    const float titleSize = std::round(56.0f * m);
    const float titleY = ta.y + std::round(24.0f * m) + smallSize * 1.05f;
    d->AddText(s.bold, titleSize, ImVec2(ta.x + pad - 0.03f * titleSize, titleY), styleColor(s.text), "MILLY");
    const float lineY = titleY + titleSize * 1.02f;
    d->AddRectFilled(ImVec2(ta.x + pad, lineY), ImVec2(ta.x + pad + 86.0f * m, lineY + std::round(4.0f * m)),
                     styleColor(s.accent));

    float y = lineY + std::round(20.0f * m);
    ImGui::SetCursorScreenPos(ImVec2(ta.x + pad, y));
    ImGui::BeginGroup();
    ImGui::PushItemWidth(innerW);

    if (data.loggedIn) {
        // Already logged in: show account status + Log Out / Back.
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float r = std::round(5.0f * m);
        d->AddCircleFilled(ImVec2(p.x + r, p.y + s.fontSize * 0.65f), r, styleColor(s.good));
        d->AddText(s.bold, s.fontSize * 1.25f, ImVec2(p.x + 2.0f * r + 10.0f * m, p.y), styleColor(s.text), data.accountName.c_str());
        ImGui::Dummy(ImVec2(innerW, s.fontSize * 1.5f));

        ImGui::PushTextWrapPos(ta.x + pad + innerW);
        ImGui::TextColored(s.muted, "%s",
                           T("account.you_re_logged_in_online", "You're logged in online. Your progress (level, weapons, camos, challenges and loadouts) is saved securely on the server – in Solo and Co-op."
                             "wird sicher auf dem Server gespeichert – im Solo und im Koop."));
        ImGui::PopTextWrapPos();
        ImGui::Dummy(ImVec2(0.0f, 22.0f * m));

        const float btnH = std::round(46.0f * m);
        if (styleButton(T("account.logout", "LOG OUT"), ImVec2(innerW, btnH))) {
            result.logout = true;
            clearAccountPasswords();
        }
        ImGui::Dummy(ImVec2(0.0f, 8.0f * m));
        if (styleButton(T("common.back", "BACK"), ImVec2(innerW, btnH), true)) {
            result.close = true;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) result.close = true;
    } else {
        // Two full tabs: LOG IN | CREATE ACCOUNT
        const float tabH = std::round(42.0f * m);
        const float half = std::floor(0.5f * innerW);
        const ImVec2 rStart = ImGui::GetCursorScreenPos();
        auto drawTab = [&](int idx, const char* title, float x0, float width) {
            ImGui::SetCursorScreenPos(ImVec2(x0, rStart.y));
            const bool active = accountTab_ == idx;
            const bool clicked = ImGui::InvisibleButton(idx == 0 ? "##tab_login" : "##tab_reg", ImVec2(width, tabH));
            const bool hovered = ImGui::IsItemHovered();
            const float t = styleSmooth(ImGui::GetItemID(), (active || hovered) ? 1.0f : 0.0f);
            d->AddRectFilled(ImVec2(x0, rStart.y), ImVec2(x0 + width, rStart.y + tabH),
                             styleColor(active ? s.surface : s.bg, active ? 0.95f : 0.5f + 0.25f * t));
            d->AddRectFilled(ImVec2(x0, rStart.y + tabH - std::round(3.0f * m)),
                             ImVec2(x0 + width, rStart.y + tabH),
                             styleColor(active ? s.accent : s.line, active ? 1.0f : 0.35f + 0.4f * t));
            const ImVec2 ts = s.bold->CalcTextSizeA(s.fontSize, 10000.0f, 0.0f, title);
            d->AddText(s.bold, s.fontSize,
                       ImVec2(std::round(x0 + 0.5f * (width - ts.x)), std::round(rStart.y + 0.5f * (tabH - ts.y))),
                       styleColor(active ? s.accent : s.text), title);
            if (clicked && !data.working) {
                accountTab_ = idx;
                accountLocalError_.clear();
            }
        };
        drawTab(0, T("account.log_in_2", "LOG IN"), rStart.x, half);
        drawTab(1, T("account.create_account_2", "CREATE ACCOUNT"), rStart.x + half, innerW - half);
        ImGui::SetCursorScreenPos(ImVec2(rStart.x, rStart.y + tabH + std::round(16.0f * m)));

        auto fieldTitle = [&](const char* title) {
            ImGui::PushFont(s.regular, s.fontSize * 0.84f);
            ImGui::TextColored(s.muted, "%s", title);
            ImGui::PopFont();
        };

        ImGui::BeginDisabled(data.working);
        fieldTitle(T("account.username", "USERNAME"));
        ImGui::InputText("##k_name", accountName_, sizeof accountName_);
        ImGui::Dummy(ImVec2(0.0f, 8.0f * m));

        fieldTitle(T("account.password", "PASSWORD"));
        const bool enter1 = ImGui::InputText("##k_pw", accountPassword_, sizeof accountPassword_,
                                             ImGuiInputTextFlags_Password | ImGuiInputTextFlags_EnterReturnsTrue);
        bool enter2 = false;
        if (accountTab_ == 1) {
            ImGui::Dummy(ImVec2(0.0f, 8.0f * m));
            fieldTitle(T("account.repeat_password", "REPEAT PASSWORD"));
            enter2 = ImGui::InputText("##k_pw2", accountPassword2_, sizeof accountPassword2_,
                                      ImGuiInputTextFlags_Password | ImGuiInputTextFlags_EnterReturnsTrue);
        }
        ImGui::Dummy(ImVec2(0.0f, 8.0f * m));
        fieldTitle(T("account.server_address_api", "SERVER ADDRESS (API)"));
        const bool enter3 = ImGui::InputTextWithHint("##k_api", "https://milly-api.example.com", accountApi_,
                                                     sizeof accountApi_, ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::EndDisabled();

        ImGui::Dummy(ImVec2(0.0f, 8.0f * m));
        if (data.working && !data.statusText.empty()) {
            ImGui::TextColored(s.warning, "%s", Tw(data.statusText).c_str());
        } else {
            const std::string& showError = !accountLocalError_.empty() ? accountLocalError_ : data.error;
            if (!showError.empty()) {
                ImGui::PushTextWrapPos(ta.x + pad + innerW);
                ImGui::TextColored(s.bad, "%s", Tw(showError).c_str());
                ImGui::PopTextWrapPos();
            } else {
                ImGui::PushTextWrapPos(ta.x + pad + innerW);
                ImGui::PushFont(s.regular, s.fontSize * 0.86f);
                ImGui::TextColored(s.muted, "%s",
                                   accountTab_ == 1
                                       ? T("account.k_3_20_characters_letters_digits", "3–20 characters (letters, digits, _ or -), password at least 8 characters.")
                                       : T("account.after_logging_in_you_stay", "After logging in, you stay signed in automatically. Transmitted via HTTPS."));
                ImGui::PopFont();
                ImGui::PopTextWrapPos();
            }
        }

        ImGui::Dummy(ImVec2(0.0f, 12.0f * m));
        const float btnH = std::round(46.0f * m);
        ImGui::BeginDisabled(data.working);
        const bool go = styleButton(accountTab_ == 1 ? T("account.create_account", "CREATE ACCOUNT")
                                                     : T("account.log_in", "LOG IN"),
                                    ImVec2(innerW, btnH), true) ||
                        enter1 || enter2 || enter3;
        if (go) {
            const std::string nameStr = accountName_;
            const std::string pwStr = accountPassword_;
            // Clean up server address: trim whitespace, default to HTTPS if no scheme.
            std::string apiStr = accountApi_;
            const auto isWs = [](unsigned char c) { return std::isspace(c) != 0; };
            while (!apiStr.empty() && isWs(static_cast<unsigned char>(apiStr.back()))) apiStr.pop_back();
            while (!apiStr.empty() && isWs(static_cast<unsigned char>(apiStr.front()))) apiStr.erase(apiStr.begin());
            if (!apiStr.empty() && apiStr.find("://") == std::string::npos) apiStr = "https://" + apiStr;
            std::snprintf(accountApi_, sizeof accountApi_, "%s", apiStr.c_str());
            result.apiUrl = apiStr;
            std::string f;
            if (apiStr.empty()) {
                accountLocalError_ = T("account.please_enter_the_server_address", "Please enter the server address (API).");
            } else if (accountTab_ == 1) {
                if (!isUsernameValid(nameStr, &f)) {
                    accountLocalError_ = f;
                } else if (!isPasswordValid(pwStr, &f)) {
                    accountLocalError_ = f;
                } else if (pwStr != std::string(accountPassword2_)) {
                    accountLocalError_ = T("account.the_two_passwords_don_t", "The two passwords don't match.");
                } else {
                    accountLocalError_.clear();
                    result.registerAccount = true;
                    result.name = nameStr;
                    result.password = pwStr;
                }
            } else {
                if (nameStr.empty() || pwStr.empty()) {
                    accountLocalError_ = T("account.please_enter_a_username_and", "Please enter a username and password.");
                } else {
                    accountLocalError_.clear();
                    result.login = true;
                    result.name = nameStr;
                    result.password = pwStr;
                }
            }
        }
        ImGui::EndDisabled();

        ImGui::Dummy(ImVec2(0.0f, 12.0f * m));
        const ImVec2 sepP = ImGui::GetCursorScreenPos();
        d->AddLine(sepP, ImVec2(sepP.x + innerW, sepP.y), styleColor(s.line, 0.55f));
        ImGui::Dummy(ImVec2(0.0f, 12.0f * m));

        if (data.atStartup) {
            if (styleButton(T("account.play_offline", "PLAY OFFLINE"), ImVec2(innerW, std::round(42.0f * m)))) {
                result.playOffline = true;
            }
            ImGui::PushTextWrapPos(ta.x + pad + innerW);
            ImGui::PushFont(s.regular, s.fontSize * 0.82f);
            ImGui::TextColored(s.muted, "%s",
                               T("account.separate_local_offline_save_not", "Separate local offline save (not transferred to the online account)."));
            ImGui::PopFont();
            ImGui::PopTextWrapPos();
            if (!data.working && ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !ImGui::IsAnyItemActive()) {
                result.playOffline = true;
            }
        } else {
            if (styleButton(T("common.back", "BACK"), ImVec2(innerW, std::round(42.0f * m)))) {
                result.close = true;
            }
            if (!data.working && ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !ImGui::IsAnyItemActive()) {
                result.close = true;
            }
        }
    }

    ImGui::PopItemWidth();
    ImGui::EndGroup();

    ImGui::PopStyleVar();
    ImGui::End();
    return result;
}

} // namespace milly
