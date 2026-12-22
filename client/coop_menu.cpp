// Co-op in the menu (M5d, steps 14.5 and 14.6): the co-op tab with server status, ping, and favorites
// und die Koop-Lobby mit den Namensschildern unter den 3D-Figuren.
// Belongs to class Menue (menu.h); kept in its own file so menu.cpp does not grow further.
#include "client/menu.h"

#include "client/menu_helpers.h"
#include "client/profile_graphics.h"
#include "client/style.h"
#include "client/icons.h"
#include "client/text.h"
#include "client/update_start.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace milly {

namespace {

constexpr ImGuiWindowFlags VOLLFLAECHE = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
                                         ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse;

ImVec2 beginneVollsurface(const char* name) {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(vp->Size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin(name, nullptr, VOLLFLAECHE);
    ImGui::PopStyleVar(2);
    return vp->Size;
}

// What is shown for a server in a row: colored dot and text.
struct StatusText {
    std::string text;
    ImVec4 farbe, punkt;
};

StatusText beschreibe(const ServerStatus& s) {
    const Style& st = style();
    StatusText z;
    z.farbe = st.muted;
    z.punkt = st.line;
    switch (s.state) {
    case ServerStatus::State::Unknown:
    case ServerStatus::State::Querying: z.text = T("coop.querying", "querying …"); break;
    case ServerStatus::State::Unreachable:
        z.text = T("coop.unreachable", "unreachable");
        z.farbe = st.bad;
        z.punkt = st.bad;
        break;
    case ServerStatus::State::Reachable:
        z.punkt = st.good;
        z.farbe = st.text;
        z.text = std::to_string(s.pingMs) + " ms";
        if (!s.hasInfo) {
            if (s.done) z.text += T("coop.older_server", "  ·  older server");
            break;
        }
        z.text += Tf("coop.players", "  ·  {0}/{1} players", {std::to_string(s.players), std::to_string(s.maxPlayers)});
        if (s.inGame) {
            z.text += s.wave > 0 ? Tf("coop.wave", "  ·  Wave {0}", {std::to_string(s.wave)})
                                  : std::string(T("coop.match_in_progress", "  ·  match in progress"));
        } else {
            z.text += T("coop.in_lobby", "  ·  in lobby");
        }
        if (s.openMode) z.text += T("coop.all_unlocked", "  ·  all unlocked");
        if (s.version != NET_PROTOCOL_VERSION) {
            z.text += Tf("coop.different_game_version_net_v", "  ·  different game version (net v{0})", {std::to_string(s.version)});
            z.farbe = st.warning;
            z.punkt = st.warning;
        } else if (s.players >= s.maxPlayers) {
            z.farbe = st.warning;
            z.punkt = st.warning;
        }
        break;
    }
    return z;
}

void zeichneStatus(ImDrawList* d, ImVec2 ort, const StatusText& z, float groesse) {
    const Style& st = style();
    const float r = std::round(0.24f * groesse);
    d->AddCircleFilled(ImVec2(ort.x + r, ort.y + 0.55f * groesse), r, styleColor(z.punkt));
    d->AddText(st.regular, groesse, ImVec2(ort.x + 2.0f * r + 8.0f * st.scale, ort.y), styleColor(z.farbe), z.text.c_str());
}

float statusBreite(const StatusText& z, float groesse) {
    const Style& st = style();
    return st.regular->CalcTextSizeA(groesse, 10000.0f, 0.0f, z.text.c_str()).x + 2.0f * std::round(0.24f * groesse) + 8.0f * st.scale;
}

// Small gray label above a field.
void beschriftung(const char* text) {
    const Style& st = style();
    ImGui::PushFont(st.regular, st.fontSize * 0.82f);
    ImGui::TextColored(st.muted, "%s", text);
    ImGui::PopFont();
}

void zeichneUpdateBannerKoop(ImDrawList* d, const ImVec2& bild, float links, float m, bool gesperrt = false) {
    const BackgroundUpdateStatus upd = backgroundUpdateStatus();
    if (!upd.available && !upd.downloading && !upd.readyToRestart) return;
    const Style& s = style();
    const float bannerH = std::round(44.0f * m);
    const float bannerB = std::min(bild.x - 2.0f * links, std::round(980.0f * m));
    const ImVec2 ba(links, std::round(0.018f * bild.y));
    const ImVec2 bb(ba.x + bannerB, ba.y + bannerH);
    const bool hatFehler = !upd.error.empty() && !upd.downloading;
    const ImU32 accentCol = upd.readyToRestart
                                ? IM_COL32(72, 214, 128, 255)
                                : (hatFehler ? IM_COL32(238, 86, 74, 255) : IM_COL32(255, 168, 52, 255));
    const ImU32 bgCol = upd.readyToRestart
                            ? IM_COL32(14, 42, 24, 238)
                            : (hatFehler ? IM_COL32(54, 18, 18, 238) : IM_COL32(48, 22, 10, 236));
    d->AddRectFilled(ba, bb, bgCol, 3.0f * m);
    d->AddRect(ba, bb, accentCol, 3.0f * m, 0, std::max(1.5f, 1.8f * m));
    d->AddRectFilled(ba, ImVec2(ba.x + std::round(5.0f * m), bb.y), accentCol);
    const float symH = std::round(20.0f * m);
    menuIconAt(d, "warning", ba.x + 12.0f * m, ba.y + 0.5f * (bannerH - symH), symH, accentCol);

    auto formatMb = [](std::uint64_t bytes) {
        char buf[32];
        std::snprintf(buf, sizeof buf, "%.1f", static_cast<double>(bytes) / (1024.0 * 1024.0));
        for (char& c : buf) {
            if (c == '.') c = ',';
        }
        return std::string(buf);
    };
    const std::string standLabel = !upd.newVersion.empty() ? upd.newVersion
                                                           : (upd.newRevision > 0 ? std::to_string(upd.newRevision) : std::string());
    std::string bannerText;
    float ladeAnteil = -1.0f;
    if (upd.downloading) {
        if (upd.totalBytes > 0) {
            ladeAnteil = std::clamp(static_cast<float>(static_cast<double>(upd.downloadedBytes) / static_cast<double>(upd.totalBytes)), 0.0f, 1.0f);
            bannerText = Tf("startup.downloading_update_mb", "Downloading update … {0} %  ({1} / {2} MB)",
                            {std::to_string(static_cast<int>(ladeAnteil * 100.0f)), formatMb(upd.downloadedBytes),
                             formatMb(upd.totalBytes)});
        } else {
            bannerText = T("startup.preparing_update", "Preparing update …");
        }
    } else if (upd.readyToRestart) {
        bannerText = !standLabel.empty()
                         ? Tf("startup.update_ready_restart_to_install", "Update ready ({0}) – restart to install it right away!", {standLabel})
                         : std::string(T("startup.update_ready_restart_to_install_2", "Update ready – restart to install it right away!"));
    } else if (hatFehler) {
        bannerText = Tf("startup.update_error", "Update error: {0}", {Tw(upd.error)});
    } else {
        bannerText = !standLabel.empty()
                         ? Tf("startup.new_update_available_version_update", "New update available (version {0}) – update now!", {standLabel})
                         : std::string(T("startup.new_update_available_update_now", "New update available – update now!"));
    }

    const float knopfH = std::round(32.0f * m);
    const float knopfY = ba.y + 0.5f * (bannerH - knopfH);
    const float rechtsPad = 8.0f * m;
    float knopfLinksX = bb.x - rechtsPad;
    ImGui::BeginDisabled(gesperrt);
    if (upd.downloading) {
        const float abbrB = std::round(146.0f * m);
        knopfLinksX = bb.x - abbrB - rechtsPad;
        ImGui::SetCursorScreenPos(ImVec2(knopfLinksX, knopfY));
        if (styleButton(T("startup.cancel", "CANCEL"), ImVec2(abbrB, knopfH), false)) {
            cancelInMenuUpdateDownload();
        }
    } else if (upd.readyToRestart) {
        const float einrB = std::round(264.0f * m);
        knopfLinksX = bb.x - einrB - rechtsPad;
        ImGui::SetCursorScreenPos(ImVec2(knopfLinksX, knopfY));
        if (styleButton(T("startup.restart_install", "RESTART & INSTALL"), ImVec2(einrB, knopfH), true)) {
            requestUpdateRestart();
        }
    } else if (hatFehler) {
        const float neuB = std::round(150.0f * m);
        const float retryB = std::round(182.0f * m);
        const float neuX = bb.x - neuB - rechtsPad;
        const float retryX = neuX - retryB - 8.0f * m;
        knopfLinksX = retryX;
        ImGui::SetCursorScreenPos(ImVec2(retryX, knopfY));
        if (styleButton(T("startup.try_again", "TRY AGAIN"), ImVec2(retryB, knopfH), true)) {
            startInMenuUpdateDownload();
        }
        ImGui::SetCursorScreenPos(ImVec2(neuX, knopfY));
        if (styleButton(T("startup.restart", "RESTART"), ImVec2(neuB, knopfH), false)) {
            requestUpdateRestart();
        }
    } else {
        const float updB = std::round(216.0f * m);
        knopfLinksX = bb.x - updB - rechtsPad;
        ImGui::SetCursorScreenPos(ImVec2(knopfLinksX, knopfY));
        if (styleButton(T("startup.update_now", "UPDATE NOW"), ImVec2(updB, knopfH), true)) {
            startInMenuUpdateDownload();
        }
    }
    ImGui::EndDisabled();

    const float tx = ba.x + 12.0f * m + symH + 10.0f * m;
    const float textRechts = knopfLinksX - 14.0f * m;
    const float g = s.fontSize * 0.90f;
    const float textY = upd.downloading && ladeAnteil >= 0.0f ? (ba.y + 6.0f * m) : (ba.y + 0.5f * (bannerH - g));
    d->PushClipRect(ImVec2(tx, ba.y), ImVec2(std::max(tx, textRechts), bb.y), true);
    d->AddText(s.bold, g, ImVec2(tx, textY), IM_COL32(255, 236, 198, 255), bannerText.c_str());
    d->PopClipRect();
    if (upd.downloading && ladeAnteil >= 0.0f && textRechts > tx + 40.0f * m) {
        const float balkenB = textRechts - tx;
        const float balkenH = std::round(4.0f * m);
        const ImVec2 pa(tx, bb.y - 9.0f * m);
        d->AddRectFilled(pa, ImVec2(pa.x + balkenB, pa.y + balkenH), styleColor(s.surface));
        if (balkenB * ladeAnteil > 0.5f) {
            d->AddRectFilled(pa, ImVec2(pa.x + balkenB * ladeAnteil, pa.y + balkenH), IM_COL32(255, 174, 56, 255));
        }
    }
}

// Styled chamfered action button for the 1v1 Duel Face-Off lobby dock & settings bar.
bool drawPvpLobbyButton(ImDrawList* d, const char* id, const char* label, ImVec2 pos, ImVec2 size,
                        ImU32 fillCol, ImU32 fillHover, ImU32 borderCol, ImU32 textCol,
                        const char* iconName = nullptr, bool disabled = false, float fontScale = 0.90f) {
    const Style& s = style();
    const float m = s.scale;
    ImGui::SetCursorScreenPos(pos);
    ImGui::BeginDisabled(disabled);
    const bool clicked = menuHotspot(id, size);
    const bool hovered = !disabled && ImGui::IsItemHovered();
    const float anim = styleSmooth(ImGui::GetItemID(), hovered ? 1.0f : 0.0f);
    ImGui::EndDisabled();

    const ImVec2 b(pos.x + size.x, pos.y + size.y);
    const float chamfer = std::round(std::min(9.0f * m, 0.24f * size.y));
    const ImVec2 pts[5] = {
        pos,
        ImVec2(b.x, pos.y),
        ImVec2(b.x, b.y - chamfer),
        ImVec2(b.x - chamfer, b.y),
        ImVec2(pos.x, b.y),
    };
    auto mixCol = [](ImU32 c0, ImU32 c1, float t, float alphaMul) -> ImU32 {
        const auto ch = [](ImU32 c, int sh) { return static_cast<float>((c >> sh) & 0xFFu); };
        const int r = static_cast<int>(ch(c0, IM_COL32_R_SHIFT) + (ch(c1, IM_COL32_R_SHIFT) - ch(c0, IM_COL32_R_SHIFT)) * t);
        const int g = static_cast<int>(ch(c0, IM_COL32_G_SHIFT) + (ch(c1, IM_COL32_G_SHIFT) - ch(c0, IM_COL32_G_SHIFT)) * t);
        const int bl = static_cast<int>(ch(c0, IM_COL32_B_SHIFT) + (ch(c1, IM_COL32_B_SHIFT) - ch(c0, IM_COL32_B_SHIFT)) * t);
        const int a = static_cast<int>((ch(c0, IM_COL32_A_SHIFT) + (ch(c1, IM_COL32_A_SHIFT) - ch(c0, IM_COL32_A_SHIFT)) * t) * alphaMul);
        return IM_COL32(std::clamp(r, 0, 255), std::clamp(g, 0, 255), std::clamp(bl, 0, 255), std::clamp(a, 0, 255));
    };
    const float alphaMul = (disabled ? 0.42f : 1.0f) * ImGui::GetStyle().Alpha;
    d->AddConvexPolyFilled(pts, 5, mixCol(fillCol, fillHover, anim, alphaMul));
    d->AddPolyline(pts, 5, mixCol(borderCol, borderCol, 0.0f, alphaMul), ImDrawFlags_Closed,
                   hovered ? std::max(1.5f, 1.8f * m) : std::max(1.0f, 1.2f * m));

    const float fg = s.fontSize * fontScale;
    const ImVec2 ts = s.bold->CalcTextSizeA(fg, 10000.0f, 0.0f, label);
    const float iconH = std::round(fg * 0.96f);
    const float iconW = (iconName && iconName[0] != '\0') ? icons().width(iconName, iconH) : 0.0f;
    const float iconGap = iconW > 0.0f ? std::round(8.0f * m) : 0.0f;
    const float contentW = iconW + iconGap + ts.x;
    float cx = std::round(pos.x + 0.5f * (size.x - contentW));
    const ImU32 fgCol = mixCol(textCol, textCol, 0.0f, alphaMul);
    if (iconW > 0.0f) {
        menuIconAt(d, iconName, cx, std::round(pos.y + 0.5f * (size.y - iconH)), iconH, fgCol);
        cx += iconW + iconGap;
    }
    d->AddText(s.bold, fg, ImVec2(cx, std::round(pos.y + 0.5f * (size.y - ts.y))), fgCol, label);
    return clicked && !disabled;
}

// High-impact 1v1 PvP Duel Face-Off Lobby (Killhouse Blue vs Orange theme, symmetric duelist cards,
// bold central VS emblem, sleek match settings strip, and bottom command dock).
CoopLobbyResult drawPvp1v1Lobby(const CoopLobbyData& daten, ImDrawList* d, const ImVec2& bild, float einblenden) {
    CoopLobbyResult ergebnis;
    const Style& s = style();
    const float m = s.scale;
    const PacketLobbyState& lobby = *daten.lobby;

    // Killhouse dual-team palette
    const ImU32 BLUE_MAIN = IM_COL32(56, 152, 232, 255);
    const ImU32 BLUE_LIGHT = IM_COL32(142, 212, 255, 255);
    const ImU32 BLUE_BG = IM_COL32(11, 20, 32, 232);
    const ImU32 ORANGE_MAIN = IM_COL32(236, 138, 46, 255);
    const ImU32 ORANGE_LIGHT = IM_COL32(255, 204, 146, 255);
    const ImU32 ORANGE_BG = IM_COL32(28, 19, 12, 232);
    const ImU32 READY_GREEN = IM_COL32(62, 214, 126, 255);
    const ImU32 READY_BG = IM_COL32(16, 62, 36, 238);
    const ImU32 WAIT_BG = IM_COL32(20, 26, 36, 224);

    // Subtle atmospheric framing: clear center window for the two 3D duelists, dual Blue/Orange side glows,
    // top header scrim, and dark bottom dock scrim.
    const ImU32 topDark = IM_COL32(4, 7, 12, static_cast<int>(215.0f * einblenden));
    const ImU32 clearCol = IM_COL32(4, 7, 12, 0);
    d->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(bild.x, 0.22f * bild.y), topDark, topDark, clearCol, clearCol);
    const ImU32 botDark = IM_COL32(5, 8, 13, static_cast<int>(232.0f * einblenden));
    d->AddRectFilledMultiColor(ImVec2(0.0f, 0.56f * bild.y), ImVec2(bild.x, bild.y), clearCol, clearCol, botDark, botDark);
    const ImU32 blueGlow = IM_COL32(26, 86, 154, static_cast<int>(64.0f * einblenden));
    const ImU32 blueZero = IM_COL32(26, 86, 154, 0);
    d->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(0.30f * bild.x, bild.y), blueGlow, blueZero, blueZero, blueGlow);
    const ImU32 orangeGlow = IM_COL32(164, 78, 18, static_cast<int>(64.0f * einblenden));
    const ImU32 orangeZero = IM_COL32(164, 78, 18, 0);
    d->AddRectFilledMultiColor(ImVec2(0.70f * bild.x, 0.0f), ImVec2(bild.x, bild.y), orangeZero, orangeGlow, orangeGlow, orangeZero);

    const float sideMargin = std::round(std::max(36.0f * m, 0.048f * bild.x));
    const float stageW = std::min(bild.x - 2.0f * sideMargin, std::round(1380.0f * m));
    const float stageX = std::round(0.5f * (bild.x - stageW));
    zeichneUpdateBannerKoop(d, bild, stageX, m, false);

    int belegt = 0, readyZahl = 0, hostPlatz = -1;
    for (int i = 0; i < 2; ++i) {
        const LobbyPlayerInfo& info = lobby.players[static_cast<std::size_t>(i)];
        if (info.occupied && hostPlatz < 0) hostPlatz = i;
        belegt += info.occupied ? 1 : 0;
        readyZahl += (info.occupied && info.ready) ? 1 : 0;
    }

    // --- 1. Top Header Bar -------------------------------------------------------------------
    const float headerY = std::round(0.042f * bild.y);
    const float titleSize = std::round(56.0f * m);
    const char* titleTxt = T("pvp.lobby_duel_title", "1V1 DUEL");
    d->AddText(s.bold, titleSize, ImVec2(stageX, headerY), styleColor(s.text), titleTxt);
    // Split Blue -> Orange Killhouse accent bar under title
    const float barY = headerY + titleSize + std::round(4.0f * m);
    const float halfBarW = std::round(76.0f * m);
    d->AddRectFilled(ImVec2(stageX, barY), ImVec2(stageX + halfBarW, barY + std::round(4.0f * m)), BLUE_MAIN);
    d->AddRectFilled(ImVec2(stageX + halfBarW, barY), ImVec2(stageX + 2.0f * halfBarW, barY + std::round(4.0f * m)), ORANGE_MAIN);

    const int roundsToWin = std::clamp(daten.values->pvp.roundsToWin, 1, 25);
    const std::string subTxt =
        Tf("pvp.lobby_subtitle_ft", "KILLHOUSE · FIRST TO {0}", {std::to_string(roundsToWin)}) +
        std::string("   ·   ") +
        (lobby.openMode ? T("pvp.lobby_all_unlocked", "ALL UNLOCKED")
                        : T("pvp.lobby_server_save", "SERVER SAVE"));
    d->AddText(s.regular, std::round(18.0f * m), ImVec2(stageX, barY + std::round(10.0f * m)), styleColor(s.muted), subTxt.c_str());

    // Top-Right: Prominent Room Code Pill + Duelist Counter Pill
    const bool hasRealCode = !lobby.roomCode.empty() && lobby.roomCode != "LOKAL" && lobby.roomCode != "PVP1";
    const float pillH = std::round(56.0f * m);
    const float pillY = headerY + std::round(6.0f * m);
    float rx = stageX + stageW;

    // Duelist counter pill (e.g. "2 / 2 DUELISTS")
    {
        const std::string cntNum = std::to_string(belegt) + " / 2";
        const std::string cntSub = Tf("coop.ready_2", "{0} ready", {std::to_string(readyZahl)});
        const float numG = s.fontSize * 1.15f;
        const float subG = s.fontSize * 0.72f;
        const ImVec2 nm = s.bold->CalcTextSizeA(numG, 10000.0f, 0.0f, cntNum.c_str());
        const ImVec2 sm = s.regular->CalcTextSizeA(subG, 10000.0f, 0.0f, cntSub.c_str());
        const float pw = std::max(std::round(118.0f * m), std::max(nm.x, sm.x) + std::round(32.0f * m));
        rx -= pw;
        const ImVec2 pa(rx, pillY);
        const ImVec2 pb(rx + pw, pillY + pillH);
        d->AddRectFilled(pa, pb, IM_COL32(12, 18, 28, 224), 6.0f * m);
        d->AddRect(pa, pb, readyZahl == 2 ? READY_GREEN : IM_COL32(74, 88, 108, 190), 6.0f * m, 0, 1.3f);
        d->AddText(s.bold, numG, ImVec2(std::round(pa.x + 0.5f * (pw - nm.x)), pa.y + std::round(6.0f * m)),
                   readyZahl == 2 ? READY_GREEN : styleColor(s.text), cntNum.c_str());
        d->AddText(s.regular, subG, ImVec2(std::round(pa.x + 0.5f * (pw - sm.x)), pb.y - subG - std::round(7.0f * m)),
                   readyZahl == 2 ? READY_GREEN : styleColor(s.muted), cntSub.c_str());
    }

    // Room Code Pill (to the left of counter pill)
    {
        const std::string codeVal = hasRealCode ? lobby.roomCode : std::string(T("pvp.lobby_local_room", "SELF-HOSTED"));
        const std::string codeLbl = hasRealCode
                                        ? (std::string(T("pvp.lobby_room_code", "ROOM CODE")) +
                                           (lobby.roomPrivate ? (std::string(" · ") + T("pvp.lobby_private", "PRIVATE")) : std::string()))
                                        : std::string(T("pvp.lobby_room_code", "ROOM CODE"));
        const float lblG = s.fontSize * 0.68f;
        const float valG = hasRealCode ? (s.fontSize * 1.24f) : (s.fontSize * 0.96f);
        const ImVec2 lm = s.bold->CalcTextSizeA(lblG, 10000.0f, 0.0f, codeLbl.c_str());
        const ImVec2 vm = s.bold->CalcTextSizeA(valG, 10000.0f, 0.0f, codeVal.c_str());
        const float pw = std::max(std::round(176.0f * m), std::max(lm.x, vm.x) + std::round(36.0f * m));
        rx -= pw + std::round(12.0f * m);
        const ImVec2 pa(rx, pillY);
        const ImVec2 pb(rx + pw, pillY + pillH);
        d->AddRectFilled(pa, pb, IM_COL32(14, 20, 30, 232), 6.0f * m);
        d->AddRectFilled(pa, ImVec2(pa.x + std::round(4.0f * m), pb.y), styleColor(s.accent), 2.0f * m);
        d->AddRect(pa, pb, styleColor(s.accent, 0.72f), 6.0f * m, 0, 1.3f);
        d->AddText(s.bold, lblG, ImVec2(pa.x + std::round(16.0f * m), pa.y + std::round(7.0f * m)),
                   styleColor(s.muted), codeLbl.c_str());
        d->AddText(s.bold, valG, ImVec2(pa.x + std::round(16.0f * m), pb.y - valG - std::round(6.0f * m)),
                   styleColor(s.accentLight), codeVal.c_str());
    }

    // --- 2. Bottom-Up Vertical Layout Budget (guaranteed zero overlap at 720p..1440p+) -------
    const float bottomMargin = std::round(28.0f * m);
    const float dockH = std::round(64.0f * m);
    const float gapDock = std::round(12.0f * m);
    const float settingsH = std::round(54.0f * m);
    const float gapCards = std::round(14.0f * m);
    const float cardH = std::round(210.0f * m);

    const float dockY = bild.y - bottomMargin - dockH;
    const float settingsY = dockY - gapDock - settingsH;
    const float cardY = settingsY - gapCards - cardH;

    // --- 3. Symmetric Blue vs Orange Face-Off Cards + Central "VS" Emblem --------------------
    const float vsGap = std::round(108.0f * m);
    const float cardW = std::floor(0.5f * (stageW - vsGap));
    const float leftCardX = stageX;
    const float rightCardX = stageX + stageW - cardW;

    auto drawDuelistCard = [&](int slot, float cx, ImU32 sideMain, ImU32 sideLight, ImU32 sideBg, const char* sideLabel) {
        const LobbyPlayerInfo& info = lobby.players[static_cast<std::size_t>(slot)];
        const ImVec2 ca(cx, cardY);
        const ImVec2 cb(cx + cardW, cardY + cardH);
        const float rund = std::round(8.0f * m);
        const float topBarH = std::round(4.0f * m);
        const float headH = std::round(34.0f * m);
        const float footH = std::round(40.0f * m);

        // Card shell & colored top bar
        d->AddRectFilled(ca, cb, info.occupied ? sideBg : IM_COL32(12, 16, 24, 198), rund);
        d->AddRectFilled(ca, ImVec2(cb.x, ca.y + topBarH), sideMain, 2.0f * m);
        d->AddRect(ca, cb, info.occupied ? sideMain : IM_COL32(82, 96, 116, 145), rund, 0,
                   info.occupied ? std::max(1.4f, 1.6f * m) : 1.1f);

        // Header strip: side label + [YOU] / [HOST] pills
        const float padX = std::round(16.0f * m);
        const float headG = s.fontSize * 0.74f;
        const float headTextY = ca.y + topBarH + std::round(0.5f * (headH - headG));
        d->AddText(s.bold, headG, ImVec2(ca.x + padX, headTextY), sideLight, sideLabel);

        if (info.occupied) {
            const bool isOwn = (slot == daten.ownSlot);
            const bool isHost = (slot == hostPlatz);
            float tagX = cb.x - padX;
            auto drawTag = [&](const char* txt, ImU32 bg, ImU32 fg) {
                const float tg = s.fontSize * 0.66f;
                const ImVec2 tm = s.bold->CalcTextSizeA(tg, 10000.0f, 0.0f, txt);
                const float tw = tm.x + std::round(14.0f * m);
                const float th = std::round(20.0f * m);
                tagX -= tw;
                const ImVec2 ta(tagX, ca.y + topBarH + std::round(0.5f * (headH - th)));
                d->AddRectFilled(ta, ImVec2(ta.x + tw, ta.y + th), bg, 4.0f * m);
                d->AddText(s.bold, tg, ImVec2(std::round(ta.x + 7.0f * m), std::round(ta.y + 0.5f * (th - tm.y))), fg, txt);
                tagX -= std::round(6.0f * m);
            };
            if (isOwn) drawTag(T("pvp.lobby_you_tag", "YOU"), sideMain, IM_COL32(12, 16, 22, 255));
            if (isHost) drawTag(T("pvp.lobby_host_tag", "HOST"), IM_COL32(54, 44, 22, 235), styleColor(s.accentLight));
        }

        const float bodyY0 = ca.y + topBarH + headH;
        const float bodyY1 = cb.y - footH;
        const float bodyH = bodyY1 - bodyY0;
        d->AddLine(ImVec2(ca.x + 1.0f, bodyY0), ImVec2(cb.x - 1.0f, bodyY0), IM_COL32(255, 255, 255, 24), 1.0f);

        if (!info.occupied) {
            // Empty challenger card: crisp Waiting for Opponent showcase
            const float iconH = std::round(34.0f * m);
            menuIconCentered(d, "person", ca.x + 0.5f * cardW, bodyY0 + std::round(0.32f * bodyH), iconH,
                             IM_COL32(142, 156, 176, 150));
            const char* waitTitle = T("pvp.lobby_waiting_title", "WAITING FOR OPPONENT");
            const float wg = s.fontSize * 1.02f;
            const ImVec2 wm = s.bold->CalcTextSizeA(wg, 10000.0f, 0.0f, waitTitle);
            d->AddText(s.bold, wg, ImVec2(std::round(ca.x + 0.5f * (cardW - wm.x)), bodyY0 + std::round(0.54f * bodyH)),
                       IM_COL32(210, 218, 228, 220), waitTitle);
            const std::string waitSub =
                hasRealCode ? Tf("pvp.lobby_waiting_code_hint", "Share room code {0} to invite a challenger", {lobby.roomCode})
                            : std::string(T("pvp.lobby_waiting_generic_hint", "Waiting for a second player to join the duel..."));
            const float sg = s.fontSize * 0.78f;
            const ImVec2 sm = s.regular->CalcTextSizeA(sg, 10000.0f, 0.0f, waitSub.c_str());
            d->PushClipRect(ImVec2(ca.x + padX, bodyY0), ImVec2(cb.x - padX, bodyY1), true);
            d->AddText(s.regular, sg,
                       ImVec2(std::round(ca.x + 0.5f * (cardW - std::min(sm.x, cardW - 2.0f * padX))),
                              bodyY0 + std::round(0.75f * bodyH)),
                       styleColor(s.muted), waitSub.c_str());
            d->PopClipRect();

            // Subtle bottom status bar
            d->AddRectFilled(ImVec2(ca.x + 1.0f, bodyY1), ImVec2(cb.x - 1.0f, cb.y - 1.0f), IM_COL32(16, 20, 28, 215), rund,
                             ImDrawFlags_RoundCornersBottom);
            const char* openTxt = T("coop.waiting", "waiting");
            const float og = s.fontSize * 0.80f;
            const ImVec2 om = s.bold->CalcTextSizeA(og, 10000.0f, 0.0f, openTxt);
            d->AddText(s.bold, og, ImVec2(std::round(ca.x + 0.5f * (cardW - om.x)), bodyY1 + std::round(0.5f * (footH - om.y))),
                       IM_COL32(130, 142, 160, 185), openTxt);
            return;
        }

        // Occupied duelist: Profile Banner behind the identity strip + readability scrim
        const Appearance profil = appearanceFromNet(*daten.values, info.appearance);
        menuProfileBanner(d, *daten.values, profil.banner, daten.profileTextures, ca.x + 1.0f, bodyY0, cb.x - 1.0f, bodyY1,
                          0.0f, 0.62f);
        d->AddRectFilledMultiColor(ImVec2(ca.x + 1.0f, bodyY0), ImVec2(cb.x - 1.0f, bodyY1),
                                   IM_COL32(8, 12, 18, 130), IM_COL32(8, 12, 18, 218),
                                   IM_COL32(8, 12, 18, 232), IM_COL32(8, 12, 18, 155));

        // Square Profile Picture + Level Badge
        const float picSize = std::round(std::min(bodyH - 22.0f * m, 92.0f * m));
        const float picX = ca.x + padX;
        const float picY = bodyY0 + std::round(0.5f * (bodyH - picSize));
        menuProfilePicture(d, *daten.values, profil.picture, picX, picY, picSize);
        d->AddRect(ImVec2(picX, picY), ImVec2(picX + picSize, picY + picSize), sideMain, 2.0f * m, 0, std::max(1.5f, 1.8f * m));
        if (info.appearance.level > 0) {
            const std::string lv = "LV " + std::to_string(info.appearance.level);
            const float lg = s.fontSize * 0.62f;
            const ImVec2 lm = s.bold->CalcTextSizeA(lg, 10000.0f, 0.0f, lv.c_str());
            const float lbW = lm.x + std::round(10.0f * m);
            const float lbH = lg + std::round(5.0f * m);
            const ImVec2 la(picX + picSize - lbW + 2.0f * m, picY + picSize - lbH + 2.0f * m);
            d->AddRectFilled(la, ImVec2(la.x + lbW, la.y + lbH), sideMain, 3.0f * m);
            d->AddText(s.bold, lg, ImVec2(std::round(la.x + 5.0f * m), std::round(la.y + 0.5f * (lbH - lm.y))),
                       IM_COL32(10, 14, 20, 255), lv.c_str());
        }

        // Identity column to the right of the avatar
        const float tx = picX + picSize + std::round(16.0f * m);
        const float maxTextW = std::max(80.0f * m, cb.x - padX - tx);
        d->PushClipRect(ImVec2(tx, bodyY0 + 2.0f * m), ImVec2(cb.x - padX, bodyY1 - 2.0f * m), true);

        // Line 1: Bold player name (auto-scaled to fit cleanly)
        float nameG = s.fontSize * 1.32f;
        ImVec2 nameM = s.bold->CalcTextSizeA(nameG, 10000.0f, 0.0f, info.name.c_str());
        if (nameM.x > maxTextW && nameM.x > 1.0f) {
            nameG *= std::clamp(maxTextW / nameM.x, 0.68f, 1.0f);
            nameM = s.bold->CalcTextSizeA(nameG, 10000.0f, 0.0f, info.name.c_str());
        }
        const float nameY = picY + std::round(2.0f * m);
        d->AddText(s.bold, nameG, ImVec2(tx, nameY), IM_COL32(246, 248, 252, 255), info.name.c_str());

        // Line 2: Weapon silhouette + Primary Weapon name (or Mirror Random Kit) + Ping
        const float line2Y = nameY + nameM.y + std::round(8.0f * m);
        const float subG = s.fontSize * 0.84f;
        float wx = tx;
        if (lobby.mirrorRandom) {
            const char* mkTxt = T("pvp.lobby_mirror_kit", "MIRROR RANDOM KIT");
            const std::string line2 = std::string(mkTxt) + "   ·   " + std::to_string(info.pingMs) + " ms";
            d->AddText(s.bold, subG, ImVec2(wx, line2Y), styleColor(s.accentLight), line2.c_str());
        } else {
            const int wk = std::clamp(static_cast<int>(info.primaryWeapon), 0, WEAPON_COUNT - 1);
            const WeaponClass wc = static_cast<WeaponClass>(wk);
            const char* wSym = weaponIconName(wc);
            const float wIconH = std::round(17.0f * m);
            const float wIconW = std::min(std::round(56.0f * m), icons().width(wSym, wIconH));
            menuIconAt(d, wSym, wx, line2Y + std::round(0.5f * (subG - wIconH)), wIconH, sideLight);
            wx += wIconW + std::round(10.0f * m);
            const std::string line2 =
                Tw(daten.values->baseWeapon(wc).name) + "   ·   " + std::to_string(info.pingMs) + " ms";
            d->AddText(s.regular, subG, ImVec2(wx, line2Y), IM_COL32(218, 224, 234, 240), line2.c_str());
        }

        // Line 3: Own PvP W/L & K/D record (from Progress) or Challenger subtitle
        const float line3Y = picY + picSize - std::round(18.0f * m);
        const float statG = s.fontSize * 0.76f;
        std::string statLine;
        if (slot == daten.ownSlot && daten.progress) {
            const PlayerStats& st = daten.progress->stats;
            if (st.pvpMatches > 0 || st.pvpKills > 0) {
                const float kd = static_cast<float>(st.pvpKills) / static_cast<float>(std::max(st.pvpDeaths, 1));
                char kdBuf[16];
                std::snprintf(kdBuf, sizeof kdBuf, "%.2f", static_cast<double>(kd));
                statLine = Tf("pvp.lobby_record_kd", "{0}W – {1}L  ·  K/D {2}",
                              {std::to_string(st.pvpWins), std::to_string(st.pvpLosses), kdBuf});
            } else {
                statLine = T("pvp.lobby_first_duel", "1V1 DUELIST · READY TO FIGHT");
            }
        } else {
            statLine = T("pvp.lobby_challenger", "CHALLENGER");
        }
        d->AddText(s.bold, statG, ImVec2(tx, line3Y), sideLight, statLine.c_str());
        d->PopClipRect();

        // Bottom Full-Width Ready Status Strip
        d->AddRectFilled(ImVec2(ca.x + 1.0f, bodyY1), ImVec2(cb.x - 1.0f, cb.y - 1.0f),
                         info.ready ? READY_BG : WAIT_BG, rund, ImDrawFlags_RoundCornersBottom);
        d->AddLine(ImVec2(ca.x + 1.0f, bodyY1), ImVec2(cb.x - 1.0f, bodyY1),
                   info.ready ? READY_GREEN : IM_COL32(255, 255, 255, 22), info.ready ? 1.5f : 1.0f);
        const std::string stTxt =
            info.ready ? std::string(T("coop.ready_3", "READY")) : std::string(T("coop.not_ready", "NOT READY"));
        const float stG = s.fontSize * 0.88f;
        const ImVec2 stM = s.bold->CalcTextSizeA(stG, 10000.0f, 0.0f, stTxt.c_str());
        const float checkH = std::round(16.0f * m);
        const float checkW = info.ready ? (icons().width("check", checkH) + 8.0f * m) : 0.0f;
        const float stX = std::round(ca.x + 0.5f * (cardW - (checkW + stM.x)));
        const float stY = bodyY1 + std::round(0.5f * (footH - stM.y));
        if (info.ready) {
            menuIconAt(d, "check", stX, bodyY1 + std::round(0.5f * (footH - checkH)), checkH, READY_GREEN);
        }
        d->AddText(s.bold, stG, ImVec2(stX + checkW, stY),
                   info.ready ? READY_GREEN : IM_COL32(166, 178, 194, 220), stTxt.c_str());
    };

    drawDuelistCard(0, leftCardX, BLUE_MAIN, BLUE_LIGHT, BLUE_BG, T("pvp.lobby_blue_side", "NORTH · BLUE SIDE"));
    drawDuelistCard(1, rightCardX, ORANGE_MAIN, ORANGE_LIGHT, ORANGE_BG, T("pvp.lobby_orange_side", "SOUTH · ORANGE SIDE"));

    // --- Central Bold "VS" Emblem between Left & Right Cards ---------------------------------
    {
        const float midX = std::round(0.5f * bild.x);
        const float midY = std::round(cardY + 0.5f * cardH);
        const float lineH = std::round(2.5f * m);
        d->AddRectFilled(ImVec2(leftCardX + cardW + 4.0f * m, midY - 0.5f * lineH),
                         ImVec2(midX, midY + 0.5f * lineH), BLUE_MAIN);
        d->AddRectFilled(ImVec2(midX, midY - 0.5f * lineH),
                         ImVec2(rightCardX - 4.0f * m, midY + 0.5f * lineH), ORANGE_MAIN);

        const float r = std::round(40.0f * m);
        const ImVec2 diamond[4] = {
            ImVec2(midX, midY - r),
            ImVec2(midX + r, midY),
            ImVec2(midX, midY + r),
            ImVec2(midX - r, midY),
        };
        const ImVec2 outerDiamond[4] = {
            ImVec2(midX, midY - r - 4.0f * m),
            ImVec2(midX + r + 4.0f * m, midY),
            ImVec2(midX, midY + r + 4.0f * m),
            ImVec2(midX - r - 4.0f * m, midY),
        };
        d->AddConvexPolyFilled(outerDiamond, 4, IM_COL32(6, 9, 15, 220));
        d->AddConvexPolyFilled(diamond, 4, IM_COL32(16, 22, 32, 248));
        // Split Blue left edges + Orange right edges on the VS diamond
        d->AddLine(diamond[0], diamond[3], BLUE_MAIN, std::max(2.0f, 2.5f * m));
        d->AddLine(diamond[3], diamond[2], BLUE_MAIN, std::max(2.0f, 2.5f * m));
        d->AddLine(diamond[0], diamond[1], ORANGE_MAIN, std::max(2.0f, 2.5f * m));
        d->AddLine(diamond[1], diamond[2], ORANGE_MAIN, std::max(2.0f, 2.5f * m));

        const float vsG = std::round(32.0f * m);
        const ImVec2 vsM = s.bold->CalcTextSizeA(vsG, 10000.0f, 0.0f, "VS");
        d->AddText(s.bold, vsG, ImVec2(std::round(midX - 0.5f * vsM.x) + 1.0f, std::round(midY - 0.5f * vsM.y) + 2.0f),
                   IM_COL32(0, 0, 0, 200), "VS");
        d->AddText(s.bold, vsG, ImVec2(std::round(midX - 0.5f * vsM.x), std::round(midY - 0.5f * vsM.y)),
                   IM_COL32(252, 250, 244, 255), "VS");
    }

    // --- 4. Sleek Match Settings Bar ---------------------------------------------------------
    {
        const ImVec2 sa(stageX, settingsY);
        const ImVec2 sb(stageX + stageW, settingsY + settingsH);
        d->AddRectFilled(sa, sb, IM_COL32(12, 17, 25, 228), 7.0f * m);
        d->AddRect(sa, sb, IM_COL32(66, 80, 98, 175), 7.0f * m, 0, 1.1f);

        // Right side: Host Mirror Random toggle OR non-host mode badge
        const bool isHost = hostPlatz >= 0 && daten.ownSlot == hostPlatz;
        const std::string modeLbl =
            isHost ? (lobby.mirrorRandom ? std::string(T("pvp.mirror_on", "MIRROR RANDOM WEAPON: ON"))
                                         : std::string(T("pvp.mirror_off", "MIRROR RANDOM WEAPON: OFF")))
                   : (lobby.mirrorRandom ? std::string(T("pvp.mirror_badge", "MIRROR RANDOM WEAPON"))
                                         : std::string(T("pvp.lobby_custom_loadout", "CUSTOM LOADOUTS")));
        const float modeBtnH = std::round(36.0f * m);
        const float modeG = s.fontSize * 0.80f;
        const ImVec2 modeM = s.bold->CalcTextSizeA(modeG, 10000.0f, 0.0f, modeLbl.c_str());
        const float modeBtnW = std::max(std::round(230.0f * m), modeM.x + std::round(36.0f * m));
        const ImVec2 modePos(sb.x - std::round(10.0f * m) - modeBtnW, sa.y + std::round(0.5f * (settingsH - modeBtnH)));

        if (isHost) {
            if (drawPvpLobbyButton(
                    d, "##pvp_mirror_toggle", modeLbl.c_str(), modePos, ImVec2(modeBtnW, modeBtnH),
                    lobby.mirrorRandom ? IM_COL32(118, 84, 18, 240) : IM_COL32(26, 34, 46, 232),
                    lobby.mirrorRandom ? IM_COL32(146, 104, 24, 248) : IM_COL32(38, 48, 64, 244),
                    lobby.mirrorRandom ? IM_COL32(250, 198, 66, 255) : IM_COL32(94, 110, 132, 200),
                    lobby.mirrorRandom ? IM_COL32(255, 246, 218, 255) : IM_COL32(224, 230, 240, 245),
                    nullptr, false, 0.80f)) {
                ergebnis.toggleMirrorRandom = true;
            }
        } else {
            const ImVec2 mb(modePos.x + modeBtnW, modePos.y + modeBtnH);
            d->AddRectFilled(modePos, mb, lobby.mirrorRandom ? IM_COL32(96, 68, 16, 224) : IM_COL32(22, 30, 42, 210), 5.0f * m);
            d->AddRect(modePos, mb, lobby.mirrorRandom ? IM_COL32(246, 194, 62, 235) : IM_COL32(74, 88, 108, 175), 5.0f * m);
            d->AddText(s.bold, modeG,
                       ImVec2(std::round(modePos.x + 0.5f * (modeBtnW - modeM.x)), std::round(modePos.y + 0.5f * (modeBtnH - modeM.y))),
                       lobby.mirrorRandom ? IM_COL32(255, 244, 212, 255) : styleColor(s.muted), modeLbl.c_str());
            ImGui::SetCursorScreenPos(modePos);
            ImGui::Dummy(ImVec2(modeBtnW, modeBtnH));
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s", T("pvp.mirror_tooltip",
                                      "Gunfight-style mode: every 2 rounds both players receive the exact same random primary, pistol, grenades, and attachments (no perks)."));
        }

        // Left side: Crisp match rule chips (Killhouse · First to 7 · 100 HP / No Armor)
        const int hpInt = static_cast<int>(std::lround(daten.values->pvp.maxHealth));
        const std::string chips[3] = {
            std::string(T("pvp.lobby_map_chip", "MAP: KILLHOUSE")),
            Tf("pvp.lobby_ft_chip", "FIRST TO {0}", {std::to_string(roundsToWin)}),
            Tf("pvp.lobby_hp_chip", "{0} HP · NO ARMOR", {std::to_string(hpInt)}),
        };
        const char* chipIcons[3] = {"target", "trophy", "health"};
        float chipX = sa.x + std::round(18.0f * m);
        const float chipLimit = modePos.x - std::round(16.0f * m);
        const float cg = s.fontSize * 0.80f;
        const float cIconH = std::round(15.0f * m);
        d->PushClipRect(ImVec2(sa.x + 8.0f * m, sa.y), ImVec2(chipLimit, sb.y), true);
        for (int ci = 0; ci < 3; ++ci) {
            if (ci > 0) {
                d->AddLine(ImVec2(chipX, sa.y + 14.0f * m), ImVec2(chipX, sb.y - 14.0f * m), IM_COL32(255, 255, 255, 34), 1.0f);
                chipX += std::round(18.0f * m);
            }
            const float iw = icons().width(chipIcons[ci], cIconH);
            menuIconAt(d, chipIcons[ci], chipX, sa.y + std::round(0.5f * (settingsH - cIconH)), cIconH,
                       ci == 0 ? BLUE_LIGHT : (ci == 1 ? styleColor(s.accentLight) : ORANGE_LIGHT));
            chipX += iw + std::round(8.0f * m);
            const ImVec2 cm = s.bold->CalcTextSizeA(cg, 10000.0f, 0.0f, chips[ci].c_str());
            d->AddText(s.bold, cg, ImVec2(chipX, sa.y + std::round(0.5f * (settingsH - cm.y))),
                       IM_COL32(228, 234, 242, 240), chips[ci].c_str());
            chipX += cm.x + std::round(18.0f * m);
        }
        d->PopClipRect();
    }

    // --- 5. Bottom Command Dock (Utility actions left, READY + START DUEL CTAs right) --------
    {
        const float btnH = std::round(50.0f * m);
        const float btnY = dockY + std::round(0.5f * (dockH - btnH));
        const float gap = std::round(10.0f * m);

        // Left: Utility buttons
        float lx = stageX;
        const float wbW = std::round(188.0f * m);
        if (drawPvpLobbyButton(d, "##pvp_wb", T("main_menu.workbench", "WORKBENCH"), ImVec2(lx, btnY), ImVec2(wbW, btnH),
                               IM_COL32(20, 28, 40, 232), IM_COL32(34, 46, 64, 244),
                               IM_COL32(82, 100, 124, 200), IM_COL32(236, 240, 246, 255), "menu_workbench", false, 0.86f)) {
            ergebnis.workbench = true;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("coop.workbench_hint", "Modify weapons and choose loadout (B)"));
        lx += wbW + gap;

        const float progW = std::round(176.0f * m);
        if (drawPvpLobbyButton(d, "##pvp_prog", T("main_menu.progress", "PROGRESSION"), ImVec2(lx, btnY), ImVec2(progW, btnH),
                               IM_COL32(20, 28, 40, 232), IM_COL32(34, 46, 64, 244),
                               IM_COL32(72, 86, 106, 185), IM_COL32(224, 230, 240, 245), "menu_progress", false, 0.84f)) {
            ergebnis.progress = true;
        }
        lx += progW + gap;

        const float setW = std::round(156.0f * m);
        if (drawPvpLobbyButton(d, "##pvp_set", T("main_menu.settings", "SETTINGS"), ImVec2(lx, btnY), ImVec2(setW, btnH),
                               IM_COL32(20, 28, 40, 232), IM_COL32(34, 46, 64, 244),
                               IM_COL32(72, 86, 106, 185), IM_COL32(224, 230, 240, 245), "menu_settings", false, 0.84f)) {
            ergebnis.settings = true;
        }
        lx += setW + gap;

        const float leaveW = std::round(142.0f * m);
        if (drawPvpLobbyButton(d, "##pvp_leave", T("pvp.lobby_leave", "LEAVE"), ImVec2(lx, btnY), ImVec2(leaveW, btnH),
                               IM_COL32(38, 18, 20, 224), IM_COL32(78, 28, 30, 240),
                               IM_COL32(186, 72, 68, 195), IM_COL32(248, 196, 192, 245), "menu_quit", false, 0.84f)) {
            ergebnis.disconnect = true;
        }

        // Right: Primary CTAs (START DUEL rightmost, READY next to it)
        const bool pvpNeedsOpponent = belegt < 2;
        const float startW = std::round(218.0f * m);
        const float readyW = std::round(206.0f * m);
        const float startX = stageX + stageW - startW;
        const float readyX = startX - gap - readyW;

        if (drawPvpLobbyButton(
                d, "##pvp_ready",
                daten.ready ? T("coop.not_ready", "NOT READY") : T("coop.ready", "READY"),
                ImVec2(readyX, btnY), ImVec2(readyW, btnH),
                daten.ready ? IM_COL32(20, 74, 44, 240) : styleColor(s.accent),
                daten.ready ? IM_COL32(28, 98, 58, 248) : styleColor(s.accentLight),
                daten.ready ? READY_GREEN : styleColor(s.accentLight),
                daten.ready ? IM_COL32(226, 255, 236, 255) : IM_COL32(18, 14, 10, 255),
                daten.ready ? "check" : nullptr, false, 0.94f)) {
            ergebnis.toggleReady = true;
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s", T("pvp.lobby_ready_hint", "Once both duelists are ready, the 1v1 match begins"));
        }

        if (drawPvpLobbyButton(
                d, "##pvp_start",
                T("pvp.lobby_start_duel", "START DUEL"),
                ImVec2(startX, btnY), ImVec2(startW, btnH),
                pvpNeedsOpponent ? IM_COL32(26, 32, 42, 220) : IM_COL32(228, 126, 36, 245),
                pvpNeedsOpponent ? IM_COL32(26, 32, 42, 220) : IM_COL32(250, 154, 58, 255),
                pvpNeedsOpponent ? IM_COL32(80, 92, 110, 160) : IM_COL32(255, 206, 134, 255),
                pvpNeedsOpponent ? IM_COL32(150, 160, 174, 210) : IM_COL32(22, 14, 8, 255),
                "menu_play", pvpNeedsOpponent, 0.94f)) {
            ergebnis.start = true;
        }
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
            ImGui::SetTooltip("%s", pvpNeedsOpponent
                                        ? T("pvp.waiting_for_opponent", "Waiting for a second player (2 players required)")
                                        : T("coop.starts_immediately_even_if_not", "Starts immediately, even if not everyone is ready"));
        }
    }

    return ergebnis;
}

} // namespace

// Keeps a row's query up to date: re-queries when the address changed (at earliest at `earliest`,
// so not every typed character starts a query) and otherwise every five seconds.
void Menu::updateServerRow(ServerRow& row, const std::string& address, int port, double now, double earliest) {
    const std::uint16_t p = static_cast<std::uint16_t>(std::clamp(port, 1, 65535));
    const bool changed = row.query.address() != address || row.query.port() != p;
    if (changed) row.shown = ServerStatus{};
    const ServerStatus s = row.query.status();
    const bool running = !changed && s.state != ServerStatus::State::Unknown && !s.done;
    // Keep the last result visible while re-querying (otherwise the row flickers every five seconds).
    if (!changed && s.state != ServerStatus::State::Unknown && s.state != ServerStatus::State::Querying) {
        const bool wasNewMismatch = s.state == ServerStatus::State::Reachable && s.hasInfo &&
                                    s.version != NET_PROTOCOL_VERSION &&
                                    (!row.shown.hasInfo || row.shown.version == NET_PROTOCOL_VERSION);
        row.shown = s;
        if (wasNewMismatch) notifyUpdateRequired(true);
    }
    if (address.empty()) return;
    if ((changed && now >= earliest) || (!changed && !running && now - row.queriedAt > 5.0)) {
        row.query.start(address, p);
        row.queriedAt = now;
        if (row.shown.state == ServerStatus::State::Unknown) row.shown.state = ServerStatus::State::Querying;
    }
}

// ---------------------------------------------------------------------------
// Koop-Reiter: Server, Status mit Ping, Favoriten
// ---------------------------------------------------------------------------
CoopConnectResult Menu::drawCoopConnect(Settings& e, bool verbindet, const std::string& status,
                                                  const std::string& fehler, bool zurueckZumHauptmenue,
                                                  const CoopOnlineData* online, bool pvpMode, bool fortressMode) {
    CoopConnectResult ergebnis;
    if (!ready_) return ergebnis;
    const Style& s = style();
    const float m = s.scale;
    const double jetzt = ImGui::GetTime();
    const bool istOnline = online != nullptr && online->loggedIn;

    const ImVec2 bild = beginneVollsurface("##koop");
    ImDrawList* d = ImGui::GetWindowDrawList();
    if (ImGui::IsWindowAppearing()) {
        ImGui::GetStateStorage()->SetFloat(ImGui::GetID("einblenden"), 0.0f);
        coopEditedAt_ = -1000.0; // query immediately on open
        coopRoomsQueriedAt_ = -1000.0;
    }
    const bool isOfficial = e.coopServerMode == COOP_MODE_OFFICIAL;
    const bool showOnlineRooms = istOnline && isOfficial;
    const bool showSelfHostedPanel = !isOfficial;
    const bool showRightPanel = showOnlineRooms || showSelfHostedPanel;
    if (showOnlineRooms && !verbindet && !online->loadingRooms && jetzt - coopRoomsQueriedAt_ > 5.0) {
        coopRoomsQueriedAt_ = jetzt;
        ergebnis.refreshRooms = true;
    }
    const float einblenden = styleSmooth(ImGui::GetID("einblenden"), 1.0f, 5.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, einblenden);
    const ImU32 dunkel = IM_COL32(4, 6, 9, static_cast<int>(225.0f * einblenden));
    const ImU32 klar = IM_COL32(4, 6, 9, 0);
    d->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(0.62f * bild.x, bild.y), dunkel, klar, klar, dunkel);

    // Keep queries up to date (never blocks: each query runs in its own thread).
    updateServerRow(coopServer_, e.activeCoopServer(), e.activeCoopPort(), jetzt, coopEditedAt_ + 0.6);
    if (!isOfficial) {
        for (std::size_t i = 0; i < coopFavorite_.size(); ++i) {
            if (i < e.coopFavorites.size()) {
                updateServerRow(coopFavorite_[i], e.coopFavorites[i].address, e.coopFavorites[i].port, jetzt, 0.0);
            }
        }
    }

    const float links = std::round(0.062f * bild.x);
    const float breite = std::round(std::min(600.0f * m, showRightPanel ? bild.x * 0.43f : 600.0f * m));
    zeichneUpdateBannerKoop(d, bild, links, m, verbindet);
    // --- Titel ---------------------------------------------------------------
    const float titelGroesse = std::round(76.0f * m);
    const float titelY = std::round(0.085f * bild.y);
    const bool isFortress = !pvpMode && fortressMode;
    d->AddText(s.bold, titelGroesse, ImVec2(links - 0.03f * titelGroesse, titelY), styleColor(s.text),
               pvpMode ? T("pvp.title", "PVP · 1V1")
                       : (isFortress ? T("fortress.coop_title", "OPERATION FORTRESS") : T("coop.co_op", "CO-OP")));
    const float strichY = titelY + titelGroesse * 1.04f;
    d->AddRectFilled(ImVec2(links, strichY), ImVec2(links + 96.0f * m, strichY + std::round(4.0f * m)), styleColor(s.accent));
    d->AddText(s.regular, std::round(21.0f * m), ImVec2(links, strichY + 14.0f * m), styleColor(s.muted),
               pvpMode ? T("pvp.subtitle", "1v1 Duel in Killhouse · First to 7 rounds.")
                       : (isFortress
                              ? T("fortress.coop_subtitle",
                                  "Up to ten players · Base Defense, 4 Sectors & Economy (No Killstreaks / Overdrive).")
                              : T("coop.subtitle", "Up to ten players in Classic Wave Mode.")));

    // --- Tafel mit Server und Status (erst der Inhalt, dann die Tafel dahinter) ------
    const float rand = std::round(22.0f * m);
    const ImVec2 tafelA(links, std::round(strichY + 62.0f * m));
    d->ChannelsSplit(2);
    d->ChannelsSetCurrent(1);
    ImGui::SetCursorScreenPos(ImVec2(tafelA.x + rand, tafelA.y + rand));
    ImGui::BeginGroup();
    ImGui::PushItemWidth(breite - 2.0f * rand);
    ImGui::BeginDisabled(verbindet);

    const float abstand = ImGui::GetStyle().ItemSpacing.x;
    beschriftung(T("coop.server_mode", "SERVER"));
    {
        const char* modeItems[] = {
            T("coop.official_server", "Official Server"),
            T("coop.self_hosted", "Self-Hosted"),
        };
        int modeIdx = isOfficial ? 0 : 1;
        ImGui::SetNextItemWidth(breite - 2.0f * rand);
        if (ImGui::Combo("##server_mode", &modeIdx, modeItems, 2)) {
            e.coopServerMode = modeIdx == 1 ? COOP_MODE_SELF_HOSTED : COOP_MODE_OFFICIAL;
            ergebnis.changed = true;
            coopEditedAt_ = -1000.0;
        }
    }
    ImGui::Dummy(ImVec2(0.0f, 8.0f * m));

    const float knopfHoehe = std::round(46.0f * m);
    if (isOfficial) {
        const ImVec2 cardA = ImGui::GetCursorScreenPos();
        const float cardW = breite - 2.0f * rand;
        const float cardH = std::round(64.0f * m);
        const ImVec2 cardB(cardA.x + cardW, cardA.y + cardH);
        d->AddRectFilled(cardA, cardB, styleColor(s.bg, 0.78f), 2.0f * m);
        d->AddRectFilled(cardA, ImVec2(cardA.x + std::round(3.0f * m), cardB.y), styleColor(s.accent));
        d->AddText(s.bold, s.fontSize * 1.05f, ImVec2(cardA.x + 14.0f * m, cardA.y + 8.0f * m),
                   styleColor(s.text), T("coop.official_server_eu", "Official Server (EU)"));
        zeichneStatus(d, ImVec2(cardA.x + 14.0f * m, cardA.y + 8.0f * m + s.fontSize * 1.25f),
                      beschreibe(coopServer_.shown), s.fontSize * 0.92f);
        ImGui::Dummy(ImVec2(cardW, cardH));
        ImGui::EndDisabled();

        ImGui::Dummy(ImVec2(0.0f, 4.0f * m));
        if (verbindet && !status.empty()) ImGui::TextColored(s.warning, "%s", Tw(status).c_str());
        if (!fehler.empty()) {
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + cardW);
            ImGui::TextColored(s.bad, "%s", Tw(fehler).c_str());
            ImGui::PopTextWrapPos();
        }
        ImGui::Dummy(ImVec2(0.0f, 6.0f * m));

        if (!verbindet) {
            if (istOnline) {
                ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + cardW);
                ImGui::PushFont(s.regular, s.fontSize * 0.84f);
                ImGui::TextColored(s.muted, "%s",
                                   T("coop.official_online_hint", "Signed in – create or join a room on the right."));
                ImGui::PopFont();
                ImGui::PopTextWrapPos();
            } else {
                ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + cardW);
                ImGui::PushFont(s.regular, s.fontSize * 0.88f);
                ImGui::TextColored(s.muted, "%s",
                                   T("coop.official_login_hint", "Sign in to an online account to play on the official server, or switch to Self-Hosted above."));
                ImGui::PopFont();
                ImGui::PopTextWrapPos();
                ImGui::Dummy(ImVec2(0.0f, 8.0f * m));
                if (styleButton(T("account.log_in", "LOG IN"), ImVec2(cardW, knopfHoehe), true)) {
                    ergebnis.openAccount = true;
                }
            }
        } else {
            if (styleButton(T("coop.cancel", "CANCEL"), ImVec2(std::round(0.5f * (cardW - abstand)), knopfHoehe))) ergebnis.cancel = true;
        }
    } else {
        const float portBreite = std::round(120.0f * m);
        beschriftung(T("coop.server_address", "SERVER ADDRESS"));
        ImGui::SameLine(breite - 2.0f * rand - portBreite);
        beschriftung(T("coop.port", "PORT"));
        char serverBuf[128] = {};
        std::snprintf(serverBuf, sizeof serverBuf, "%s", e.coopServer.c_str());
        ImGui::SetNextItemWidth(breite - 2.0f * rand - portBreite - abstand);
        if (ImGui::InputText("##server", serverBuf, sizeof serverBuf)) {
            e.coopServer = serverBuf;
            ergebnis.changed = true;
            coopEditedAt_ = jetzt;
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(portBreite);
        if (ImGui::InputInt("##port", &e.coopPort, 0, 0)) {
            e.coopPort = std::clamp(e.coopPort, 1, 65535);
            ergebnis.changed = true;
            coopEditedAt_ = jetzt;
        }
        ImGui::EndDisabled();

        // Status des Servers im Adressfeld.
        ImGui::Dummy(ImVec2(0.0f, 2.0f * m));
        {
            const ImVec2 ort = ImGui::GetCursorScreenPos();
            zeichneStatus(d, ort, beschreibe(coopServer_.shown), s.fontSize);
            ImGui::Dummy(ImVec2(breite - 2.0f * rand, s.fontSize * 1.25f));
        }
        if (verbindet && !status.empty()) ImGui::TextColored(s.warning, "%s", Tw(status).c_str());
        if (!fehler.empty()) {
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + breite - 2.0f * rand);
            ImGui::TextColored(s.bad, "%s", Tw(fehler).c_str());
            ImGui::PopTextWrapPos();
        }
        ImGui::Dummy(ImVec2(0.0f, 4.0f * m));

        if (!verbindet) {
            ImGui::BeginDisabled(e.coopServer.empty());
            if (styleButton(T("coop.test_connection", "TEST CONNECTION"), ImVec2(breite - 2.0f * rand, knopfHoehe), false)) {
                const std::uint16_t p = static_cast<std::uint16_t>(std::clamp(e.coopPort, 1, 65535));
                coopServer_.shown = ServerStatus{};
                coopServer_.shown.state = ServerStatus::State::Querying;
                coopServer_.query.start(e.coopServer, p);
                coopServer_.queriedAt = jetzt;
            }
            ImGui::EndDisabled();
            // Als Favorit merken, mit eigenem Namen: nur, wenn dieser Server noch nicht in der Liste steht und Platz ist.
            bool schonFavorit = false;
            for (const CoopFavorite& f : e.coopFavorites) schonFavorit = schonFavorit || (f.address == e.coopServer && f.port == e.coopPort);
            const bool voll = static_cast<int>(e.coopFavorites.size()) >= COOP_FAVORITES_MAX;
            ImGui::Dummy(ImVec2(0.0f, 2.0f * m));
            ImGui::BeginDisabled(schonFavorit || voll || e.coopServer.empty());
            const float merkenBreite = std::round(230.0f * m);
            const float feldHoehe = ImGui::GetFrameHeight();
            ImGui::SetNextItemWidth(breite - 2.0f * rand - merkenBreite - abstand);
            ImGui::InputTextWithHint("##favoritname", T("coop.name_for_the_favorite_e", "Name for the favorite (e.g. My Server)"), coopFavoriteName_,
                                     sizeof coopFavoriteName_);
            ImGui::SameLine();
            if (styleButton(schonFavorit ? T("coop.is_favorite", "IS FAVORITE")
                                       : (voll ? T("coop.favorites_full", "FAVORITES FULL") : T("coop.save_as_favorite", "SAVE AS FAVORITE")),
                          ImVec2(merkenBreite, feldHoehe))) {
                CoopFavorite f;
                f.name = coopFavoriteName_[0] != '\0' ? std::string(coopFavoriteName_) : e.coopServer;
                f.address = e.coopServer;
                f.port = e.coopPort;
                e.coopFavorites.push_back(f);
                coopFavoriteName_[0] = '\0';
                ergebnis.changed = true;
            }
            ImGui::EndDisabled();
        } else {
            if (styleButton(T("coop.cancel", "CANCEL"), ImVec2(std::round(0.5f * (breite - 2.0f * rand - abstand)), knopfHoehe))) ergebnis.cancel = true;
        }
    }
    ImGui::PopItemWidth();
    ImGui::EndGroup();
    const ImVec2 tafelB(tafelA.x + breite, ImGui::GetItemRectMax().y + rand);
    d->ChannelsSetCurrent(0);
    stylePanel(d, tafelA, tafelB, 0.90f);
    d->ChannelsMerge();

    // --- Favoriten (nur Self-Hosted) -------------------------------------------
    float y = tafelB.y + std::round(26.0f * m);
    if (!isOfficial) {
        d->AddText(s.regular, s.fontSize * 0.86f, ImVec2(links, y), styleColor(s.muted),
                   e.coopFavorites.empty() ? T("coop.favorites_none_saved_yet", "FAVORITES  ·  none saved yet") : T("coop.favorites", "FAVORITES"));
        y += std::round(26.0f * m);
        const float zeilenHoehe = std::round(54.0f * m);
        int loeschen = -1;
        ImGui::BeginDisabled(verbindet);
        for (int i = 0; i < static_cast<int>(e.coopFavorites.size()) && i < COOP_FAVORITES_MAX; ++i) {
            CoopFavorite& f = e.coopFavorites[static_cast<std::size_t>(i)];
            ImGui::PushID(i);
            const ImVec2 a(links, y);
            const ImVec2 b(links + breite, y + zeilenHoehe - 4.0f * m);
            const float knopfX = b.x - std::round(40.0f * m);
            ImGui::SetCursorScreenPos(a);
            const bool gewaehlt = f.address == e.coopServer && f.port == e.coopPort;
            const bool klick = menuHotspot("zeile", ImVec2(knopfX - a.x - 4.0f * m, b.y - a.y));
            const bool ueber = ImGui::IsItemHovered();
            const float t = styleSmooth(ImGui::GetItemID(), ueber ? 1.0f : 0.0f);
            d->AddRectFilled(a, b, styleColor(s.bg, 0.78f + 0.12f * t));
            d->AddRectFilled(a, ImVec2(a.x + std::round(3.0f * m), b.y), styleColor(gewaehlt ? s.accent : s.line, gewaehlt ? 1.0f : 0.4f + 0.6f * t));
            const float tx = a.x + std::round(16.0f * m);
            d->AddText(s.bold, s.fontSize, ImVec2(tx, a.y + 5.0f * m), styleColor(gewaehlt ? s.accent : s.text), f.name.c_str());
            const std::string adresse = f.address + ":" + std::to_string(f.port);
            if (f.name != f.address) {
                d->AddText(s.regular, s.fontSize * 0.82f, ImVec2(tx, a.y + 5.0f * m + s.fontSize * 1.08f), styleColor(s.muted), adresse.c_str());
            }
            const StatusText st = beschreibe(coopFavorite_[static_cast<std::size_t>(i)].shown);
            const float sb = statusBreite(st, s.fontSize * 0.9f);
            ImGui::PushClipRect(ImVec2(tx + 180.0f * m, a.y), ImVec2(knopfX - 6.0f * m, b.y), true);
            zeichneStatus(d, ImVec2(std::max(knopfX - 12.0f * m - sb, tx + 180.0f * m), a.y + 0.5f * (b.y - a.y - s.fontSize * 0.9f) - 1.0f), st,
                          s.fontSize * 0.9f);
            ImGui::PopClipRect();
            if (klick) {
                e.coopServer = f.address;
                e.coopPort = f.port;
                ergebnis.changed = true;
                coopEditedAt_ = -1000.0;
            }
            // Kleines Kreuz: den Favoriten entfernen.
            ImGui::SetCursorScreenPos(ImVec2(knopfX, a.y));
            const bool weg = menuHotspot("weg", ImVec2(b.x - knopfX, b.y - a.y));
            const float tw = styleSmooth(ImGui::GetItemID(), ImGui::IsItemHovered() ? 1.0f : 0.0f);
            const ImVec2 mitte(0.5f * (knopfX + b.x), 0.5f * (a.y + b.y));
            const float k = std::round(6.0f * m);
            const ImU32 kreuz = styleColor(tw > 0.5f ? s.bad : s.muted, 0.55f + 0.45f * tw);
            d->AddLine(ImVec2(mitte.x - k, mitte.y - k), ImVec2(mitte.x + k, mitte.y + k), kreuz, std::max(1.5f, 2.0f * m));
            d->AddLine(ImVec2(mitte.x - k, mitte.y + k), ImVec2(mitte.x + k, mitte.y - k), kreuz, std::max(1.5f, 2.0f * m));
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("coop.remove_favorite", "Remove favorite"));
            if (weg) loeschen = i;
            ImGui::PopID();
            y += zeilenHoehe;
        }
        ImGui::EndDisabled();
        if (loeschen >= 0) {
            e.coopFavorites.erase(e.coopFavorites.begin() + loeschen);
            // Queries shift up with the list (otherwise the deleted server's status would briefly appear on the next one).
            for (auto& row : coopFavorite_) row.shown = ServerStatus{};
            ergebnis.changed = true;
        }
    }

    // --- Online rooms on the right (only when loggedIn & Official mode, M6) -------------------
    if (showOnlineRooms) {
        const float rLinks = links + breite + std::round(32.0f * m);
        const float rBreite = std::max(std::round(340.0f * m), bild.x - links - rLinks);
        const ImVec2 rA(rLinks, tafelA.y);
        d->ChannelsSplit(2);
        d->ChannelsSetCurrent(1);
        ImGui::SetCursorScreenPos(ImVec2(rA.x + rand, rA.y + rand));
        ImGui::BeginGroup();
        ImGui::BeginDisabled(verbindet);

        styleHeading(pvpMode ? T("pvp.online_rooms", "1V1 DUEL ROOMS")
                             : (isFortress ? T("fortress.online_rooms", "FORTRESS ROOMS")
                                           : T("coop.online_rooms", "ONLINE ROOMS")),
                     1.12f);
        ImGui::PushFont(s.regular, s.fontSize * 0.85f);
        ImGui::TextColored(s.muted, "%s",
                           Tf("coop.signed_in_as_server_save", "Signed in as {0} · server save active", {online->username}).c_str());
        ImGui::PopFont();
        ImGui::Dummy(ImVec2(0.0f, 10.0f * m));

        const float innenR = rBreite - 2.0f * rand;
        const float knopfH = std::round(44.0f * m);
        static bool s_koopRaumHardcore = false;
        static bool s_pvpRaumMirror = false;
        if (styleButton(pvpMode ? T("pvp.create_room", "CREATE NEW 1V1 ROOM")
                                : (isFortress ? T("fortress.create_room", "CREATE NEW FORTRESS ROOM")
                                              : T("coop.create_new_co_op_room", "CREATE NEW CO-OP ROOM")),
                        ImVec2(innenR, knopfH), true)) {
            ergebnis.createRoom = true;
            ergebnis.privateRoom = coopRoomPrivate_;
            ergebnis.hardcore = pvpMode ? false : s_koopRaumHardcore;
            ergebnis.fortress = isFortress;
            ergebnis.mirrorRandom = pvpMode ? s_pvpRaumMirror : false;
        }
        ImGui::Checkbox(T("coop.private_room_4_character_code", "Private room (4-character code only)"), &coopRoomPrivate_);
        if (pvpMode) {
            ImGui::Checkbox(T("pvp.mirror_checkbox", "Mirror Random Weapon (same random kit every 2 rounds)"), &s_pvpRaumMirror);
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s", T("pvp.mirror_tooltip",
                                          "Gunfight-style mode: every 2 rounds both players receive the exact same random primary, pistol, grenades, and attachments (no perks)."));
            }
        } else {
            const std::string hcCheck = std::string(T("hardcore.hardcore_mode", "Hardcore Mode")) + " (" + T("hardcore.k_200_xp", "+200 % XP") + ")";
            ImGui::Checkbox(hcCheck.c_str(), &s_koopRaumHardcore);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("hardcore.hardcore_rules_50_health_and", "Hardcore Rules:\n• 50 % Health and Armor\n• No automatic health regeneration\n• Friendly Fire active in Co-op (team fire damages teammates)\n• All weapons and enemies deal significantly more damage\n• Minimal HUD (no crosshair, reduced compass)\n• Reward: +200 % Player and Weapon XP (3× XP)"));
        }
        ImGui::Dummy(ImVec2(0.0f, 10.0f * m));

        beschriftung(T("coop.join_with_room_code", "JOIN WITH ROOM CODE"));
        const float codeKnopfB = std::round(170.0f * m);
        ImGui::SetNextItemWidth(std::max(100.0f * m, innenR - codeKnopfB - abstand));
        ImGui::InputTextWithHint("##raumcode", Tw("e.g. K7M2"), coopRoomCode_, 6, ImGuiInputTextFlags_CharsUppercase | ImGuiInputTextFlags_CharsNoBlank);
        ImGui::SameLine();
        const bool hatCode = coopRoomCode_[0] != '\0';
        ImGui::BeginDisabled(!hatCode);
        if (styleButton(T("coop.join", "JOIN"), ImVec2(codeKnopfB, ImGui::GetFrameHeight()))) {
            ergebnis.joinRoom = true;
            ergebnis.roomCode = coopRoomCode_;
        }
        ImGui::EndDisabled();

        ImGui::Dummy(ImVec2(0.0f, 14.0f * m));
        beschriftung(pvpMode ? T("pvp.open_rooms", "OPEN 1V1 ROOMS") : T("coop.open_rooms", "OPEN ROOMS"));
        ImGui::SameLine(innenR - std::round(130.0f * m));
        if (styleButton(online->loadingRooms ? T("coop.loading", "LOADING …") : T("coop.reload", "RELOAD"),
                      ImVec2(std::round(130.0f * m), std::round(28.0f * m)))) {
            coopRoomsQueriedAt_ = jetzt;
            ergebnis.refreshRooms = true;
        }
        ImGui::Dummy(ImVec2(0.0f, 6.0f * m));

        std::vector<const OpenRoomInfo*> filteredRooms;
        filteredRooms.reserve(online->rooms.size());
        for (const OpenRoomInfo& r : online->rooms) {
            if (pvpMode) {
                if (r.isPvp1v1) filteredRooms.push_back(&r);
            } else {
                if (!r.isPvp1v1 && r.fortress == isFortress) filteredRooms.push_back(&r);
            }
        }

        if (filteredRooms.empty()) {
            ImGui::TextColored(
                s.muted, "%s",
                pvpMode ? T("pvp.no_open_rooms", "No open 1v1 rooms right now – create a new duel above.")
                        : (isFortress
                               ? T("fortress.no_open_rooms",
                                   "No open Operation Fortress rooms right now – create a new one above.")
                               : T("coop.no_open_rooms_right_now", "No open rooms right now – just create a new one.")));
        } else {
            const float zeileH = std::round(50.0f * m);
            const std::size_t anzahlRaeume = std::min<std::size_t>(filteredRooms.size(), static_cast<std::size_t>(MAX_COOP_ROOMS));
            const bool scrollen = anzahlRaeume > 5;
            if (scrollen) {
                const float verfuegbarH = std::max(std::round(220.0f * m), bild.y - ImGui::GetCursorScreenPos().y - rand - std::round(24.0f * m));
                const float listeH = std::min(static_cast<float>(anzahlRaeume) * zeileH + 4.0f * m, std::min(verfuegbarH, std::round(320.0f * m)));
                ImGui::BeginChild("##rooms_liste", ImVec2(innenR, listeH), ImGuiChildFlags_NavFlattened);
            }
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const float zeilenB = scrollen ? std::max(innenR - std::round(14.0f * m), std::round(240.0f * m)) : innenR;
            for (std::size_t i = 0; i < anzahlRaeume; ++i) {
                const OpenRoomInfo& r = *filteredRooms[i];
                const bool voll = r.players >= r.maxPlayers || (pvpMode && r.inGame);
                ImGui::PushID(static_cast<int>(i));
                const ImVec2 za = ImGui::GetCursorScreenPos();
                const ImVec2 zb(za.x + zeilenB, za.y + zeileH - 4.0f * m);
                dl->AddRectFilled(za, zb, styleColor(s.bg, 0.80f));
                const ImVec4 streifenFarbe = voll ? s.warning : (r.inGame ? s.accent : s.good);
                dl->AddRectFilled(za, ImVec2(za.x + std::round(3.0f * m), zb.y), styleColor(streifenFarbe));
                const float tx = za.x + std::round(12.0f * m);
                const std::string titel = r.hostName + "  [" + r.code + "]";
                dl->AddText(s.bold, s.fontSize * 0.96f, ImVec2(tx, za.y + 4.0f * m), styleColor(s.text), titel.c_str());
                if (r.hardcore && !pvpMode) {
                    const ImVec2 titelMass = s.bold->CalcTextSizeA(s.fontSize * 0.96f, 10000.0f, 0.0f, titel.c_str());
                    const char* hcTag = T("coop.hardcore", "HARDCORE");
                    const float hcG = s.fontSize * 0.72f;
                    const ImVec2 hcMass = s.bold->CalcTextSizeA(hcG, 10000.0f, 0.0f, hcTag);
                    const ImVec2 ha(tx + titelMass.x + 8.0f * m, za.y + 5.0f * m);
                    const ImVec2 hb(ha.x + hcMass.x + 10.0f * m, ha.y + hcG + 4.0f * m);
                    dl->AddRectFilled(ha, hb, IM_COL32(198, 42, 34, 238), 3.0f * m);
                    dl->AddText(s.bold, hcG, ImVec2(ha.x + 5.0f * m, ha.y + 2.0f * m), IM_COL32(255, 240, 236, 255), hcTag);
                } else if (pvpMode && r.mirrorRandom) {
                    const ImVec2 titelMass = s.bold->CalcTextSizeA(s.fontSize * 0.96f, 10000.0f, 0.0f, titel.c_str());
                    const char* mTag = T("pvp.mirror_short", "MIRROR");
                    const float mg = s.fontSize * 0.72f;
                    const ImVec2 mMass = s.bold->CalcTextSizeA(mg, 10000.0f, 0.0f, mTag);
                    const ImVec2 ha(tx + titelMass.x + 8.0f * m, za.y + 5.0f * m);
                    const ImVec2 hb(ha.x + mMass.x + 10.0f * m, ha.y + mg + 4.0f * m);
                    dl->AddRectFilled(ha, hb, IM_COL32(175, 126, 24, 235), 3.0f * m);
                    dl->AddText(s.bold, mg, ImVec2(ha.x + 5.0f * m, ha.y + 2.0f * m), IM_COL32(255, 248, 224, 255), mTag);
                }
                const std::string spStr = std::to_string(r.players);
                const std::string maxStr = std::to_string(r.maxPlayers);
                const std::string info =
                    r.inGame
                        ? (pvpMode
                               ? Tf("pvp.room_in_duel", "{0}/{1} players  ·  Duel in progress", {spStr, maxStr})
                               : (r.wave > 0
                                      ? Tf("coop.players_running_wave", "{0}/{1} players  ·  Running · Wave {2}", {spStr, maxStr, std::to_string(r.wave)})
                                      : Tf("coop.players_running_preparation", "{0}/{1} players  ·  Running · Preparation", {spStr, maxStr})))
                        : Tf("coop.players_in_lobby", "{0}/{1} players  ·  in lobby", {spStr, maxStr});
                dl->AddText(s.regular, s.fontSize * 0.82f, ImVec2(tx, za.y + 4.0f * m + s.fontSize * 1.05f),
                            styleColor(r.inGame && !voll ? s.accentLight : s.muted), info.c_str());
                const float jb = std::round(134.0f * m);
                const float jh = std::round(32.0f * m);
                ImGui::SetCursorScreenPos(ImVec2(zb.x - jb - 8.0f * m, za.y + 0.5f * ((zb.y - za.y) - jh)));
                ImGui::BeginDisabled(voll);
                const char* knopfText =
                    voll ? (pvpMode && r.inGame ? T("pvp.in_match", "IN MATCH") : T("coop.full", "FULL"))
                         : (r.inGame ? T("coop.join_late", "JOIN LATE") : T("coop.join", "JOIN"));
                if (styleButton(knopfText, ImVec2(jb, jh), true)) {
                    ergebnis.joinRoom = true;
                    ergebnis.roomCode = r.code;
                }
                ImGui::EndDisabled();
                // Die Zeile als ein Element anmelden: Nur den Cursor weiterzusetzen mag ImGui nicht (sonst roter Rand
                // and "Message from Dear ImGui"). The next line starts exactly rowH lower as before.
                ImGui::SetCursorScreenPos(za);
                ImGui::Dummy(ImVec2(zeilenB, zeileH - ImGui::GetStyle().ItemSpacing.y));
                ImGui::PopID();
            }
            if (scrollen) ImGui::EndChild();
        }

        ImGui::EndDisabled();
        ImGui::EndGroup();
        const ImVec2 rB(rA.x + rBreite, ImGui::GetItemRectMax().y + rand);
        d->ChannelsSetCurrent(0);
        stylePanel(d, rA, rB, 0.90f);
        d->ChannelsMerge();
    } else if (showSelfHostedPanel) {
        const float rLinks = links + breite + std::round(32.0f * m);
        const float rBreite = std::max(std::round(340.0f * m), bild.x - links - rLinks);
        const ImVec2 rA(rLinks, tafelA.y);
        d->ChannelsSplit(2);
        d->ChannelsSetCurrent(1);
        ImGui::SetCursorScreenPos(ImVec2(rA.x + rand, rA.y + rand));
        ImGui::BeginGroup();
        ImGui::BeginDisabled(verbindet);

        styleHeading(pvpMode ? T("pvp.self_hosted_lobby", "SELF-HOSTED 1V1 LOBBY")
                             : T("coop.self_hosted_lobby", "SELF-HOSTED LOBBY"), 1.12f);
        ImGui::PushFont(s.regular, s.fontSize * 0.85f);
        const char* subLabel =
            pvpMode
                ? ((coopServer_.shown.state == ServerStatus::State::Reachable && coopServer_.shown.openMode)
                       ? T("pvp.self_hosted_subtitle_open", "Direct UDP 1v1 duel · all unlocked")
                       : T("pvp.self_hosted_subtitle", "Direct UDP 1v1 duel · local save"))
                : ((coopServer_.shown.state == ServerStatus::State::Reachable && coopServer_.shown.openMode)
                       ? T("coop.self_hosted_subtitle_open", "Direct UDP co-op · all unlocked")
                       : T("coop.self_hosted_subtitle", "Direct UDP co-op · local save"));
        ImGui::TextColored(s.muted, "%s", subLabel);
        ImGui::PopFont();
        ImGui::Dummy(ImVec2(0.0f, 10.0f * m));

        const float innenR = rBreite - 2.0f * rand;
        const ImVec2 cardA = ImGui::GetCursorScreenPos();
        const float cardH = std::round(64.0f * m);
        const ImVec2 cardB(cardA.x + innenR, cardA.y + cardH);
        d->AddRectFilled(cardA, cardB, styleColor(s.bg, 0.80f), 2.0f * m);
        ImVec4 stripeColor = s.line;
        if (coopServer_.shown.state == ServerStatus::State::Reachable) {
            const bool warn = coopServer_.shown.hasInfo &&
                              (coopServer_.shown.version != NET_PROTOCOL_VERSION ||
                               coopServer_.shown.players >= coopServer_.shown.maxPlayers);
            stripeColor = warn ? s.warning : s.good;
        } else if (coopServer_.shown.state == ServerStatus::State::Unreachable) {
            stripeColor = s.bad;
        }
        d->AddRectFilled(cardA, ImVec2(cardA.x + std::round(3.0f * m), cardB.y), styleColor(stripeColor));
        const std::string hostTitle =
            e.coopServer.empty() ? std::string(T("coop.no_server_entered", "No server entered"))
                                 : (e.coopServer + ":" + std::to_string(e.coopPort));
        d->PushClipRect(ImVec2(cardA.x + 14.0f * m, cardA.y), ImVec2(cardB.x - 10.0f * m, cardB.y), true);
        d->AddText(s.bold, s.fontSize * 1.02f, ImVec2(cardA.x + 14.0f * m, cardA.y + 8.0f * m),
                   styleColor(s.text), hostTitle.c_str());
        zeichneStatus(d, ImVec2(cardA.x + 14.0f * m, cardA.y + 8.0f * m + s.fontSize * 1.25f),
                      beschreibe(coopServer_.shown), s.fontSize * 0.90f);
        d->PopClipRect();
        ImGui::Dummy(ImVec2(innenR, cardH));
        ImGui::Dummy(ImVec2(0.0f, 10.0f * m));

        const float knopfH = std::round(44.0f * m);
        const char* joinLabel =
            pvpMode
                ? T("pvp.join_self_hosted", "JOIN 1V1 LOBBY")
                : ((coopServer_.shown.state == ServerStatus::State::Reachable && coopServer_.shown.hasInfo && coopServer_.shown.inGame)
                       ? T("coop.join_running_match", "JOIN RUNNING MATCH")
                       : T("coop.join_lobby", "JOIN LOBBY"));
        ImGui::BeginDisabled(e.coopServer.empty());
        if (styleButton(joinLabel, ImVec2(innenR, knopfH), true)) ergebnis.connect = true;
        ImGui::EndDisabled();
        ImGui::Dummy(ImVec2(0.0f, 6.0f * m));

        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + innenR);
        ImGui::PushFont(s.regular, s.fontSize * 0.84f);
        ImGui::TextColored(s.muted, "%s",
                           pvpMode
                               ? T("pvp.self_hosted_hint", "Joins the 1v1 PvP lobby on the self-hosted server on the left (same milly_server binary, UDP). Uses your local save data – no online account required.")
                               : T("coop.self_hosted_hint", "Joins the lobby on the self-hosted server on the left (UDP). Uses your local save data – no online account required."));
        ImGui::PopFont();
        ImGui::PopTextWrapPos();

        ImGui::EndDisabled();
        ImGui::EndGroup();
        const ImVec2 rB(rA.x + rBreite, ImGui::GetItemRectMax().y + rand);
        d->ChannelsSetCurrent(0);
        stylePanel(d, rA, rB, 0.90f);
        d->ChannelsMerge();
    }

    // --- Back -------------------------------------------------------------------
    if (!verbindet) {
        ImGui::SetCursorScreenPos(ImVec2(links, std::min(y + 14.0f * m, bild.y - std::round(0.13f * bild.y))));
        if (styleMenuRow(zurueckZumHauptmenue ? T("common.back", "BACK") : T("coop.single_player", "SINGLE PLAYER"),
                           zurueckZumHauptmenue ? T("common.to_main_menu_esc", "To Main Menu (Esc)")
                                                : T("coop.continue_without_co_op_esc", "Continue without co-op (Esc)"),
                           std::round(520.0f * m))) {
            ergebnis.singleplayer = true;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !ImGui::IsAnyItemActive()) ergebnis.singleplayer = true;
        if (!zurueckZumHauptmenue &&
            styleMenuRow(T("pause.quit_game", "QUIT GAME"), T("common.back_to_windows", "Back to Windows"),
                           std::round(520.0f * m))) {
            ergebnis.quit = true;
        }
    }

    ImGui::PopStyleVar();
    ImGui::End();
    return ergebnis;
}

// ---------------------------------------------------------------------------
// Co-op lobby: nameplates under the characters, buttons on the left
// ---------------------------------------------------------------------------
CoopLobbyResult Menu::drawCoopLobby(const CoopLobbyData& daten) {
    CoopLobbyResult ergebnis;
    if (!ready_ || !daten.lobby || !daten.values) return ergebnis;
    const Style& s = style();
    const float m = s.scale;
    const PacketLobbyState& lobby = *daten.lobby;

    const ImVec2 bild = beginneVollsurface("##lobby");
    ImDrawList* d = ImGui::GetWindowDrawList();
    if (ImGui::IsWindowAppearing()) ImGui::GetStateStorage()->SetFloat(ImGui::GetID("einblenden"), 0.0f);
    const float einblenden = styleSmooth(ImGui::GetID("einblenden"), 1.0f, 5.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, einblenden);
    if (lobby.isPvp1v1) {
        ergebnis = drawPvp1v1Lobby(daten, d, bild, einblenden);
        ImGui::PopStyleVar();
        ImGui::End();
        return ergebnis;
    }
    const ImU32 dunkel = IM_COL32(4, 6, 9, static_cast<int>(215.0f * einblenden));
    const ImU32 klar = IM_COL32(4, 6, 9, 0);
    d->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(0.52f * bild.x, bild.y), dunkel, klar, klar, dunkel);
    const ImU32 unten = IM_COL32(4, 6, 9, static_cast<int>(170.0f * einblenden));
    d->AddRectFilledMultiColor(ImVec2(0.0f, 0.74f * bild.y), ImVec2(bild.x, bild.y), klar, klar, unten, unten);

    const float links = std::round(0.062f * bild.x);
    zeichneUpdateBannerKoop(d, bild, links, m, false);
    const bool isPvp = lobby.isPvp1v1;
    const int maxSlots = isPvp ? 2 : MAX_COOP_PLAYERS;
    int belegt = 0, readyZahl = 0, hostPlatz = -1;
    for (int i = 0; i < maxSlots; ++i) {
        const LobbyPlayerInfo& info = lobby.players[static_cast<std::size_t>(i)];
        if (info.occupied && hostPlatz < 0) hostPlatz = i;
        belegt += info.occupied ? 1 : 0;
        readyZahl += info.occupied && info.ready ? 1 : 0;
    }

    // --- Titel ---------------------------------------------------------------
    const float titelGroesse = std::round(76.0f * m);
    const float titelY = std::round(0.085f * bild.y);
    d->AddText(s.bold, titelGroesse, ImVec2(links - 0.03f * titelGroesse, titelY), styleColor(s.text),
               isPvp ? T("pvp.lobby_title", "1V1 LOBBY")
                     : (lobby.fortress ? T("fortress.lobby_title", "FORTRESS LOBBY") : T("coop.lobby", "LOBBY")));
    const float strichY = titelY + titelGroesse * 1.04f;
    d->AddRectFilled(ImVec2(links, strichY), ImVec2(links + 96.0f * m, strichY + std::round(4.0f * m)), styleColor(s.accent));
    const std::string codeZusatz =
        (!lobby.roomCode.empty() && lobby.roomCode != "LOKAL" && lobby.roomCode != "PVP1" && lobby.roomCode != "FORT")
            ? (std::string(Tw("Room code: ")) + lobby.roomCode + (lobby.roomPrivate ? Tw(" (Private)  ·  ") : Tw("  ·  ")))
            : std::string();
    const std::string unter =
        codeZusatz +
        (lobby.openMode
             ? Tf("coop.of_players_ready_all_unlocked", "{0} of {1} players  ·  {2} ready  ·  all unlocked, nothing is saved",
                  {std::to_string(belegt), std::to_string(maxSlots), std::to_string(readyZahl)})
             : Tf("coop.of_players_ready_each_with", "{0} of {1} players  ·  {2} ready  ·  each with their own save data",
                  {std::to_string(belegt), std::to_string(maxSlots), std::to_string(readyZahl)}));
    d->AddText(s.regular, std::round(21.0f * m), ImVec2(links, strichY + 14.0f * m), styleColor(s.muted), unter.c_str());

    // Hardcore / Mirror Random Weapon notice visible for all players in the lobby
    float knopfStartY = std::round(strichY + 70.0f * m);
    if (isPvp && lobby.mirrorRandom) {
        const float badgeY = strichY + 46.0f * m;
        const float badgeH = std::round(30.0f * m);
        const char* mrHinweis = T("pvp.lobby_mirror_banner", "Mirror Random Weapon active · Same random kit every 2 rounds (no perks)");
        const ImVec2 tm = s.bold->CalcTextSizeA(s.fontSize * 0.90f, 10000.0f, 0.0f, mrHinweis);
        const ImVec2 ba(links, badgeY);
        const ImVec2 bb(links + tm.x + 28.0f * m, badgeY + badgeH);
        d->AddRectFilled(ba, bb, IM_COL32(110, 78, 16, 225), 3.0f * m);
        d->AddRectFilled(ba, ImVec2(ba.x + std::round(4.0f * m), bb.y), IM_COL32(250, 198, 66, 255));
        d->AddText(s.bold, s.fontSize * 0.90f, ImVec2(ba.x + 14.0f * m, ba.y + 0.5f * (badgeH - s.fontSize * 0.90f)),
                   IM_COL32(255, 244, 215, 255), mrHinweis);
        knopfStartY = std::round(badgeY + badgeH + 20.0f * m);
    } else if (!isPvp && (lobby.hardcore || lobby.fortress)) {
        float badgeY = strichY + 46.0f * m;
        const float badgeH = std::round(30.0f * m);
        if (lobby.fortress) {
            const char* ftHinweis = T("fortress.lobby_banner",
                                      "Operation Fortress · Base Defense & Economy · No Killstreaks / Overdrive");
            const float sh = std::round(18.0f * m);
            const ImVec2 tm = s.bold->CalcTextSizeA(s.fontSize * 0.90f, 10000.0f, 0.0f, ftHinweis);
            const ImVec2 ba(links, badgeY);
            const ImVec2 bb(links + sh + tm.x + 28.0f * m, badgeY + badgeH);
            d->AddRectFilled(ba, bb, IM_COL32(20, 68, 92, 224), 3.0f * m);
            d->AddRectFilled(ba, ImVec2(ba.x + std::round(4.0f * m), bb.y), IM_COL32(82, 214, 255, 255));
            menuIconAt(d, "fortress_crest", ba.x + 10.0f * m, ba.y + 0.5f * (badgeH - sh), sh,
                       IM_COL32(190, 240, 255, 255));
            d->AddText(s.bold, s.fontSize * 0.90f, ImVec2(ba.x + 16.0f * m + sh, ba.y + 0.5f * (badgeH - s.fontSize * 0.90f)),
                       IM_COL32(226, 246, 255, 255), ftHinweis);
            badgeY += badgeH + 8.0f * m;
        }
        if (lobby.hardcore) {
            const char* hcHinweis = T("hardcore.hardcore_mode_active_friendly_fire", "Hardcore Mode active · Friendly Fire ON · +200 % XP");
            const float sh = std::round(18.0f * m);
            const ImVec2 tm = s.bold->CalcTextSizeA(s.fontSize * 0.90f, 10000.0f, 0.0f, hcHinweis);
            const ImVec2 ba(links, badgeY);
            const ImVec2 bb(links + sh + tm.x + 28.0f * m, badgeY + badgeH);
            d->AddRectFilled(ba, bb, IM_COL32(145, 28, 22, 220), 3.0f * m);
            d->AddRectFilled(ba, ImVec2(ba.x + std::round(4.0f * m), bb.y), IM_COL32(245, 78, 62, 255));
            menuIconAt(d, "hardcore", ba.x + 10.0f * m, ba.y + 0.5f * (badgeH - sh), sh, IM_COL32(255, 215, 205, 255));
            d->AddText(s.bold, s.fontSize * 0.90f, ImVec2(ba.x + 16.0f * m + sh, ba.y + 0.5f * (badgeH - s.fontSize * 0.90f)),
                       IM_COL32(255, 232, 225, 255), hcHinweis);
            badgeY += badgeH + 8.0f * m;
        }
        knopfStartY = std::round(badgeY + 12.0f * m);
    }

    // --- Buttons on the left -----------------------------------------------------------
    ImGui::SetCursorScreenPos(ImVec2(links, knopfStartY));
    ImGui::BeginGroup();
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, std::round(2.0f * m)));
    const float breite = std::round(520.0f * m);
    if (styleMenuRow(daten.ready ? T("coop.not_ready", "NOT READY") : T("coop.ready", "READY"),
                       isPvp ? T("pvp.lobby_ready_hint", "Once both duelists are ready, the 1v1 match begins")
                             : T("coop.once_everyone_is_ready_the", "Once everyone is ready, the match begins"),
                       breite, !daten.ready)) {
        ergebnis.toggleReady = true;
    }
    const bool pvpNeedsOpponent = isPvp && belegt < 2;
    ImGui::BeginDisabled(pvpNeedsOpponent);
    if (styleMenuRow(T("coop.start_now", "START NOW"),
                       pvpNeedsOpponent ? T("pvp.waiting_for_opponent", "Waiting for a second player (2 players required)")
                                        : T("coop.starts_immediately_even_if_not", "Starts immediately, even if not everyone is ready"),
                       breite)) {
        ergebnis.start = true;
    }
    ImGui::EndDisabled();
    if (hostPlatz >= 0 && daten.ownSlot == hostPlatz) {
        if (isPvp) {
            const std::string mrLabel = lobby.mirrorRandom ? std::string(T("pvp.mirror_on", "MIRROR RANDOM WEAPON: ON"))
                                                           : std::string(T("pvp.mirror_off", "MIRROR RANDOM WEAPON: OFF"));
            if (styleMenuRow(mrLabel.c_str(),
                               T("pvp.mirror_row_hint", "Every 2 rounds both players receive the exact same random weapon kit"),
                               breite, lobby.mirrorRandom)) {
                ergebnis.toggleMirrorRandom = true;
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s", T("pvp.mirror_tooltip",
                                          "Gunfight-style mode: every 2 rounds both players receive the exact same random primary, pistol, grenades, and attachments (no perks)."));
            }
        } else {
            const std::string ftLabel = lobby.fortress
                                            ? std::string(T("fortress.lobby_toggle_on", "MODE: OPERATION FORTRESS"))
                                            : std::string(T("fortress.lobby_toggle_off", "MODE: CLASSIC WAVES"));
            if (styleMenuRow(ftLabel.c_str(),
                               lobby.fortress
                                   ? T("fortress.lobby_toggle_hint_on", "Base Defense, 4 Sectors, Turrets & Shop · No Killstreaks / Overdrive")
                                   : T("fortress.lobby_toggle_hint_off", "Classic Industrial Survival · Killstreaks & Wave 11+ Overdrive"),
                               breite, lobby.fortress)) {
                ergebnis.toggleFortress = true;
            }
            const std::string hcLabel = lobby.hardcore ? std::string(T("hardcore.hardcore_on", "HARDCORE: ON"))
                                                       : std::string(T("hardcore.off", "HARDCORE: OFF"));
            if (styleMenuRow(hcLabel.c_str(),
                               T("hardcore.half_hp_armor_no_regen", "Half HP & Armor · No Regen · Friendly Fire · Minimal HUD · +200 % XP"),
                               breite, lobby.hardcore)) {
                ergebnis.toggleHardcore = true;
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("hardcore.hardcore_rules_50_health_and", "Hardcore Rules:\n• 50 % Health and Armor\n• No automatic health regeneration\n• Friendly Fire active in Co-op (team fire damages teammates)\n• All weapons and enemies deal significantly more damage\n• Minimal HUD (no crosshair, reduced compass)\n• Reward: +200 % Player and Weapon XP (3× XP)"));
        }
    }
    if (styleMenuRow(T("main_menu.workbench", "WORKBENCH"), T("coop.workbench_hint", "Modify weapons and choose loadout (B)"), breite)) {
        ergebnis.workbench = true;
    }
    if (styleMenuRow(T("main_menu.progress", "PROGRESSION"),
                       T("pause.progress_hint", "Level, Challenges, Camo and Stats"), breite)) {
        ergebnis.progress = true;
    }
    if (styleMenuRow(T("main_menu.settings", "SETTINGS"), T("coop.settings_hint", "Controls, display and sound (F1)"), breite)) {
        ergebnis.settings = true;
    }
    ImGui::Dummy(ImVec2(0.0f, 12.0f * m));
    if (styleMenuRow(T("coop.disconnect", "DISCONNECT"), T("coop.leaves_the_lobby", "Leaves the lobby"), breite)) ergebnis.disconnect = true;
    ImGui::PopStyleVar();
    ImGui::EndGroup();

    // --- Clean squad / duelist list on the right (3D characters stay clear in the center) ---
    {
        const float listeB = std::round(std::clamp(0.24f * bild.x, 320.0f * m, 430.0f * m));
        const float listeX = std::round(bild.x - 0.042f * bild.x - listeB);
        const float listeY = titelY;
        const float kopfH = std::round(44.0f * m);
        const float zeileBelegtH = std::round(56.0f * m);
        const float zeileFreiH = std::round(30.0f * m);
        const float luecke = std::round(5.0f * m);
        float gesamtH = kopfH + 14.0f * m;
        for (int i = 0; i < maxSlots; ++i) {
            gesamtH += (lobby.players[static_cast<std::size_t>(i)].occupied ? zeileBelegtH : zeileFreiH) + luecke;
        }
        gesamtH += 8.0f * m;
        // Cleanly cap and adjust row height at 720p when many slots are occupied.
        const float maxH = bild.y - listeY - 24.0f * m;
        const float skalaH = gesamtH > maxH ? (maxH - kopfH - 22.0f * m) / std::max(gesamtH - kopfH - 22.0f * m, 1.0f) : 1.0f;
        const float zBelH = std::max(std::round(zeileBelegtH * skalaH), std::round(40.0f * m));
        const float zFreiH = std::max(std::round(zeileFreiH * skalaH), std::round(22.0f * m));
        const float zLuecke = std::max(std::round(luecke * skalaH), std::round(3.0f * m));
        float echtH = kopfH + 14.0f * m;
        for (int i = 0; i < maxSlots; ++i) {
            echtH += (lobby.players[static_cast<std::size_t>(i)].occupied ? zBelH : zFreiH) + zLuecke;
        }
        echtH += 6.0f * m;

        const ImVec2 pa(listeX, listeY);
        const ImVec2 pb(listeX + listeB, listeY + echtH);
        stylePanel(d, pa, pb, 0.86f, false);
        d->AddRectFilled(pa, ImVec2(pb.x, pa.y + std::round(3.0f * m)), styleColor(s.accent));

        const std::string kopfLinks = isPvp
                                          ? Tf("pvp.duelists_header", "DUELISTS  ({0}/{1})",
                                               {std::to_string(belegt), std::to_string(maxSlots)})
                                          : Tf("coop.squad", "SQUAD  ({0}/{1})",
                                               {std::to_string(belegt), std::to_string(maxSlots)});
        const std::string kopfRechts = Tf("coop.ready_2", "{0} ready", {std::to_string(readyZahl)});
        const float kg = s.fontSize * 0.96f;
        d->AddText(s.bold, kg, ImVec2(pa.x + 14.0f * m, pa.y + 13.0f * m), styleColor(s.text), kopfLinks.c_str());
        const ImVec2 krm = s.regular->CalcTextSizeA(s.fontSize * 0.84f, 10000.0f, 0.0f, kopfRechts.c_str());
        d->AddText(s.regular, s.fontSize * 0.84f, ImVec2(pb.x - 14.0f * m - krm.x, pa.y + 15.0f * m),
                   styleColor(readyZahl == belegt && belegt > 0 ? s.good : s.muted), kopfRechts.c_str());
        d->AddLine(ImVec2(pa.x + 12.0f * m, pa.y + kopfH), ImVec2(pb.x - 12.0f * m, pa.y + kopfH),
                   IM_COL32(255, 255, 255, 26), 1.0f);

        float ry = pa.y + kopfH + 10.0f * m;
        for (int i = 0; i < maxSlots; ++i) {
            const LobbyPlayerInfo& info = lobby.players[static_cast<std::size_t>(i)];
            const float zh = info.occupied ? zBelH : zFreiH;
            const ImVec2 za(pa.x + 12.0f * m, ry);
            const ImVec2 zb(pb.x - 12.0f * m, ry + zh);
            if (!info.occupied) {
                d->AddRectFilled(za, zb, IM_COL32(18, 24, 32, 110), 2.0f * m);
                const std::string freiText = Tf("coop.slot_free", "Slot {0} free", {std::to_string(i + 1)});
                const float fg = s.fontSize * 0.78f;
                d->AddText(s.regular, fg, ImVec2(za.x + 12.0f * m, za.y + 0.5f * (zh - fg)), styleColor(s.muted, 0.65f),
                           freiText.c_str());
                ry += zh + zLuecke;
                continue;
            }
            const bool ich = i == daten.ownSlot;
            const bool host = i == hostPlatz;
            d->AddRectFilled(za, zb, ich ? IM_COL32(34, 46, 58, 215) : IM_COL32(18, 25, 34, 195), 2.0f * m);
            // Spieler-Profil (v15): das Banner muted hinter der Zeile, links das Profilbild mit Level.
            const Appearance profil = appearanceFromNet(*daten.values, info.appearance);
            menuProfileBanner(d, *daten.values, profil.banner, daten.profileTextures, za.x, za.y, zb.x, zb.y, 0.0f, 0.55f);
            d->AddRectFilledMultiColor(za, zb, IM_COL32(10, 14, 19, 90), IM_COL32(10, 14, 19, 225), IM_COL32(10, 14, 19, 225),
                                       IM_COL32(10, 14, 19, 90));
            d->AddRectFilled(za, ImVec2(za.x + std::round(3.5f * m), zb.y),
                             styleColor(info.ready ? s.good : (ich ? s.accent : s.line)));
            const float bildG = std::round(zh - 8.0f * m);
            const float bildX = za.x + 9.0f * m;
            menuProfilePicture(d, *daten.values, profil.picture, bildX, za.y + 4.0f * m, bildG);
            if (info.appearance.level > 0 && zh >= 40.0f * m) {
                const std::string lv = std::to_string(info.appearance.level);
                const float lg = s.fontSize * 0.62f;
                const ImVec2 lm = s.bold->CalcTextSizeA(lg, 10000.0f, 0.0f, lv.c_str());
                const ImVec2 la(bildX + bildG - lm.x - 5.0f * m, za.y + 4.0f * m + bildG - lg - 2.0f * m);
                d->AddRectFilled(la, ImVec2(bildX + bildG + 2.0f * m, za.y + 4.0f * m + bildG + 2.0f * m), styleColor(s.accent));
                d->AddText(s.bold, lg, ImVec2(la.x + 3.0f * m, la.y + 1.0f * m), IM_COL32(20, 16, 10, 255), lv.c_str());
            }

            const std::string statusText =
                info.ready ? std::string(T("coop.ready_3", "READY")) : std::string(T("coop.waiting", "waiting"));
            const float stG = s.fontSize * 0.78f;
            const ImVec2 stM = s.bold->CalcTextSizeA(stG, 10000.0f, 0.0f, statusText.c_str());
            const float stX = zb.x - 12.0f * m - stM.x;
            d->AddText(s.bold, stG, ImVec2(stX, za.y + 0.5f * (zh - stG)), styleColor(info.ready ? s.good : s.muted),
                       statusText.c_str());

            float nx = bildX + bildG + 10.0f * m;
            const float nameG = s.fontSize * (skalaH < 0.85f ? 0.88f : 0.96f);
            const float nameY = za.y + (zh >= 48.0f * m ? 7.0f * m : 4.0f * m);
            d->PushClipRect(ImVec2(nx, za.y), ImVec2(stX - 10.0f * m, zb.y), true);
            const std::string nameAnzeige = host ? (info.name + "  [HOST]") : info.name;
            d->AddText(s.bold, nameG, ImVec2(nx, nameY), styleColor(ich ? s.accentLight : s.text), nameAnzeige.c_str());
            const int wk = std::clamp(static_cast<int>(info.primaryWeapon), 0, WEAPON_COUNT - 1);
            const float subG = s.fontSize * (skalaH < 0.85f ? 0.72f : 0.78f);
            const std::string sub = Tw(daten.values->baseWeapon(static_cast<WeaponClass>(wk)).name) + "  ·  " +
                                    std::to_string(info.pingMs) + " ms";
            d->AddText(s.regular, subG, ImVec2(nx, zb.y - subG - (zh >= 48.0f * m ? 7.0f * m : 4.0f * m)),
                       styleColor(s.muted), sub.c_str());
            d->PopClipRect();
            ry += zh + zLuecke;
        }
    }

    ImGui::PopStyleVar();
    ImGui::End();
    return ergebnis;
}

} // namespace milly
