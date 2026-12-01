// Co-op HUD & Scoreboard: 3D teammate markers, team cards top-left (full & compact),
// revive/downed/spectator prompts, and the Tab overview (scoreboard).
#include "client/hud_internal.h"

#include "client/profile_graphics.h"
#include "client/scene_frame.h"
#include "client/text.h"
#include "core/math.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

namespace milly::hud_internal {

namespace {

// 1. 3D-projected markers above teammates
void drawTeammateMarkers(const HudFrame& f) {
    const float aspect = static_cast<float>(f.width) / std::max(static_cast<float>(f.height), 1.0f);
    for (const TeammateState& tm : f.s.teammates) {
        if (!tm.active || tm.bledOut || tm.dead) continue;
        if (f.spectatorTarget && f.extras.spectatorFirstPerson && tm.slot == f.spectatorTarget->slot) continue;
        const Vec3 headPos = tm.pos + Vec3{0.0f, tm.downed ? 1.25f : 2.08f, 0.0f};
        float px = 0.0f, py = 0.0f;
        if (!projectPoint(f.camera, aspect, headPos, &px, &py)) continue;
        const float sx = px * static_cast<float>(f.width);
        const float sy = py * static_cast<float>(f.height);
        if (sx < -120.0f || sx > f.width + 120.0f || sy < -60.0f || sy > f.height + 60.0f) continue;

        const float dist = length(tm.pos - f.s.player.pos);
        if (tm.downed) {
            const float pulse = 0.70f + 0.30f * std::sin(static_cast<float>(f.gameTime) * 10.0f);
            const std::string title = Tw("[E] REVIVE  ") + tm.name + "  (" +
                                      std::to_string(static_cast<int>(std::ceil(std::max(tm.bleedoutRemaining, 0.0f)))) + "s, " +
                                      std::to_string(static_cast<int>(std::lround(dist))) + "m)";
            const float tw = f.hud.textWidth(title, f.smallFont);
            DrawRectangleRec(
                Rectangle{sx - 0.5f * tw - 8.0f * f.m, sy - f.smallFont - 6.0f * f.m, tw + 16.0f * f.m, f.smallFont + 12.0f * f.m},
                withAlpha(Color{150, 28, 20, 225}, pulse));
            f.hud.text(title, sx - 0.5f * tw, sy - f.smallFont, f.smallFont, withAlpha(f.yellow, pulse));
            if (tm.reviveProgress > 0.01f) {
                const float bw = 120.0f * f.m, bh = 7.0f * f.m;
                DrawRectangleRec(Rectangle{sx - 0.5f * bw, sy + 6.0f * f.m, bw, bh}, SHADOW_COL);
                DrawRectangleRec(Rectangle{sx - 0.5f * bw, sy + 6.0f * f.m, bw * tm.reviveProgress, bh},
                                 Color{80, 215, 255, 255});
            }
        } else {
            const float g = f.smallFont * 0.88f;
            const float tw = f.hud.textWidth(tm.name, g);
            const float bw = 56.0f * f.m, bh = 4.5f * f.m;
            const float hpRatio = std::clamp(tm.health / std::max(tm.healthMax, 1.0f), 0.0f, 1.0f);
            const float hpY = sy - 5.0f * f.m;
            DrawRectangleRec(Rectangle{sx - 0.5f * bw - 1.0f, hpY - 1.0f, bw + 2.0f, bh + 2.0f}, Color{0, 0, 0, 150});
            DrawRectangleRec(Rectangle{sx - 0.5f * bw, hpY, bw * hpRatio, bh}, Color{110, 235, 130, 235});
            float topY = hpY;
            if (tm.armorMax > 0.0f) {
                const int plates = std::clamp(static_cast<int>(std::lround(tm.armorMax / f.pointsPerPlate)), 1, 5);
                const float perPlate = tm.armorMax / static_cast<float>(plates);
                const float gap = 2.5f * f.m;
                const float ph = 3.2f * f.m;
                const float pw = (bw - gap * static_cast<float>(plates - 1)) / static_cast<float>(plates);
                const float py = hpY - ph - 3.0f * f.m;
                for (int i = 0; i < plates; ++i) {
                    const float ppx = sx - 0.5f * bw + static_cast<float>(i) * (pw + gap);
                    const float full = std::clamp((tm.armor - perPlate * static_cast<float>(i)) / perPlate, 0.0f, 1.0f);
                    DrawRectangleRec(Rectangle{ppx - 0.8f, py - 0.8f, pw + 1.6f, ph + 1.6f}, Color{0, 0, 0, 145});
                    if (full > 0.005f) {
                        DrawRectangleRec(Rectangle{ppx, py, pw * full, ph}, withAlpha(ARMOR_COL, 0.92f));
                    }
                }
                topY = py;
            }
            f.hud.text(tm.name, sx - 0.5f * tw, topY - g - 4.0f * f.m, g, Color{125, 220, 255, 235});
        }
    }
}

void drawTeamCardsFull(const HudFrame& f, const std::vector<const TeammateState*>& activeList) {
    float ty = f.margin;
    const float boxW = 256.0f * f.m, boxH = 54.0f * f.m;
    for (const TeammateState* tmPtr : activeList) {
        const TeammateState& tm = *tmPtr;
        const bool spec = tm.bledOut || tm.dead;
        const bool watched = f.spectatorTarget && tm.slot == f.spectatorTarget->slot;
        const Color bg = tm.downed ? Color{95, 22, 18, 188} : Color{12, 18, 26, 178};
        const Color accentBar = tm.downed ? Color{255, 110, 70, 240}
                                          : (spec ? Color{140, 148, 160, 150}
                                                  : (watched ? Color{255, 200, 105, 240} : Color{110, 200, 255, 220}));
        DrawRectangleRec(Rectangle{f.margin, ty, boxW, boxH}, bg);
        DrawRectangleRec(Rectangle{f.margin, ty, std::max(2.5f, 3.0f * f.m), boxH}, accentBar);
        DrawRectangleLinesEx(Rectangle{f.margin, ty, boxW, boxH}, watched ? 1.5f : 1.0f,
                             watched ? Color{255, 200, 105, 185} : Color{255, 255, 255, 26});

        const float textX = f.margin + 10.0f * f.m;
        const float nameG = f.smallFont * 0.84f;
        const std::string line = tm.name + "  (" + std::to_string(tm.kills) + " K)";
        f.hud.text(line, textX, ty + 5.0f * f.m, nameG, Color{168, 228, 255, 255});

        if (!tm.downed && !spec) {
            float rx = f.margin + boxW - 8.0f * f.m;
            if (tm.armorMax > 0.0f) {
                const float eg = f.smallFont * 0.72f;
                const float eh = std::round(13.5f * f.m);
                const std::string spareStr = std::to_string(std::max(tm.sparePlates, 0));
                const Color spareColor = tm.sparePlates > 0 ? ARMOR_COL : withAlpha(WHITE_COL, 0.36f);
                rx -= f.hud.textWidth(spareStr, eg);
                f.hud.text(spareStr, rx, ty + 6.5f * f.m, eg, spareColor);
                rx -= f.ico.width("plate", eh) + 3.0f * f.m;
                f.ico.drawWithShadow("plate", rx, ty + 5.5f * f.m, eh, spareColor);
                rx -= 8.0f * f.m;
            }
            if (tm.reviveShieldRemaining > 0.01f) {
                const float shS = std::round(14.0f * f.m);
                f.ico.drawWithShadow("plate", rx - shS, ty + 5.0f * f.m, shS, Color{160, 240, 255, 255});
            }
        }

        if (tm.downed) {
            const std::string st = Tw("DOWNED! ") + std::to_string(static_cast<int>(std::ceil(tm.bleedoutRemaining))) + "s";
            f.hud.text(st, textX, ty + 28.0f * f.m, f.smallFont * 0.80f, Color{255, 195, 75, 255});
        } else if (spec) {
            f.hud.text(Tw("Spectating (next wave)"), textX, ty + 28.0f * f.m, f.smallFont * 0.76f, Color{210, 165, 165, 220});
        } else {
            const float bw = boxW - 18.0f * f.m;
            if (tm.armorMax > 0.0f) {
                const int plates = std::clamp(static_cast<int>(std::lround(tm.armorMax / f.pointsPerPlate)), 1, 5);
                const float perPlate = tm.armorMax / static_cast<float>(plates);
                const float gap = 4.0f * f.m;
                const float ph = 7.0f * f.m;
                const float pw = (bw - gap * static_cast<float>(plates - 1)) / static_cast<float>(plates);
                const float py = ty + 27.5f * f.m;
                for (int i = 0; i < plates; ++i) {
                    const float px = textX + static_cast<float>(i) * (pw + gap);
                    const float full = std::clamp((tm.armor - perPlate * static_cast<float>(i)) / perPlate, 0.0f, 1.0f);
                    DrawRectangleRec(Rectangle{px, py, pw, ph}, Color{5, 9, 14, 190});
                    if (full > 0.005f) {
                        DrawRectangleRec(Rectangle{px, py, pw * full, ph}, ARMOR_COL);
                        DrawRectangleRec(Rectangle{px, py, pw * full, std::max(1.0f, 1.5f * f.m)},
                                         Color{198, 236, 255, 155});
                    }
                    DrawRectangleLinesEx(Rectangle{px, py, pw, ph}, 1.0f,
                                         full > 0.005f ? Color{150, 220, 255, 140} : Color{110, 200, 255, 58});
                }
            }
            const float bh = 6.0f * f.m;
            const float hy = ty + 39.0f * f.m;
            const float hpRatio = std::clamp(tm.health / std::max(tm.healthMax, 1.0f), 0.0f, 1.0f);
            const Color hpColor = hpRatio > 0.5f ? Color{110, 235, 130, 240} : (hpRatio > 0.25f ? f.yellow : RED_COL);
            DrawRectangleRec(Rectangle{textX, hy, bw, bh}, Color{0, 0, 0, 165});
            DrawRectangleRec(Rectangle{textX, hy, bw * hpRatio, bh}, hpColor);
        }
        ty += boxH + 6.0f * f.m;
    }
    f.hud.occupyTopLeftUntil(ty + 6.0f * f.m);
}

void drawTeamCardsCompact(const HudFrame& f, const std::vector<const TeammateState*>& activeList) {
    // Compact mode: 4..5 teammates (5..6 players) = 1 column; 6..9 teammates (7..10 players) = 2 columns.
    const int numTeammates = static_cast<int>(activeList.size());
    const int cols = numTeammates >= 6 ? 2 : 1;
    const int rowsPerCol = (numTeammates + cols - 1) / cols;
    const float boxW = (cols == 2 ? 202.0f : 244.0f) * f.m;
    const float boxH = 34.0f * f.m;
    const float colGap = 6.0f * f.m;
    const float rowGap = 4.0f * f.m;
    for (int idx = 0; idx < numTeammates; ++idx) {
        const TeammateState& tm = *activeList[static_cast<std::size_t>(idx)];
        const int col = idx / rowsPerCol;
        const int row = idx % rowsPerCol;
        const float bx = f.margin + static_cast<float>(col) * (boxW + colGap);
        const float by = f.margin + static_cast<float>(row) * (boxH + rowGap);
        const bool spec = tm.bledOut || tm.dead;
        const bool watched = f.spectatorTarget && tm.slot == f.spectatorTarget->slot;
        const Color bg = tm.downed ? Color{95, 22, 18, 192} : Color{12, 18, 26, 174};
        const Color accentBar = tm.downed ? Color{255, 110, 70, 245}
                                          : (spec ? Color{140, 148, 160, 150}
                                                  : (watched ? Color{255, 200, 105, 245} : Color{110, 200, 255, 220}));
        DrawRectangleRec(Rectangle{bx, by, boxW, boxH}, bg);
        DrawRectangleRec(Rectangle{bx, by, std::max(2.0f, 2.5f * f.m), boxH}, accentBar);
        DrawRectangleLinesEx(Rectangle{bx, by, boxW, boxH}, watched ? 1.5f : 1.0f,
                             watched ? Color{255, 200, 105, 185} : Color{255, 255, 255, 24});

        const float tx = bx + 8.0f * f.m;
        const float nameG = f.smallFont * 0.72f;
        float rx = bx + boxW - 6.0f * f.m;
        if (tm.downed) {
            const std::string st = Tw("DOWN ") + std::to_string(static_cast<int>(std::ceil(tm.bleedoutRemaining))) + "s";
            rx -= f.hud.textWidth(st, nameG * 0.92f);
            f.hud.text(st, rx, by + 3.5f * f.m, nameG * 0.92f, Color{255, 195, 75, 255});
            rx -= 6.0f * f.m;
        } else if (spec) {
            const std::string st = Tw("SPEC.");
            rx -= f.hud.textWidth(st, nameG * 0.90f);
            f.hud.text(st, rx, by + 3.5f * f.m, nameG * 0.90f, Color{210, 165, 165, 220});
            rx -= 6.0f * f.m;
        } else if (tm.armorMax > 0.0f) {
            const float eg = f.smallFont * 0.64f;
            const float eh = std::round(11.0f * f.m);
            const std::string spareStr = std::to_string(std::max(tm.sparePlates, 0));
            const Color spareColor = tm.sparePlates > 0 ? ARMOR_COL : withAlpha(WHITE_COL, 0.36f);
            rx -= f.hud.textWidth(spareStr, eg);
            f.hud.text(spareStr, rx, by + 4.0f * f.m, eg, spareColor);
            rx -= f.ico.width("plate", eh) + 2.0f * f.m;
            f.ico.drawWithShadow("plate", rx, by + 3.5f * f.m, eh, spareColor);
            rx -= 6.0f * f.m;
        }
        // Truncate name on the left so it never overlaps status/plates.
        std::string shortName = tm.name;
        const float maxNameW = std::max(rx - tx - 4.0f * f.m, 24.0f * f.m);
        const std::string killSuffix = " (" + std::to_string(tm.kills) + ")";
        if (f.hud.textWidth(shortName + killSuffix, nameG) <= maxNameW) {
            shortName += killSuffix;
        } else {
            while (shortName.size() > 3 && f.hud.textWidth(shortName + "…", nameG) > maxNameW) shortName.pop_back();
            if (shortName != tm.name) shortName += "…";
        }
        f.hud.text(shortName, tx, by + 3.0f * f.m, nameG, Color{168, 228, 255, 255});

        // Slim armor plates & HP bars in the lower half.
        const float bw = boxW - 14.0f * f.m;
        if (!tm.downed && !spec) {
            if (tm.armorMax > 0.0f) {
                const int plates = std::clamp(static_cast<int>(std::lround(tm.armorMax / f.pointsPerPlate)), 1, 5);
                const float perPlate = tm.armorMax / static_cast<float>(plates);
                const float gap = 2.5f * f.m;
                const float ph = 4.0f * f.m;
                const float pw = (bw - gap * static_cast<float>(plates - 1)) / static_cast<float>(plates);
                const float py = by + 19.5f * f.m;
                for (int i = 0; i < plates; ++i) {
                    const float px = tx + static_cast<float>(i) * (pw + gap);
                    const float full = std::clamp((tm.armor - perPlate * static_cast<float>(i)) / perPlate, 0.0f, 1.0f);
                    DrawRectangleRec(Rectangle{px, py, pw, ph}, Color{5, 9, 14, 190});
                    if (full > 0.005f) DrawRectangleRec(Rectangle{px, py, pw * full, ph}, ARMOR_COL);
                }
            }
            const float bh = 4.0f * f.m;
            const float hy = by + 26.0f * f.m;
            const float hpRatio = std::clamp(tm.health / std::max(tm.healthMax, 1.0f), 0.0f, 1.0f);
            const Color hpColor = hpRatio > 0.5f ? Color{110, 235, 130, 240} : (hpRatio > 0.25f ? f.yellow : RED_COL);
            DrawRectangleRec(Rectangle{tx, hy, bw, bh}, Color{0, 0, 0, 165});
            DrawRectangleRec(Rectangle{tx, hy, bw * hpRatio, bh}, hpColor);
        } else if (tm.downed) {
            const float bh = 5.0f * f.m;
            const float hy = by + 23.0f * f.m;
            const float ratio = std::clamp(tm.bleedoutRemaining / COOP_BLEEDOUT_DURATION, 0.0f, 1.0f);
            DrawRectangleRec(Rectangle{tx, hy, bw, bh}, Color{0, 0, 0, 175});
            DrawRectangleRec(Rectangle{tx, hy, bw * ratio, bh}, Color{255, 115, 65, 240});
        }
    }
    const float totalBottom = f.margin + static_cast<float>(rowsPerCol) * (boxH + rowGap) + 6.0f * f.m;
    f.hud.occupyTopLeftUntil(totalBottom);
}

// 2. Team status top-left: up to 4 players (<= 3 teammates) full cards; 5+ players compact cards.
void drawTeamStatus(const HudFrame& f) {
    if (f.s.teammates.empty()) return;
    std::vector<const TeammateState*> activeList;
    activeList.reserve(f.s.teammates.size());
    for (const TeammateState& tm : f.s.teammates) {
        if (tm.active) activeList.push_back(&tm);
    }
    const int numTeammates = static_cast<int>(activeList.size());
    if (numTeammates > 0 && numTeammates <= 3) {
        drawTeamCardsFull(f, activeList);
    } else if (numTeammates >= 4) {
        drawTeamCardsCompact(f, activeList);
    }
}

// 3. Own co-op prompts in the center (revive / downed / spectator)
void drawCoopPrompts(const HudFrame& f) {
    const PlayerState& ps = f.s.player;
    const WaveState& ws = f.s.waves;

    if (f.hs.revivingRatio > 0.01f && !f.hs.dead) {
        const float bw = 260.0f * f.m, bh = 12.0f * f.m, bx = f.cx - 0.5f * bw, by = f.cy + 105.0f * f.m;
        DrawRectangleRec(Rectangle{bx - 2.0f, by - 2.0f, bw + 4.0f, bh + 4.0f}, SHADOW_COL);
        DrawRectangleRec(Rectangle{bx, by, bw * f.hs.revivingRatio, bh}, Color{90, 220, 255, 255});
        const std::string t = Tw("Reviving teammate ...");
        f.hud.text(t, f.cx - 0.5f * f.hud.textWidth(t, f.smallFont), by + 18.0f * f.m, f.smallFont,
                   Color{150, 235, 255, 255});
    } else if (!f.spectatorHud && ps.canRevive && !ps.downed && !ps.bledOut && !ps.dead) {
        const std::string t = Tw("Hold [E] to revive teammate");
        const float tw = f.hud.textWidth(t, f.mediumFont * 0.82f);
        DrawRectangleRec(Rectangle{f.cx - 0.5f * tw - 12.0f * f.m, f.cy + 95.0f * f.m, tw + 24.0f * f.m, f.mediumFont + 8.0f * f.m},
                         Color{10, 25, 40, 180});
        f.hud.text(t, f.cx - 0.5f * tw, f.cy + 100.0f * f.m, f.mediumFont * 0.82f, f.yellow);
    }

    if (ps.downed && ws.phase != WavePhase::End) {
        DrawRectangle(0, 0, f.width, f.height, Color{90, 10, 10, 75});
        const std::string top = ps.reviveProgress > 0.01f ? Tw("BEING REVIVED ...") : Tw("DOWNED!");
        const std::string bottom =
            ps.reviveProgress > 0.01f
                ? Tw("Hang in there!")
                : (Tw("Bleeding out in ") + std::to_string(static_cast<int>(std::ceil(std::max(ps.bleedoutRemaining, 0.0f)))) +
                   Tw(" s  —  Teammate can revive you with [E]"));
        f.hud.text(top, f.cx - 0.5f * f.hud.textWidth(top, f.largeFont), 0.24f * static_cast<float>(f.height), f.largeFont,
                   ps.reviveProgress > 0.01f ? Color{110, 230, 255, 255} : RED_COL);
        f.hud.text(bottom, f.cx - 0.5f * f.hud.textWidth(bottom, f.mediumFont * 0.8f),
                   0.24f * static_cast<float>(f.height) + f.largeFont + 8.0f * f.m, f.mediumFont * 0.8f, WHITE_COL);
        if (ps.reviveProgress > 0.01f) {
            const float bw = 300.0f * f.m, bh = 14.0f * f.m;
            DrawRectangleRec(Rectangle{f.cx - 0.5f * bw, f.cy + 60.0f * f.m, bw, bh}, SHADOW_COL);
            DrawRectangleRec(Rectangle{f.cx - 0.5f * bw, f.cy + 60.0f * f.m, bw * ps.reviveProgress, bh},
                             Color{90, 225, 255, 255});
        }
    } else if (ps.bledOut && ws.phase != WavePhase::End) {
        const std::string view = f.extras.spectatorFirstPerson ? Tw("1st Person") : Tw("3rd Person");
        const std::string top = f.spectatorTarget ? (Tw("SPECTATING: ") + f.spectatorTarget->name + "  [" + view + "]")
                                                  : Tw("BLED OUT (SPECTATING)");
        const std::string bottom =
            Tw("Space: switch view  |  Click: switch player  |  Rejoin next wave");
        const float twTop = f.hud.textWidth(top, f.mediumFont);
        const float twBottom = f.hud.textWidth(bottom, f.smallFont);
        const float boxW = std::max(twTop, twBottom) + 32.0f * f.m;
        DrawRectangleRec(
            Rectangle{f.cx - 0.5f * boxW, static_cast<float>(f.height) - f.margin - 102.0f * f.m, boxW, 82.0f * f.m},
            Color{10, 15, 22, 175});
        f.hud.text(top, f.cx - 0.5f * twTop, static_cast<float>(f.height) - f.margin - 94.0f * f.m, f.mediumFont,
                   Color{255, 200, 105, 255});
        f.hud.text(bottom, f.cx - 0.5f * twBottom, static_cast<float>(f.height) - f.margin - 52.0f * f.m, f.smallFont, WHITE_COL);
    }
}

struct ScoreboardRow {
    std::string name;
    std::string status;
    Color statusColor{};
    int kills = 0, assists = 0, headshots = 0, revives = 0, ping = 0, damage = 0;
    int weapon = 0, plates = 0, maxPlates = 0, spare = 0;
    std::array<std::string, 3> perks;
    bool self = false;
    Appearance profile; // Player profile: picture and banner for this row
};

void setScoreboardStatus(bool spectator, bool downed, ScoreboardRow& row) {
    if (spectator) {
        row.status = Tw("Spectator");
        row.statusColor = Color{210, 145, 145, 255};
    } else if (downed) {
        row.status = Tw("Downed");
        row.statusColor = Color{255, 185, 70, 255};
    } else {
        row.status = Tw("Active");
        row.statusColor = Color{125, 235, 145, 255};
    }
}

std::vector<ScoreboardRow> collectScoreboardRows(const HudFrame& f) {
    const PlayerState& ps = f.s.player;
    const WeaponState& ws = f.s.weapon;
    const HudState& ds = f.s.hud;
    std::vector<ScoreboardRow> rows;
    {
        ScoreboardRow self;
        self.name = f.extras.ownName.empty() ? Tw("You") : f.extras.ownName;
        self.self = true;
        self.kills = ds.kills;
        self.assists = ds.assists;
        self.headshots = ds.headshots;
        self.revives = ds.revives;
        self.ping = f.extras.pingMs;
        self.damage = static_cast<int>(ds.damageSum + 0.5f);
        self.weapon = ws.weaponClass;
        self.maxPlates = static_cast<int>(std::lround(ps.armorMax / f.pointsPerPlate));
        self.plates = static_cast<int>(std::ceil(ps.armor / f.pointsPerPlate - 0.01f));
        self.spare = ps.sparePlates;
        self.perks = f.extras.perks;
        self.profile = f.extras.ownProfile;
        setScoreboardStatus(ps.bledOut || ps.dead, ps.downed, self);
        rows.push_back(std::move(self));
    }
    if (f.extras.coopActive) {
        for (const TeammateState& tm : f.s.teammates) {
            if (!tm.active) continue;
            ScoreboardRow mr;
            mr.name = tm.name;
            mr.kills = tm.kills;
            mr.assists = tm.assists;
            mr.headshots = tm.headshots;
            mr.revives = tm.revives;
            mr.ping = tm.pingMs;
            mr.damage = tm.damage;
            mr.weapon = tm.activeWeaponKind;
            mr.maxPlates = static_cast<int>(std::lround(tm.armorMax / f.pointsPerPlate));
            mr.plates = static_cast<int>(std::ceil(tm.armor / f.pointsPerPlate - 0.01f));
            mr.spare = tm.sparePlates;
            if (tm.slot >= 0 && tm.slot < MAX_COOP_PLAYERS) {
                mr.perks = f.extras.teammatePerks[static_cast<std::size_t>(tm.slot)];
                mr.profile = f.extras.teammateProfiles[static_cast<std::size_t>(tm.slot)];
            }
            setScoreboardStatus(tm.bledOut || tm.dead, tm.downed, mr);
            rows.push_back(std::move(mr));
        }
    }
    std::stable_sort(rows.begin(), rows.end(), [](const ScoreboardRow& a, const ScoreboardRow& b) {
        if (a.kills != b.kills) return a.kills > b.kills;
        return a.headshots > b.headshots;
    });
    return rows;
}

} // namespace

void drawHudCoop(const HudFrame& f) {
    if (!f.extras.coopActive) return;
    drawTeammateMarkers(f);
    drawTeamStatus(f);
    drawCoopPrompts(f);
}

// --- Scoreboard while holding Tab (Co-op & Solo; menu-style with icons) ---
void drawHudScoreboard(const HudFrame& f) {
    const WaveState& ws = f.s.waves;
    if (!f.extras.scoreboardOpen || ws.phase == WavePhase::End) return;

    const std::vector<ScoreboardRow> rows = collectScoreboardRows(f);
    const bool coop = f.extras.coopActive;
    const float boardW = (coop ? 1220.0f : 980.0f) * f.m;
    const float rowH = (rows.size() > 6 ? 38.0f : 46.0f) * f.m;
    const float headH = 108.0f * f.m;
    const float boardH = headH + static_cast<float>(rows.size()) * rowH + 24.0f * f.m;
    const float tx = f.cx - 0.5f * boardW;
    const float ty = f.cy - 0.5f * boardH;

    DrawRectangleRec(Rectangle{tx, ty, boardW, boardH}, Color{10, 14, 19, 236});
    DrawRectangleRec(Rectangle{tx, ty, boardW, std::max(3.0f, 4.0f * f.m)}, f.accent);
    DrawRectangleLinesEx(Rectangle{tx, ty, boardW, boardH}, std::max(1.0f, f.m), Color{255, 255, 255, 34});

    const int sec = static_cast<int>(ws.time);
    const bool hasRoomCode = coop && !f.extras.roomCode.empty() && f.extras.roomCode != "LOKAL" && f.extras.roomCode != "SOLO";
    const std::string title = coop ? (hasRoomCode ? (Tw("CO-OP  ·  ROOM ") + f.extras.roomCode) : Tw("CO-OP"))
                                   : (ws.phase != WavePhase::Off ? Tw("WAVE MODE") : Tw("SHOOTING RANGE"));
    f.hud.text(title, tx + 24.0f * f.m, ty + 18.0f * f.m, f.mediumFont, f.yellow);
    if (f.hc) {
        const float bx = tx + 24.0f * f.m + f.hud.textWidth(title, f.mediumFont) + 16.0f * f.m;
        const float by = ty + 19.0f * f.m;
        const float bg = 0.82f * f.smallFont;
        const float bsh = std::round(1.05f * bg);
        const std::string hcBadge =
            std::string(T("hardcore.hardcore", "HARDCORE")) +
            (coop ? (std::string("  ·  ") + T("hardcore.friendly_fire", "FRIENDLY FIRE")) : std::string()) +
            "  ·  " + T("hardcore.k_200_xp", "+200 % XP");
        const float bw = f.ico.width("hardcore", bsh) + f.hud.textWidth(hcBadge, bg) + 22.0f * f.m;
        const float bh = std::round(bg + 10.0f * f.m);
        DrawRectangleRec(Rectangle{bx, by, bw, bh}, Color{155, 28, 22, 230});
        DrawRectangleRec(Rectangle{bx, by, std::max(2.0f, 3.0f * f.m), bh}, Color{255, 82, 66, 255});
        const float iconW = f.ico.draw("hardcore", bx + 9.0f * f.m, by + 0.5f * (bh - bsh), bsh, Color{255, 220, 210, 255});
        f.hud.text(hcBadge, bx + 9.0f * f.m + iconW + 6.0f * f.m, by + 0.5f * (bh - bg), bg, Color{255, 238, 230, 255});
    }
    if (ws.phase != WavePhase::Off) {
        // Top-right: wave, enemies, and time as icons with numbers.
        const float sh = std::round(1.05f * f.smallFont);
        float x = tx + boardW - 24.0f * f.m;
        auto meta = [&](const char* name, const std::string& val) {
            x -= f.hud.textWidth(val, f.smallFont);
            f.hud.text(val, x, ty + 24.0f * f.m, f.smallFont, WHITE_COL);
            x -= f.ico.width(name, sh) + 7.0f * f.m;
            f.ico.draw(name, x, ty + 24.0f * f.m + 0.5f * (f.smallFont - sh), sh, withAlpha(WHITE_COL, 0.75f));
            x -= 26.0f * f.m;
        };
        meta("clock", TextFormat("%d:%02d", sec / 60, sec % 60));
        meta("enemy_soldier", std::to_string(std::max(ws.left, 0)));
        meta("wave", std::to_string(ws.wave));
    }

    // Columns: left name and status, then weapon, plates, perks; right the numbers under their icons.
    const float colName = tx + 24.0f * f.m;
    const float colStatus = tx + 222.0f * f.m;
    const float colWeapon = tx + 330.0f * f.m;
    const float colPlates = tx + 440.0f * f.m;
    const float colPerks = tx + 560.0f * f.m;
    struct Column {
        const char* icon;
        float x;
    };
    std::vector<Column> numbers;
    float zx = tx + boardW - 54.0f * f.m;
    auto colLeft = [&](const char* icon, float colW) {
        numbers.push_back({icon, zx});
        zx -= colW;
    };
    // Right to left.
    if (coop) colLeft("ping", 86.0f * f.m);
    colLeft(coop ? "explosion" : "xp", 98.0f * f.m);
    if (coop) colLeft("revive", 68.0f * f.m);
    colLeft("headshot", 68.0f * f.m);
    if (coop) colLeft("menu_coop", 68.0f * f.m);
    colLeft("kill", 68.0f * f.m);

    const float hdrY = ty + 70.0f * f.m;
    const Color HEAD_GRAY{150, 162, 176, 235};
    const float hg = 0.8f * f.smallFont;
    f.hud.text(Tw("PLAYERS"), colName, hdrY, hg, HEAD_GRAY);
    f.hud.text(Tw("WEAPON"), colWeapon, hdrY, hg, HEAD_GRAY);
    f.hud.text(Tw("PLATES"), colPlates, hdrY, hg, HEAD_GRAY);
    f.hud.text(Tw("PERKS"), colPerks, hdrY, hg, HEAD_GRAY);
    const float hs = std::round(1.1f * f.smallFont);
    for (const Column& col : numbers) f.ico.drawCentered(col.icon, col.x, hdrY + 0.5f * hg, hs, HEAD_GRAY);
    DrawRectangleRec(Rectangle{tx + 18.0f * f.m, ty + headH - 8.0f * f.m, boardW - 36.0f * f.m, std::max(1.0f, 1.5f * f.m)},
                     Color{255, 255, 255, 40});

    float ry = ty + headH + 2.0f * f.m;
    for (const ScoreboardRow& row : rows) {
        DrawRectangleRec(Rectangle{tx + 12.0f * f.m, ry, boardW - 24.0f * f.m, rowH - 5.0f * f.m},
                         row.self ? withAlpha(f.accent, 0.16f) : Color{255, 255, 255, 10});
        if (row.self) {
            DrawRectangleRec(Rectangle{tx + 12.0f * f.m, ry, std::max(2.0f, 3.0f * f.m), rowH - 5.0f * f.m}, f.accent);
        }
        const float midY = ry + 0.5f * (rowH - 5.0f * f.m);
        const float tyR = midY - 0.5f * f.smallFont;
        // Player profile: faint banner behind name & status, profile picture in front; name shifts right.
        float nameX = colName;
        if (f.extras.profileValues) {
            const float rh = rowH - 5.0f * f.m;
            const Rectangle bannerR{tx + 12.0f * f.m, ry, colWeapon - 14.0f * f.m - (tx + 12.0f * f.m), rh};
            drawProfileBanner(*f.extras.profileValues, row.profile.banner, f.extras.profileTextures, bannerR, 0.42f);
            DrawRectangleGradientH(static_cast<int>(bannerR.x), static_cast<int>(bannerR.y), static_cast<int>(bannerR.width),
                                   static_cast<int>(bannerR.height), Color{10, 14, 19, 120}, Color{10, 14, 19, 235});
            if (row.self) DrawRectangleRec(Rectangle{tx + 12.0f * f.m, ry, std::max(2.0f, 3.0f * f.m), rh}, f.accent);
            const float bg = std::round(rh - 6.0f * f.m);
            drawProfilePicture(*f.extras.profileValues, row.profile.picture, colName - 6.0f * f.m, ry + 3.0f * f.m, bg);
            nameX = colName - 6.0f * f.m + bg + 9.0f * f.m;
        }
        BeginScissorMode(static_cast<int>(nameX), static_cast<int>(ry),
                         static_cast<int>(std::max(colStatus - 8.0f * f.m - nameX, 1.0f)), static_cast<int>(rowH));
        f.hud.text(row.name, nameX, tyR, f.smallFont, row.self ? f.yellow : WHITE_COL);
        EndScissorMode();
        f.hud.text(row.status, colStatus, tyR + 0.08f * f.smallFont, 0.85f * f.smallFont, row.statusColor);
        const float whh = std::round(19.0f * f.m);
        f.ico.draw(weaponIcon(row.weapon), colWeapon, midY - 0.5f * whh, whh, withAlpha(WHITE_COL, 0.92f));
        // Plates: vest segments (full or empty), followed by spare plates as a number.
        const float ph = std::round(20.0f * f.m);
        float px = colPlates;
        for (int i = 0; i < std::clamp(row.maxPlates, 0, 5); ++i) {
            px += f.ico.draw("plate", px, midY - 0.5f * ph, ph, i < row.plates ? ARMOR_COL : withAlpha(WHITE_COL, 0.22f)) +
                  2.0f * f.m;
        }
        if (row.maxPlates > 0) {
            f.hud.text("+" + std::to_string(row.spare), px + 5.0f * f.m, tyR + 0.1f * f.smallFont, 0.82f * f.smallFont,
                       withAlpha(WHITE_COL, 0.7f));
        }
        // Perks: one icon per slot (empty slot: faint dot).
        const float kh = std::round(24.0f * f.m);
        float kx = colPerks;
        for (const std::string& perk : row.perks) {
            if (perk.empty()) {
                f.hud.drawCircleAA(Vector2{kx + 0.5f * kh, midY}, 2.5f * f.m, withAlpha(WHITE_COL, 0.25f));
            } else {
                f.ico.draw("perk_" + perk, kx, midY - 0.5f * kh, kh, f.yellow);
            }
            kx += kh + 10.0f * f.m;
        }
        std::size_t n = 0;
        auto val = [&](const std::string& t, Color color) {
            if (n >= numbers.size()) return;
            f.hud.text(t, numbers[n].x - 0.5f * f.hud.textWidth(t, f.smallFont), tyR, f.smallFont, color);
            ++n;
        };
        if (coop) {
            const Color pColor = row.ping < 45 ? Color{120, 235, 145, 255}
                                               : (row.ping < 95 ? Color{255, 215, 95, 255} : Color{255, 115, 100, 255});
            val(std::to_string(row.ping), pColor);
            val(std::to_string(row.damage), withAlpha(WHITE_COL, 0.85f));
            val(std::to_string(row.revives), Color{125, 220, 255, 255});
        } else {
            val(std::to_string(f.s.hud.xpTotal), Color{150, 205, 255, 255});
        }
        val(std::to_string(row.headshots), f.yellow);
        if (coop) val(std::to_string(row.assists), Color{120, 225, 255, 255});
        val(std::to_string(row.kills), WHITE_COL);
        ry += rowH;
    }
}

} // namespace milly::hud_internal
