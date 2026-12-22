// Status HUD: XP chain, medals, streaks, plate break, health & armor, ammo & loadout,
// wave status (compass, wave risk, banner, countdown, checkpoint), score, kill feed, and hints.
#include "client/hud_internal.h"

#include "client/effects.h"
#include "client/text.h"
#include "core/fortress.h"
#include "core/game.h"
#include "core/math.h"
#include "core/world.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace milly::hud_internal {

namespace {

const char* enemyName(EnemyType type, bool dummy) {
    if (dummy) return Tw("Training Dummy");
    if (type == EnemyType::Rusher) return Tw("Rusher");
    if (type == EnemyType::Armored) return Tw("Heavy");
    if (type == EnemyType::Juggernaut) return Tw("Juggernaut");
    if (type == EnemyType::Infiltrator) return Tw("Infiltrator");
    if (type == EnemyType::Grenadier) return Tw("Grenadier");
    if (type == EnemyType::Sniper) return Tw("Sniper");
    if (type == EnemyType::Bomber) return Tw("Bomber");
    if (type == EnemyType::Shieldbearer) return T("shieldbearer.shieldbearer", "Shieldbearer");
    if (type == EnemyType::Pyro) return T("bosses.pyro", "Pyro");
    if (type == EnemyType::Phantom) return T("bosses.phantom", "Phantom");
    if (type == EnemyType::Technician) return T("bosses.technician", "Technician");
    if (type == EnemyType::CommanderVex) return T("bosses.commander_vex", "Commander VEX");
    if (type == EnemyType::K9) return T("sandbox.k9", "K9 Dog");
    return Tw("Mercenary");
}

Color enemyAccentColor(EnemyType type) {
    if (type == EnemyType::Pyro) return Color{255, 138, 52, 255};
    if (type == EnemyType::Phantom) return Color{96, 245, 200, 255};
    if (type == EnemyType::Technician) return Color{88, 198, 255, 255};
    if (type == EnemyType::CommanderVex) return Color{255, 68, 52, 255};
    if (type == EnemyType::Juggernaut) return Color{255, 206, 72, 255};
    if (type == EnemyType::K9) return Color{255, 78, 62, 255};
    return Color{255, 125, 105, 255};
}

constexpr float STREAK_PI = 3.14159265359f;
constexpr float STREAK_TAU = 6.28318530718f;

struct StreakVisualStyle {
    Color primary{245, 248, 255, 255};
    Color secondary{165, 218, 255, 255};
    bool prismatic = false;   // Iridescent color flow (13+ kills / tier 12+)
    bool crownEmblem = false; // Crown icon on multiplier chip (12+ kills / tier 11+)
    int intensity = 0;        // 0..4 wing & framing escalation
    int rings = 0;            // 0..3 expanding SDF shockwave rings
    int particles = 0;        // 0..44 analytical sparks & diamond shards
    bool lightning = false;   // Crackling mini-lightning arcs around wings (12+ kills)
};

Color mixColor(Color a, Color b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    auto ch = [t](unsigned char c0, unsigned char c1) {
        return static_cast<unsigned char>(std::clamp(lerp(static_cast<float>(c0), static_cast<float>(c1), t), 0.0f, 255.0f));
    };
    return Color{ch(a.r, b.r), ch(a.g, b.g), ch(a.b, b.b), ch(a.a, b.a)};
}

float streakHash01(std::uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return static_cast<float>(x & 0x00FFFFFFu) / 16777216.0f;
}

Color cyclePalette(const Color* cols, int count, float phase) {
    const float wrapped = phase - std::floor(phase);
    const float scaled = wrapped * static_cast<float>(count);
    const int i0 = static_cast<int>(scaled) % count;
    const int i1 = (i0 + 1) % count;
    return mixColor(cols[i0], cols[i1], smoothstep(scaled - std::floor(scaled)));
}

Color streakPrismaticColor(int tier, float phase, bool secondary) {
    const float p = secondary ? (phase + 0.34f) : phase;
    if (tier == 12) {
        // Beyond Godlike: iridescent Cyan / Violet / Radiant Gold
        constexpr Color PAL[3] = {
            Color{88, 238, 255, 255},
            Color{212, 128, 255, 255},
            Color{255, 218, 96, 255},
        };
        return cyclePalette(PAL, 3, p);
    }
    if (tier == 13) {
        // Extinction: Supernova Crimson / Molten Gold / Hot Plasma Coral
        constexpr Color PAL[3] = {
            Color{255, 58, 76, 255},
            Color{255, 214, 82, 255},
            Color{255, 118, 152, 255},
        };
        return cyclePalette(PAL, 3, p);
    }
    if (tier == 14) {
        // Apocalypse: Void Violet / Neon Magenta / Solar Gold
        constexpr Color PAL[3] = {
            Color{174, 82, 255, 255},
            Color{255, 84, 206, 255},
            Color{255, 208, 78, 255},
        };
        return cyclePalette(PAL, 3, p);
    }
    // Ascended (25+): full Prismatic Hypernova spectrum
    constexpr Color PAL[5] = {
        Color{96, 246, 255, 255},
        Color{216, 124, 255, 255},
        Color{255, 224, 96, 255},
        Color{92, 255, 186, 255},
        Color{255, 120, 208, 255},
    };
    return cyclePalette(PAL, 5, p);
}

const char* streakTitle(int kills) {
    switch (streakTier(kills)) {
    case 1: return Tw("DOUBLE KILL");
    case 2: return Tw("TRIPLE KILL");
    case 3: return Tw("QUAD KILL");
    case 4: return Tw("RAMPAGE");
    case 5: return Tw("UNSTOPPABLE");
    case 6: return Tw("DOMINATING");
    case 7: return Tw("MEGA KILL");
    case 8: return Tw("ULTRA KILL");
    case 9: return Tw("MONSTER KILL");
    case 10: return Tw("LUDICROUS");
    case 11: return Tw("GODLIKE");
    case 12: return Tw("BEYOND GODLIKE");
    case 13: return Tw("EXTINCTION");
    case 14: return Tw("APOCALYPSE");
    case 15: return Tw("ASCENDED");
    default: return Tw("DOUBLE KILL");
    }
}

Color streakColor(int kills, Color yellow) {
    switch (streakTier(kills)) {
    case 1: return Color{238, 246, 255, 255};
    case 2: return yellow;
    case 3: return Color{255, 162, 54, 255};
    case 4: return Color{255, 68, 60, 255};
    case 5: return Color{206, 126, 255, 255};
    case 6: return Color{74, 232, 255, 255};
    case 7: return Color{255, 76, 198, 255};
    case 8: return Color{255, 214, 62, 255};
    case 9: return Color{255, 92, 38, 255};
    case 10: return Color{58, 250, 168, 255};
    case 11: return Color{255, 246, 198, 255};
    case 12: return Color{128, 238, 255, 255};
    case 13: return Color{255, 62, 82, 255};
    case 14: return Color{182, 84, 255, 255};
    case 15:
    default: return Color{255, 248, 224, 255};
    }
}

StreakVisualStyle streakVisualStyle(int kills, Color accent, Color yellow) {
    const Color primary = streakColor(kills, yellow);
    switch (streakTier(kills)) {
    case 1: // 2 kills: Double Kill (Standard)
        return {primary, accent, false, false, 0, 0, 0, false};
    case 2: // 3 kills: Triple Kill (Standard)
        return {primary, Color{255, 186, 56, 255}, false, false, 1, 1, 10, false};
    case 3: // 4 kills: Quad Kill (Rising)
        return {primary, Color{255, 220, 120, 255}, false, false, 1, 1, 14, false};
    case 4: // 5 kills: Rampage (Rising)
        return {primary, Color{255, 174, 92, 255}, false, false, 2, 1, 18, false};
    case 5: // 6 kills: Unstoppable (Elite)
        return {primary, Color{118, 226, 255, 255}, false, false, 2, 2, 20, false};
    case 6: // 7 kills: Dominating (Elite)
        return {primary, Color{180, 250, 255, 255}, false, false, 2, 2, 22, false};
    case 7: // 8 kills: Mega Kill (Elite)
        return {primary, Color{255, 196, 242, 255}, false, false, 2, 2, 26, false};
    case 8: // 9 kills: Ultra Kill (Master)
        return {primary, Color{255, 134, 42, 255}, false, false, 3, 2, 30, false};
    case 9: // 10 kills: Monster Kill (Master)
        return {primary, Color{255, 216, 86, 255}, false, false, 3, 3, 32, false};
    case 10: // 11 kills: Ludicrous (Master)
        return {primary, Color{72, 232, 255, 255}, false, false, 3, 3, 34, false};
    case 11: // 12 kills: Godlike (Legendary)
        return {primary, Color{255, 204, 66, 255}, false, true, 4, 3, 36, true};
    case 12: // 13-14 kills: Beyond Godlike (Legendary)
        return {primary, Color{216, 132, 255, 255}, true, true, 4, 3, 38, true};
    case 13: // 15-19 kills: Extinction (Mythic)
        return {primary, Color{255, 214, 84, 255}, true, true, 4, 3, 40, true};
    case 14: // 20-24 kills: Apocalypse (Mythic)
        return {primary, Color{255, 206, 78, 255}, true, true, 4, 3, 42, true};
    case 15: // 25+ kills: Ascended (Mythic+)
    default:
        return {primary, Color{106, 244, 255, 255}, true, true, 4, 3, 44, true};
    }
}

void drawStreakDiamond(const Hud& hud, Vector2 c, float rx, float ry, Color col) {
    if (col.a == 0 || rx <= 0.2f || ry <= 0.2f) return;
    const Vector2 top{c.x, c.y - ry};
    const Vector2 right{c.x + rx, c.y};
    const Vector2 bot{c.x, c.y + ry};
    const Vector2 left{c.x - rx, c.y};
    hud.drawTriangleAA(top, right, left, col);
    hud.drawTriangleAA(bot, left, right, col);
}

void drawStreakDiamondOutline(const Hud& hud, Vector2 c, float rx, float ry, float thickness, Color col) {
    if (col.a == 0 || rx <= 0.2f || ry <= 0.2f) return;
    const Vector2 top{c.x, c.y - ry};
    const Vector2 right{c.x + rx, c.y};
    const Vector2 bot{c.x, c.y + ry};
    const Vector2 left{c.x - rx, c.y};
    hud.drawLineAA(top, right, thickness, col);
    hud.drawLineAA(right, bot, thickness, col);
    hud.drawLineAA(bot, left, thickness, col);
    hud.drawLineAA(left, top, thickness, col);
}

// Analytical 5-point SDF star (avoids Unicode star glyphs outside Latin-1 font range).
void drawStreakStar(const Hud& hud, Vector2 c, float outerR, float innerR, Color col) {
    if (col.a == 0 || outerR <= 0.3f) return;
    constexpr int POINTS = 5;
    for (int i = 0; i < POINTS; ++i) {
        const float a0 = -0.5f * STREAK_PI + (STREAK_TAU * static_cast<float>(i)) / static_cast<float>(POINTS);
        const float aPrev = a0 - STREAK_PI / static_cast<float>(POINTS);
        const float aNext = a0 + STREAK_PI / static_cast<float>(POINTS);
        const Vector2 tip{c.x + std::cos(a0) * outerR, c.y + std::sin(a0) * outerR};
        const Vector2 left{c.x + std::cos(aPrev) * innerR, c.y + std::sin(aPrev) * innerR};
        const Vector2 right{c.x + std::cos(aNext) * innerR, c.y + std::sin(aNext) * innerR};
        hud.drawTriangleAA(c, left, tip, col);
        hud.drawTriangleAA(c, tip, right, col);
    }
}

std::string formatCommaInt(int value) {
    const std::string digits = std::to_string(std::max(value, 0));
    std::string out;
    out.reserve(digits.size() + digits.size() / 3);
    for (std::size_t i = 0; i < digits.size(); ++i) {
        if (i > 0 && (digits.size() - i) % 3 == 0) out += ',';
        out += digits[i];
    }
    return out;
}

// Analytical kill-pips (2-9 kills) or 6-milestone rank bar (10+ kills) directly above the multiplier chip.
void drawStreakPips(Hud& hud, float cx, float rowY, float rowH, float s, int kills, float age, Color colPrimary,
                    Color colSecondary, float alpha) {
    if (alpha <= 0.01f) return;
    if (kills < 10) {
        constexpr int SLOTS = 9;
        const float step = 14.5f * s;
        const float startX = cx - 0.5f * static_cast<float>(SLOTS - 1) * step;
        const float midY = rowY + 0.5f * rowH;
        const float outlineW = std::max(1.0f, 1.15f * s);
        for (int i = 0; i < SLOTS; ++i) {
            const Vector2 pos{startX + static_cast<float>(i) * step, midY};
            const bool filled = (i < kills);
            const bool newest = (i == kills - 1);
            if (filled) {
                const float flash = (newest && age < 0.24f) ? (1.0f - smoothstep(age / 0.24f)) : 0.0f;
                const float pop = 1.0f + 0.45f * flash;
                const float rx = 4.4f * s * pop;
                const float ry = 5.3f * s * pop;
                if (newest && flash > 0.02f) {
                    hud.drawCircleAA(pos, rx * 2.15f, withAlpha(Color{255, 244, 178, 255}, 0.44f * flash * alpha));
                }
                drawStreakDiamond(hud, Vector2{pos.x, pos.y + 1.0f * s}, rx + 1.1f * s, ry + 1.1f * s,
                                  withAlpha(Color{0, 0, 0, 175}, alpha));
                const Color pipCol = mixColor(colPrimary, Color{255, 252, 224, 255}, 0.85f * flash);
                drawStreakDiamond(hud, pos, rx, ry, withAlpha(pipCol, 0.98f * alpha));
                drawStreakDiamond(hud, Vector2{pos.x, pos.y - 0.22f * ry}, rx * 0.46f, ry * 0.42f,
                                  withAlpha(Color{255, 255, 255, 255}, (0.48f + 0.42f * flash) * alpha));
            } else {
                const float rx = 3.6f * s;
                const float ry = 4.4f * s;
                drawStreakDiamond(hud, pos, rx, ry, withAlpha(Color{10, 14, 20, 160}, alpha));
                drawStreakDiamondOutline(hud, pos, rx, ry, outlineW, withAlpha(WHITE_COL, 0.34f * alpha));
            }
        }
        return;
    }

    // 10+ kills: compact 6-milestone rank bar (6x, 10x, 12x, 15x, 20x, 25x+)
    constexpr int COUNT = 6;
    constexpr int THRESH[COUNT] = {6, 10, 12, 15, 20, 25};
    constexpr const char* LABELS[COUNT] = {"6\xC3\x97", "10\xC3\x97", "12\xC3\x97", "15\xC3\x97", "20\xC3\x97", "25\xC3\x97+"};
    const float step = 42.0f * s;
    const float startX = cx - 0.5f * static_cast<float>(COUNT - 1) * step;
    const float nodeY = rowY + 6.0f * s;
    const float labelSize = std::max(12.0f, 12.8f * s);
    const float labelY = rowY + 12.5f * s;

    int highestReached = 0;
    for (int i = 0; i < COUNT; ++i) {
        if (kills >= THRESH[i]) highestReached = i;
    }

    // Subtle pixel-snapped dark backing strip behind the milestone rail so crisp drop-shadow labels stay legible on bright sky
    {
        const int cxI = static_cast<int>(std::lround(cx));
        const int halfI = std::max(1, static_cast<int>(std::lround(0.5f * static_cast<float>(COUNT - 1) * step + 28.0f * s)));
        const int yI = static_cast<int>(std::lround(rowY - 1.0f * s));
        const int hI = std::max(1, static_cast<int>(std::lround(rowH + 2.0f * s)));
        const Color clearDark{6, 9, 14, 0};
        const Color midDark = withAlpha(Color{6, 9, 14, 112}, alpha);
        DrawRectangleGradientH(cxI - halfI, yI, halfI, hI, clearDark, midDark);
        DrawRectangleGradientH(cxI, yI, halfI, hI, midDark, clearDark);
    }

    // Connecting rail behind milestone nodes
    const float railW = std::max(1.2f, 1.5f * s);
    hud.drawLineAA(Vector2{startX, nodeY}, Vector2{startX + static_cast<float>(COUNT - 1) * step, nodeY}, railW,
                   withAlpha(Color{255, 255, 255, 72}, alpha), railW + 1.8f * s, withAlpha(Color{0, 0, 0, 150}, alpha));
    if (highestReached > 0) {
        hud.drawLineAA(Vector2{startX, nodeY}, Vector2{startX + static_cast<float>(highestReached) * step, nodeY},
                       railW * 1.15f, withAlpha(colSecondary, 0.92f * alpha));
    }

    const float outlineW = std::max(1.0f, 1.15f * s);
    for (int i = 0; i < COUNT; ++i) {
        const Vector2 pos{startX + static_cast<float>(i) * step, nodeY};
        const bool reached = (kills >= THRESH[i]);
        const bool isHighest = (i == highestReached);
        const bool isStar = (i == COUNT - 1);
        const float flash = (isHighest && age < 0.24f) ? (1.0f - smoothstep(age / 0.24f)) : 0.0f;
        const float pop = 1.0f + 0.38f * flash;

        if (reached) {
            if (isHighest && flash > 0.02f) {
                hud.drawCircleAA(pos, 10.0f * s * pop, withAlpha(Color{255, 244, 178, 255}, 0.44f * flash * alpha));
            }
            const Color nodeCol = mixColor(isStar ? Color{255, 224, 96, 255} : colPrimary,
                                           Color{255, 252, 226, 255}, 0.80f * flash);
            if (isStar) {
                const float rOut = 6.2f * s * pop;
                drawStreakStar(hud, Vector2{pos.x, pos.y + 0.8f * s}, rOut + 1.2f * s, (rOut + 1.2f * s) * 0.44f,
                               withAlpha(Color{0, 0, 0, 185}, alpha));
                drawStreakStar(hud, pos, rOut, rOut * 0.44f, withAlpha(nodeCol, 0.98f * alpha));
            } else {
                const float rx = 4.6f * s * pop;
                const float ry = 5.4f * s * pop;
                drawStreakDiamond(hud, Vector2{pos.x, pos.y + 0.8f * s}, rx + 1.1f * s, ry + 1.1f * s,
                                  withAlpha(Color{0, 0, 0, 180}, alpha));
                drawStreakDiamond(hud, pos, rx, ry, withAlpha(nodeCol, 0.98f * alpha));
                drawStreakDiamond(hud, Vector2{pos.x, pos.y - 0.2f * ry}, rx * 0.44f, ry * 0.40f,
                                  withAlpha(Color{255, 255, 255, 255}, (0.45f + 0.45f * flash) * alpha));
            }
        } else {
            const float rx = 3.7f * s;
            const float ry = 4.4f * s;
            drawStreakDiamond(hud, pos, rx, ry, withAlpha(Color{10, 14, 20, 185}, alpha));
            drawStreakDiamondOutline(hud, pos, rx, ry, outlineW, withAlpha(WHITE_COL, 0.45f * alpha));
        }

        const std::string lbl = LABELS[i];
        const float lw = hud.textWidth(lbl, labelSize);
        const Color lblCol = reached ? (isHighest ? Color{255, 248, 206, 255} : lighten(colSecondary, 0.55f))
                                     : withAlpha(Color{222, 230, 242, 255}, 0.72f);
        hud.text(lbl, std::round(pos.x - 0.5f * lw), std::round(labelY), labelSize, withAlpha(lblCol, alpha));
    }
}

// Draws a crisp slanted gloss stripe analytically clipped to clipRect (no FBO/DPI scissor issues).
void drawStreakGlossBand(const Hud& hud, Rectangle clip, float xc, float bandW, float slant, Color col) {
    if (clip.width < 2.0f || clip.height < 2.0f || bandW <= 0.5f || col.a == 0) return;
    const float halfW = 0.5f * bandW;
    const float halfSlant = 0.5f * slant;
    Vector2 polyA[8] = {
        Vector2{xc - halfW + halfSlant, clip.y},
        Vector2{xc - halfW - halfSlant, clip.y + clip.height},
        Vector2{xc + halfW - halfSlant, clip.y + clip.height},
        Vector2{xc + halfW + halfSlant, clip.y},
    };
    int countA = 4;
    auto clipX = [](const Vector2* in, int inN, Vector2* out, float planeX, bool keepGreater) -> int {
        int outN = 0;
        if (inN < 3) return 0;
        auto inside = [&](const Vector2& p) { return keepGreater ? (p.x >= planeX) : (p.x <= planeX); };
        Vector2 prev = in[inN - 1];
        bool prevIn = inside(prev);
        for (int i = 0; i < inN; ++i) {
            const Vector2 cur = in[i];
            const bool curIn = inside(cur);
            if (curIn != prevIn) {
                const float dx = cur.x - prev.x;
                const float t = (std::fabs(dx) > 1e-5f) ? ((planeX - prev.x) / dx) : 0.0f;
                if (outN < 8) out[outN++] = Vector2{planeX, prev.y + t * (cur.y - prev.y)};
            }
            if (curIn && outN < 8) out[outN++] = cur;
            prev = cur;
            prevIn = curIn;
        }
        return outN;
    };
    Vector2 polyB[8];
    const int countB = clipX(polyA, countA, polyB, clip.x, true);
    const int countC = clipX(polyB, countB, polyA, clip.x + clip.width, false);
    if (countC < 3) return;
    for (int i = 1; i + 1 < countC; ++i) {
        hud.drawTriangleAA(polyA[0], polyA[i], polyA[i + 1], col);
    }
}

void drawStreakWings(const Hud& hud, float cx, float midY, float halfTitleW, float s, const StreakVisualStyle& style,
                     Color colPrimary, Color colSecondary, float wingOpen, float alpha) {
    if (wingOpen <= 0.01f || alpha <= 0.01f) return;
    const float baseStart = halfTitleW + 14.0f * s;
    const float lineW = std::max(1.8f, (2.1f + 0.25f * static_cast<float>(style.intensity)) * s);
    const float shW = lineW + 2.4f * s;
    const Color shCol = withAlpha(Color{0, 0, 0, 175}, alpha);

    for (int side = -1; side <= 1; side += 2) {
        const float dir = static_cast<float>(side);
        if (style.intensity == 0) {
            // Standard (Double Kill): sleek symmetric accent line + subtle tick
            const float len = 34.0f * s * wingOpen;
            const float x0 = cx + dir * baseStart;
            const float x1 = x0 + dir * len;
            hud.drawLineAA(Vector2{x0, midY}, Vector2{x1, midY}, lineW, withAlpha(colSecondary, 0.92f * alpha), shW, shCol);
            hud.drawLineAA(Vector2{x1, midY - 4.0f * s * wingOpen}, Vector2{x1, midY + 4.0f * s * wingOpen},
                           std::max(1.4f, 1.6f * s), withAlpha(colPrimary, 0.85f * alpha), shW * 0.8f, shCol);
            continue;
        }

        // Core horizontal spine connecting chevron tips
        const float spineLen = (32.0f + 13.0f * static_cast<float>(style.intensity)) * s * wingOpen;
        const float sx0 = cx + dir * baseStart;
        const float sx1 = sx0 + dir * spineLen;
        if (style.intensity >= 4) {
            hud.drawLineAA(Vector2{sx0, midY}, Vector2{sx1 + dir * 10.0f * s * wingOpen, midY}, lineW * 2.6f,
                           withAlpha(colSecondary, 0.22f * alpha));
        }
        hud.drawLineAA(Vector2{sx0, midY}, Vector2{sx1, midY}, lineW * 0.92f, withAlpha(colSecondary, 0.92f * alpha),
                       shW, shCol);

        // Layered chevrons unfolding outward: 1 (intensity 1), 2 (intensity 2), 3 (intensity 3..4)
        const int chevrons = (style.intensity == 1) ? 1 : (style.intensity == 2 ? 2 : 3);
        for (int c = 0; c < chevrons; ++c) {
            const float cf = static_cast<float>(c);
            const float localOpen = std::clamp((wingOpen - cf * 0.14f) / std::max(0.25f, 1.0f - cf * 0.14f), 0.0f, 1.0f);
            if (localOpen <= 0.01f) continue;
            const float tipX = sx0 + dir * ((14.0f + cf * 15.0f) * s * localOpen);
            const float backX = tipX - dir * ((10.0f + cf * 1.6f) * s * localOpen);
            const float armY = (11.5f + cf * 3.8f + (style.intensity >= 4 ? 2.5f : 0.0f)) * s * localOpen;
            const Color cCol = (c == 0) ? colPrimary : ((c == 1) ? colSecondary : lighten(colPrimary, 0.35f));
            const float cAlpha = (0.96f - 0.10f * cf) * alpha;
            if (style.intensity >= 4) {
                hud.drawLineAA(Vector2{backX, midY - armY}, Vector2{tipX, midY}, lineW * 2.2f,
                               withAlpha(cCol, 0.24f * cAlpha));
                hud.drawLineAA(Vector2{backX, midY + armY}, Vector2{tipX, midY}, lineW * 2.2f,
                               withAlpha(cCol, 0.24f * cAlpha));
            }
            hud.drawLineAA(Vector2{backX, midY - armY}, Vector2{tipX, midY}, lineW, withAlpha(cCol, cAlpha), shW, shCol);
            hud.drawLineAA(Vector2{backX, midY + armY}, Vector2{tipX, midY}, lineW, withAlpha(cCol, cAlpha), shW, shCol);
        }

        // Slanted tactical accent blades (intensity >= 2)
        if (style.intensity >= 2) {
            const float bladeX0 = sx0 + dir * 6.0f * s;
            const float bladeX1 = sx0 + dir * ((24.0f + 7.0f * static_cast<float>(style.intensity)) * s * wingOpen);
            const float bladeY0 = (16.5f + 1.5f * static_cast<float>(style.intensity)) * s;
            const float bladeY1 = (11.5f + 1.0f * static_cast<float>(style.intensity)) * s;
            const Color bCol = withAlpha(colPrimary, 0.72f * alpha);
            hud.drawLineAA(Vector2{bladeX0, midY - bladeY0}, Vector2{bladeX1, midY - bladeY1},
                           std::max(1.3f, 1.5f * s), bCol, shW * 0.75f, shCol);
            hud.drawLineAA(Vector2{bladeX0, midY + bladeY0}, Vector2{bladeX1, midY + bladeY1},
                           std::max(1.3f, 1.5f * s), bCol, shW * 0.75f, shCol);
        }

        // Diamond crest nodes (intensity >= 3) & radiant outer pinions (intensity == 4)
        if (style.intensity >= 3) {
            const float dX = sx1 + dir * 6.0f * s * wingOpen;
            drawStreakDiamond(hud, Vector2{dX, midY}, 6.2f * s * wingOpen, 5.2f * s * wingOpen,
                              withAlpha(Color{0, 0, 0, 185}, alpha));
            drawStreakDiamond(hud, Vector2{dX, midY}, 4.8f * s * wingOpen, 3.8f * s * wingOpen,
                              withAlpha(lighten(colSecondary, 0.30f), 0.96f * alpha));
            if (style.intensity >= 4) {
                const float pinStart = dX + dir * 6.5f * s * wingOpen;
                const float pinEnd = pinStart + dir * 22.0f * s * wingOpen;
                hud.drawLineAA(Vector2{pinStart, midY - 2.0f * s}, Vector2{pinEnd, midY - 9.0f * s * wingOpen},
                               std::max(1.4f, 1.7f * s), withAlpha(lighten(colPrimary, 0.25f), 0.88f * alpha),
                               shW * 0.75f, shCol);
                hud.drawLineAA(Vector2{pinStart, midY + 2.0f * s}, Vector2{pinEnd, midY + 9.0f * s * wingOpen},
                               std::max(1.4f, 1.7f * s), withAlpha(lighten(colPrimary, 0.25f), 0.88f * alpha),
                               shW * 0.75f, shCol);
            }
        }
    }
}

void drawStreakLightning(const Hud& hud, float cx, float midY, float halfTitleW, float s, int kills, int tier,
                         float age, Color glowCol, bool prismatic, float alpha) {
    constexpr float LIGHTNING_DUR = 0.45f;
    if (age >= LIGHTNING_DUR || alpha <= 0.01f) return;

    const float life = 1.0f - smoothstep((age - 0.16f) / (LIGHTNING_DUR - 0.16f));
    const int step = static_cast<int>(std::floor(age * 28.0f));
    // 2 arcs at Godlike (12 kills), 4 arcs at Beyond Godlike+ (13+ kills), strictly symmetric around wings.
    const int arcsPerSide = (tier >= 12) ? 2 : 1;

    for (int side = -1; side <= 1; side += 2) {
        const float dir = static_cast<float>(side);
        for (int a = 0; a < arcsPerSide; ++a) {
            const std::uint32_t seed = static_cast<std::uint32_t>(kills * 97 + step * 31 + (side + 2) * 17 + a * 131);
            // Brief deterministic crackle flicker per step
            const float flicker = 0.65f + 0.35f * streakHash01(seed ^ 0x9e3779b9u);
            const float arcAlpha = life * flicker * alpha;
            if (arcAlpha <= 0.03f) continue;

            const float startX = cx + dir * (halfTitleW + (8.0f + 12.0f * static_cast<float>(a)) * s);
            const float len = (44.0f + 26.0f * streakHash01(seed + 3u) + 8.0f * static_cast<float>(tier - 11)) * s;
            const float yBias = (arcsPerSide == 1)
                                    ? ((streakHash01(seed + 5u) - 0.5f) * 14.0f * s)
                                    : ((a == 0 ? -12.0f : 12.0f) * s + (streakHash01(seed + 5u) - 0.5f) * 6.0f * s);
            const Color arcGlow = prismatic
                                      ? streakPrismaticColor(tier, static_cast<float>(step) * 0.17f + 0.25f * static_cast<float>(a),
                                                             side > 0)
                                      : glowCol;

            constexpr int SEGS = 4;
            Vector2 pts[SEGS + 1];
            pts[0] = Vector2{startX, midY + yBias * 0.55f};
            for (int k = 1; k <= SEGS; ++k) {
                const float f = static_cast<float>(k) / static_cast<float>(SEGS);
                const float jitterAmp = (k == SEGS ? 5.0f : 11.5f) * s;
                const float jy = (streakHash01(seed + static_cast<std::uint32_t>(k * 19 + 7)) * 2.0f - 1.0f) * jitterAmp;
                const float jx = (streakHash01(seed + static_cast<std::uint32_t>(k * 23 + 11)) * 2.0f - 1.0f) * 4.0f * s;
                pts[k] = Vector2{startX + dir * (len * f) + jx, midY + yBias + jy};
            }
            for (int k = 0; k < SEGS; ++k) {
                hud.drawLineAA(pts[k], pts[k + 1], std::max(2.6f, 3.6f * s), withAlpha(arcGlow, 0.42f * arcAlpha));
                hud.drawLineAA(pts[k], pts[k + 1], std::max(1.1f, 1.4f * s),
                               withAlpha(Color{255, 254, 245, 255}, 0.96f * arcAlpha));
            }
        }
    }
}

// Badge fill color for a medal (icon comes from assets/icons: medal_<id>.svg).
Color badgeColor(Medal m) {
    switch (m) {
    case Medal::Collateral: return Color{235, 140, 50, 255};
    case Medal::Longshot: return Color{80, 150, 235, 255};
    case Medal::Wallbang: return Color{128, 132, 142, 255};
    case Medal::Headhunter: return Color{214, 172, 48, 255};
    case Medal::Silent: return Color{140, 90, 200, 255};
    case Medal::Fireworks: return Color{220, 60, 50, 255};
    case Medal::DirectHit: return Color{70, 165, 85, 255};
    case Medal::CloseCall: return Color{160, 34, 46, 255};
    case Medal::OnTheMove: return Color{48, 170, 182, 255};
    case Medal::CanOpener: return Color{120, 134, 150, 255};
    case Medal::LastRound: return Color{184, 115, 51, 255};
    case Medal::OneShot: return Color{200, 100, 70, 255};
    case Medal::Quickscope: return Color{86, 180, 233, 255};
    case Medal::Quickdraw: return Color{158, 120, 84, 255};
    case Medal::SmokeGhost: return Color{100, 136, 170, 255};
    case Medal::UnderbarrelAce: return Color{120, 152, 82, 255};
    case Medal::Defused: return Color{78, 168, 138, 255};
    case Medal::ChainReaction: return Color{230, 120, 40, 255};
    case Medal::ThroughTheVisor: return Color{90, 124, 194, 255};
    case Medal::CounterSniper: return Color{72, 144, 184, 255};
    case Medal::TankBuster: return Color{232, 88, 40, 255};
    case Medal::ShortCircuit: return Color{60, 184, 176, 255};
    case Medal::Dismantled: return Color{216, 154, 40, 255};
    case Medal::DeathFromAbove: return Color{138, 100, 70, 255};
    case Medal::Parkour: return Color{70, 152, 150, 255};
    case Medal::Blinded: return Color{200, 168, 56, 255};
    case Medal::Trap: return Color{152, 104, 68, 255};
    case Medal::Pyromaniac: return Color{216, 76, 40, 255};
    case Medal::Untouchable: return Color{56, 136, 216, 255};
    case Medal::NightHunter: return Color{98, 80, 184, 255};
    case Medal::RiskTaker: return Color{200, 70, 120, 255};
    case Medal::GuardianAngel: return Color{72, 176, 104, 255};
    case Medal::LastBreath: return Color{184, 50, 72, 255};
    case Medal::Extracted: return Color{54, 204, 128, 255};
    case Medal::OverdriveVeteran: return Color{242, 194, 32, 255};
    case Medal::Crowned: return Color{236, 178, 42, 255};
    case Medal::DuelChampion: return Color{226, 108, 44, 255};
    case Medal::ClownSurvivor: return Color{214, 72, 146, 255};
    case Medal::DoubleChaos: return Color{196, 56, 232, 255};
    case Medal::FortressArchitect: return Color{76, 184, 232, 255};
    case Medal::SectorBreacher: return Color{72, 216, 138, 255};
    case Medal::HeavyOrdnance: return Color{240, 136, 52, 255};
    case Medal::IronBastion: return Color{232, 166, 56, 255};
    case Medal::BrrrtOperator: return Color{232, 76, 56, 255};
    case Medal::PackAlpha: return Color{200, 150, 82, 255};
    }
    return WHITE_COL;
}

Color badgeBorderColor(Medal m) {
    switch (medalTier(m)) {
    case MedalTier::Bronze: return Color{214, 148, 84, 255};
    case MedalTier::Silver: return Color{220, 230, 242, 255};
    case MedalTier::Gold: return Color{255, 212, 77, 255};
    }
    return WHITE_COL;
}

std::string medalIcon(Medal m) {
    return std::string("medal_") + medalId(m);
}

const char* enemyIcon(EnemyType type, bool dummy) {
    if (dummy) return "dummy";
    if (type == EnemyType::Rusher) return "enemy_rusher";
    if (type == EnemyType::Armored) return "enemy_heavy";
    if (type == EnemyType::Juggernaut) return "enemy_juggernaut";
    if (type == EnemyType::Infiltrator) return "enemy_infiltrator";
    if (type == EnemyType::Grenadier) return "enemy_grenadier";
    if (type == EnemyType::Sniper) return "enemy_sniper";
    if (type == EnemyType::Bomber) return "enemy_bomber";
    if (type == EnemyType::Shieldbearer) return "enemy_shieldbearer";
    if (type == EnemyType::Pyro) return "enemy_pyro";
    if (type == EnemyType::Phantom) return "enemy_phantom";
    if (type == EnemyType::Technician) return "enemy_technician";
    if (type == EnemyType::CommanderVex) return "enemy_vex";
    if (type == EnemyType::K9) return "enemy_k9";
    return "enemy_soldier";
}

const char* sourceIcon(const KillFeedEntry& k) {
    switch (k.source) {
    case KillSource::Weapon: return weaponIcon(k.weapon);
    case KillSource::Knife: return "knife";
    case KillSource::Grenade: return "grenade_frag";
    case KillSource::Barrel: return "barrel";
    case KillSource::Killstreak:
        // `weapon` carries KillstreakKind (-1 = legacy server: mortar).
        switch (k.weapon) {
        case static_cast<int>(KillstreakKind::Napalm): return "streak_napalm";
        case static_cast<int>(KillstreakKind::PlayerSentry): return "streak_sentry";
        case static_cast<int>(KillstreakKind::HunterDrones): return "streak_drones";
        case static_cast<int>(KillstreakKind::JuggernautSuit): return "weapon_minigun";
        case static_cast<int>(KillstreakKind::JammerPulse): return "streak_jammer_pulse";
        case static_cast<int>(KillstreakKind::K9Unit): return "streak_k9";
        default: return "streak_mortar";
        }
    case KillSource::PlayerDowned: return "damage_player";
    case KillSource::Other: break;
    }
    return "explosion";
}

struct DownedFeedInfo {
    bool hasEnemy = false;
    const char* causeIcon = "damage_player";
    std::string causeLabel;
    Color accent{255, 96, 72, 255};
};

DownedFeedInfo describeDownedCause(const KillFeedEntry& k) {
    DownedFeedInfo info;
    const DownedCause cause = static_cast<DownedCause>(k.weapon);
    switch (cause) {
    case DownedCause::EnemyGunfire:
        info.hasEnemy = true;
        info.causeIcon = "damage_player";
        info.accent = enemyAccentColor(k.enemy);
        break;
    case DownedCause::EnemyMelee:
        info.hasEnemy = true;
        info.causeIcon = "knife";
        info.causeLabel = k.enemy == EnemyType::Phantom ? T("killfeed.cause_katana", "Katana")
                                                        : T("killfeed.cause_knife", "Knife");
        info.accent = enemyAccentColor(k.enemy);
        break;
    case DownedCause::EnemyK9:
        info.hasEnemy = true;
        info.causeIcon = "enemy_k9";
        info.causeLabel = T("killfeed.cause_k9", "K9 Bite");
        info.accent = enemyAccentColor(EnemyType::K9);
        break;
    case DownedCause::EnemyGrenade:
        info.hasEnemy = true;
        info.causeIcon = k.enemy == EnemyType::Grenadier ? "weapon_grenade_launcher" : "grenade_frag";
        info.causeLabel = T("killfeed.cause_grenade", "Grenade");
        info.accent = enemyAccentColor(k.enemy);
        break;
    case DownedCause::EnemyBomber:
        info.hasEnemy = true;
        info.causeIcon = "explosion";
        info.causeLabel = T("killfeed.cause_explosion", "Explosion");
        info.accent = enemyAccentColor(k.enemy);
        break;
    case DownedCause::EnemyFlamethrower:
        info.hasEnemy = true;
        info.causeIcon = "weapon_flamethrower";
        info.causeLabel = T("killfeed.cause_flamethrower", "Flamethrower");
        info.accent = enemyAccentColor(k.enemy);
        break;
    case DownedCause::EnemyPyroTank:
        info.hasEnemy = true;
        info.causeIcon = "explosion";
        info.causeLabel = T("killfeed.cause_fuel_tank", "Fuel Tank");
        info.accent = enemyAccentColor(k.enemy);
        break;
    case DownedCause::EnemyShuriken:
        info.hasEnemy = true;
        info.causeIcon = "knife";
        info.causeLabel = T("killfeed.cause_shuriken", "Shuriken");
        info.accent = enemyAccentColor(k.enemy);
        break;
    case DownedCause::EnemyEmp:
        info.hasEnemy = true;
        info.causeIcon = "streak_jammer_pulse";
        info.causeLabel = T("killfeed.cause_emp", "EMP");
        info.accent = enemyAccentColor(k.enemy);
        break;
    case DownedCause::EnemySentry:
        info.hasEnemy = true;
        info.causeIcon = "streak_sentry";
        info.causeLabel = T("killfeed.cause_sentry", "Sentry");
        info.accent = enemyAccentColor(k.enemy);
        break;
    case DownedCause::EnemyFire:
        info.hasEnemy = true;
        info.causeIcon = "grenade_molotov";
        info.causeLabel = T("killfeed.cause_fire", "Fire");
        info.accent = enemyAccentColor(k.enemy);
        break;
    case DownedCause::VexLaser:
        info.hasEnemy = true;
        info.causeIcon = "warning";
        info.causeLabel = T("killfeed.cause_laser", "Laser");
        info.accent = enemyAccentColor(EnemyType::CommanderVex);
        break;
    case DownedCause::VexRocket:
        info.hasEnemy = true;
        info.causeIcon = "weapon_rpg";
        info.causeLabel = T("killfeed.cause_rocket", "Rocket");
        info.accent = enemyAccentColor(EnemyType::CommanderVex);
        break;
    case DownedCause::VexShockwave:
        info.hasEnemy = true;
        info.causeIcon = "explosion";
        info.causeLabel = T("killfeed.cause_shockwave", "Shockwave");
        info.accent = enemyAccentColor(EnemyType::CommanderVex);
        break;
    case DownedCause::VexNapalm:
        info.hasEnemy = true;
        info.causeIcon = "streak_napalm";
        info.causeLabel = T("killfeed.cause_napalm", "Napalm");
        info.accent = enemyAccentColor(EnemyType::CommanderVex);
        break;
    case DownedCause::Barrel:
        info.causeIcon = "barrel";
        info.causeLabel = T("killfeed.cause_barrel", "Explosive Barrel");
        info.accent = FIRE_COL;
        break;
    case DownedCause::SelfGrenade:
        info.causeIcon = "grenade_frag";
        info.causeLabel = T("killfeed.cause_self_grenade", "Own Grenade");
        info.accent = FIRE_COL;
        break;
    case DownedCause::SelfFire:
        info.causeIcon = "grenade_molotov";
        info.causeLabel = T("killfeed.cause_self_fire", "Own Fire");
        info.accent = FIRE_COL;
        break;
    case DownedCause::SelfC4:
        info.causeIcon = "grenade_c4";
        info.causeLabel = T("killfeed.cause_self_c4", "Own C4");
        info.accent = FIRE_COL;
        break;
    case DownedCause::SelfClaymore:
        info.causeIcon = "grenade_claymore";
        info.causeLabel = T("killfeed.cause_self_claymore", "Own Claymore");
        info.accent = FIRE_COL;
        break;
    case DownedCause::SelfLauncher:
        info.causeIcon = "weapon_grenade_launcher";
        info.causeLabel = T("killfeed.cause_self_launcher", "Own Explosive");
        info.accent = FIRE_COL;
        break;
    case DownedCause::SelfRocket:
        info.causeIcon = "weapon_rpg";
        info.causeLabel = T("killfeed.cause_self_rocket", "Own RPG");
        info.accent = FIRE_COL;
        break;
    case DownedCause::SelfMortar:
        info.causeIcon = "streak_mortar";
        info.causeLabel = T("killfeed.cause_self_mortar", "Own Mortar");
        info.accent = FIRE_COL;
        break;
    case DownedCause::SelfNapalm:
        info.causeIcon = "streak_napalm";
        info.causeLabel = T("killfeed.cause_self_napalm", "Own Napalm");
        info.accent = FIRE_COL;
        break;
    case DownedCause::FriendlyFire:
        info.causeIcon = "warning";
        info.causeLabel = k.playerName.empty()
                              ? std::string(T("killfeed.cause_friendly_fire", "Friendly Fire"))
                              : Tf("killfeed.cause_friendly_fire_by", "{0} (FF)", {k.playerName});
        info.accent = Color{255, 198, 72, 255};
        break;
    case DownedCause::BledOut:
        info.causeIcon = "health";
        info.causeLabel = T("killfeed.cause_bled_out", "Bled Out");
        info.accent = RED_COL;
        break;
    case DownedCause::ToxicFog:
        info.causeIcon = "warning";
        info.causeLabel = T("killfeed.cause_toxic_fog", "Toxic Fog");
        info.accent = Color{84, 240, 96, 255};
        break;
    case DownedCause::ArtilleryPanic:
        info.causeIcon = "streak_mortar";
        info.causeLabel = T("killfeed.cause_artillery_panic", "Artillery Strike");
        info.accent = Color{255, 86, 60, 255};
        break;
    case DownedCause::Bloodlust:
        info.causeIcon = "health";
        info.causeLabel = T("killfeed.cause_bloodlust", "Bloodlust Bleed");
        info.accent = Color{225, 48, 68, 255};
        break;
    case DownedCause::Unknown:
    default:
        info.causeIcon = "damage_player";
        info.accent = RED_COL;
        break;
    }
    return info;
}

// --- XP chain below crosshair ---
void drawXpChain(const HudFrame& f) {
    if (f.extras.xpSum <= 0 || f.extras.xpSince < 0.0f || f.extras.xpSince >= XP_CHAIN_WINDOW + 0.5f) return;

    const HudState& ds = f.s.hud;
    const float visibleXp = 1.0f - smoothstep((f.extras.xpSince - XP_CHAIN_WINDOW) / 0.5f);
    const float pop = 1.0f + 0.30f * (1.0f - smoothstep(f.extras.xpSince / 0.12f));
    const std::string sum = "+" + std::to_string(f.extras.xpSum);
    const float g = f.mediumFont * pop;
    float y = f.cy + 38.0f * f.m;
    // If breath bar is centered below crosshair (sniper ADS), shift list to the left.
    const bool breathBar = f.sightActive && f.weapon.sway > 0.0f && f.s.player.adsRatio > 0.5f;
    auto xLeft = [&](float w) { return breathBar ? f.cx - 14.0f * f.m - w : f.cx - 0.5f * w; };
    f.hud.text(sum, xLeft(f.hud.textWidth(sum, g)), y - 0.5f * (g - f.mediumFont), g,
               withAlpha(Color{255, 236, 170, 255}, visibleXp));
    y += f.mediumFont + 4.0f * f.m;
    const std::size_t from = ds.xp.size() > 3 ? ds.xp.size() - 3 : 0;
    for (std::size_t i = from; i < ds.xp.size(); ++i) {
        const XpPopup& xp = ds.xp[i];
        const float alpha = smoothstep(xp.age / 0.08f) * (1.0f - smoothstep((xp.age - 1.3f) / 0.5f));
        const char* what = "Kill";
        Color color = WHITE_COL;
        switch (xp.kind) {
        case XpKind::Headshot: what = Tw("Headshot"); color = f.yellow; break;
        case XpKind::Knife: what = Tw("Knife"); break;
        case XpKind::Milestone: what = Tw("Checkpoint"); color = Color{150, 255, 150, 255}; break;
        case XpKind::Streak: what = Tw("Streak"); color = Color{255, 170, 80, 255}; break;
        case XpKind::Medal: what = Tw("Medal"); color = Color{150, 205, 255, 255}; break;
        case XpKind::Assist: what = T("coop_hud.assist", "Assist"); color = Color{120, 225, 255, 255}; break;
        case XpKind::Savior: what = T("coop_hud.rescuer", "Rescuer"); color = Color{140, 255, 180, 255}; break;
        case XpKind::Medic: what = T("coop_hud.medic", "Medic"); color = Color{110, 240, 220, 255}; break;
        case XpKind::WaveRisk: what = T("coop_hud.risk_bonus", "Risk Bonus"); color = f.yellow; break;
        case XpKind::Objective: what = T("coop_hud.mini_objective", "Mini-Objective"); color = Color{150, 255, 160, 255}; break;
        case XpKind::Killstreak: what = T("coop_hud.killstreak", "Killstreak"); color = Color{255, 185, 95, 255}; break;
        case XpKind::LootDrop: what = T("coop_hud.loot_bonus", "LootDrop Bonus"); color = Color{220, 170, 255, 255}; break;
        case XpKind::HardcoreBonus: what = T("coop_hud.hardcore_bonus", "Hardcore Bonus"); color = Color{255, 115, 95, 255}; break;
        case XpKind::BossKill: what = T("bosses.boss_kill", "Boss Kill"); color = Color{255, 110, 75, 255}; break;
        case XpKind::PvpRoundWin: what = T("pvp.xp_round_win", "Round Win"); color = Color{130, 235, 165, 255}; break;
        case XpKind::PvpMatchWin: what = T("pvp.xp_match_win", "Match Victory"); color = f.yellow; break;
        case XpKind::Evacuation: what = T("overdrive.xp_evacuation", "Evacuation Bonus"); color = Color{95, 245, 165, 255}; break;
        case XpKind::Kill: break;
        }
        const std::string line = "+" + std::to_string(xp.points) + "  " + what;
        f.hud.text(line, xLeft(f.hud.textWidth(line, f.smallFont)), y, f.smallFont, withAlpha(color, 0.9f * alpha));
        y += f.smallFont + 2.0f * f.m;
    }
    if (!breathBar) {
        f.hud.occupyBelowCrosshairUntil(y + 6.0f * f.m);
    }
}

// --- Medals (stacking from 2x) ---
void drawMedals(const HudFrame& f) {
    struct MedalStack {
        Medal medal = Medal::Collateral;
        int count = 0;
        int xpSum = 0;
        float age = 4.0f;
    };
    std::vector<MedalStack> stacks;
    for (const AwardPopup& aw : f.s.hud.awards) {
        if (aw.streak || aw.age >= 4.0f) continue;
        auto it = std::find_if(stacks.begin(), stacks.end(),
                               [&](const MedalStack& st) { return st.medal == aw.medal; });
        if (it == stacks.end()) {
            stacks.push_back({aw.medal, 1, aw.xp, aw.age});
        } else {
            MedalStack updated = *it;
            updated.count += 1;
            updated.xpSum += aw.xp;
            updated.age = std::min(updated.age, aw.age);
            stacks.erase(it);
            stacks.push_back(updated); // most recently earned kind on top
        }
    }
    const std::size_t show = std::min<std::size_t>(stacks.size(), 3);
    for (std::size_t i = 0; i < show; ++i) {
        const MedalStack& st = stacks[stacks.size() - 1 - i];
        const float alpha = smoothstep(st.age / 0.06f) * (1.0f - smoothstep((st.age - 3.3f) / 0.7f));
        const float pop = 1.0f + 0.6f * (1.0f - smoothstep(st.age / 0.14f));
        const float r = 23.0f * f.m * pop;
        const Vector2 center{f.cx + 108.0f * f.m, f.cy - 62.0f * f.m + static_cast<float>(i) * 66.0f * f.m};
        const Color borderColor = badgeBorderColor(st.medal);
        const float borderThickness =
            medalTier(st.medal) == MedalTier::Gold ? std::max(2.0f, 2.7f * f.m) : std::max(1.5f, 2.1f * f.m);
        f.hud.drawMedalAA(center, r, borderThickness, 4.0f * f.m,
                          withAlpha(badgeColor(st.medal), 0.97f * alpha),
                          withAlpha(borderColor, alpha), alpha);
        f.ico.drawCentered(medalIcon(st.medal), center.x, center.y, 1.12f * r, withAlpha(WHITE_COL, alpha));
        if (st.count >= 2) {
            const std::string counter = std::to_string(st.count) + "x";
            const float zg = 0.82f * f.smallFont;
            const float zw = f.hud.textWidth(counter, zg) + 9.0f * f.m;
            const float zh = zg + 4.0f * f.m;
            const Rectangle badge{center.x + 0.55f * r - 2.0f * f.m, center.y + 0.38f * r, zw, zh};
            DrawRectangleRounded(badge, 0.45f, 6, withAlpha(Color{18, 22, 28, 255}, 0.92f * alpha));
            DrawRectangleRoundedLinesEx(badge, 0.45f, 6, std::max(1.0f, 1.4f * f.m), withAlpha(borderColor, 0.95f * alpha));
            f.hud.textOutline(counter, badge.x + 4.5f * f.m, badge.y + 2.0f * f.m, zg, withAlpha(borderColor, alpha));
        }
        f.hud.textOutline(Tw(medalName(st.medal)), center.x + 34.0f * f.m, center.y - 0.5f * f.smallFont - 9.0f * f.m,
                          f.smallFont, withAlpha(WHITE_COL, alpha));
        if (st.xpSum > 0) {
            f.hud.textOutline("+" + std::to_string(st.xpSum) + " XP", center.x + 34.0f * f.m, center.y + 3.0f * f.m,
                              0.85f * f.smallFont, withAlpha(Color{150, 205, 255, 255}, 0.95f * alpha));
        }
    }
}

// --- Streaks: tactical dopamine banner top-center (100% deterministic, strictly compact) ---
void drawStreaks(const HudFrame& f) {
    const float window = (f.extras.values && f.extras.values->streaks.window > 0.1f)
                             ? f.extras.values->streaks.window
                             : 2.5f;
    const AwardPopup* streak = nullptr;
    for (const AwardPopup& aw : f.s.hud.awards) {
        if (aw.streak && aw.age >= 0.0f && aw.age < window) streak = &aw;
    }
    if (!streak || f.s.player.dead) return;

    const int kills = streak->kills;
    const int tier = streakTier(kills);
    if (tier <= 0) return;

    const float age = streak->age;
    const float fadeOutDur = std::min(0.45f, 0.25f * window);
    const float alpha = smoothstep(age / 0.045f) * (1.0f - smoothstep((age - (window - fadeOutDur)) / fadeOutDur));
    if (alpha <= 0.005f) return;

    const StreakVisualStyle style = streakVisualStyle(kills, f.accent, f.yellow);
    const float prismPhase = static_cast<float>(f.gameTime) * 0.95f + age * 0.35f;
    const Color dynPrimary = style.prismatic ? streakPrismaticColor(tier, prismPhase, false) : style.primary;
    const Color dynSecondary = style.prismatic ? streakPrismaticColor(tier, prismPhase, true) : style.secondary;

    const std::string title = streakTitle(kills);
    const bool showBar = (f.s.hud.streak >= 2);
    const bool showXp = (streak->xp > 0);
    const bool showChainXp = showXp && kills >= 3 && f.extras.streakChainXp > streak->xp;
    const float recordDur = window + 0.5f;
    const bool showRecord =
        (f.extras.streakNewRecordKills >= 3 && f.extras.streakNewRecordSince >= 0.0f &&
         f.extras.streakNewRecordSince < recordDur);
    const bool showClutch =
        (showBar && f.extras.streakClutchSince >= 0.0f && f.extras.streakClutchSince < 1.35f);

    // Base layout metrics (compressed slightly if needed to keep crosshair & boss bars 100% clear).
    const float rawRecordH = showRecord ? 19.0f * f.m : 0.0f;
    const float rawRecordGap = showRecord ? 4.0f * f.m : 0.0f;
    const float rawPipH = (kills >= 10 ? 26.0f : 13.5f) * f.m;
    const float rawPipGap = 4.0f * f.m;
    const float rawChipH = 23.0f * f.m;
    const float rawChipGap = 3.5f * f.m;
    const float rawTitleBase = f.largeFont * (0.93f + 0.011f * static_cast<float>(std::min(tier, 15)));
    const float rawBarGap = 6.0f * f.m;
    const float rawBarH = (tier >= 11 ? 6.5f : 5.5f) * f.m;
    const float rawXpGap = 5.0f * f.m;
    const float rawXpFont = 0.76f * f.mediumFont;
    const float rawTotalH = rawRecordH + rawRecordGap + rawPipH + rawPipGap + rawChipH + rawChipGap + rawTitleBase +
                            (showBar ? (rawBarGap + rawBarH) : 0.0f) + (showXp ? (rawXpGap + rawXpFont) : 0.0f);

    const float topFloor = f.hud.topOccupiedUntil() + 10.0f * f.m;
    const float maxBottom = f.cy - 68.0f * f.m;
    float yTop = std::max(topFloor, 0.205f * static_cast<float>(f.height));
    if (yTop + rawTotalH > maxBottom) {
        yTop = std::max(topFloor, maxBottom - rawTotalH);
    }
    const float availH = maxBottom - yTop;
    if (availH < 0.68f * rawTotalH) return;
    const float compact = std::clamp(availH / rawTotalH, 0.68f, 1.0f);
    const float s = f.m * compact;

    const float recordH = rawRecordH * compact;
    const float recordGap = rawRecordGap * compact;
    const float pipH = rawPipH * compact;
    const float pipGap = rawPipGap * compact;
    const float chipH = rawChipH * compact;
    const float chipGap = rawChipGap * compact;
    float titleBase = rawTitleBase * compact;
    const float maxTitleW = 0.76f * static_cast<float>(f.width);
    const float measuredBaseW = f.hud.textWidth(title, titleBase);
    if (measuredBaseW > maxTitleW && measuredBaseW > 1.0f) {
        titleBase *= (maxTitleW / measuredBaseW);
    }
    const float baseTitleW = f.hud.textWidth(title, titleBase);
    const float barGap = rawBarGap * compact;
    const float barH = rawBarH * compact;
    const float xpGap = rawXpGap * compact;
    const float xpFont = rawXpFont * compact;

    const float recordY = yTop;
    const float pipY = recordY + recordH + recordGap;
    const float chipY = pipY + pipH + pipGap;
    const float titleTopY = chipY + chipH + chipGap;
    const float titleCenterY = titleTopY + 0.5f * titleBase;
    const float barY = titleTopY + titleBase + barGap;
    const float xpY = showBar ? (barY + barH + xpGap) : (titleTopY + titleBase + xpGap);
    const float bottom = showXp ? (xpY + xpFont) : (showBar ? (barY + barH) : (titleTopY + titleBase));

    const std::string xpSingleText = showXp ? ("+" + formatCommaInt(streak->xp) + " XP") : std::string{};
    const std::string xpChainText =
        showChainXp ? ("  \xC2\xB7  CHAIN +" + formatCommaInt(f.extras.streakChainXp) + " XP") : std::string{};
    const float xpTotalBaseW = showXp ? (f.hud.textWidth(xpSingleText, xpFont) +
                                         (showChainXp ? f.hud.textWidth(xpChainText, 0.86f * xpFont) : 0.0f))
                                      : 0.0f;

    // Elastic spring impact slam (0.00 -> 0.24 s): punchy entry, brief squash (0.96x), crisp rebound (1.03x), settle.
    float slamScale = 1.0f;
    if (age < 0.24f) {
        const float peak = 0.44f + 0.013f * static_cast<float>(tier); // ~1.45x .. 1.64x at t=0, ~1.09x at t=0.08s
        if (age < 0.115f) {
            slamScale = lerp(1.0f + peak, 0.96f, smoothstep(age / 0.115f));
        } else if (age < 0.185f) {
            slamScale = lerp(0.96f, 1.032f, smoothstep((age - 0.115f) / 0.070f));
        } else {
            slamScale = lerp(1.032f, 1.00f, smoothstep((age - 0.185f) / 0.055f));
        }
    }

    // Banner micro-tremor (4+ kills, first 0.14 s, 1.5-4.0 px damped) — title only, never crosshair or camera.
    float shakeX = 0.0f, shakeY = 0.0f;
    if (kills >= 4 && age < 0.14f) {
        const float amp = std::clamp(1.5f + 0.22f * static_cast<float>(tier - 2), 1.5f, 4.0f) * s;
        const float env = 1.0f - age / 0.14f;
        const float damp = env * env;
        const float seed = static_cast<float>(kills) * 1.73f;
        shakeX = std::sin(age * 165.0f + seed) * amp * damp;
        shakeY = std::cos(age * 210.0f + seed * 1.37f) * (amp * 0.55f) * damp;
    }

    const float titleSize = titleBase * slamScale;
    const float titleW = f.hud.textWidth(title, titleSize);
    const float titleX = f.cx - 0.5f * titleW + shakeX;
    const float titleY = titleTopY - 0.5f * (titleSize - titleBase) + shakeY;

    // 1. Feather-soft dark readability scrim behind banner (pixel-snapped so left & right halves meet seamlessly)
    {
        const float scrimHalfW = std::min(0.46f * static_cast<float>(f.width),
                                          std::max(0.5f * baseTitleW + 92.0f * s, 0.5f * xpTotalBaseW + 46.0f * s));
        const float scrimY = titleTopY - 8.0f * s;
        const float scrimH = (bottom - scrimY) + 8.0f * s;
        const int cxI = static_cast<int>(std::lround(f.cx));
        const int halfI = std::max(1, static_cast<int>(std::lround(scrimHalfW)));
        const int yI = static_cast<int>(std::lround(scrimY));
        const int hI = std::max(1, static_cast<int>(std::lround(scrimH)));
        const Color clearDark{6, 9, 14, 0};
        const Color midDark = withAlpha(Color{6, 9, 14, 118}, alpha);
        DrawRectangleGradientH(cxI - halfI, yI, halfI, hI, clearDark, midDark);
        DrawRectangleGradientH(cxI, yI, halfI, hI, midDark, clearDark);
    }

    // 2. Compact SDF shockwave rings (3-5: 1, 6-9: 2, 10+: 3) + starburst rays (10+), bounded around banner
    const float maxVertClear = std::max(32.0f * s, std::min(titleCenterY - (topFloor - 6.0f * s), maxBottom - titleCenterY));
    const float maxRingR = std::min(74.0f * s, maxVertClear);
    if (style.rings > 0 && age < 0.44f) {
        for (int r = 0; r < style.rings; ++r) {
            const float delay = static_cast<float>(r) * 0.038f;
            const float dur = 0.30f + static_cast<float>(r) * 0.045f;
            const float rt = (age - delay) / dur;
            if (rt <= 0.0f || rt >= 1.0f) continue;
            const float ease = 1.0f - (1.0f - rt) * (1.0f - rt) * (1.0f - rt);
            const float rOut = lerp(16.0f * s, maxRingR * (0.82f + 0.09f * static_cast<float>(r)), ease);
            const float thick = std::max(1.4f, (4.8f - 0.9f * static_cast<float>(r)) * s * (1.0f - 0.65f * rt));
            const float rAlpha = (1.0f - smoothstep(rt)) * (0.78f - 0.12f * static_cast<float>(r)) * alpha;
            const Color rCol = (r % 2 == 0) ? dynPrimary : dynSecondary;
            f.hud.drawRingAA(Vector2{f.cx, titleCenterY}, std::max(0.0f, rOut - thick), rOut, 0.0f, 360.0f,
                             withAlpha(rCol, rAlpha), 1.4f * s);
        }
    }

    // Radial starburst rays (10+ kills, first 0.28 s) flattened vertically so they frame the banner cleanly
    if (kills >= 10 && age < 0.28f) {
        const float bt = age / 0.28f;
        const float bEase = 1.0f - (1.0f - bt) * (1.0f - bt);
        const float bAlpha = (1.0f - smoothstep(bt)) * 0.72f * alpha;
        const int rays = (tier >= 13) ? 16 : 12;
        const float rxBase = 0.42f * baseTitleW;
        const float ryBase = 14.0f * s;
        for (int i = 0; i < rays; ++i) {
            const float ang = STREAK_TAU * (static_cast<float>(i) + 0.5f) / static_cast<float>(rays);
            const float ca = std::cos(ang), sa = std::sin(ang);
            const float rayLen = (24.0f + 16.0f * static_cast<float>(i % 2)) * s * (0.45f + 0.75f * bEase);
            const Vector2 p0{f.cx + ca * (rxBase * (0.70f + 0.35f * bEase)),
                             titleCenterY + sa * (ryBase * (0.65f + 0.35f * bEase))};
            const Vector2 p1{p0.x + ca * rayLen * 1.35f, p0.y + sa * std::min(rayLen * 0.52f, maxVertClear * 0.55f)};
            const Color rayCol = (i % 2 == 0) ? dynPrimary : lighten(dynSecondary, 0.30f);
            f.hud.drawLineAA(p0, p1, std::max(1.2f, 1.8f * s * (1.0f - 0.5f * bt)), withAlpha(rayCol, bAlpha));
        }
    }

    // 3. Horizontal energy slash (0.00 -> 0.22 s): razor-sharp light flash behind the title center
    if (age < 0.22f) {
        const float st = age / 0.22f;
        const float sEase = 1.0f - (1.0f - st) * (1.0f - st) * (1.0f - st);
        const float sFade = std::pow(1.0f - st, 1.45f) * alpha;
        const float slashHalfW = (0.5f * baseTitleW + (42.0f + 22.0f * static_cast<float>(style.intensity)) * s) *
                                 (0.35f + 0.80f * sEase);
        const float slashHalfH = (4.5f + 2.2f * static_cast<float>(style.intensity)) * s * (1.0f - 0.65f * st);
        const Color outerSlash = withAlpha(dynSecondary, (0.62f + 0.08f * static_cast<float>(style.intensity)) * sFade);
        const Color coreSlash = withAlpha(Color{255, 255, 255, 255}, 0.90f * sFade);
        drawStreakDiamond(f.hud, Vector2{f.cx, titleCenterY}, slashHalfW, slashHalfH, outerSlash);
        drawStreakDiamond(f.hud, Vector2{f.cx, titleCenterY}, slashHalfW * 0.72f, slashHalfH * 0.42f, coreSlash);
    }

    // 4. Analytical sparks & diamond shards (0..44 deterministic particles bursting outward along banner)
    if (style.particles > 0 && age < 0.66f) {
        const float maxHoriz = 0.5f * baseTitleW + 96.0f * s;
        const float maxVert = std::min(56.0f * s, maxVertClear * 0.88f);
        for (int i = 0; i < style.particles; ++i) {
            const std::uint32_t seed = static_cast<std::uint32_t>(kills * 193 + i * 73 + 17);
            const float lifeDur = 0.38f + 0.26f * streakHash01(seed + 1u);
            const float pt = age / lifeDur;
            if (pt >= 1.0f) continue;

            const float ang = static_cast<float>(i) * 2.3999632f + static_cast<float>(kills) * 0.67f;
            const float speedFactor = 0.55f + 0.60f * streakHash01(seed + 2u);
            const float drag = 1.0f - std::exp(-5.4f * pt);
            const float px = f.cx + std::cos(ang) * (maxHoriz * speedFactor * drag);
            const float py = titleCenterY + std::sin(ang) * (maxVert * speedFactor * drag) + 10.0f * s * pt * pt;
            const float pAlpha = (1.0f - smoothstep((pt - 0.35f) / 0.65f)) * alpha;
            if (pAlpha <= 0.02f) continue;

            const Color pCol = (i % 5 == 0)
                                   ? Color{255, 252, 236, 255}
                                   : ((i % 2 == 0) ? dynPrimary : dynSecondary);
            const float sz = (2.4f + 2.6f * streakHash01(seed + 4u)) * s * (1.0f - 0.45f * pt);

            if (kills >= 5 && (i % 2 == 0)) {
                // Elongated diamond shard oriented along travel vector
                const Vector2 dir{std::cos(ang), std::sin(ang) * 0.45f};
                const float dl = std::max(std::hypot(dir.x, dir.y), 0.001f);
                const Vector2 fwd{dir.x / dl, dir.y / dl};
                const Vector2 perp{-fwd.y, fwd.x};
                const float len = sz * 2.35f;
                const float wid = sz * 0.72f;
                const Vector2 nose{px + fwd.x * len, py + fwd.y * len};
                const Vector2 tail{px - fwd.x * len * 0.7f, py - fwd.y * len * 0.7f};
                const Vector2 left{px + perp.x * wid, py + perp.y * wid};
                const Vector2 right{px - perp.x * wid, py - perp.y * wid};
                f.hud.drawTriangleAA(nose, left, right, withAlpha(pCol, 0.94f * pAlpha));
                f.hud.drawTriangleAA(tail, right, left, withAlpha(pCol, 0.72f * pAlpha));
            } else {
                f.hud.drawCircleAA(Vector2{px, py}, sz * 0.85f, withAlpha(pCol, 0.92f * pAlpha));
            }
        }
    }

    // 5. Animated symmetric chevron wings unfolding over 0.00 -> 0.20 s
    {
        const float wt = std::clamp(age / 0.20f, 0.0f, 1.0f);
        const float wingOpen = 1.0f - (1.0f - wt) * (1.0f - wt) * (1.0f - wt);
        drawStreakWings(f.hud, f.cx, titleCenterY, 0.5f * baseTitleW, s, style, dynPrimary, dynSecondary, wingOpen,
                        alpha);
    }

    // 6. Crackling mini-lightning arcs around the wings (12+ kills, first 0.45 s)
    if (style.lightning) {
        drawStreakLightning(f.hud, f.cx, titleCenterY, 0.5f * baseTitleW, s, kills, tier, age, dynSecondary,
                            style.prismatic, alpha);
    }

    // 7. Chromatic / neon split-snap (5+ kills, first 0.16 s): colored ghosts snapping inward
    if (kills >= 5 && age < 0.16f) {
        const float splitT = 1.0f - smoothstep(age / 0.16f);
        const float splitOff = (9.0f + 1.3f * static_cast<float>(tier)) * s * splitT;
        const float splitAlpha = (0.56f + 0.015f * static_cast<float>(tier)) * splitT * alpha;
        const Color leftGhost = style.prismatic
                                    ? Color{64, 242, 255, 255}
                                    : mixColor(Color{62, 228, 255, 255}, dynSecondary, 0.35f);
        const Color rightGhost = style.prismatic
                                     ? Color{255, 84, 206, 255}
                                     : mixColor(Color{255, 72, 118, 255}, dynPrimary, 0.45f);
        f.hud.textNoShadow(title, titleX - splitOff, titleY, titleSize, withAlpha(leftGhost, splitAlpha));
        f.hud.textNoShadow(title, titleX + splitOff, titleY, titleSize, withAlpha(rightGhost, splitAlpha));
    }

    // 8. Main title with crisp outline + high-tier gloss sweep (12+ kills)
    {
        // Brief bright impact flash on entry so the slam feels electric
        const float hitFlash = (age < 0.11f) ? (1.0f - smoothstep(age / 0.11f)) * 0.45f : 0.0f;
        const Color mainTextCol = lighten(dynPrimary, hitFlash);
        f.hud.textOutline(title, titleX, titleY, titleSize, withAlpha(mainTextCol, alpha));

        if (tier >= 11) {
            // Sweeping bright gloss highlight across the title banner (GODLIKE divine gold & 13+ prismatic sheen)
            const float cycle = std::fmod(age + 0.08f, 1.35f);
            if (cycle < 0.44f) {
                const float gt = cycle / 0.44f;
                const Rectangle titleRect{titleX - 6.0f * s, titleY + 0.08f * titleSize, titleW + 12.0f * s,
                                          titleSize * 0.84f};
                const float gx = lerp(titleRect.x - 24.0f * s, titleRect.x + titleRect.width + 24.0f * s, gt);
                const float gEnv = std::sin(gt * STREAK_PI);
                const Color glossOuter = style.prismatic
                                             ? withAlpha(lighten(dynSecondary, 0.45f), 0.24f * gEnv * alpha)
                                             : withAlpha(Color{255, 242, 180, 255}, 0.24f * gEnv * alpha);
                const Color glossCore = withAlpha(Color{255, 255, 255, 255}, 0.34f * gEnv * alpha);
                drawStreakGlossBand(f.hud, titleRect, gx, 38.0f * s, 20.0f * s, glossOuter);
                drawStreakGlossBand(f.hud, titleRect, gx, 14.0f * s, 20.0f * s, glossCore);
            }
        }
    }

    // 9a. Golden NEW RECORD stamp with analytical 5-point stars (above pips when all-time best is broken)
    if (showRecord) {
        const float recAge = f.extras.streakNewRecordSince;
        const float recFade = std::min(0.45f, 0.25f * recordDur);
        const float recAlpha =
            smoothstep(recAge / 0.06f) * (1.0f - smoothstep((recAge - (recordDur - recFade)) / recFade)) * alpha;
        if (recAlpha > 0.01f) {
            const float recPop = 1.0f + 0.28f * (1.0f - smoothstep(recAge / 0.18f));
            const Color goldBright{255, 224, 88, 255};
            const Color goldRim{255, 198, 48, 255};
            const std::string recLabel = "NEW RECORD";
            const float rg = std::max(10.5f, 0.62f * f.smallFont * compact * recPop);
            const float starR = 4.8f * s * recPop;
            const float padX = 9.0f * s;
            const float starGap = 6.0f * s;
            const float txtW = f.hud.textWidth(recLabel, rg);
            const float boxW = padX * 2.0f + starR * 4.0f + starGap * 2.0f + txtW;
            const float boxH = recordH * (0.94f + 0.12f * (recPop - 1.0f));
            const float bx = f.cx - 0.5f * boxW;
            const float by = recordY + 0.5f * (recordH - boxH);
            const float midY = by + 0.5f * boxH;

            f.hud.drawRoundedRectAA(Rectangle{bx - 3.0f * s, by - 2.0f * s, boxW + 6.0f * s, boxH + 4.0f * s}, 0.50f,
                                    0.0f, withAlpha(goldRim, 0.24f * recAlpha), BLANK);
            f.hud.drawRoundedRectAA(Rectangle{bx, by, boxW, boxH}, 0.48f, std::max(1.1f, 1.35f * s),
                                    withAlpha(Color{26, 19, 6, 232}, recAlpha), withAlpha(goldBright, 0.96f * recAlpha));
            drawStreakStar(f.hud, Vector2{bx + padX + starR, midY}, starR, starR * 0.44f,
                           withAlpha(goldBright, recAlpha));
            drawStreakStar(f.hud, Vector2{bx + boxW - padX - starR, midY}, starR, starR * 0.44f,
                           withAlpha(goldBright, recAlpha));
            f.hud.textOutline(recLabel, f.cx - 0.5f * txtW, midY - 0.5f * rg - 0.4f * s, rg,
                              withAlpha(Color{255, 246, 204, 255}, recAlpha));

            if (recAge < 0.42f) {
                const float gt = recAge / 0.42f;
                const float gx = lerp(bx - 12.0f * s, bx + boxW + 12.0f * s, gt);
                drawStreakGlossBand(f.hud, Rectangle{bx + 1.0f, by + 1.0f, boxW - 2.0f, boxH - 2.0f}, gx, 22.0f * s,
                                    10.0f * s, withAlpha(Color{255, 252, 226, 255}, 0.42f * std::sin(gt * STREAK_PI) * recAlpha));
            }
        }
    }

    // 9b. Analytical kill-pips (2-9 kills) or 6-milestone rank bar (10+ kills)
    drawStreakPips(f.hud, f.cx, pipY, pipH, s, kills, age, dynPrimary, dynSecondary, alpha);

    // 9c. Compact glowing multiplier chip (x2..x25+) with "streak" or "profile_head_crown" icon
    {
        const float chipPop = 1.0f + 0.24f * (1.0f - smoothstep(age / 0.15f));
        const std::string chipText = "\xC3\x97" + std::to_string(kills);
        const char* chipIcon = style.crownEmblem ? "profile_head_crown" : "streak";
        const float cg = std::max(12.0f, 0.74f * f.smallFont * compact * chipPop);
        const float icoH = std::round((style.crownEmblem ? 15.0f : 14.0f) * s * chipPop);
        const float icoW = f.ico.width(chipIcon, icoH);
        const float txtW = f.hud.textWidth(chipText, cg);
        const float padX = 10.0f * s;
        const float gap = 5.0f * s;
        const float pillW = padX * 2.0f + icoW + gap + txtW;
        const float pillH = chipH * (0.94f + 0.12f * (chipPop - 1.0f));
        const float px = f.cx - 0.5f * pillW;
        const float py = chipY + 0.5f * (chipH - pillH);

        // Soft outer halo behind the multiplier chip
        f.hud.drawRoundedRectAA(Rectangle{px - 3.0f * s, py - 2.5f * s, pillW + 6.0f * s, pillH + 5.0f * s}, 0.48f,
                                0.0f, withAlpha(dynPrimary, (0.18f + 0.04f * static_cast<float>(style.intensity)) * alpha),
                                BLANK);
        const Color chipFill = withAlpha(Color{11, 15, 22, 228}, alpha);
        const Color chipBorder = withAlpha(style.crownEmblem ? lighten(dynSecondary, 0.22f) : dynPrimary, 0.92f * alpha);
        f.hud.drawRoundedRectAA(Rectangle{px, py, pillW, pillH}, 0.46f, std::max(1.2f, 1.5f * s), chipFill, chipBorder);

        const float ix = px + padX;
        const Color icoCol = style.crownEmblem ? Color{255, 218, 76, 255} : dynPrimary;
        f.ico.drawWithShadow(chipIcon, ix, py + 0.5f * (pillH - icoH), icoH, withAlpha(icoCol, alpha));
        f.hud.textOutline(chipText, ix + icoW + gap, py + 0.5f * (pillH - cg) - 0.5f * s, cg,
                          withAlpha(style.crownEmblem ? Color{255, 248, 214, 255} : WHITE_COL, alpha));

        if (style.crownEmblem) {
            const float pipR = std::max(2.0f, 2.6f * s);
            const Color pipCol = withAlpha(dynSecondary, 0.95f * alpha);
            drawStreakDiamond(f.hud, Vector2{px - 6.0f * s, py + 0.5f * pillH}, pipR * 1.25f, pipR, pipCol);
            drawStreakDiamond(f.hud, Vector2{px + pillW + 6.0f * s, py + 0.5f * pillH}, pipR * 1.25f, pipR, pipCol);
        }
    }

    // 10. Glowing combo countdown bar directly beneath the title (+ CLUTCH SAVE flash & tag)
    if (showBar) {
        const float remaining = std::clamp(1.0f - age / window, 0.0f, 1.0f);
        const float remSec = std::max(0.0f, window - age);
        const float urgentWindow = std::min(0.65f, 0.30f * window);
        const bool urgent = (remSec < urgentWindow && remSec > 0.0f);
        const float urgPulse = urgent ? (0.5f + 0.5f * std::sin(static_cast<float>(f.gameTime) * 18.0f + age * 14.0f)) : 0.0f;
        const float resetFlash = (age < 0.22f) ? (1.0f - smoothstep(age / 0.22f)) : 0.0f;
        const float clutchAge = f.extras.streakClutchSince;
        const float clutchFlash =
            (showClutch && clutchAge < 0.45f) ? (1.0f - smoothstep(clutchAge / 0.45f)) : 0.0f;

        const float barW = std::clamp(baseTitleW * 0.86f, 172.0f * s, 326.0f * s);
        const float barX = f.cx - 0.5f * barW;

        // Subtle outer glow (boosted on reset flash, final urgency pulse, and CLUTCH SAVE)
        const float glowStrength = (0.14f + 0.24f * resetFlash + 0.20f * urgPulse + 0.34f * clutchFlash) * alpha;
        const Color glowCol = clutchFlash > 0.02f
                                  ? mixColor(dynPrimary, Color{255, 240, 160, 255}, clutchFlash)
                                  : (urgent ? lighten(dynPrimary, 0.25f) : dynPrimary);
        f.hud.drawRoundedRectAA(Rectangle{barX - 3.5f * s, barY - 3.0f * s, barW + 7.0f * s, barH + 6.0f * s}, 0.50f,
                                0.0f, withAlpha(glowCol, glowStrength), BLANK);

        // Dark tactical track + crisp subtle rim
        const Color rimCol = clutchFlash > 0.02f ? Color{255, 238, 154, 255} : dynPrimary;
        f.hud.drawRoundedRectAA(Rectangle{barX, barY, barW, barH}, 0.45f, std::max(1.0f, 1.1f * s),
                                withAlpha(Color{10, 14, 20, 215}, alpha),
                                withAlpha(rimCol, (0.45f + 0.35f * resetFlash + 0.25f * urgPulse + 0.35f * clutchFlash) * alpha));

        const float innerPad = std::max(1.0f, 1.1f * s);
        const float fillMaxW = std::max(0.0f, barW - 2.0f * innerPad);
        const float fillW = fillMaxW * remaining;
        const float fillH = std::max(2.0f, barH - 2.0f * innerPad);
        if (fillW > 0.5f) {
            Color fillCol = dynPrimary;
            if (urgent) fillCol = mixColor(dynPrimary, Color{255, 240, 175, 255}, 0.30f + 0.35f * urgPulse);
            fillCol = lighten(fillCol, std::clamp(0.55f * resetFlash + 0.65f * clutchFlash, 0.0f, 0.85f));
            const Rectangle fillRect{barX + innerPad, barY + innerPad, fillW, fillH};
            f.hud.drawRoundedRectAA(fillRect, 0.40f, 0.0f, withAlpha(fillCol, 0.96f * alpha), BLANK);
            // Crisp specular top highlight along the filled strip
            DrawRectangleRec(Rectangle{fillRect.x, fillRect.y, fillRect.width, std::max(1.0f, 0.34f * fillH)},
                             withAlpha(Color{255, 255, 255, 255}, (0.42f + 0.40f * resetFlash + 0.35f * clutchFlash) * alpha));

            // Glowing leading edge pip
            const Vector2 tip{fillRect.x + fillRect.width, barY + 0.5f * barH};
            const float tipR = (2.8f + 1.4f * resetFlash + 1.1f * urgPulse + 1.4f * clutchFlash) * s;
            f.hud.drawCircleAA(tip, tipR * 1.75f, withAlpha(dynSecondary, (0.36f + 0.30f * urgPulse + 0.30f * clutchFlash) * alpha));
            f.hud.drawCircleAA(tip, tipR, withAlpha(Color{255, 255, 255, 255}, 0.95f * alpha));
        }

        // Subtle tactical quarter tick marks along the track
        for (int q = 1; q <= 3; ++q) {
            const float tx = barX + barW * (0.25f * static_cast<float>(q));
            DrawRectangleRec(Rectangle{tx, barY + innerPad, std::max(1.0f, 1.0f * s), fillH},
                             withAlpha(Color{8, 11, 16, 125}, alpha));
        }

        // CLUTCH SAVE bright white-gold energy sweep across the entire combo bar (first 0.45 s) + compact tag beside bar
        if (showClutch) {
            if (clutchAge < 0.45f) {
                const float ct = clutchAge / 0.45f;
                const float gx = lerp(barX - 18.0f * s, barX + barW + 18.0f * s, ct);
                const float env = std::sin(ct * STREAK_PI);
                const Rectangle barClip{barX + innerPad, barY, std::max(2.0f, barW - 2.0f * innerPad), barH};
                drawStreakGlossBand(f.hud, barClip, gx, 48.0f * s, 14.0f * s,
                                    withAlpha(Color{255, 232, 122, 255}, 0.72f * env * alpha));
                drawStreakGlossBand(f.hud, barClip, gx, 18.0f * s, 14.0f * s,
                                    withAlpha(Color{255, 255, 255, 255}, 0.95f * env * alpha));
            }
            const float tagAlpha = smoothstep(clutchAge / 0.06f) * (1.0f - smoothstep((clutchAge - 0.95f) / 0.40f)) * alpha;
            if (tagAlpha > 0.01f) {
                const float tagPop = 1.0f + 0.18f * (1.0f - smoothstep(clutchAge / 0.14f));
                const float slide = smoothstep(clutchAge / 0.14f);
                const std::string tagTxt = "CLUTCH SAVE";
                const float tg = std::max(10.0f, 0.58f * f.smallFont * compact * tagPop);
                const float dR = 3.2f * s;
                const float padX = 7.0f * s;
                const float tagW = padX * 2.0f + dR * 2.0f + 5.0f * s + f.hud.textWidth(tagTxt, tg);
                const float tagH = std::max(15.0f * s, tg + 5.5f * s);
                const float tagX = std::min(barX + barW + lerp(2.0f * s, 10.0f * s, slide),
                                            static_cast<float>(f.width) - 16.0f * s - tagW);
                const float tagY = barY + 0.5f * (barH - tagH);
                const Color goldEdge{255, 228, 118, 255};
                f.hud.drawRoundedRectAA(Rectangle{tagX - 2.0f * s, tagY - 1.5f * s, tagW + 4.0f * s, tagH + 3.0f * s},
                                        0.44f, 0.0f, withAlpha(goldEdge, 0.22f * tagAlpha), BLANK);
                f.hud.drawRoundedRectAA(Rectangle{tagX, tagY, tagW, tagH}, 0.42f, std::max(1.0f, 1.2f * s),
                                        withAlpha(Color{24, 19, 8, 228}, tagAlpha), withAlpha(goldEdge, 0.94f * tagAlpha));
                drawStreakDiamond(f.hud, Vector2{tagX + padX + dR, tagY + 0.5f * tagH}, dR * 1.1f, dR * 1.15f,
                                  withAlpha(Color{255, 242, 168, 255}, tagAlpha));
                f.hud.textOutline(tagTxt, tagX + padX + dR * 2.0f + 5.0f * s, tagY + 0.5f * (tagH - tg) - 0.3f * s, tg,
                                  withAlpha(Color{255, 248, 210, 255}, tagAlpha));
            }
        }
    }

    // 11. Clean +XP & cumulative CHAIN XP readout below the countdown bar with subtle entry pop
    if (showXp) {
        const float xpPop = 1.0f + 0.20f * (1.0f - smoothstep(age / 0.14f));
        const float gSingle = xpFont * xpPop;
        const float gChain = 0.86f * xpFont * (1.0f + 0.10f * (xpPop - 1.0f));
        const float wSingle = f.hud.textWidth(xpSingleText, gSingle);
        const float wChain = showChainXp ? f.hud.textWidth(xpChainText, gChain) : 0.0f;
        const float x0 = f.cx - 0.5f * (wSingle + wChain);
        const Color xpCol = (tier >= 11) ? Color{255, 232, 128, 255} : f.yellow;
        f.hud.textOutline(xpSingleText, x0, xpY - 0.5f * (gSingle - xpFont), gSingle, withAlpha(xpCol, alpha));
        if (showChainXp) {
            const Color chainCol = lighten(dynSecondary, 0.50f);
            f.hud.textOutline(xpChainText, x0 + wSingle, xpY + 0.5f * (xpFont - gChain) + 0.5f * s, gChain,
                              withAlpha(chainCol, 0.95f * alpha));
        }
    }

    f.hud.occupyTopUntil(bottom + 4.0f * f.m);
}

// --- Plate shattered: blue shard flash at screen edges ---
void drawPlateBreakFlash(const HudFrame& f) {
    if (f.extras.plateBreakSince < 0.0f || f.extras.plateBreakSince >= 0.5f || f.s.player.dead) return;

    const float t = f.extras.plateBreakSince / 0.5f;
    const float alpha = 1.0f - smoothstep(t);
    const Color outer = withAlpha(Color{70, 160, 255, 255}, 0.45f * alpha);
    const Color inner = Color{70, 160, 255, 0};
    const int thickness = static_cast<int>(0.13f * static_cast<float>(f.height));
    DrawRectangleGradientV(0, 0, f.width, thickness, outer, inner);
    DrawRectangleGradientV(0, f.height - thickness, f.width, thickness, inner, outer);
    DrawRectangleGradientH(0, 0, thickness, f.height, outer, inner);
    DrawRectangleGradientH(f.width - thickness, 0, thickness, f.height, inner, outer);
    // Shards: triangles around the edge flying outward (fixed deterministic layout).
    for (int i = 0; i < 22; ++i) {
        const float w = 6.2832f * (static_cast<float>(i) + 0.37f * static_cast<float>(i % 3)) / 22.0f;
        const float rx = 0.44f * static_cast<float>(f.width) + 0.06f * static_cast<float>(f.width) * t;
        const float ry = 0.40f * static_cast<float>(f.height) + 0.06f * static_cast<float>(f.height) * t;
        const Vector2 p{f.cx + std::cos(w) * rx, f.cy + std::sin(w) * ry};
        const float g = (12.0f + 9.0f * static_cast<float>((i * 7) % 4)) * f.m;
        const float rot = w + 1.3f * static_cast<float>(i) + 2.0f * t;
        const Vector2 e1{p.x + std::cos(rot) * g, p.y + std::sin(rot) * g};
        const Vector2 e2{p.x + std::cos(rot + 2.3f) * 0.6f * g, p.y + std::sin(rot + 2.3f) * 0.6f * g};
        const Vector2 e3{p.x + std::cos(rot + 4.1f) * 0.8f * g, p.y + std::sin(rot + 4.1f) * 0.8f * g};
        const Color shard = withAlpha(Color{185, 230, 255, 255}, 0.9f * alpha);
        f.hud.drawTriangleAA(e1, e2, e3, shard);
    }
}

// --- Health & Armor bottom-left (with icons; hidden in hardcore) ---
void drawHealthAndArmor(const HudFrame& f) {
    if (f.hc) return;

    const bool ringOn = !f.e || f.e->progressRing;
    const bool inSuit = f.hs.ksJuggernaut.suitActive && !f.hs.dead && !f.hs.bledOut;
    const float w = 300.0f * f.m, h = 14.0f * f.m, x = f.margin, y = static_cast<float>(f.height) - f.margin - h;
    const float sh = std::round(0.56f * f.largeFont);
    const float numY = y - f.largeFont - 4.0f * f.m;
    if (f.empActive) {
        // EMP HUD blackout bottom-left: glitched cyan bars & "---" instead of real HP/plate values
        const float fl = 0.45f + 0.40f * std::fabs(std::sin(f.empTick * 6.3f));
        const Color empCyan = withAlpha(Color{74, 224, 255, 255}, fl);
        DrawRectangleRec(Rectangle{x - 2.0f, y - 2.0f, w + 4.0f, h + 4.0f}, SHADOW_COL);
        for (int seg = 0; seg < 6; ++seg) {
            if (((static_cast<int>(f.empTick) + seg) % 3) == 0) continue;
            DrawRectangleRec(Rectangle{x + static_cast<float>(seg) * (w / 6.0f) + 2.0f * f.m, y + 2.0f * f.m,
                                       w / 6.0f - 4.0f * f.m, h - 4.0f * f.m},
                             empCyan);
        }
        if (inSuit) {
            const float icoH = std::round(0.62f * f.largeFont);
            f.ico.drawWithShadow("streak_juggernaut", x, numY + 0.5f * (f.largeFont - icoH) + 1.0f * f.m, icoH, empCyan);
            f.hud.text("---", x + icoH + 10.0f * f.m, numY, f.largeFont, empCyan);
            f.hud.occupyBottomLeftUntil(numY - 6.0f * f.m);
        } else {
            f.ico.drawWithShadow("health", x, numY + 0.5f * (f.largeFont - sh) + 1.0f * f.m, sh, empCyan);
            f.hud.text("---", x + sh + 10.0f * f.m, numY, f.largeFont, empCyan);
            f.hud.occupyBottomLeftUntil(numY - 6.0f * f.m);
            if (f.hs.armorMax > 0.0f) {
                const float gap = 6.0f * f.m, ph = 10.0f * f.m;
                const float pw = (w - gap * 2.0f) / 3.0f;
                const float py = y - f.largeFont - 22.0f * f.m;
                for (int i = 0; i < 3; ++i) {
                    const float px = x + static_cast<float>(i) * (pw + gap);
                    DrawRectangleRec(Rectangle{px - 2.0f, py - 2.0f, pw + 4.0f, ph + 4.0f}, SHADOW_COL);
                    DrawRectangleRec(Rectangle{px, py, pw * (0.2f + 0.5f * std::fabs(std::sin(f.empTick * 4.1f + i))), ph},
                                     withAlpha(Color{74, 224, 255, 255}, 0.38f));
                }
                f.hud.occupyBottomLeftUntil(py - 10.0f * f.m);
            }
        }
    } else if (inSuit) {
        const KsJuggernautPlayer& j = f.hs.ksJuggernaut;
        const float armorRatio = j.armorMax > 0.0f ? std::clamp(j.armor / j.armorMax, 0.0f, 1.0f) : 0.0f;
        const bool critical = armorRatio < 0.30f;
        const float pulse = 0.55f + 0.45f * std::sin(static_cast<float>(f.gameTime) * 7.5f);
        const Color suitCol = critical ? withAlpha(RED_COL, 0.65f + 0.35f * pulse) : ARMOR_COL;
        DrawRectangleRec(Rectangle{x - 2.0f, y - 2.0f, w + 4.0f, h + 4.0f}, SHADOW_COL);
        DrawRectangleRec(Rectangle{x, y, w * armorRatio, h}, suitCol);
        const float icoH = std::round(0.62f * f.largeFont);
        const float icoW = f.ico.drawWithShadow("streak_juggernaut", x, numY + 0.5f * (f.largeFont - icoH) + 1.0f * f.m,
                                                icoH, suitCol);
        const std::string curStr = std::to_string(static_cast<int>(std::ceil(std::max(j.armor, 0.0f))));
        const std::string maxStr = " / " + std::to_string(static_cast<int>(std::lround(std::max(j.armorMax, 1.0f))));
        const float numX = x + icoW + 10.0f * f.m;
        f.hud.text(curStr, numX, numY, f.largeFont, suitCol);
        f.hud.text(maxStr, numX + f.hud.textWidth(curStr, f.largeFont), y - f.mediumFont - 8.0f * f.m, f.mediumFont,
                   withAlpha(WHITE_COL, 0.72f));
        f.hud.occupyBottomLeftUntil(numY - 6.0f * f.m);
    } else {
        const float ratio = std::clamp(f.hs.health / std::max(f.hs.healthMax, 1.0f), 0.0f, 1.0f);
        const Color color = ratio > 0.5f ? WHITE_COL : (ratio > 0.25f ? f.yellow : RED_COL);
        DrawRectangleRec(Rectangle{x - 2.0f, y - 2.0f, w + 4.0f, h + 4.0f}, SHADOW_COL);
        DrawRectangleRec(Rectangle{x, y, w * ratio, h}, color);
        f.ico.drawWithShadow("health", x, numY + 0.5f * (f.largeFont - sh) + 1.0f * f.m, sh, color);
        f.hud.text(std::to_string(static_cast<int>(std::ceil(f.hs.health))), x + sh + 10.0f * f.m, numY, f.largeFont,
                   color);
        f.hud.occupyBottomLeftUntil(numY - 6.0f * f.m);

        // Armor: VEX Exo Armor (huge +500 bonus armor) or regular vest plate segments.
        if (f.hs.overdrive.tempWeapon == OverdriveTempWeapon::VexCannon && f.hs.armorMax > 250.0f) {
            const float armRatio = std::clamp(f.hs.armor / std::max(f.hs.armorMax, 1.0f), 0.0f, 1.0f);
            const float py = y - f.largeFont - 24.0f * f.m;
            const float ph = 12.0f * f.m;
            const Color vexOrange{255, 138, 42, 255};
            const Color vexGold{255, 214, 86, 255};
            DrawRectangleRec(Rectangle{x - 2.0f, py - 2.0f, w + 4.0f, ph + 4.0f}, SHADOW_COL);
            DrawRectangleRec(Rectangle{x, py, w * armRatio, ph}, vexOrange);
            const float ag = 0.78f * f.smallFont;
            const std::string lbl = T("overdrive.vex_armor_label", "VEX EXO ARMOR");
            const std::string valStr = std::to_string(static_cast<int>(std::ceil(std::max(f.hs.armor, 0.0f)))) +
                                       " / " + std::to_string(static_cast<int>(std::lround(f.hs.armorMax)));
            const float ly = py - ag - 6.0f * f.m;
            f.hud.textOutline(lbl, x, ly, ag, vexGold);
            f.hud.textOutline(valStr, x + w - f.hud.textWidth(valStr, ag), ly, ag, WHITE_COL);
            f.hud.occupyBottomLeftUntil(ly - 10.0f * f.m);
        } else if (f.hs.armorMax > 0.0f) {
            const int plates = std::max(1, static_cast<int>(std::lround(f.hs.armorMax / f.pointsPerPlate)));
            const float perPlate = f.hs.armorMax / static_cast<float>(plates);
            const float gap = 6.0f * f.m, ph = 10.0f * f.m;
            const float pw = (w - gap * static_cast<float>(plates - 1)) / static_cast<float>(plates);
            const float py = y - f.largeFont - 22.0f * f.m;
            for (int i = 0; i < plates; ++i) {
                const float px = x + static_cast<float>(i) * (pw + gap);
                const float full = std::clamp((f.hs.armor - perPlate * static_cast<float>(i)) / perPlate, 0.0f, 1.0f);
                DrawRectangleRec(Rectangle{px - 2.0f, py - 2.0f, pw + 4.0f, ph + 4.0f}, SHADOW_COL);
                DrawRectangleRec(Rectangle{px, py, pw * full, ph}, ARMOR_COL);
            }
            // Spare plates: one icon per plate (5+: one icon and the number), followed by the keycap.
            const float ih = std::round(1.25f * f.smallFont);
            const float iy = py - ih - 8.0f * f.m;
            float ix = x;
            const Color plateColor = f.hs.sparePlates > 0 ? ARMOR_COL : withAlpha(WHITE_COL, 0.35f);
            if (f.hs.sparePlates <= 4) {
                for (int i = 0; i < std::max(f.hs.sparePlates, 1); ++i) {
                    ix += f.ico.drawWithShadow("plate", ix, iy, ih, plateColor) + 4.0f * f.m;
                }
            } else {
                ix += f.ico.drawWithShadow("plate", ix, iy, ih, plateColor) + 6.0f * f.m;
                const std::string n = "×" + std::to_string(f.hs.sparePlates);
                f.hud.text(n, ix, iy + 0.5f * (ih - f.smallFont), f.smallFont, plateColor);
                ix += f.hud.textWidth(n, f.smallFont) + 4.0f * f.m;
            }
            // Keycap bright only when a plate is missing and a spare is available, otherwise dim.
            const bool missing = f.hs.armor < f.hs.armorMax - 0.5f && f.hs.sparePlates > 0;
            drawKeycap(f, keyShort(f, KeyAction::Plate), ix + 6.0f * f.m, iy + 0.5f * (ih - 1.24f * 0.8f * f.smallFont),
                       0.8f * f.smallFont, missing ? 1.0f : 0.4f);
            f.hud.occupyBottomLeftUntil(iy - 10.0f * f.m);
        }
    }
    if (!inSuit && f.hs.plateRatio > 0.0f && (!ringOn || (f.spectatorHud && !f.extras.spectatorFirstPerson))) {
        const float pw = 220.0f * f.m, ph = 8.0f * f.m, px = f.cx - 0.5f * pw;
        const float py = std::max(f.cy + 150.0f * f.m, f.hud.belowCrosshairUntil());
        DrawRectangleRec(Rectangle{px - 2.0f, py - 2.0f, pw + 4.0f, ph + 4.0f}, SHADOW_COL);
        DrawRectangleRec(Rectangle{px, py, pw * std::clamp(f.hs.plateRatio, 0.0f, 1.0f), ph}, ARMOR_COL);
        f.hud.occupyBelowCrosshairUntil(py + ph + 8.0f * f.m);
    }
    // Co-op revive protection: compact shield badge with remaining time above armor bar.
    if (f.hs.reviveShieldRemaining > 0.01f && !f.hs.dead && !f.hs.downed && !f.hs.bledOut) {
        const float duration = f.extras.values ? std::max(f.extras.values->coop.reviveShieldDuration, 0.1f) : 3.0f;
        const float shieldRatio = std::clamp(f.hs.reviveShieldRemaining / duration, 0.0f, 1.0f);
        const float pulse = 0.85f + 0.15f * std::sin(static_cast<float>(f.gameTime) * 10.0f);
        const Color edgeBlue = withAlpha(ARMOR_COL, 0.14f * shieldRatio * pulse);
        const Color edgeClear = Color{110, 200, 255, 0};
        const int thickness = static_cast<int>(0.08f * static_cast<float>(f.height));
        DrawRectangleGradientV(0, 0, f.width, thickness, edgeBlue, edgeClear);
        DrawRectangleGradientV(0, f.height - thickness, f.width, thickness, edgeClear, edgeBlue);

        const int tenths = static_cast<int>(std::ceil(f.hs.reviveShieldRemaining * 10.0f));
        const std::string timeStr = std::to_string(tenths / 10) + "," + std::to_string(tenths % 10);
        const std::string label = Tf("coop_hud.revive_protection_s", "REVIVE PROTECTION  {0} s", {timeStr});
        const float sg = 0.88f * f.smallFont;
        const float ish = std::round(1.05f * sg);
        const float padX = 12.0f * f.m;
        const float boxH = std::round(34.0f * f.m);
        const float boxW = std::max(w, padX * 2.0f + f.ico.width("plate", ish) + 8.0f * f.m + f.hud.textWidth(label, sg) +
                                       6.0f * f.m);
        const float sy = f.hud.bottomLeftUntil() - boxH;
        DrawRectangleRec(Rectangle{x, sy, boxW, boxH}, Color{10, 22, 34, 205});
        DrawRectangleRec(Rectangle{x, sy, std::max(3.0f, 4.0f * f.m), boxH}, ARMOR_COL);
        DrawRectangleLinesEx(Rectangle{x, sy, boxW, boxH}, std::max(1.0f, f.m), withAlpha(ARMOR_COL, 0.6f));
        float sx = x + padX + 4.0f * f.m;
        sx += f.ico.drawWithShadow("plate", sx, sy + 0.5f * (boxH - ish) - 2.0f * f.m, ish, ARMOR_COL) + 8.0f * f.m;
        f.hud.text(label, sx, sy + 0.5f * (boxH - sg) - 2.0f * f.m, sg, Color{200, 238, 255, 255});
        DrawRectangleRec(Rectangle{x, sy + boxH - 4.0f * f.m, boxW * shieldRatio, 4.0f * f.m}, ARMOR_COL);
        f.hud.occupyBottomLeftUntil(sy - 8.0f * f.m);
    }
}

// --- Ammo bottom-right (with icons; hidden in hardcore) ---
void drawAmmoAndWeapons(const HudFrame& f) {
    if (f.hc || (f.spectatorHud && !f.hasFullSpectator)) return;

    const float right = static_cast<float>(f.width) - f.margin;
    const float bottom = static_cast<float>(f.height) - f.margin;
    const float pulse = 0.72f + 0.28f * std::sin(static_cast<float>(f.gameTime) * 9.0f);
    // Juggernaut Suit: show only Spin-up, Minigun icon, and Minigun ammo in the unified HUD style.
    const bool inSuit = f.hs.ksJuggernaut.suitActive && !f.hs.dead && !f.hs.bledOut;
    if (inSuit) {
        const KsJuggernautPlayer& j = f.hs.ksJuggernaut;
        const float empFl = 0.48f + 0.42f * std::fabs(std::sin(f.empTick * 5.9f));
        const Color empCyan = withAlpha(Color{74, 224, 255, 255}, empFl);
        if (f.empActive) {
            const std::string num = "--";
            const std::string fullStr = " / --";
            const float wFull = f.hud.textWidth(fullStr, f.mediumFont), wNum = f.hud.textWidth(num, f.largeFont);
            f.hud.text(fullStr, right - wFull, bottom - f.mediumFont - 4.0f * f.m, f.mediumFont, empCyan);
            f.hud.text(num, right - wFull - wNum, bottom - f.largeFont, f.largeFont, empCyan);
        } else {
            const int ammo = std::max(j.ammo, 0);
            const int full = f.extras.values ? std::max(f.extras.values->killstreaks.juggernaut.ammo, 1) : 450;
            const bool low = ammo <= full / 5;
            const std::string num = std::to_string(ammo);
            const std::string fullStr = " / " + std::to_string(full);
            const float wFull = f.hud.textWidth(fullStr, f.mediumFont), wNum = f.hud.textWidth(num, f.largeFont);
            f.hud.text(fullStr, right - wFull, bottom - f.mediumFont - 4.0f * f.m, f.mediumFont,
                       withAlpha(WHITE_COL, 0.8f));
            f.hud.text(num, right - wFull - wNum, bottom - f.largeFont, f.largeFont,
                       low ? withAlpha(RED_COL, pulse) : WHITE_COL);
        }
        const float wh = std::round(36.0f * f.m);
        const float iconY = bottom - f.largeFont - wh - 8.0f * f.m;
        const float wb = f.ico.width("weapon_minigun", wh);
        f.ico.drawWithShadow("weapon_minigun", right - wb, iconY, wh, f.empActive ? empCyan : WHITE_COL);

        const float spinW = 200.0f * f.m;
        const float spinH = 9.0f * f.m;
        const float spinX = right - spinW;
        const float spinY = iconY - spinH - 10.0f * f.m;
        DrawRectangleRec(Rectangle{spinX - 2.0f, spinY - 2.0f, spinW + 4.0f, spinH + 4.0f}, SHADOW_COL);
        if (f.empActive) {
            for (int seg = 0; seg < 4; ++seg) {
                if (((static_cast<int>(f.empTick) + seg) % 3) == 0) continue;
                DrawRectangleRec(Rectangle{spinX + static_cast<float>(seg) * (spinW / 4.0f) + 2.0f * f.m,
                                           spinY + 2.0f * f.m, spinW / 4.0f - 4.0f * f.m, spinH - 4.0f * f.m},
                                 empCyan);
            }
        } else {
            const float spinUp = std::clamp(j.spinUp, 0.0f, 1.0f);
            const Color barCol = j.firing ? Color{255, 120, 40, 255} : Color{255, 176, 58, 255};
            DrawRectangleRec(Rectangle{spinX, spinY, spinW * spinUp, spinH}, barCol);
        }
        const std::string spinTxt = T("events.spin_up", "SPIN-UP");
        const float sg = 0.72f * f.smallFont;
        const float labelY = spinY - sg - 4.0f * f.m;
        const Color spinLabelCol =
            f.empActive ? empCyan
                        : (j.firing ? Color{255, 156, 86, 255}
                                    : (j.spinUp > 0.01f ? Color{255, 196, 92, 255} : withAlpha(WHITE_COL, 0.72f)));
        f.hud.text(spinTxt, spinX, labelY, sg, spinLabelCol);
        f.hud.occupyBottomRightUntil(labelY - 14.0f * f.m);
        return;
    }

    // Forbidden Minigun (M5 Mystery Crate): black-and-gold Explosive M134 with infinite ammo
    const bool inForbiddenMinigun =
        !inSuit && f.hs.overdrive.tempWeapon == OverdriveTempWeapon::ForbiddenMinigun && !f.hs.dead && !f.hs.bledOut;
    if (inForbiddenMinigun) {
        const Color hazGold{255, 212, 46, 255};
        const Color hazAmber{255, 148, 34, 255};
        const std::string tag = T("overdrive.temp_forbidden_minigun", "EXPLOSIVE M134");
        const std::string full = " / INF";
        const float wFull = f.hud.textWidth(full, f.mediumFont);
        f.hud.text(full, right - wFull, bottom - f.mediumFont - 4.0f * f.m, f.mediumFont, hazGold);

        const float rOuter = std::max(8.0f, 0.22f * f.largeFont);
        const float rInner = std::max(4.5f, 0.13f * f.largeFont);
        const float sep = 0.86f * rOuter;
        const float cxInf = right - wFull - 2.0f * sep - 8.0f * f.m;
        const float cyInf = bottom - 0.48f * f.largeFont;
        f.hud.drawRingAA({cxInf - sep, cyInf}, std::max(rInner - 1.5f, 1.0f), rOuter + 1.5f, 0.0f, 360.0f, SHADOW_COL);
        f.hud.drawRingAA({cxInf + sep, cyInf}, std::max(rInner - 1.5f, 1.0f), rOuter + 1.5f, 0.0f, 360.0f, SHADOW_COL);
        f.hud.drawRingAA({cxInf - sep, cyInf}, rInner, rOuter, 0.0f, 360.0f, hazGold);
        f.hud.drawRingAA({cxInf + sep, cyInf}, rInner, rOuter, 0.0f, 360.0f, hazGold);

        const float wh = std::round(36.0f * f.m);
        const float iconY = bottom - f.largeFont - wh - 8.0f * f.m;
        const float wb = f.ico.width("weapon_minigun", wh);
        f.ico.drawWithShadow("weapon_minigun", right - wb, iconY, wh, hazGold);
        const float sg = 0.74f * f.smallFont;
        const float tw = f.hud.textWidth(tag, sg);
        f.hud.textOutline(tag, right - tw, iconY - sg - 4.0f * f.m, sg, hazAmber);
        f.hud.occupyBottomRightUntil(iconY - sg - 24.0f * f.m);
        return;
    }

    // Commander VEX Mode (M6): crimson-gold VEX Heavy Cannon with infinite ammo & timer
    const bool inVexCannon =
        !inSuit && f.hs.overdrive.tempWeapon == OverdriveTempWeapon::VexCannon && !f.hs.dead && !f.hs.bledOut;
    if (inVexCannon) {
        const Color vexRed{255, 108, 46, 255};
        const Color vexGold{255, 214, 72, 255};
        char remBuf[24];
        std::snprintf(remBuf, sizeof(remBuf), " / %.1fs", std::max(f.hs.overdrive.tempWeaponRemaining, 0.0f));
        const std::string full(remBuf);
        const float wFull = f.hud.textWidth(full, f.mediumFont);
        f.hud.text(full, right - wFull, bottom - f.mediumFont - 4.0f * f.m, f.mediumFont, vexGold);

        const float rOuter = std::max(8.0f, 0.22f * f.largeFont);
        const float rInner = std::max(4.5f, 0.13f * f.largeFont);
        const float sep = 0.86f * rOuter;
        const float cxInf = right - wFull - 2.0f * sep - 8.0f * f.m;
        const float cyInf = bottom - 0.48f * f.largeFont;
        f.hud.drawRingAA({cxInf - sep, cyInf}, std::max(rInner - 1.5f, 1.0f), rOuter + 1.5f, 0.0f, 360.0f, SHADOW_COL);
        f.hud.drawRingAA({cxInf + sep, cyInf}, std::max(rInner - 1.5f, 1.0f), rOuter + 1.5f, 0.0f, 360.0f, SHADOW_COL);
        f.hud.drawRingAA({cxInf - sep, cyInf}, rInner, rOuter, 0.0f, 360.0f, vexRed);
        f.hud.drawRingAA({cxInf + sep, cyInf}, rInner, rOuter, 0.0f, 360.0f, vexRed);

        const float wh = std::round(36.0f * f.m);
        const float iconY = bottom - f.largeFont - wh - 8.0f * f.m;
        const float wb = f.ico.width("weapon_lmg", wh);
        f.ico.drawWithShadow("weapon_lmg", right - wb, iconY, wh, vexGold);
        const std::string tag = T("overdrive.temp_vex_cannon", "VEX HEAVY CANNON");
        const float sg = 0.74f * f.smallFont;
        const float tw = f.hud.textWidth(tag, sg);
        f.hud.textOutline(tag, right - tw, iconY - sg - 4.0f * f.m, sg, vexRed);
        f.hud.occupyBottomRightUntil(iconY - sg - 24.0f * f.m);
        return;
    }

    const bool ringOn = !f.e || f.e->progressRing;
    // Large display shows whichever is active: knife, rifle, or underbarrel weapon.
    const bool knifeActive = f.hs.knifeEquipped;
    const bool underbarrel = !knifeActive && f.hw.underbarrelActive && f.hw.underbarrelKind != 0;
    const bool akimbo = !knifeActive && !underbarrel && f.hw.akimbo;
    const int ammo = underbarrel ? f.hw.underbarrelAmmo : f.hw.ammo;
    const int ammoLeft = akimbo ? f.hw.ammoLeft : 0;
    const int magazine = underbarrel ? f.hw.underbarrelMag : f.hw.magazine;
    const int reserve = underbarrel ? f.hw.underbarrelReserve : f.hw.reserve; // -1 = unlimited
    const bool overchargeInf = !knifeActive && !f.empActive &&
                               (f.s.overdrive.midWaveEvent == MidWaveEvent::OverchargeFever ||
                                f.hs.overdrive.godModeRemaining > 0.01f ||
                                f.hs.overdrive.tempWeapon == OverdriveTempWeapon::ForbiddenRpg);
    const bool lowRight = !knifeActive && !overchargeInf && (underbarrel ? ammo == 0 : ammo <= magazine / 4);
    const bool lowLeft = akimbo && !overchargeInf && (ammoLeft <= magazine / 4);
    const bool low = akimbo ? (lowLeft || lowRight) : lowRight;
    // Low reserve: at most one magazine (or one dual pair for Akimbo) left in reserve.
    const bool reserveLow = !knifeActive && !overchargeInf && reserve >= 0 &&
                            reserve <= (akimbo ? magazine * 2 : magazine);
    const float wh = std::round(34.0f * f.m);
    float rowY = bottom - f.largeFont - wh - 8.0f * f.m;
    const float ih = std::round(26.0f * f.m);
    const float tg = 0.78f * f.smallFont;
    bool drewTempTag = false;

    if (knifeActive) {
        const std::string knifeTitle = T("hud.knife", "KNIFE");
        const float gKnife = std::round(0.76f * f.largeFont);
        const float kw = f.hud.textWidth(knifeTitle, gKnife);
        f.hud.text(knifeTitle, right - kw, bottom - gKnife - 4.0f * f.m, gKnife, f.yellow);
        const float mh = std::round(36.0f * f.m);
        const float mw = f.ico.width("knife", mh);
        rowY = bottom - gKnife - mh - 10.0f * f.m;
        f.ico.drawWithShadow("knife", right - mw, rowY, mh, WHITE_COL);
    } else if (f.empActive) {
        const float empFl = 0.48f + 0.42f * std::fabs(std::sin(f.empTick * 5.9f));
        const Color empCyan = withAlpha(Color{74, 224, 255, 255}, empFl);
        const std::string num = akimbo ? "-- | --" : "--";
        const std::string full = akimbo ? "  /  --" : " / --";
        const float wFull = f.hud.textWidth(full, f.mediumFont), wNum = f.hud.textWidth(num, f.largeFont);
        f.hud.text(full, right - wFull, bottom - f.mediumFont - 4.0f * f.m, f.mediumFont, empCyan);
        f.hud.text(num, right - wFull - wNum, bottom - f.largeFont, f.largeFont, empCyan);
        const char* weapIco = weaponIcon(f.hw.weaponClass);
        const float wb = f.ico.width(weapIco, wh);
        f.ico.drawWithShadow(weapIco, right - wb, rowY, wh, empCyan);
    } else if (overchargeInf) {
        const Color infCyan{76, 236, 255, 255};
        const Color infGold{255, 214, 72, 255};
        const std::string full = " / INF";
        const float wFull = f.hud.textWidth(full, f.mediumFont);
        f.hud.text(full, right - wFull, bottom - f.mediumFont - 4.0f * f.m, f.mediumFont, infGold);

        // Vector-drawn infinity symbol (bundled font does not include U+221E)
        const float rOuter = std::max(8.0f, 0.22f * f.largeFont);
        const float rInner = std::max(4.5f, 0.13f * f.largeFont);
        const float sep = 0.86f * rOuter;
        const float cxInf = right - wFull - 2.0f * sep - 8.0f * f.m;
        const float cyInf = bottom - 0.48f * f.largeFont;
        const Vector2 leftLoop{cxInf - sep, cyInf};
        const Vector2 rightLoop{cxInf + sep, cyInf};
        f.hud.drawRingAA(leftLoop, std::max(rInner - 1.5f, 1.0f), rOuter + 1.5f, 0.0f, 360.0f, SHADOW_COL);
        f.hud.drawRingAA(rightLoop, std::max(rInner - 1.5f, 1.0f), rOuter + 1.5f, 0.0f, 360.0f, SHADOW_COL);
        f.hud.drawRingAA(leftLoop, rInner, rOuter, 0.0f, 360.0f, infCyan);
        f.hud.drawRingAA(rightLoop, rInner, rOuter, 0.0f, 360.0f, infCyan);

        const char* weapIco = weaponIcon(f.hw.weaponClass);
        const float wb = f.ico.width(weapIco, wh);
        f.ico.drawWithShadow(weapIco, right - wb, rowY, wh, infCyan);
        if (f.hs.overdrive.tempWeapon == OverdriveTempWeapon::ForbiddenRpg) {
            const std::string tag = T("overdrive.temp_forbidden_rpg", "QUAD-SALVO RPG");
            const float sg = 0.72f * f.smallFont;
            f.hud.textOutline(tag, right - f.hud.textWidth(tag, sg), rowY - sg - 4.0f * f.m, sg, infGold);
            drewTempTag = true;
        }
    } else {
        const Color reserveColor = reserve == 0 ? RED_COL : (reserveLow ? f.yellow : withAlpha(WHITE_COL, 0.8f));
        float ammoLeftEdge = right;
        if (akimbo) {
            // Dual ammo readout: "17 | 17  /  136" with independent per-hand low-ammo / empty warnings.
            const std::string numLeft = std::to_string(ammoLeft);
            const std::string sep = " | ";
            const std::string numRight = std::to_string(ammo);
            const std::string full = "  /  " + std::to_string(reserve >= 0 ? reserve : (magazine * 2));
            const float sepFont = std::round(0.84f * f.largeFont);
            const float wFull = f.hud.textWidth(full, f.mediumFont);
            const float wRight = f.hud.textWidth(numRight, f.largeFont);
            const float wSep = f.hud.textWidth(sep, sepFont);
            const float wLeft = f.hud.textWidth(numLeft, f.largeFont);
            auto handColor = [&](int handAmmo, bool handLow) -> Color {
                if (f.hs.dead || !handLow) return WHITE_COL;
                if (handAmmo == 0) return withAlpha(RED_COL, f.hw.reloading ? 1.0f : pulse);
                return withAlpha(f.yellow, f.hw.reloading ? 1.0f : (0.78f + 0.22f * pulse));
            };
            const float xFull = right - wFull;
            const float xRight = xFull - wRight;
            const float xSep = xRight - wSep;
            const float xLeft = xSep - wLeft;
            f.hud.text(full, xFull, bottom - f.mediumFont - 4.0f * f.m, f.mediumFont, reserveColor);
            f.hud.text(numRight, xRight, bottom - f.largeFont, f.largeFont, handColor(ammo, lowRight));
            f.hud.text(sep, xSep, bottom - f.largeFont + 0.06f * f.largeFont, sepFont, withAlpha(WHITE_COL, 0.45f));
            f.hud.text(numLeft, xLeft, bottom - f.largeFont, f.largeFont, handColor(ammoLeft, lowLeft));
            ammoLeftEdge = xLeft;
        } else {
            const std::string num = std::to_string(ammo);
            // Finite ammo (wave mode): reserve is shown after the slash.
            const std::string full = " / " + std::to_string(reserve >= 0 ? reserve : magazine);
            const float wFull = f.hud.textWidth(full, f.mediumFont), wNum = f.hud.textWidth(num, f.largeFont);
            f.hud.text(full, right - wFull, bottom - f.mediumFont - 4.0f * f.m, f.mediumFont, reserveColor);
            f.hud.text(num, right - wFull - wNum, bottom - f.largeFont, f.largeFont,
                       low && !f.hs.dead ? withAlpha(RED_COL, f.hw.reloading ? 1.0f : pulse) : WHITE_COL);
            ammoLeftEdge = right - wFull - wNum;
        }
        if (reserveLow && !f.hs.dead) {
            // Warning icon left of the number: reserve is running low.
            const float warnH = std::round(0.9f * f.mediumFont);
            f.ico.drawWithShadow("warning", ammoLeftEdge - warnH - 12.0f * f.m,
                                 bottom - f.mediumFont - 2.0f * f.m, warnH, reserve == 0 ? RED_COL : f.yellow);
        }

        // Above it: weapon icon; to its left: fire mode, underbarrel weapon, and bipod.
        const char* weapIco = weaponIcon(f.hw.weaponClass);
        const float wb = f.ico.width(weapIco, wh);
        f.ico.drawWithShadow(weapIco, right - wb, rowY, wh, underbarrel ? withAlpha(WHITE_COL, 0.5f) : WHITE_COL);
        if (!knifeActive && !f.s.pvp.active && f.s.waves.phase != WavePhase::Off &&
            f.hwActive >= 0 && f.hwActive < MAX_WEAPON_SLOTS) {
            const int ocLv = static_cast<int>(f.hs.fortress.overclock[static_cast<std::size_t>(f.hwActive)]);
            if (ocLv > 0) {
                const std::string ocTag = Tf("fortress.hud_oc_badge", "OVERCLOCK LV.{0}", {std::to_string(ocLv)});
                const float sg = 0.70f * f.smallFont;
                const Color ocCol = ocLv >= 3 ? Color{255, 214, 72, 255} : Color{82, 224, 255, 255};
                f.hud.textOutline(ocTag, right - f.hud.textWidth(ocTag, sg), rowY - sg - 4.0f * f.m, sg, ocCol);
                drewTempTag = true;
            }
        }
        if (!knifeActive && f.hs.overdrive.tempWeapon == OverdriveTempWeapon::PeaShooter) {
            const std::string tag = T("overdrive.temp_pea_shooter", "PEA SHOOTER");
            const float sg = 0.72f * f.smallFont;
            f.hud.textOutline(tag, right - f.hud.textWidth(tag, sg), rowY - sg - 4.0f * f.m, sg,
                              Color{132, 242, 74, 255});
            drewTempTag = true;
        }
        float xl = right - wb - 16.0f * f.m;
        auto iconWithKey = [&](const char* name, KeyAction action, Color color, const std::string& extraText) {
            // Right to left: icon, keycap in front, optional small number behind.
            if (!extraText.empty()) {
                xl -= f.hud.textWidth(extraText, tg);
                f.hud.text(extraText, xl, rowY + 0.5f * (wh - tg), tg, color);
                xl -= 5.0f * f.m;
            }
            xl -= f.ico.width(name, ih);
            f.ico.drawWithShadow(name, xl, rowY + 0.5f * (wh - ih), ih, color);
            const std::string key = keyShort(f, action);
            xl -= keycapWidth(f, key, tg) + 6.0f * f.m;
            drawKeycap(f, key, xl, rowY + 0.5f * (wh - 1.24f * tg), tg, 0.55f);
            xl -= 16.0f * f.m;
        };
        if (f.hwValues.fireModes) {
            const char* mode = f.hw.fireMode == FIRE_MODE_SEMI ? "fire_single"
                               : (f.hw.fireMode == FIRE_MODE_BURST ? "fire_burst" : "fire_auto");
            const std::string burstTag =
                (f.hw.fireMode == FIRE_MODE_BURST && f.hwValues.burstCount > 0 && f.hwValues.burstCount != 3)
                    ? (std::to_string(f.hwValues.burstCount) + "x")
                    : std::string();
            iconWithKey(mode, KeyAction::FireMode, underbarrel ? withAlpha(WHITE_COL, 0.45f) : WHITE_COL, burstTag);
        }
        if (f.hw.underbarrelKind != 0) {
            const char* ul = f.hw.underbarrelKind == 1 ? "underbarrel_grenade_launcher" : "underbarrel_buckshot";
            iconWithKey(ul, KeyAction::Underbarrel, underbarrel ? f.yellow : withAlpha(WHITE_COL, 0.8f),
                        underbarrel ? std::string() : std::to_string(f.hw.underbarrelAmmo));
        }
        if (f.hw.bipodDeployed) {
            xl -= f.ico.width("bipod", ih);
            f.ico.drawWithShadow("bipod", xl, rowY + 0.5f * (wh - ih), ih, GREEN_COL);
            xl -= 16.0f * f.m;
        }
    }

    // Other loadout weapons (2, or 3 with Gunsmith) + Knife slot [4]: small icon, ammo, and keycap.
    if (drewTempTag) rowY -= 0.72f * f.smallFont + 8.0f * f.m;
    if (akimbo && !f.empActive) {
        const std::string ctrl = T("hud.akimbo_controls", "LMB Left · RMB Right · No ADS");
        const float cg = std::max(12.0f, std::round(0.68f * f.smallFont));
        const float cw = f.hud.textWidth(ctrl, cg);
        f.hud.textOutline(ctrl, right - cw, rowY - cg - 4.0f * f.m, cg, withAlpha(WHITE_COL, 0.65f));
        rowY -= cg + 8.0f * f.m;
    }
    auto actionForSlot = [](int slot) {
        return slot == 0 ? KeyAction::Weapon1 : (slot == 1 ? KeyAction::Weapon2 : KeyAction::Weapon3);
    };
    const int weaponCount = std::clamp(f.hwCount, 1, STATE_WEAPON_SLOTS);
    {
        const float rh = std::round((weaponCount >= 3 || knifeActive ? 18.0f : 20.0f) * f.m);
        const float gapY = (weaponCount >= 3 || knifeActive ? 7.0f : 10.0f) * f.m;
        if (!knifeActive) {
            // Compact [4] Knife slot at the bottom of the weapon list.
            rowY -= rh + gapY;
            const std::string keyK = keyShort(f, KeyAction::WeaponKnife);
            const std::string labelK = T("hud.knife", "KNIFE");
            float xm = right - keycapWidth(f, keyK, tg);
            drawKeycap(f, keyK, xm, rowY + 0.5f * (rh - 1.24f * tg), tg, 0.5f);
            xm -= f.hud.textWidth(labelK, tg) + 8.0f * f.m;
            f.hud.text(labelK, xm, rowY + 0.5f * (rh - tg), tg, withAlpha(WHITE_COL, 0.55f));
            xm -= f.ico.width("knife", rh) + 8.0f * f.m;
            f.ico.drawWithShadow("knife", xm, rowY, rh, withAlpha(WHITE_COL, 0.55f));
        }
        if (!f.otherWeapon.empty() || weaponCount > 1 || knifeActive) {
            for (int slot = weaponCount - 1; slot >= 0; --slot) {
                if (!knifeActive && slot == f.hwActive) continue;
                const WeaponState& r = f.hwSlots[static_cast<std::size_t>(slot)];
                rowY -= rh + gapY;
                const std::string status =
                    r.akimbo
                        ? (std::to_string(r.ammoLeft) + "|" + std::to_string(r.ammo) + " / " +
                           std::to_string(r.reserve >= 0 ? r.reserve : (r.magazine * 2)))
                        : (std::to_string(r.ammo) + " / " + std::to_string(r.reserve >= 0 ? r.reserve : r.magazine));
                const std::string key = keyShort(f, actionForSlot(slot));
                const char* rs = weaponIcon(r.weaponClass);
                float x = right - keycapWidth(f, key, tg);
                drawKeycap(f, key, x, rowY + 0.5f * (rh - 1.24f * tg), tg, 0.5f);
                x -= f.hud.textWidth(status, tg) + 8.0f * f.m;
                f.hud.text(status, x, rowY + 0.5f * (rh - tg), tg, withAlpha(WHITE_COL, 0.6f));
                x -= f.ico.width(rs, rh) + 8.0f * f.m;
                f.ico.drawWithShadow(rs, x, rowY, rh, withAlpha(WHITE_COL, 0.6f));
            }
        }
    }
    // Grenades: icon, count, and keycap for lethal and tactical grenades.
    if (f.hs.armorMax > 0.0f || f.s.overdrive.midWaveEvent == MidWaveEvent::OverchargeFever) {
        const float gh = std::round(26.0f * f.m);
        rowY -= gh + 12.0f * f.m;
        float x = right;
        const bool infGrenades = f.s.overdrive.midWaveEvent == MidWaveEvent::OverchargeFever;
        auto grenade = [&](const char* name, int count, KeyAction action) {
            const std::string key = keyShort(f, action);
            const std::string n = infGrenades ? std::string("INF") : std::to_string(count);
            const Color color = infGrenades ? Color{88, 240, 255, 255}
                                            : (count > 0 ? WHITE_COL : withAlpha(WHITE_COL, 0.35f));
            x -= keycapWidth(f, key, tg);
            drawKeycap(f, key, x, rowY + 0.5f * (gh - 1.24f * tg), tg, (infGrenades || count > 0) ? 0.55f : 0.3f);
            x -= f.hud.textWidth(n, f.smallFont) + 7.0f * f.m;
            f.hud.text(n, x, rowY + 0.5f * (gh - f.smallFont), f.smallFont, color);
            x -= f.ico.width(name, gh) + 4.0f * f.m;
            f.ico.drawWithShadow(name, x, rowY, gh, color);
            x -= 20.0f * f.m;
        };
        const char* tactIco = "grenade_flash";
        switch (tacticalFromGrenadeKind(f.hs.tacticalKind)) {
        case TacticalKind::Smoke: tactIco = "grenade_smoke"; break;
        case TacticalKind::Stim: tactIco = "tactical_stim"; break;
        case TacticalKind::Emp: tactIco = "grenade_emp"; break;
        case TacticalKind::Cryo: tactIco = "grenade_cryo"; break;
        case TacticalKind::Flash: break;
        }
        const char* lethalIco = "grenade_frag";
        switch (static_cast<LethalKind>(std::clamp(static_cast<int>(f.hs.lethalKind), 0, LETHAL_COUNT - 1))) {
        case LethalKind::Molotov: lethalIco = "grenade_molotov"; break;
        case LethalKind::C4: lethalIco = "grenade_c4"; break;
        case LethalKind::Claymore: lethalIco = "grenade_claymore"; break;
        case LethalKind::ThrowingKnife: lethalIco = "grenade_throwing_knife"; break;
        case LethalKind::Frag: break;
        }
        grenade(tactIco, f.hs.tacticalGrenades, KeyAction::Tactical);
        grenade(lethalIco, f.hs.fragGrenades, KeyAction::Grenade);
    }
    f.hud.occupyBottomRightUntil(rowY - 14.0f * f.m);
    if (f.hw.reloading && !inSuit) {
        if (!ringOn || (f.spectatorHud && !f.extras.spectatorFirstPerson)) {
            const float w = 220.0f * f.m, h = 8.0f * f.m, x = f.cx - 0.5f * w;
            const float y = std::max(f.cy + 150.0f * f.m, f.hud.belowCrosshairUntil());
            DrawRectangleRec(Rectangle{x - 2.0f, y - 2.0f, w + 4.0f, h + 4.0f}, SHADOW_COL);
            DrawRectangleRec(Rectangle{x, y, w * f.hw.reloadRatio, h}, WHITE_COL);
            f.hud.occupyBelowCrosshairUntil(y + h + 8.0f * f.m);
        }
    } else if (low && !f.hs.dead && f.hs.plateRatio <= 0.0f && (!f.spectatorHud || f.extras.spectatorFirstPerson)) {
        // Clear warning below crosshair: keycap and action on a dark backing.
        const bool empty = akimbo ? (f.hw.ammo == 0 && f.hw.ammoLeft == 0) : (f.hw.ammo == 0);
        const bool nothingLeft = empty && f.hw.reserve == 0;
        std::string hint = nothingLeft ? Tw("Out of ammo") : (empty ? Tw("Magazine empty") : Tw("Reload"));
        std::string key = (nothingLeft || f.spectatorHud) ? std::string() : keyShort(f, KeyAction::Reload);
        // Empty and no reserve: another weapon in the loadout might still have ammo.
        if (nothingLeft && (!f.otherWeapon.empty() || weaponCount > 1)) {
            for (int slot = 0; slot < weaponCount; ++slot) {
                if (slot == f.hwActive) continue;
                const WeaponState& r = f.hwSlots[static_cast<std::size_t>(slot)];
                if (r.ammo > 0 || (r.akimbo && r.ammoLeft > 0) || r.reserve != 0) {
                    if (!f.spectatorHud) key = keyShort(f, actionForSlot(slot));
                    hint += slot == 0 ? Tw("  ·  Draw Primary")
                                      : (slot == 1 ? Tw("  ·  Draw Secondary") : Tw("  ·  Draw Special Weapon"));
                    break;
                }
            }
        }
        const float kw = key.empty() ? 0.0f : keycapWidth(f, key, f.smallFont) + 10.0f * f.m;
        const float total = kw + f.hud.textWidth(hint, f.smallFont);
        const float boxH = 1.24f * f.smallFont + 14.0f * f.m;
        const float x = f.cx - 0.5f * total;
        const float boxY = std::max(f.cy + 139.0f * f.m, f.hud.belowCrosshairUntil());
        const float y = boxY + 7.0f * f.m;
        const Color color = empty ? RED_COL : f.yellow;
        DrawRectangleRec(Rectangle{x - 14.0f * f.m, boxY, total + 28.0f * f.m, boxH},
                         withAlpha(Color{10, 14, 19, 150}, empty ? pulse : 1.0f));
        if (!key.empty()) drawKeycap(f, key, x, y, f.smallFont, 1.0f);
        f.hud.text(hint, x + kw, y + 0.12f * f.smallFont, f.smallFont, color);
        f.hud.occupyBelowCrosshairUntil(boxY + boxH + 6.0f * f.m);
    }
}

// Compass bar (hidden in hardcore): under EMP shows "EMP · NO SIGNAL".
void drawCompass(const HudFrame& f, float& top) {
    if (f.hc || (f.e && !f.e->compassEnabled) || !f.hudActive || f.hs.dead) return;

    const WaveState& ws = f.s.waves;
    const float cw = 440.0f * f.m, ch = std::round(24.0f * f.m);
    const float kx = f.cx - 0.5f * cw;
    f.hud.setCompassBounds(top + 0.5f * ch, cw);
    if (f.empActive) {
        DrawRectangleRec(Rectangle{kx, top, cw, ch}, Color{8, 16, 24, 195});
        DrawRectangleRec(Rectangle{kx, top + ch - std::max(1.0f, f.m), cw, std::max(1.0f, f.m)},
                         withAlpha(Color{74, 224, 255, 255}, 0.55f));
        const std::string sig = T("bosses.emp_no_signal", "EMP · NO SIGNAL");
        const float sg = 0.78f * f.smallFont;
        f.hud.text(sig, f.cx - 0.5f * f.hud.textWidth(sig, sg), top + 0.5f * (ch - sg) - 1.0f * f.m, sg,
                   withAlpha(Color{110, 238, 255, 255}, 0.72f + 0.25f * std::sin(f.empTick * 7.1f)));
        top += ch + 12.0f * f.m;
        return;
    }

    const float degWidth = 140.0f; // how many degrees fit on the bar
    // Look direction as compass angle: 0 = North (-Z), 90 = East (+X).
    const float heading = std::atan2(std::sin(f.cameraYaw), -std::cos(f.cameraYaw)) * 180.0f / PI;
    auto offset = [&](float deg) { // -180..180: how far the direction is right of center
        float d = std::fmod(deg - heading, 360.0f);
        if (d > 180.0f) d -= 360.0f;
        if (d < -180.0f) d += 360.0f;
        return d;
    };
    DrawRectangleRec(Rectangle{kx, top, cw, ch}, Color{10, 14, 19, 120});
    DrawRectangleRec(Rectangle{kx, top + ch - std::max(1.0f, f.m), cw, std::max(1.0f, f.m)}, Color{255, 255, 255, 60});
    static const char* const NAMES[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    for (int g = 0; g < 360; g += 15) {
        const float d = offset(static_cast<float>(g));
        if (std::abs(d) > 0.5f * degWidth) continue;
        const float x = f.cx + d / degWidth * cw;
        const float edge01 = 1.0f - smoothstep((std::abs(d) / (0.5f * degWidth) - 0.75f) / 0.25f); // fade near edges
        if (g % 45 == 0) {
            const bool cardinal = g % 90 == 0;
            const std::string n = Tw(NAMES[g / 45]);
            const float ng = cardinal ? 0.92f * f.smallFont : 0.72f * f.smallFont;
            f.hud.text(n, x - 0.5f * f.hud.textWidth(n, ng), top + 0.5f * (ch - ng) - 1.0f * f.m, ng,
                       withAlpha(g == 0 ? f.yellow : WHITE_COL, (cardinal ? 1.0f : 0.6f) * edge01));
        } else {
            DrawRectangleRec(
                Rectangle{x - 0.5f * std::max(1.0f, f.m), top + 0.55f * ch, std::max(1.0f, 1.3f * f.m), 0.28f * ch},
                withAlpha(WHITE_COL, 0.45f * edge01));
        }
    }
    // Center marker: where you are looking.
    f.hud.drawTriangleAA(Vector2{f.cx - 5.0f * f.m, top + ch + 1.0f * f.m}, Vector2{f.cx, top + ch + 7.0f * f.m},
                         Vector2{f.cx + 5.0f * f.m, top + ch + 1.0f * f.m}, withAlpha(WHITE_COL, 0.9f));
    // Operation Fortress announced/active attack route markers on compass (Prep, Break & Combat).
    const bool isFortressCompass = f.extras.world && f.extras.world->scene() == Scene::Fortress && !f.s.pvp.active;
    if (isFortressCompass) {
        const std::uint8_t routeMask =
            (ws.phase == WavePhase::Combat) ? f.s.fortress.activeRouteMask : f.s.fortress.nextWaveRouteMask;
        if (routeMask != 0u) {
            const float pulse = 0.62f + 0.38f * std::sin(static_cast<float>(f.gameTime) * 5.0f);
            const Color routeBg =
                (ws.phase == WavePhase::Combat) ? Color{150, 26, 20, 215} : Color{168, 96, 18, 215};
            const Color routeIconCol =
                (ws.phase == WavePhase::Combat) ? Color{255, 215, 205, 255} : Color{255, 232, 165, 255};
            for (int gate = 0; gate < 4; ++gate) {
                if ((routeMask & static_cast<std::uint8_t>(1u << gate)) == 0u) continue;
                const float d = std::clamp(offset(90.0f * static_cast<float>(gate)), -0.5f * degWidth, 0.5f * degWidth);
                const float x = f.cx + d / degWidth * cw;
                const float th = std::round(0.95f * ch);
                DrawRectangleRec(Rectangle{x - 0.5f * th - 3.0f * f.m, top, th + 6.0f * f.m, ch},
                                 withAlpha(routeBg, pulse));
                f.ico.drawCentered("gate", x, top + 0.5f * ch, 0.8f * th, withAlpha(routeIconCol, pulse));
            }
        }
    }
    // Classic Wave Mode gate markers: which gates enemies recently spawned from (stays 10 s, then fades).
    // If a gate is outside the bar, its marker sits at the edge: turn toward it.
    for (int gate = 0; gate < 4 && !isFortressCompass && ws.phase == WavePhase::Combat; ++gate) {
        const float since = ws.gateSince[static_cast<std::size_t>(gate)];
        if (since >= 10.0f) continue;
        const float d = std::clamp(offset(90.0f * static_cast<float>(gate)), -0.5f * degWidth, 0.5f * degWidth);
        const float x = f.cx + d / degWidth * cw;
        const float alpha = 1.0f - smoothstep((since - 8.0f) / 2.0f);
        const float th = std::round(0.95f * ch);
        DrawRectangleRec(Rectangle{x - 0.5f * th - 3.0f * f.m, top, th + 6.0f * f.m, ch},
                         withAlpha(Color{150, 26, 20, 215}, alpha));
        f.ico.drawCentered("gate", x, top + 0.5f * ch, 0.8f * th, withAlpha(WHITE_COL, alpha));
    }
    // PvP unsuppressed enemy shot compass blip (flashes red for ~1.5 s; suppressors stay hidden).
    if (f.s.pvp.active && f.s.pvp.enemyShotBlipTimer > 0.01f) {
        const float maxDur = f.extras.values ? std::max(f.extras.values->pvp.compassShotDuration, 0.1f) : 1.5f;
        const float alpha = std::clamp(f.s.pvp.enemyShotBlipTimer / std::min(maxDur, 0.45f), 0.0f, 1.0f);
        // Convert world yaw (0 = +Z, +PI/2 = +X) to compass degrees (0 = -Z, 90 = +X).
        const float shotDeg = std::atan2(std::sin(f.s.pvp.enemyShotBlipYaw), -std::cos(f.s.pvp.enemyShotBlipYaw)) * 180.0f / PI;
        const float d = std::clamp(offset(shotDeg), -0.5f * degWidth, 0.5f * degWidth);
        const float bx = f.cx + d / degWidth * cw;
        const float by = top + 0.5f * ch;
        const float r = 6.5f * f.m;
        f.hud.drawCircleAA(Vector2{bx, by}, r * 1.45f, withAlpha(Color{255, 50, 42, 255}, 0.35f * alpha));
        f.hud.drawCircleAA(Vector2{bx, by}, r, withAlpha(Color{255, 62, 52, 255}, 0.95f * alpha));
        f.hud.drawCircleAA(Vector2{bx, by}, r * 0.45f, withAlpha(Color{255, 220, 210, 255}, alpha));
    }
    // v4.0 M4 Operation Fortress: blinking red/cyan warning chevrons pointing toward attacked, low-HP, EMP'd, or collapsed pads.
    if (!f.s.pvp.active && ws.phase == WavePhase::Combat && f.extras.world &&
        f.extras.world->scene() == Scene::Fortress && f.extras.world->game()) {
        const Map& map = f.extras.world->game()->map();
        const float tNow = static_cast<float>(f.gameTime);
        for (const PadDef& pd : map.pads) {
            if (pd.padId >= FORTRESS_PAD_COUNT) continue;
            const FortressPadState& pad = f.s.fortress.pads[pd.padId];
            const bool collapsed = !pad.active() && pad.rebuildCooldown > 0.05f;
            const bool hitNow = pad.active() && (pad.fxBits & PAD_FX_HIT_FLASH) != 0u;
            const bool empNow = pad.active() && (pad.fxBits & PAD_FX_EMP) != 0u;
            const bool lowHp = pad.active() && pad.hpMax > 1.0f && (pad.hp / pad.hpMax) < 0.50f;
            if (!collapsed && !hitNow && !empNow && !lowHp) continue;

            const float dx = pd.pos.x - f.s.player.pos.x;
            const float dz = pd.pos.z - f.s.player.pos.z;
            if (dx * dx + dz * dz < 0.25f) continue;
            // Compass degrees: 0 = North (-Z), 90 = East (+X).
            const float padDeg = std::atan2(dx, -dz) * 180.0f / PI;
            const float d = std::clamp(offset(padDeg), -0.5f * degWidth, 0.5f * degWidth);
            const float bx = f.cx + d / degWidth * cw;
            const float blinkSpeed = (collapsed || hitNow) ? 13.0f : 8.5f;
            const float blink = 0.30f + 0.70f * (0.5f + 0.5f * std::sin(tNow * blinkSpeed + static_cast<float>(pd.padId) * 0.65f));
            const bool empOnly = empNow && !hitNow && !lowHp && !collapsed;
            const Color baseCol = empOnly ? Color{96, 214, 255, 255} : Color{255, 56, 46, 255};
            const Color coreCol = empOnly ? Color{215, 246, 255, 255} : Color{255, 212, 92, 255};

            // Blinking downward-pointing double warning chevron on top edge of compass bar
            const float hw = 6.5f * f.m;
            const float cheH = 6.0f * f.m;
            const float topY = top - 2.0f * f.m;
            f.hud.drawTriangleAA(Vector2{bx - hw, topY}, Vector2{bx + hw, topY}, Vector2{bx, topY + cheH},
                                 withAlpha(baseCol, 0.96f * blink));
            f.hud.drawTriangleAA(Vector2{bx - hw * 0.55f, topY + 1.0f * f.m},
                                 Vector2{bx + hw * 0.55f, topY + 1.0f * f.m},
                                 Vector2{bx, topY + cheH * 0.62f}, withAlpha(coreCol, 0.90f * blink));
            // Subtle bottom accent pip inside compass bar for urgent hits / collapse
            if (collapsed || hitNow) {
                f.hud.drawTriangleAA(Vector2{bx - hw * 0.72f, top + 0.36f * ch},
                                     Vector2{bx + hw * 0.72f, top + 0.36f * ch},
                                     Vector2{bx, top + 0.36f * ch + cheH * 0.75f},
                                     withAlpha(baseCol, 0.80f * blink));
            }
        }
        // Defendable Main Base & Sector Outposts: blinking red diamond on top compass when attacked or low HP (<55%).
        auto drawBaseCompassDiamond = [&](Vec3 basePos, float hp, float hpMax, bool hit, bool destroyed, int seed) {
            const float ratio = hpMax > 0.1f ? std::clamp(hp / hpMax, 0.0f, 1.0f) : 1.0f;
            if (!hit && ratio >= 0.55f && !destroyed) return;
            const float dx = basePos.x - f.s.player.pos.x;
            const float dz = basePos.z - f.s.player.pos.z;
            if (dx * dx + dz * dz < 0.25f) return;
            const float baseDeg = std::atan2(dx, -dz) * 180.0f / PI;
            const float d = std::clamp(offset(baseDeg), -0.5f * degWidth, 0.5f * degWidth);
            const float bx = f.cx + d / degWidth * cw;
            const float by = top + 0.5f * ch;
            const float blink = 0.30f + 0.70f * (0.5f + 0.5f * std::sin(tNow * 14.0f + static_cast<float>(seed) * 1.1f));
            const float rx = 7.5f * f.m;
            const float ry = 7.5f * f.m;
            drawStreakDiamond(f.hud, Vector2{bx, by}, rx * 1.35f, ry * 1.35f, withAlpha(Color{255, 42, 36, 255}, 0.40f * blink));
            drawStreakDiamond(f.hud, Vector2{bx, by}, rx, ry, withAlpha(Color{255, 58, 48, 255}, 0.96f * blink));
            drawStreakDiamond(f.hud, Vector2{bx, by}, rx * 0.45f, ry * 0.45f, withAlpha(Color{255, 224, 150, 255}, blink));
        };
        if (map.hasMainBase) {
            const float mMax = std::max(f.s.fortress.mainBaseHpMax,
                                        f.extras.values ? f.extras.values->fortress.mainBaseHpMax : 6000.0f);
            drawBaseCompassDiamond(map.mainBasePos, f.s.fortress.mainBaseHp, mMax, f.s.fortress.mainBaseHitFlash,
                                   f.s.fortress.baseDestroyed, FORTRESS_MAIN_BASE_ID);
        }
        for (const SectorDef& sec : map.sectors) {
            if (sec.id < 0 || sec.id >= FORTRESS_SECTOR_COUNT) continue;
            const std::uint8_t bit = static_cast<std::uint8_t>(1u << sec.id);
            if ((f.s.fortress.sectorUnlockedMask & bit) == 0u || (f.s.fortress.sectorLostMask & bit) != 0u) continue;
            const float hp = f.s.fortress.baseHp[static_cast<std::size_t>(sec.id)];
            const float hpMax = std::max(f.s.fortress.baseHpMax[static_cast<std::size_t>(sec.id)],
                                         f.extras.values ? f.extras.values->fortress.baseHpMax : 4000.0f);
            drawBaseCompassDiamond(sec.basePos, hp, hpMax, (f.s.fortress.baseHitFlashMask & bit) != 0u, hp <= 0.01f,
                                   sec.id);
        }
    }
    top += ch + 12.0f * f.m;
}

// --- Wave Risk ("Double or Nothing"): banner in intermission & small badge in combat ---
void drawWaveRisk(const HudFrame& f, float& top) {
    const WaveState& ws = f.s.waves;
    const PlayerState& ps = f.s.player;
    const WaveRiskValues wr = f.extras.values ? f.extras.values->waveRisk : WaveRiskValues{};
    auto riskInfos = [&](WaveRisk r, std::string& name, std::string& info, std::string& reward, std::string& shortTxt) {
        switch (r) {
        case WaveRisk::MoreSpecialists: {
            const std::string pct = std::to_string(static_cast<int>(std::lround(wr.specialistsXpBonus * 100.0f)));
            name = T("wave_risk.specialist_assault", "Specialist Assault");
            info = T("wave_risk.more_specialists_in_the_next", "More specialists in the next wave");
            reward = Tf("wave_risk.weapon_player_xp", "+{0} % Weapon & Player XP", {pct});
            shortTxt = Tf("wave_risk.xp", "+{0} % XP", {pct});
            break;
        }
        case WaveRisk::Aggressive: {
            const std::string pct = std::to_string(static_cast<int>(std::lround(wr.aggressiveXpBonus * 100.0f)));
            name = T("wave_risk.rush_attack", "Rush Attack");
            info = T("wave_risk.faster_and_more_aggressive_enemies", "Faster and more aggressive enemies");
            reward = Tf("wave_risk.guaranteed_armor_plate_per_specialist", "Guaranteed Armor Plate per Specialist & +{0} % XP", {pct});
            shortTxt = Tf("wave_risk.plate_specialist_xp", "Plate/Specialist & +{0} % XP", {pct});
            break;
        }
        case WaveRisk::NoRegen: {
            const std::string pct = std::to_string(static_cast<int>(std::lround(wr.noRegenXpBonus * 100.0f)));
            name = T("wave_risk.no_mercy", "No Mercy");
            info = T("wave_risk.no_auto_regeneration_harsher_hits", "No auto-regeneration & harsher hits");
            reward = Tf("wave_risk.weapon_player_xp_2", "+{0} % Weapon & Player XP", {pct});
            shortTxt = Tf("wave_risk.xp_2", "+{0} % XP", {pct});
            break;
        }
        case WaveRisk::None: break;
        }
    };

    if (ws.phase == WavePhase::Break && ws.riskOffer != WaveRisk::None && !ps.dead) {
        std::string rName, rInfo, rRew, rShort;
        riskInfos(ws.riskOffer, rName, rInfo, rRew, rShort);
        const bool accepted = ws.riskAccepted;
        const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(f.gameTime) * 5.2f);
        const Color gold = Color{255, 196, 56, 255};
        const Color goldLight = Color{255, 224, 118, 255};
        const Color emerald = Color{76, 232, 138, 255};
        const Color edge = accepted ? emerald : gold;
        const std::string line1 = accepted
                                      ? Tf("wave_risk.wave_risk_accepted", "WAVE RISK ACCEPTED  ·  {0}", {rName})
                                      : Tf("wave_risk.wave_risk", "WAVE RISK  ·  {0}", {rName});
        const std::string rewLabel = Tf("wave_risk.reward", "Reward: {0}", {rRew});
        int votes = 0;
        for (int b = 0; b < MAX_COOP_PLAYERS; ++b) {
            if ((ws.riskVotesMask & (1u << b)) != 0) ++votes;
        }
        const int needed = std::max<int>(ws.riskRequired, 1);
        const bool selfVoted =
            !accepted && f.extras.ownSlot >= 0 && f.extras.ownSlot < MAX_COOP_PLAYERS &&
            (ws.riskVotesMask & (1u << f.extras.ownSlot)) != 0u;
        std::string actionText;
        if (accepted) {
            actionText = T("wave_risk.active_from_next_wave", "Active from next wave");
        } else if (selfVoted && needed > 1) {
            actionText = Tf("wave_risk.agreed", "Agreed ({0}/{1})",
                            {std::to_string(votes), std::to_string(needed)});
        } else if (needed > 1) {
            actionText = Tf("wave_risk.accept_2", "Accept ({0}/{1})",
                            {std::to_string(votes), std::to_string(needed)});
        } else {
            actionText = T("wave_risk.accept", "Accept");
        }

        const float g1 = 1.12f * f.smallFont;
        const float g2 = 0.85f * f.smallFont;
        const float gRew = 0.85f * f.smallFont;
        const float gt = 0.92f * f.smallFont;
        const std::string keyStr = keyShort(f, KeyAction::WaveRisk);
        const bool showKey = !accepted && !selfVoted;
        const float capW =
            showKey ? (std::max(f.hud.textWidth(keyStr, gt * 1.04f) + 0.78f * gt, 1.48f * gt) + 10.0f * f.m) : 0.0f;
        const float ctaPadX = 14.0f * f.m;
        const float ctaContentW = capW + f.hud.textWidth(actionText, gt);
        const float ctaW = std::max(ctaContentW + ctaPadX * 2.0f, (needed > 1 ? 185.0f : 140.0f) * f.m);

        const float rewIcoH = std::round(15.0f * f.m);
        const float rewIcoW = f.ico.width("xp", rewIcoH) + 5.0f * f.m;
        const float infoLineW = f.hud.textWidth(rInfo, g2) + 16.0f * f.m + rewIcoW + f.hud.textWidth(rewLabel, gRew);
        const float leftW = std::max(f.hud.textWidth(line1, g1), infoLineW);
        const float medSize = std::round(46.0f * f.m);
        const float padX = 18.0f * f.m;
        const float sepGap = 24.0f * f.m;
        const float boxW = std::min(static_cast<float>(f.width) - 72.0f * f.m,
                                    padX * 2.0f + 6.0f * f.m + medSize + 14.0f * f.m + leftW + sepGap + ctaW);
        const float boxH = std::round((needed > 1 ? 86.0f : 78.0f) * f.m);
        const float bx = f.cx - 0.5f * boxW;
        const float by = top + 8.0f * f.m;

        // Soft pulsing outer glow (amber/gold when offered, emerald when accepted).
        const float glowA = accepted ? (0.14f + 0.06f * pulse) : (0.18f + 0.16f * pulse);
        const float glowB = accepted ? (0.07f + 0.03f * pulse) : (0.08f + 0.09f * pulse);
        f.hud.drawRoundedRectAA(Rectangle{bx - 6.0f * f.m, by - 6.0f * f.m, boxW + 12.0f * f.m, boxH + 12.0f * f.m},
                                0.20f, 0.0f, withAlpha(edge, glowB), BLANK);
        f.hud.drawRoundedRectAA(Rectangle{bx - 2.5f * f.m, by - 2.5f * f.m, boxW + 5.0f * f.m, boxH + 5.0f * f.m},
                                0.17f, 0.0f, withAlpha(edge, glowA), BLANK);

        // High-contrast tactical card with subtle top tint and crisp gold/emerald border.
        const float borderThickness = std::max(1.5f, (accepted ? 1.8f : (1.8f + 0.7f * pulse)) * f.m);
        const Color borderColor = accepted ? withAlpha(emerald, 0.88f)
                                           : withAlpha(goldLight, 0.78f + 0.22f * pulse);
        f.hud.drawRoundedRectAA(Rectangle{bx, by, boxW, boxH}, 0.14f, borderThickness,
                                Color{11, 15, 22, 236}, borderColor);
        // Subtle warm top tint inside card.
        DrawRectangleRec(Rectangle{bx + 5.0f * f.m, by + borderThickness, boxW - 10.0f * f.m, boxH * 0.44f},
                         withAlpha(edge, accepted ? 0.09f : (0.11f + 0.05f * pulse)));
        // Prominent left accent bar.
        DrawRectangleRec(Rectangle{bx + 1.0f, by + 5.0f * f.m, std::max(4.0f, 5.0f * f.m), boxH - 10.0f * f.m}, edge);

        // Left icon medallion.
        const float medX = bx + padX + 4.0f * f.m;
        const float medY = by + 0.5f * (boxH - medSize);
        f.hud.drawRoundedRectAA(Rectangle{medX, medY, medSize, medSize}, 0.24f, std::max(1.0f, 1.4f * f.m),
                                withAlpha(edge, accepted ? 0.18f : (0.16f + 0.09f * pulse)),
                                withAlpha(edge, 0.65f));
        const float icoH = std::round(28.0f * f.m);
        const char* iconName = accepted ? "check" : "warning";
        const float icoW = f.ico.width(iconName, icoH);
        f.ico.drawWithShadow(iconName, medX + 0.5f * (medSize - icoW), medY + 0.5f * (medSize - icoH),
                             icoH, accepted ? emerald : goldLight);

        // Title, risk info, and highlighted reward.
        const float tx = medX + medSize + 14.0f * f.m;
        const float textTop = by + (needed > 1 ? 15.0f : 13.0f) * f.m;
        f.hud.textOutline(line1, tx, textTop, g1, accepted ? emerald : goldLight);

        const float line2Y = textTop + g1 + 9.0f * f.m;
        f.hud.text(rInfo, tx, line2Y, g2, withAlpha(WHITE_COL, 0.92f));
        const float rewX = tx + f.hud.textWidth(rInfo, g2) + 12.0f * f.m;
        const float rewPillW = rewIcoW + f.hud.textWidth(rewLabel, gRew) + 14.0f * f.m;
        const float rewPillH = std::round(gRew + 8.0f * f.m);
        if (rewX + rewPillW < bx + boxW - padX - ctaW - 8.0f * f.m) {
            f.hud.drawRoundedRectAA(Rectangle{rewX, line2Y - 4.0f * f.m, rewPillW, rewPillH}, 0.30f,
                                    std::max(1.0f, f.m), withAlpha(gold, 0.15f), withAlpha(gold, 0.45f));
            f.ico.drawWithShadow("xp", rewX + 7.0f * f.m, line2Y - 4.0f * f.m + 0.5f * (rewPillH - rewIcoH),
                                 rewIcoH, goldLight);
            f.hud.text(rewLabel, rewX + 7.0f * f.m + rewIcoW, line2Y, gRew, goldLight);
        } else {
            f.hud.text("·  " + rewLabel, rewX - 4.0f * f.m, line2Y, gRew, goldLight);
        }

        // Right action box: prominent [H] button + co-op vote segments.
        const float ctaX = bx + boxW - padX - ctaW;
        const float ctaH = std::round((needed > 1 ? 42.0f : 44.0f) * f.m);
        const float ctaY = by + (needed > 1 ? 11.0f * f.m : 0.5f * (boxH - ctaH));
        const Color ctaBorder = (accepted || selfVoted) ? withAlpha(emerald, 0.80f)
                                                        : withAlpha(goldLight, 0.85f + 0.15f * pulse);
        const Color ctaFill = (accepted || selfVoted)
                                  ? withAlpha(emerald, 0.16f)
                                  : withAlpha(gold, 0.18f + 0.10f * pulse);
        f.hud.drawRoundedRectAA(Rectangle{ctaX, ctaY, ctaW, ctaH}, 0.22f, std::max(1.3f, 1.6f * f.m),
                                ctaFill, ctaBorder);

        const float contentX = ctaX + 0.5f * (ctaW - ctaContentW);
        if (showKey) {
            const float kw = std::max(f.hud.textWidth(keyStr, gt * 1.04f) + 0.78f * gt, 1.48f * gt);
            const float kh = std::round(1.34f * gt);
            const Rectangle kr{std::round(contentX), std::round(ctaY + 0.5f * (ctaH - kh)), std::round(kw), kh};
            f.hud.drawRoundedRectAA(kr, 0.28f, std::max(1.4f, 1.6f * f.m), Color{24, 19, 8, 240}, goldLight);
            const float ktw = f.hud.textWidth(keyStr, gt * 1.04f);
            f.hud.textNoShadow(keyStr, kr.x + 0.5f * (kr.width - ktw), kr.y + 0.12f * gt, gt * 1.04f, goldLight);
            f.hud.textOutline(actionText, contentX + capW, ctaY + 0.5f * (ctaH - gt), gt, WHITE_COL);
        } else {
            f.hud.textOutline(actionText, contentX, ctaY + 0.5f * (ctaH - gt), gt, emerald);
        }

        // Co-op vote segments (e.g. 0/2, 1/3, 2/4) neatly below the action box.
        if (needed > 1) {
            const float segGap = 5.0f * f.m;
            const float segH = std::round(8.0f * f.m);
            const float segY = ctaY + ctaH + 8.0f * f.m;
            const float segW = (ctaW - segGap * static_cast<float>(needed - 1)) / static_cast<float>(needed);
            for (int i = 0; i < needed; ++i) {
                const bool full = i < votes;
                const Rectangle sr{ctaX + static_cast<float>(i) * (segW + segGap), segY, segW, segH};
                const Color sFill = full ? (accepted ? emerald : gold) : Color{255, 255, 255, 26};
                const Color sEdge = full ? (accepted ? withAlpha(emerald, 0.95f) : goldLight) : Color{255, 255, 255, 70};
                f.hud.drawRoundedRectAA(sr, 0.45f, std::max(1.0f, f.m), sFill, sEdge);
            }
        }
        top = by + boxH + 8.0f * f.m;
    } else if (ws.phase == WavePhase::Combat && ws.riskActive != WaveRisk::None && !ps.dead) {
        std::string rName, rInfo, rRew, rShort;
        riskInfos(ws.riskActive, rName, rInfo, rRew, rShort);
        const std::string pillText = Tf("wave_risk.risk_active", "RISK ACTIVE: {0}  ·  {1}", {rName, rShort});
        const Color gold = Color{255, 196, 56, 255};
        const Color goldLight = Color{255, 224, 118, 255};
        const float pg = 0.86f * f.smallFont;
        const float psh = std::round(1.10f * pg);
        const float padX = 14.0f * f.m;
        const float pw = padX * 2.0f + 4.0f * f.m + f.ico.width("warning", psh) + 8.0f * f.m + f.hud.textWidth(pillText, pg);
        const float ph = std::round(30.0f * f.m);
        const float px = f.cx - 0.5f * pw;
        const float py = top + 4.0f * f.m;
        f.hud.drawRoundedRectAA(Rectangle{px, py, pw, ph}, 0.24f, std::max(1.2f, 1.3f * f.m),
                                Color{14, 18, 26, 222}, withAlpha(gold, 0.78f));
        DrawRectangleRec(Rectangle{px + 1.0f, py + 4.0f * f.m, std::max(3.0f, 3.5f * f.m), ph - 8.0f * f.m}, gold);
        float sx = px + padX + 3.0f * f.m;
        sx += f.ico.drawWithShadow("warning", sx, py + 0.5f * (ph - psh), psh, goldLight) + 8.0f * f.m;
        f.hud.textOutline(pillText, sx, py + 0.5f * (ph - pg), pg, goldLight);
        top = py + ph + 5.0f * f.m;
    }
}

// --- Wave Mode (compass, icons, countdown, and animated announcements) ---
std::string formatFortressRouteMask(std::uint8_t mask) {
    if ((mask & 0x0Fu) == 0x0Fu) {
        return T("fortress.routes_all", "All Fronts");
    }
    static constexpr const char* DIR_KEYS[4] = {
        "fortress.dir_north", "fortress.dir_east", "fortress.dir_south", "fortress.dir_west"};
    static constexpr const char* DIR_DEFS[4] = {"North", "East", "South", "West"};
    std::vector<std::string> names;
    for (int d = 0; d < 4; ++d) {
        if ((mask & static_cast<std::uint8_t>(1u << d)) != 0u) {
            names.push_back(T(DIR_KEYS[d], DIR_DEFS[d]));
        }
    }
    if (names.empty()) return T("fortress.routes_all", "All Fronts");
    if (names.size() == 1) return names[0];
    if (names.size() == 2) return names[0] + " & " + names[1];
    return names[0] + ", " + names[1] + " & " + names[2];
}

// --- Persistent Defendable Main Base + Sector Outposts HP Strip ---
void drawFortressSectorBasesHud(const HudFrame& f, float& top) {
    if (f.s.pvp.active || f.isRange || f.extras.scoreboardOpen) return;
    if (!f.extras.world || f.extras.world->scene() != Scene::Fortress) return;

    struct BaseCard {
        int id = -1; // FORTRESS_MAIN_BASE_ID or 0..3
        std::string name;
        float hp = 0.0f;
        float hpMax = 1.0f;
        bool hit = false;
        bool flawless = false;
        bool lost = false;
        bool isMain = false;
    };
    std::vector<BaseCard> cards;
    const float defMainHp = f.extras.values ? f.extras.values->fortress.mainBaseHpMax : 6000.0f;
    const float defSecHp = f.extras.values ? f.extras.values->fortress.baseHpMax : 4000.0f;

    if (f.s.fortress.mainBaseHpMax > 0.1f || f.s.fortress.mainBaseHp > 0.1f) {
        const float hp = f.s.fortress.mainBaseHp;
        const float hpMax = std::max(f.s.fortress.mainBaseHpMax, defMainHp);
        cards.push_back({FORTRESS_MAIN_BASE_ID, T("fortress.main_base_short", "MAIN BASE"), hp, hpMax,
                         f.s.fortress.mainBaseHitFlash, !f.s.fortress.baseDestroyed && !f.s.fortress.mainBaseDamagedWave,
                         hp <= 0.01f, true});
    }

    static constexpr const char* SHORT_KEYS[FORTRESS_SECTOR_COUNT] = {
        "fortress.base_short_north", "fortress.base_short_west", "fortress.base_short_east", "fortress.base_short_south"};
    static constexpr const char* SHORT_DEFS[FORTRESS_SECTOR_COUNT] = {
        "NORTH OUTPOST", "WEST OUTPOST", "EAST OUTPOST", "SOUTH OUTPOST"};
    for (int sid = 0; sid < FORTRESS_SECTOR_COUNT; ++sid) {
        const std::uint8_t bit = static_cast<std::uint8_t>(1u << sid);
        if ((f.s.fortress.sectorUnlockedMask & bit) == 0u) continue;
        const float hp = f.s.fortress.baseHp[static_cast<std::size_t>(sid)];
        const float hpMax = std::max(f.s.fortress.baseHpMax[static_cast<std::size_t>(sid)], defSecHp);
        const bool lost = (f.s.fortress.sectorLostMask & bit) != 0u || hp <= 0.01f;
        cards.push_back({sid, T(SHORT_KEYS[sid], SHORT_DEFS[sid]), hp, hpMax,
                         (f.s.fortress.baseHitFlashMask & bit) != 0u,
                         !lost && (f.s.fortress.baseDamagedWaveMask & bit) == 0u, lost, false});
    }
    if (cards.empty()) return;

    const float tNow = static_cast<float>(f.gameTime);
    const float cardW = std::round((cards.size() >= 5 ? 162.0f : 178.0f) * f.m);
    const float cardH = std::round(34.0f * f.m);
    const float gap = std::round(7.0f * f.m);
    const float totalW = static_cast<float>(cards.size()) * cardW + static_cast<float>(cards.size() - 1) * gap;
    const float x0 = f.cx - 0.5f * totalW;
    const float y0 = top + 2.0f * f.m;
    const float lblFs = std::max(10.0f, 0.66f * f.smallFont);
    const float tagFs = std::max(9.0f, 0.56f * f.smallFont);

    for (std::size_t idx = 0; idx < cards.size(); ++idx) {
        const BaseCard& bc = cards[idx];
        const float ratio = bc.hpMax > 0.1f ? std::clamp(bc.hp / bc.hpMax, 0.0f, 1.0f) : 0.0f;
        const int hpPct = static_cast<int>(std::lround(ratio * 100.0f));
        const float flash = bc.hit || (!bc.lost && ratio < 0.30f)
                                ? (0.45f + 0.55f * std::sin(tNow * 14.0f + static_cast<float>(bc.id)))
                                : 0.0f;

        Color barCol = bc.isMain ? Color{68, 238, 192, 255} : Color{68, 220, 255, 255};
        if (bc.lost || ratio < 0.30f) barCol = Color{255, 68, 56, 255};
        else if (ratio < 0.60f) barCol = Color{255, 192, 56, 255};

        const float cx = x0 + static_cast<float>(idx) * (cardW + gap);
        const Color bgCol = bc.lost ? Color{42, 12, 14, 232}
                                    : (bc.hit ? Color{48, 16, 18, 232}
                                              : (bc.isMain ? Color{12, 22, 26, 228} : Color{12, 17, 25, 218}));
        const Color borderCol = (bc.hit || bc.lost || ratio < 0.30f)
                                    ? withAlpha(Color{255, 68, 56, 255}, 0.55f + 0.45f * flash)
                                    : (bc.isMain ? withAlpha(Color{246, 196, 62, 255}, 0.72f) : withAlpha(barCol, 0.55f));
        f.hud.drawRoundedRectAA(Rectangle{cx, y0, cardW, cardH}, 0.18f, std::max(1.2f, 1.4f * f.m), bgCol, borderCol);
        DrawRectangleRec(Rectangle{cx + 1.0f, y0 + 3.0f * f.m, std::max(3.0f, 3.5f * f.m), cardH - 6.0f * f.m}, barCol);

        f.hud.textOutline(bc.name, cx + 9.0f * f.m, y0 + 4.0f * f.m, lblFs,
                          bc.lost ? barCol : (bc.isMain ? Color{255, 234, 152, 255} : WHITE_COL));

        const std::string pctStr =
            bc.lost ? (bc.isMain ? std::string(T("fortress.base_destroyed_tag", "DESTROYED"))
                                 : std::string(T("fortress.outpost_lost_tag", "LOST")))
                    : (std::to_string(hpPct) + "%");
        const float pctW = f.hud.textWidth(pctStr, lblFs);
        const float rx = cx + cardW - 7.0f * f.m - pctW;
        f.hud.textOutline(pctStr, rx, y0 + 4.0f * f.m, lblFs, barCol);

        if (bc.flawless) {
            const std::string tag = T("fortress.base_flawless_tag", "0 DMG");
            const float tw = f.hud.textWidth(tag, tagFs) + 8.0f * f.m;
            const float th = tagFs + 3.0f * f.m;
            const float tx = rx - tw - 5.0f * f.m;
            const float ty = y0 + 4.0f * f.m;
            const Color emerald{72, 232, 142, 255};
            f.hud.drawRoundedRectAA(Rectangle{tx, ty, tw, th}, 0.25f, 1.0f, Color{14, 44, 28, 232}, emerald);
            f.hud.textNoShadow(tag, tx + 4.0f * f.m, ty + 0.5f * (th - tagFs), tagFs, emerald);
        }

        const float bx = cx + 9.0f * f.m;
        const float bw = cardW - 16.0f * f.m;
        const float bh = std::max(4.0f, 6.0f * f.m);
        const float by = y0 + cardH - bh - 5.0f * f.m;
        DrawRectangleRec(Rectangle{bx, by, bw, bh}, Color{255, 255, 255, 34});
        if (ratio > 0.001f) {
            DrawRectangleRec(Rectangle{bx, by, bw * ratio, bh}, barCol);
        }
    }
    top = y0 + cardH + 6.0f * f.m;
}

void drawWaveStatus(const HudFrame& f) {
    const WaveState& ws = f.s.waves;
    if (ws.phase == WavePhase::Off) return;

    float top = f.margin;
    drawCompass(f, top);

    const bool isFortress = f.extras.world && f.extras.world->scene() == Scene::Fortress;
    const int victoryWave = f.extras.values ? std::max(f.extras.values->fortress.victoryWave, 1) : 20;

    // Wave and remaining enemies as a single line with icons (outlined for legibility against sky).
    const int rem = static_cast<int>(std::ceil(std::max(ws.remaining, 0.0f)));
    const bool evacMode = f.s.overdrive.evacActive;
    const bool overdriveBadge = f.s.overdrive.active && !evacMode;
    std::string title;
    Color titleColor = WHITE_COL;
    if (evacMode) {
        title = T("overdrive.evac_header", "EVACUATION");
        titleColor = f.s.overdrive.evacHolding ? Color{82, 245, 152, 255} : Color{255, 198, 62, 255};
    } else if (ws.paused) {
        title = ws.wave >= 1 ? (Tw("Wave ") + std::to_string(ws.wave) + Tw(" · Stopped")) : Tw("Waves stopped");
        titleColor = f.yellow;
    } else if (ws.phase == WavePhase::Prep) {
        title = isFortress ? T("fortress.prep_header", "Preparation · Wave 1 / 20") : std::string(Tw("Preparation"));
    } else if (ws.phase == WavePhase::Break) {
        if (isFortress && f.s.fortress.victoryChoiceActive) {
            title = T("fortress.victory_header", "VICTORY · WAVE 20 CLEARED");
            titleColor = Color{255, 214, 72, 255};
        } else {
            title = Tw("Wave ") + std::to_string(ws.wave) + Tw(" completed");
            titleColor = GREEN_COL;
        }
    } else {
        if (isFortress) {
            if (f.s.fortress.endlessMode || ws.wave > victoryWave) {
                title = Tf("fortress.wave_endless", "Wave {0} · ENDLESS", {std::to_string(ws.wave)});
                titleColor = Color{255, 206, 86, 255};
            } else if (ws.wave == victoryWave) {
                title = Tf("fortress.wave_finale", "Wave {0} / {1} · VEX FINALE",
                           {std::to_string(ws.wave), std::to_string(victoryWave)});
                titleColor = Color{255, 112, 82, 255};
            } else {
                title = Tf("fortress.wave_goal", "Wave {0} / {1}",
                           {std::to_string(ws.wave), std::to_string(victoryWave)});
            }
        } else {
            title = Tw("Wave ") + std::to_string(ws.wave);
        }
    }
    const float sh = std::round(0.82f * f.mediumFont);
    std::string extraText;
    const char* extraIcon = nullptr;
    if (evacMode) {
        const int eRem = static_cast<int>(std::ceil(std::max(f.s.overdrive.evacRemaining, 0.0f)));
        extraText = TextFormat("%d:%02d", eRem / 60, eRem % 60);
        extraIcon = "clock";
    } else if (ws.phase == WavePhase::Combat && !f.hc) {
        extraText = std::to_string(ws.left);
        extraIcon = "enemy_soldier";
    } else if (!ws.paused && (ws.phase == WavePhase::Prep || ws.phase == WavePhase::Break)) {
        extraText = TextFormat("%d:%02d", rem / 60, rem % 60);
        extraIcon = "clock";
    } else if (ws.paused) {
        int active = 0;
        for (const SoldierState& e : f.s.soldiers) active += (e.alive && !e.dummy) ? 1 : 0;
        if (active > 0) {
            extraText = std::to_string(active);
            extraIcon = "enemy_soldier";
        }
    }
    const std::string odBadgeText = T("overdrive.badge", "OVERDRIVE");
    const float odFont = std::max(11.0f, 0.72f * f.smallFont);
    const float odPadX = 8.0f * f.m;
    const float wBadge = overdriveBadge ? (14.0f * f.m + f.hud.textWidth(odBadgeText, odFont) + 2.0f * odPadX) : 0.0f;
    const float wTitle = f.hud.textWidth(title, f.mediumFont);
    const float wExtra =
        extraIcon ? 26.0f * f.m + f.ico.width(extraIcon, sh) + 7.0f * f.m + f.hud.textWidth(extraText, f.mediumFont)
                  : 0.0f;
    float x = f.cx - 0.5f * (f.ico.width("wave", sh) + 9.0f * f.m + wTitle + wBadge + wExtra);
    x += f.ico.drawWithShadow("wave", x, top + 0.5f * (f.mediumFont - sh), sh, titleColor) + 9.0f * f.m;
    f.hud.textOutline(title, x, top, f.mediumFont, titleColor);
    x += wTitle;
    if (overdriveBadge) {
        const float bw = f.hud.textWidth(odBadgeText, odFont) + 2.0f * odPadX;
        const float bh = std::round(odFont + 7.0f * f.m);
        const float bx = x + 14.0f * f.m;
        const float by = top + 0.5f * (f.mediumFont - bh);
        const Color hazYellow{255, 208, 28, 255};
        f.hud.drawRoundedRectAA(Rectangle{bx, by, bw, bh}, 0.24f, std::max(1.2f, 1.4f * f.m),
                                Color{14, 15, 18, 236}, hazYellow);
        f.hud.textNoShadow(odBadgeText, bx + odPadX, by + 0.5f * (bh - odFont), odFont, hazYellow);
        x = bx + bw;
    }
    if (extraIcon) {
        x += 26.0f * f.m;
        const Color zf = evacMode ? titleColor
                                  : (ws.phase == WavePhase::Combat ? Color{255, 125, 105, 255} : WHITE_COL);
        x += f.ico.drawWithShadow(extraIcon, x, top + 0.5f * (f.mediumFont - sh), sh, zf) + 7.0f * f.m;
        f.hud.textOutline(extraText, x, top, f.mediumFont, zf);
    }
    top += f.mediumFont + 4.0f * f.m;
    // Gate announcement: "Enemies at North Gate" (for 4 s when enemies spawn at another gate).
    if (ws.phase == WavePhase::Combat && ws.gate >= 0 && ws.sinceGate < 4.0f && ws.sinceWaveStart >= 3.5f) {
        const float alpha = smoothstep(ws.sinceGate / 0.2f) * (1.0f - smoothstep((ws.sinceGate - 3.3f) / 0.7f));
        const std::string msg = std::string(Tw("Enemies at ")) + Tw(gateName(ws.gate));
        f.hud.textOutline(msg, f.cx - 0.5f * f.hud.textWidth(msg, f.smallFont), top, f.smallFont,
                          withAlpha(Color{255, 150, 130, 255}, alpha));
        top += f.smallFont + 4.0f * f.m;
    } else if (ws.phase == WavePhase::Break && ws.remaining > 0.0f && ws.sinceWaveStart > 0.0f) {
        const std::string info = Tw("Ammo, armor and grenades refilled");
        f.hud.textOutline(info, f.cx - 0.5f * f.hud.textWidth(info, 0.9f * f.smallFont), top, 0.9f * f.smallFont,
                          withAlpha(WHITE_COL, 0.8f));
        top += f.smallFont + 4.0f * f.m;
    }
    // v4.0 Operation Fortress Wave Forecast + Prep/Break Action Strip ([B] SHOP + [F8] READY) + Sector Token Hint
    if (isFortress && (ws.phase == WavePhase::Break || ws.phase == WavePhase::Prep) &&
        !f.s.fortress.victoryChoiceActive && !f.s.pvp.active && !f.isRange && !f.s.player.dead) {
        // 1. Announced Attack Routes & Wave Threat Forecast pill (Point 1)
        if (f.s.fortress.nextWaveRouteMask != 0u) {
            const int nextW = ws.wave + 1;
            const std::string routesStr = formatFortressRouteMask(f.s.fortress.nextWaveRouteMask);
            std::string forecast = Tf("fortress.forecast_prefix", "WAVE {0}: {1}",
                                      {std::to_string(nextW), routesStr});
            if (f.s.fortress.nextWaveVex) {
                forecast += std::string("  ·  ") + T("fortress.forecast_vex", "COMMANDER VEX FINALE");
            }
            if (f.s.fortress.nextWaveBomberCount > 0) {
                forecast += std::string("  ·  ") +
                            Tf("fortress.forecast_bombers", "{0} Bombers",
                               {std::to_string(f.s.fortress.nextWaveBomberCount)});
            }
            if (f.s.fortress.nextWaveBossCount > 0) {
                forecast += std::string("  ·  ") +
                            Tf("fortress.forecast_bosses", "{0} Heavy Bosses",
                               {std::to_string(f.s.fortress.nextWaveBossCount)});
            }
            if (f.s.fortress.nextWaveEnemyCount > 0) {
                forecast += std::string("  ·  ") +
                            Tf("fortress.forecast_hostiles", "{0} Hostiles",
                               {std::to_string(f.s.fortress.nextWaveEnemyCount)});
            }
            const float fg = 0.86f * f.smallFont;
            const float icoH = std::round(1.08f * fg);
            const float padX = 14.0f * f.m;
            const float pw = std::min(static_cast<float>(f.width) - 48.0f * f.m,
                                      padX * 2.0f + f.ico.width("gate", icoH) + 8.0f * f.m + f.hud.textWidth(forecast, fg));
            const float ph = std::round(28.0f * f.m);
            const float px = f.cx - 0.5f * pw;
            const float py = top + 2.0f * f.m;
            const Color accent = f.s.fortress.nextWaveVex ? Color{255, 86, 66, 255} : Color{255, 192, 68, 255};
            f.hud.drawRoundedRectAA(Rectangle{px, py, pw, ph}, 0.24f, std::max(1.2f, 1.4f * f.m),
                                    Color{14, 18, 26, 232}, withAlpha(accent, 0.86f));
            DrawRectangleRec(Rectangle{px + 1.0f, py + 4.0f * f.m, std::max(3.0f, 3.5f * f.m), ph - 8.0f * f.m}, accent);
            float fx0 = px + padX;
            fx0 += f.ico.drawWithShadow("gate", fx0, py + 0.5f * (ph - icoH), icoH, accent) + 8.0f * f.m;
            f.hud.textOutline(forecast, fx0, py + 0.5f * (ph - fg), fg, Color{255, 236, 192, 255});
            top = py + ph + 5.0f * f.m;
        }

        // 2. Player-chosen Sector Unlock Token prompt (Point 2)
        if (f.s.fortress.sectorUnlockTokens > 0) {
            const std::string tokMsg = Tf("fortress.token_ready_hud",
                                          "SECTOR UNLOCK READY (×{0})  ·  Open any Gate [E] or Base HQ [B]",
                                          {std::to_string(f.s.fortress.sectorUnlockTokens)});
            const float tg = 0.80f * f.smallFont;
            const float padX = 12.0f * f.m;
            const float tw = padX * 2.0f + f.hud.textWidth(tokMsg, tg);
            const float th = std::round(24.0f * f.m);
            const float tx = f.cx - 0.5f * tw;
            const float ty = top + 1.0f * f.m;
            const Color emerald{72, 236, 146, 255};
            f.hud.drawRoundedRectAA(Rectangle{tx, ty, tw, th}, 0.25f, std::max(1.1f, 1.3f * f.m),
                                    Color{12, 34, 24, 232}, withAlpha(emerald, 0.90f));
            f.hud.textOutline(tokMsg, tx + padX, ty + 0.5f * (th - tg), tg, emerald);
            top = ty + th + 5.0f * f.m;
        }

        const std::string shopKey = f.extras.sandbox ? std::string("N") : keyShort(f, KeyAction::Workbench);
        const std::string shopLbl = Tf("fortress.hud_open_shop", "OPEN SHOP  ·  ${0}",
                                       {formatCommaInt(f.s.player.fortress.cash)});
        int readyCount = 0;
        int totalPlayers = 1;
        if (f.extras.coopActive && !f.extras.onlineSolo) {
            totalPlayers = 1 + static_cast<int>(f.s.teammates.size());
            for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                if ((f.s.fortress.breakReadyMask & static_cast<std::uint16_t>(1u << p)) != 0u) ++readyCount;
            }
        } else {
            readyCount = f.s.player.fortress.breakReady ? 1 : 0;
        }
        const int needed = (f.extras.coopActive && !f.extras.onlineSolo) ? (std::max(totalPlayers, 1) / 2 + 1) : 1;
        const bool selfReady = f.s.player.fortress.breakReady;
        const bool skipping = readyCount >= needed && ws.remaining <= 3.2f;
        const std::string readyKey = "F8";
        const std::string readyLbl =
            skipping
                ? Tf("fortress.hud_ready_starting", "STARTING IN {0}s",
                     {std::to_string(std::max(1, static_cast<int>(std::ceil(ws.remaining))))})
                : (selfReady ? Tf("fortress.hud_ready_done", "READY ({0}/{1})",
                                  {std::to_string(readyCount), std::to_string(needed)})
                             : Tf("fortress.hud_ready_prompt", "READY ({0}/{1})",
                                  {std::to_string(readyCount), std::to_string(needed)}));

        const float g = 0.84f * f.smallFont;
        const float pillH = std::round(30.0f * f.m);
        const float padX = 12.0f * f.m;
        const float kShopW = keycapWidth(f, shopKey, g);
        const float kReadyW = keycapWidth(f, readyKey, g);
        const float shopPillW = padX * 2.0f + kShopW + 8.0f * f.m + f.hud.textWidth(shopLbl, g);
        const float readyPillW = padX * 2.0f + kReadyW + 8.0f * f.m + f.hud.textWidth(readyLbl, g);
        const float stripGap = 12.0f * f.m;
        const float totalW = shopPillW + stripGap + readyPillW;
        const float sx = f.cx - 0.5f * totalW;
        const float sy = top + 3.0f * f.m;

        const Color emerald{72, 232, 142, 255};
        const Color gold{255, 206, 72, 255};

        // Shop pill
        f.hud.drawRoundedRectAA(Rectangle{sx, sy, shopPillW, pillH}, 0.24f, std::max(1.2f, 1.4f * f.m),
                                Color{12, 20, 26, 224}, withAlpha(emerald, 0.85f));
        float cx0 = sx + padX;
        cx0 += drawKeycap(f, shopKey, cx0, sy + 0.5f * (pillH - 1.24f * g), g, 0.98f) + 8.0f * f.m;
        f.hud.textOutline(shopLbl, cx0, sy + 0.5f * (pillH - g), g, emerald);

        // Ready [F8] pill
        const float rx0 = sx + shopPillW + stripGap;
        const Color rCol = (selfReady || skipping) ? emerald : gold;
        f.hud.drawRoundedRectAA(Rectangle{rx0, sy, readyPillW, pillH}, 0.24f, std::max(1.2f, 1.4f * f.m),
                                (selfReady || skipping) ? Color{14, 34, 24, 232} : Color{16, 18, 26, 224},
                                withAlpha(rCol, 0.88f));
        float cx1 = rx0 + padX;
        cx1 += drawKeycap(f, readyKey, cx1, sy + 0.5f * (pillH - 1.24f * g), g, 0.98f) + 8.0f * f.m;
        f.hud.textOutline(readyLbl, cx1, sy + 0.5f * (pillH - g), g, rCol);

        top = sy + pillH + 6.0f * f.m;
    }
    drawFortressSectorBasesHud(f, top);
    drawWaveRisk(f, top);
    f.hud.occupyTopUntil(top);
}

// --- Transient wave banners (drawn after top status & boss bars so they never collide) ---
void drawWaveAnnouncements(const HudFrame& f) {
    const WaveState& ws = f.s.waves;
    if (ws.phase == WavePhase::Off) return;
    const int rem = static_cast<int>(std::ceil(std::max(ws.remaining, 0.0f)));
    const float maxBottom = f.cy - 68.0f * f.m;

    const bool odBannerShowing =
        (f.extras.overdriveEngagedKind == 1 && f.extras.overdriveEngagedSince >= 1.0f &&
         f.extras.overdriveEngagedSince < 5.2f) ||
        (f.extras.overdriveEngagedKind >= 2 && f.extras.overdriveEngagedSince >= 0.0f &&
         f.extras.overdriveEngagedSince < 3.4f);

    // Large announcement at wave start: title pops in, accent line grows underneath.
    // In a Commander VEX boss wave, Overdrive banner, or Evacuation, suppress the generic wave banner.
    if (!f.s.overdrive.evacActive && !odBannerShowing &&
        ws.phase == WavePhase::Combat && ws.sinceWaveStart < 3.6f && !f.s.vex.active) {
        const float t = ws.sinceWaveStart;
        const float alpha = smoothstep(t / 0.18f) * (1.0f - smoothstep((t - 2.9f) / 0.7f));
        const float pop = 1.0f + 0.9f * (1.0f - smoothstep(t / 0.28f));
        const std::string big1 = Tw("WAVE ") + std::to_string(ws.wave);
        const float baseG = 1.35f * f.largeFont;
        const float g = baseG * pop;
        const float y = std::max(f.hud.topOccupiedUntil() + 10.0f * f.m, 0.22f * static_cast<float>(f.height));
        const float blockBottom = y + baseG + 20.0f * f.m + f.mediumFont;
        if (blockBottom <= maxBottom) {
            f.hud.textOutline(big1, f.cx - 0.5f * f.hud.textWidth(big1, g), y - 0.5f * (g - baseG), g,
                              withAlpha(WHITE_COL, alpha));
            const float lineW = 0.5f * f.hud.textWidth(big1, baseG) * smoothstep((t - 0.1f) / 0.45f);
            const float sy = y + baseG + 4.0f * f.m;
            DrawRectangleRec(Rectangle{f.cx - lineW, sy, 2.0f * lineW, std::max(3.0f, 5.0f * f.m)}, withAlpha(f.accent, alpha));
            std::string line = std::string(Tw("The ")) + Tw(ENEMY_FACTION) + Tw(" attacks");
            const bool isFtBanner = f.extras.world && f.extras.world->scene() == Scene::Fortress;
            if (isFtBanner && f.s.fortress.activeRouteMask != 0u) {
                line += std::string("  ·  ") + formatFortressRouteMask(f.s.fortress.activeRouteMask);
            } else if (ws.gate >= 0) {
                line += std::string("  ·  ") + Tw(gateName(ws.gate));
            }
            const float zalpha = alpha * smoothstep((t - 0.35f) / 0.3f);
            f.hud.textOutline(line, f.cx - 0.5f * f.hud.textWidth(line, f.mediumFont), sy + 16.0f * f.m, f.mediumFont,
                              withAlpha(WHITE_COL, zalpha));
            f.hud.occupyTopUntil(blockBottom + 8.0f * f.m);
        }
    }
    // Countdown before next wave: last 5 seconds large in the center, each number pops in.
    if (!f.s.overdrive.evacActive && !odBannerShowing && !ws.paused &&
        (ws.phase == WavePhase::Prep || ws.phase == WavePhase::Break) && ws.remaining > 0.0f &&
        ws.remaining <= 5.0f && !f.s.player.dead) {
        const float frac = static_cast<float>(rem) - ws.remaining; // 0 right after number changes, grows to 1
        const float pop = 1.0f + 0.55f * (1.0f - smoothstep(frac / 0.22f));
        const float alpha = 1.0f - 0.55f * smoothstep((frac - 0.55f) / 0.45f);
        const std::string num = std::to_string(rem);
        const float baseG = 1.9f * f.largeFont;
        const float g = baseG * pop;
        const float y = std::max(f.hud.topOccupiedUntil() + 10.0f * f.m, 0.20f * static_cast<float>(f.height));
        const float blockBottom = y + f.mediumFont + 6.0f * f.m + baseG;
        if (blockBottom <= maxBottom + 40.0f * f.m) {
            const std::string head = Tw("Wave ") + std::to_string(ws.wave + 1) + Tw(" in");
            f.hud.textOutline(head, f.cx - 0.5f * f.hud.textWidth(head, f.mediumFont), y, f.mediumFont, withAlpha(WHITE_COL, 0.9f));
            f.hud.textOutline(num, f.cx - 0.5f * f.hud.textWidth(num, g),
                              y + f.mediumFont + 6.0f * f.m - 0.5f * (g - baseG), g,
                              withAlpha(rem <= 3 ? f.yellow : WHITE_COL, alpha));
            f.hud.occupyTopUntil(blockBottom + 8.0f * f.m);
        }
    }
    // Checkpoint every 5 waves.
    if (ws.sinceCheckpoint < 4.0f) {
        const float alpha = smoothstep(ws.sinceCheckpoint / 0.3f) * (1.0f - smoothstep((ws.sinceCheckpoint - 3.3f) / 0.7f));
        const float pop = 1.0f + 0.4f * (1.0f - smoothstep(ws.sinceCheckpoint / 0.2f));
        const std::string big1 = Tw("Checkpoint reached!");
        const std::string line = "+" + std::to_string(ws.checkpointXp) + Tw(" Bonus XP");
        const float g = f.largeFont * pop;
        const float y = std::max(f.hud.topOccupiedUntil() + 10.0f * f.m, 0.26f * static_cast<float>(f.height));
        const float blockBottom = y + f.largeFont + 6.0f * f.m + f.mediumFont;
        if (blockBottom <= maxBottom) {
            f.hud.textOutline(big1, f.cx - 0.5f * f.hud.textWidth(big1, g), y - 0.5f * (g - f.largeFont), g,
                              withAlpha(f.yellow, alpha));
            f.hud.textOutline(line, f.cx - 0.5f * f.hud.textWidth(line, f.mediumFont), y + f.largeFont + 6.0f * f.m, f.mediumFont,
                              withAlpha(f.yellow, alpha));
            f.hud.occupyTopUntil(blockBottom + 8.0f * f.m);
        }
    }
}

// --- Score top-right: Cash ($), XP, kills, headshots as icon with number (only Cash shown in hardcore) ---
void drawScore(const HudFrame& f) {
    const bool isFortress = f.extras.world && f.extras.world->scene() == Scene::Fortress;
    const bool showCash = isFortress && !f.isRange && !f.s.pvp.active && f.s.waves.phase != WavePhase::Off;
    if (f.hc && !showCash) return;

    const HudState& ds = f.s.hud;
    const float sh = std::round(1.05f * f.smallFont);
    float x = static_cast<float>(f.width) - f.margin;
    auto entry = [&](const char* name, const std::string& val, Color color) {
        x -= f.hud.textWidth(val, f.smallFont);
        f.hud.text(val, x, f.margin, f.smallFont, color);
        x -= f.ico.width(name, sh) + 6.0f * f.m;
        f.ico.drawWithShadow(name, x, f.margin + 0.5f * (f.smallFont - sh), sh, color);
        x -= 22.0f * f.m;
    };
    if (!f.hc) {
        if (f.extras.coopActive) {
            if (f.extras.allUnlocked) {
                const std::string clear = Tw("All clear");
                x -= f.hud.textWidth(clear, 0.85f * f.smallFont);
                f.hud.text(clear, x, f.margin + 0.08f * f.smallFont, 0.85f * f.smallFont, f.yellow);
                x -= 22.0f * f.m;
            }
            entry("ping", std::to_string(f.extras.pingMs) + " ms", withAlpha(WHITE_COL, 0.8f));
        }
        entry("headshot", std::to_string(ds.headshots), f.yellow);
        entry("kill", std::to_string(ds.kills), WHITE_COL);
        entry("xp", std::to_string(ds.xpTotal), Color{150, 205, 255, 255});
    }
    if (showCash) {
        const Color emerald{72, 238, 144, 255};
        const std::string cashTxt = "$" + formatCommaInt(f.s.player.fortress.cash);
        const float cg = 1.06f * f.smallFont;
        const float tw = f.hud.textWidth(cashTxt, cg);
        const float padX = 10.0f * f.m;
        const float pillW = tw + 2.0f * padX;
        const float pillH = std::round(cg + 8.0f * f.m);
        x -= pillW;
        const float py = f.margin - 4.0f * f.m;
        f.hud.drawRoundedRectAA(Rectangle{x, py, pillW, pillH}, 0.28f, std::max(1.1f, 1.3f * f.m),
                                Color{10, 28, 18, 212}, withAlpha(emerald, 0.85f));
        f.hud.textOutline(cashTxt, x + padX, py + 0.5f * (pillH - cg), cg, emerald);
    }
    f.hud.occupyTopRightUntil(f.margin + f.smallFont + 18.0f * f.m);
}

// --- Kill feed top-right (icons instead of text): weapon, headshot, wallbang, enemy ---
void drawKillFeed(const HudFrame& f) {
    if (f.e && !f.e->killFeedEnabled) return;

    float y = std::max(f.margin + f.smallFont + 16.0f * f.m, f.hud.topRightUntil());
    const float right = static_cast<float>(f.width) - f.margin;
    const float rh = std::round(1.5f * f.smallFont);  // row height
    const float wh = std::round(0.92f * f.smallFont); // weapons are wide: slightly shorter
    const float ih = std::round(1.08f * f.smallFont);
    // Keep kill feed cleanly above the mid-right killstreak stack so they never collide.
    const float maxKillFeedY = std::max(y + rh, 0.38f * static_cast<float>(f.height) - 18.0f * f.m);
    for (const KillFeedEntry& k : f.s.hud.killFeed) {
        if (y + rh > maxKillFeedY) break;
        const float fadeIn = smoothstep(k.age / 0.12f);
        const float alpha = fadeIn * (1.0f - smoothstep((k.age - 4.4f) / 0.6f));
        if (alpha <= 0.01f) continue;

        if (k.source == KillSource::DuelRoast) {
            const char* roastKeys[6] = {
                "killfeed.duel_roast_0", "killfeed.duel_roast_1", "killfeed.duel_roast_2",
                "killfeed.duel_roast_3", "killfeed.duel_roast_4", "killfeed.duel_roast_5",
            };
            const char* roastDefaults[6] = {
                "{0} provided moral support",
                "{0} supervised from a safe distance",
                "{0} forgot to take off the safety",
                "{0} brought a clipboard to a gunfight",
                "{0} donated all points to charity",
                "{0} is pacing themselves for next wave",
            };
            const int rIdx = std::clamp(k.weapon, 0, 5);
            const std::string who = !k.victimName.empty() ? k.victimName : std::string(T("killfeed.you", "You"));
            const std::string text = Tf(roastKeys[rIdx], roastDefaults[rIdx], {who});
            const std::string roastTag = T("killfeed.duel_roast_tag", "0 PTS");
            const Color roastAmber{255, 198, 64, 255};
            const float tagG = std::max(11.0f, std::round(0.68f * f.smallFont));
            const float tagW = f.hud.textWidth(roastTag, tagG) + 10.0f * f.m;
            const float rowG = 0.88f * f.smallFont;
            const float total = f.ico.width("trophy_cup", ih) + 7.0f * f.m + f.hud.textWidth(text, rowG) + 8.0f * f.m + tagW;
            float x = right - total + (1.0f - fadeIn) * 40.0f * f.m;
            DrawRectangleRec(Rectangle{x - 10.0f * f.m, y, total + 20.0f * f.m, rh},
                             withAlpha(Color{32, 22, 10, 186}, alpha));
            DrawRectangleRec(Rectangle{x - 10.0f * f.m, y, std::max(2.5f, 3.5f * f.m), rh},
                             withAlpha(roastAmber, 0.95f * alpha));
            x += f.ico.draw("trophy_cup", x, y + 0.5f * (rh - ih), ih, withAlpha(roastAmber, alpha)) + 7.0f * f.m;
            f.hud.text(text, x, y + 0.5f * (rh - rowG), rowG, withAlpha(Color{252, 232, 178, 255}, alpha));
            x += f.hud.textWidth(text, rowG) + 8.0f * f.m;
            const float pillH = tagG + 4.0f * f.m;
            const float pillY = y + 0.5f * (rh - pillH);
            DrawRectangleRec(Rectangle{x, pillY, tagW, pillH}, withAlpha(roastAmber, 0.22f * alpha));
            DrawRectangleLinesEx(Rectangle{x, pillY, tagW, pillH}, 1.0f, withAlpha(roastAmber, 0.88f * alpha));
            f.hud.text(roastTag, x + 5.0f * f.m, pillY + 2.0f * f.m, tagG, withAlpha(roastAmber, alpha));
            y += rh + 6.0f * f.m;
            continue;
        }

        if (k.source == KillSource::PlayerDowned) {
            const DownedFeedInfo info = describeDownedCause(k);
            const DownedCause cause = static_cast<DownedCause>(k.weapon);
            const std::string victim = !k.victimName.empty()
                                           ? k.victimName
                                           : (!f.extras.ownName.empty() ? f.extras.ownName
                                                                        : std::string(T("killfeed.you", "You")));
            const std::string statusTag = cause == DownedCause::BledOut
                                              ? std::string(T("killfeed.bled_out_tag", "BLED OUT"))
                                              : (k.headshot ? std::string(T("killfeed.eliminated_tag", "KILLED"))
                                                            : std::string(T("killfeed.downed_tag", "DOWNED")));
            const Color statusCol = (cause == DownedCause::BledOut || k.headshot) ? RED_COL : Color{255, 168, 66, 255};
            const float tagG = std::max(11.0f, std::round(0.68f * f.smallFont));
            const float tagW = f.hud.textWidth(statusTag, tagG) + 10.0f * f.m;
            const float causeG = std::max(12.0f, std::round(0.84f * f.smallFont));
            const float gap = 7.0f * f.m;
            const std::string attackerName = info.hasEnemy ? std::string(enemyName(k.enemy, false)) : std::string();
            const bool isWideIcon = std::string(info.causeIcon).rfind("weapon_", 0) == 0;
            const float ch = isWideIcon ? wh : ih;

            float total = 0.0f;
            if (info.hasEnemy) {
                total += f.ico.width(enemyIcon(k.enemy, false), ih) + 5.0f * f.m +
                         f.hud.textWidth(attackerName, f.smallFont) + gap;
            }
            total += f.ico.width(info.causeIcon, ch) + (info.causeLabel.empty() ? gap : 5.0f * f.m);
            if (!info.causeLabel.empty()) {
                total += f.hud.textWidth(info.causeLabel, causeG) + gap + 3.0f * f.m;
            }
            total += f.hud.textWidth(victim, f.smallFont) + 7.0f * f.m + tagW;

            float x = right - total + (1.0f - fadeIn) * 40.0f * f.m;
            DrawRectangleRec(Rectangle{x - 10.0f * f.m, y, total + 20.0f * f.m, rh},
                             withAlpha(Color{42, 14, 16, 178}, alpha));
            DrawRectangleRec(Rectangle{x - 10.0f * f.m, y, std::max(2.5f, 3.5f * f.m), rh},
                             withAlpha(statusCol, 0.95f * alpha));

            const float ty = y + 0.5f * (rh - f.smallFont);
            if (info.hasEnemy) {
                const Color ec = withAlpha(info.accent, alpha);
                x += f.ico.draw(enemyIcon(k.enemy, false), x, y + 0.5f * (rh - ih), ih, ec) + 5.0f * f.m;
                f.hud.text(attackerName, x, ty, f.smallFont, ec);
                x += f.hud.textWidth(attackerName, f.smallFont) + gap;
            }
            const Color ic = withAlpha(info.hasEnemy ? Color{240, 224, 214, 255} : info.accent, alpha);
            x += f.ico.draw(info.causeIcon, x, y + 0.5f * (rh - ch), ch, ic) +
                 (info.causeLabel.empty() ? gap : 5.0f * f.m);
            if (!info.causeLabel.empty()) {
                f.hud.text(info.causeLabel, x, y + 0.5f * (rh - causeG), causeG, ic);
                x += f.hud.textWidth(info.causeLabel, causeG) + gap + 3.0f * f.m;
            }
            f.hud.text(victim, x, ty, f.smallFont, withAlpha(Color{135, 224, 255, 255}, alpha));
            x += f.hud.textWidth(victim, f.smallFont) + 7.0f * f.m;

            const float pillH = tagG + 4.0f * f.m;
            const float pillY = y + 0.5f * (rh - pillH);
            DrawRectangleRec(Rectangle{x, pillY, tagW, pillH}, withAlpha(statusCol, 0.24f * alpha));
            DrawRectangleLinesEx(Rectangle{x, pillY, tagW, pillH}, 1.0f, withAlpha(statusCol, 0.88f * alpha));
            f.hud.text(statusTag, x + 5.0f * f.m, pillY + 2.0f * f.m, tagG, withAlpha(statusCol, alpha));
            y += rh + 6.0f * f.m;
            continue;
        }

        const std::string player =
            k.playerName.empty()
                ? std::string()
                : (k.assistName.empty() ? (k.playerName + "  ") : (k.playerName + " + " + k.assistName + "  "));
        const bool isPvpKill = !k.victimName.empty();
        const std::string enemy = isPvpKill ? k.victimName : enemyName(k.enemy, k.dummy);
        const bool isBoss = !isPvpKill && !k.dummy && isBossEnemy(k.enemy);
        const std::string bossTag = isBoss ? T("bosses.boss", "BOSS") : std::string();
        const float bossTagG = std::max(11.0f, std::round(0.68f * f.smallFont));
        const float bossTagW = isBoss ? (f.hud.textWidth(bossTag, bossTagG) + 10.0f * f.m) : 0.0f;
        const char* src = sourceIcon(k);
        const bool isWeapon = k.source == KillSource::Weapon;
        const float qh = isWeapon ? wh : ih;
        const float gap = 9.0f * f.m;
        float total = (player.empty() ? 0.0f : f.hud.textWidth(player, f.smallFont)) + f.ico.width(src, qh) + gap;
        if (k.headshot) total += ih + gap;
        if (k.wallbang) total += ih + gap;
        if (isBoss) total += bossTagW + 6.0f * f.m;
        total += (isPvpKill ? 0.0f : (f.ico.width(enemyIcon(k.enemy, k.dummy), ih) + 6.0f * f.m)) +
                 f.hud.textWidth(enemy, f.smallFont);
        const Color bossAccent = isPvpKill ? RED_COL : enemyAccentColor(k.enemy);
        float x = right - total + (1.0f - fadeIn) * 40.0f * f.m;
        DrawRectangleRec(Rectangle{x - 10.0f * f.m, y, total + 20.0f * f.m, rh},
                         withAlpha(isBoss ? Color{18, 16, 22, 175} : Color{10, 14, 19, 135}, alpha));
        DrawRectangleRec(Rectangle{x - 10.0f * f.m, y, std::max(2.0f, (isBoss ? 3.5f : 3.0f) * f.m), rh},
                         withAlpha(k.headshot ? f.yellow : (isBoss ? bossAccent : WHITE_COL), 0.9f * alpha));
        const float ty = y + 0.5f * (rh - f.smallFont);
        if (!player.empty()) {
            f.hud.text(player, x, ty, f.smallFont, withAlpha(Color{110, 215, 255, 255}, alpha));
            x += f.hud.textWidth(player, f.smallFont);
        }
        x += f.ico.draw(src, x, y + 0.5f * (rh - qh), qh, withAlpha(WHITE_COL, alpha)) + gap;
        if (k.headshot) x += f.ico.draw("headshot", x, y + 0.5f * (rh - ih), ih, withAlpha(f.yellow, alpha)) + gap;
        if (k.wallbang) x += f.ico.draw("wallbang", x, y + 0.5f * (rh - ih), ih, withAlpha(ARMOR_COL, alpha)) + gap;
        const Color gf = withAlpha(bossAccent, alpha);
        if (isBoss) {
            const float pillH = bossTagG + 4.0f * f.m;
            const float pillY = y + 0.5f * (rh - pillH);
            DrawRectangleRec(Rectangle{x, pillY, bossTagW, pillH}, withAlpha(bossAccent, 0.22f * alpha));
            DrawRectangleLinesEx(Rectangle{x, pillY, bossTagW, pillH}, 1.0f, withAlpha(bossAccent, 0.85f * alpha));
            f.hud.text(bossTag, x + 5.0f * f.m, pillY + 2.0f * f.m, bossTagG, gf);
            x += bossTagW + 6.0f * f.m;
        }
        if (!isPvpKill) x += f.ico.draw(enemyIcon(k.enemy, k.dummy), x, y + 0.5f * (rh - ih), ih, gf) + 6.0f * f.m;
        f.hud.text(enemy, x, ty, f.smallFont, gf);
        y += rh + 6.0f * f.m;
    }
    f.hud.occupyTopRightUntil(y);
}

// --- Control hints: one line at the right moment, only in early rounds ---
void drawControlHints(const HudFrame& f) {
    const PlayerState& ps = f.s.player;
    const WaveState& ws = f.s.waves;
    const WeaponState& w = f.s.weapon;
    if (!f.extras.hints || ps.dead || f.extras.scoreboardOpen || ps.mortarAiming || ps.ksJuggernaut.suitActive) return;

    struct Hint {
        std::string key, text;
    };
    std::vector<Hint> list;
    float alpha = 1.0f;
    const bool waves = ws.phase != WavePhase::Off;
    if (waves && ps.armorMax > 0.0f && ps.armor < ps.armorMax - 0.5f && ps.sparePlates > 0 && ps.plateRatio <= 0.0f &&
        ws.phase == WavePhase::Combat) {
        list.push_back({keyShort(f, KeyAction::Plate), Tw("Insert plate (hold: multiple)")});
    } else if (ws.phase == WavePhase::Prep && ws.remaining > 5.0f) {
        const bool isFortressPrep = f.extras.world && f.extras.world->scene() == Scene::Fortress && !f.extras.sandbox;
        list.push_back({keyShort(f, KeyAction::Workbench),
                        isFortressPrep ? T("fortress.sandbox_shop_hint", "Shop") : Tw("Workbench")});
        list.push_back({keyShort(f, KeyAction::Scoreboard), Tw("Overview")});
        list.push_back({"Esc", Tw("Pause")});
    } else if (ws.phase == WavePhase::Combat && ws.wave == 1 && ws.sinceWaveStart > 4.0f && ws.sinceWaveStart < 16.0f) {
        alpha = smoothstep((ws.sinceWaveStart - 4.0f) / 0.5f) * (1.0f - smoothstep((ws.sinceWaveStart - 14.5f) / 1.5f));
        const char* lethalText = Tw("Frag Grenade");
        switch (static_cast<LethalKind>(std::clamp(static_cast<int>(ps.lethalKind), 0, LETHAL_COUNT - 1))) {
        case LethalKind::Molotov: lethalText = Tw("Molotov"); break;
        case LethalKind::C4: lethalText = Tw("C4 Charge"); break;
        case LethalKind::Claymore: lethalText = Tw("Claymore Mine"); break;
        case LethalKind::ThrowingKnife: lethalText = T("equipment.throwing_knife_long", "Throwing Knife"); break;
        case LethalKind::Frag: break;
        }
        const char* tactText = Tw("Flashbang");
        switch (tacticalFromGrenadeKind(ps.tacticalKind)) {
        case TacticalKind::Smoke: tactText = Tw("Smoke Grenade"); break;
        case TacticalKind::Stim: tactText = Tw("Stim Shot"); break;
        case TacticalKind::Emp: tactText = T("equipment.emp_grenade", "EMP Grenade"); break;
        case TacticalKind::Cryo: tactText = T("equipment.cryo_grenade", "Cryo Grenade"); break;
        case TacticalKind::Flash: break;
        }
        list.push_back({keyShort(f, KeyAction::Grenade), lethalText});
        list.push_back({keyShort(f, KeyAction::Tactical), tactText});
        list.push_back({keyShort(f, KeyAction::Knife), Tw("Knife")});
    } else if (ws.phase == WavePhase::Combat && ws.wave == 2 && ws.sinceWaveStart > 4.0f && ws.sinceWaveStart < 14.0f &&
               (f.weapon.fireModes || w.underbarrelKind != 0)) {
        alpha = smoothstep((ws.sinceWaveStart - 4.0f) / 0.5f) * (1.0f - smoothstep((ws.sinceWaveStart - 12.5f) / 1.5f));
        if (f.weapon.fireModes) list.push_back({keyShort(f, KeyAction::FireMode), Tw("Fire Mode")});
        if (w.underbarrelKind != 0) list.push_back({keyShort(f, KeyAction::Underbarrel), Tw("Underbarrel Weapon")});
        list.push_back({keyShort(f, KeyAction::Inspect), Tw("Inspect Weapon")});
    } else if (!waves && !f.s.pvp.active && f.gameTime < 10.0) {
        alpha = 1.0f - smoothstep(static_cast<float>(f.gameTime - 8.5) / 1.5f);
        list.push_back({keyShort(f, KeyAction::Workbench), Tw("Workbench")});
        if (f.isRange) list.push_back({"", Tw("Right: targets (10 to 150 m)  ·  Center: dummies  ·  Left: rest and walls")});
    }
    if (list.empty() || alpha <= 0.01f) return;

    const float g = 0.92f * f.smallFont;
    float total = 0.0f;
    for (const Hint& h : list) {
        total += (h.key.empty() ? 0.0f : keycapWidth(f, h.key, g) + 8.0f * f.m) + f.hud.textWidth(h.text, g) +
                 26.0f * f.m;
    }
    total -= 26.0f * f.m;
    float x = f.cx - 0.5f * total;
    const float boxH = 1.24f * g + 16.0f * f.m;
    const float boxY = std::min(static_cast<float>(f.height) - f.margin - 96.0f * f.m - 8.0f * f.m,
                                f.hud.bottomCenterUntil() - boxH);
    const float y = boxY + 8.0f * f.m;
    DrawRectangleRec(Rectangle{x - 16.0f * f.m, boxY, total + 32.0f * f.m, boxH},
                     withAlpha(Color{10, 14, 19, 140}, alpha));
    for (const Hint& h : list) {
        if (!h.key.empty()) x += drawKeycap(f, h.key, x, y, g, alpha) + 8.0f * f.m;
        f.hud.text(h.text, x, y + 0.12f * g, g, withAlpha(WHITE_COL, 0.92f * alpha));
        x += f.hud.textWidth(h.text, g) + 26.0f * f.m;
    }
    f.hud.occupyBottomCenterUntil(boxY - 8.0f * f.m);
}

// --- Minimalist back hint on the right in firing range ("ESC Back") ---
void drawRangeBackHint(const HudFrame& f) {
    if (!f.isRange || !f.extras.rangeBack || f.s.player.dead || f.extras.scoreboardOpen || f.opticImage >= 0.5f) {
        return;
    }

    const float alpha = 1.0f - std::clamp(f.opticImage * 2.0f, 0.0f, 1.0f);
    const float g = std::max(14.0f, std::round(0.84f * f.smallFont));
    const float kg = std::max(12.0f, std::round(0.84f * g));
    const std::string key = "ESC";
    const std::string label = T("range.back", "Back");
    const float padX = std::round(10.0f * f.m);
    const float padY = std::round(6.0f * f.m);
    const float kw = keycapWidth(f, key, kg);
    const float lw = f.hud.textWidth(label, g);
    const float gap = std::round(8.0f * f.m);
    const float w = padX + kw + gap + lw + padX;
    const float h = std::round(std::max(1.24f * kg, g) + 2.0f * padY);
    const float px = std::round(static_cast<float>(f.width) - f.margin - w);
    const float py = std::round(0.48f * static_cast<float>(f.height) - 0.5f * h);
    f.hud.drawRoundedRectAA(Rectangle{px, py, w, h}, 0.24f, std::max(1.0f, std::round(1.0f * f.m)),
                            withAlpha(Color{10, 14, 19, 130}, alpha),
                            withAlpha(Color{232, 236, 240, 42}, alpha));
    const float midY = py + 0.5f * h;
    const float kx = px + padX;
    drawKeycap(f, key, kx, midY - 0.62f * kg, kg, 0.88f * alpha);
    f.hud.text(label, kx + kw + gap, midY - 0.5f * g, g, withAlpha(WHITE_COL, 0.86f * alpha));
}

// --- Sandbox hint top-left (compact, below FPS overlay) ---
void drawSandboxHint(const HudFrame& f) {
    if (!f.extras.sandbox || f.extras.coopActive || f.s.player.dead || f.extras.scoreboardOpen) return;

    const float g = std::max(14.0f, std::round(0.82f * f.smallFont));
    const float sx = std::round(36.0f * f.m);
    float sy = std::max(f.hud.topLeftUntil(), std::round(44.0f * f.m));
    const float padX = std::round(10.0f * f.m);
    const float padY = std::round(6.0f * f.m);
    const float sh = std::round(1.05f * g);
    const bool isFortress = f.extras.world && f.extras.world->scene() == Scene::Fortress;
    const std::string titleS = isFortress ? Tw("SANDBOX · FORTRESS") : Tw("SANDBOX");
    const std::string kMenu = "F4";
    const std::string lMenu = Tw("Menu");
    const std::string kBench = keyShort(f, KeyAction::Workbench);
    const std::string lBench = Tw("Workbench");
    const std::string kShop = "N";
    const std::string lShop = T("fortress.sandbox_shop_hint", "Shop");
    float w = 3.0f * f.m + padX + f.ico.width("menu_sandbox", sh) + 7.0f * f.m + f.hud.textWidth(titleS, g) +
              14.0f * f.m + keycapWidth(f, kMenu, 0.88f * g) + 5.0f * f.m + f.hud.textWidth(lMenu, g) +
              12.0f * f.m + keycapWidth(f, kBench, 0.88f * g) + 5.0f * f.m + f.hud.textWidth(lBench, g) + padX;
    if (isFortress) {
        w += 12.0f * f.m + keycapWidth(f, kShop, 0.88f * g) + 5.0f * f.m + f.hud.textWidth(lShop, g);
    }
    const float h = std::max(sh, 1.24f * 0.88f * g) + 2.0f * padY;
    DrawRectangleRec(Rectangle{sx, sy, w, h}, Color{10, 14, 19, 175});
    DrawRectangleRec(Rectangle{sx, sy, std::max(2.0f, std::round(3.0f * f.m)), h}, f.accent);
    float x = sx + 3.0f * f.m + padX;
    const float midY = sy + 0.5f * h;
    x += f.ico.draw("menu_sandbox", x, midY - 0.5f * sh, sh, f.accent) + 7.0f * f.m;
    f.hud.text(titleS, x, midY - 0.5f * g, g, f.yellow);
    x += f.hud.textWidth(titleS, g) + 14.0f * f.m;
    x += drawKeycap(f, kMenu, x, midY - 0.62f * 0.88f * g, 0.88f * g, 0.92f) + 5.0f * f.m;
    f.hud.text(lMenu, x, midY - 0.5f * g, g, withAlpha(WHITE_COL, 0.90f));
    x += f.hud.textWidth(lMenu, g) + 12.0f * f.m;
    x += drawKeycap(f, kBench, x, midY - 0.62f * 0.88f * g, 0.88f * g, 0.92f) + 5.0f * f.m;
    f.hud.text(lBench, x, midY - 0.5f * g, g, withAlpha(WHITE_COL, 0.90f));
    if (isFortress) {
        x += f.hud.textWidth(lBench, g) + 12.0f * f.m;
        x += drawKeycap(f, kShop, x, midY - 0.62f * 0.88f * g, 0.88f * g, 0.92f) + 5.0f * f.m;
        f.hud.text(lShop, x, midY - 0.5f * g, g, Color{72, 238, 144, 240});
    }
    sy += h + 6.0f * f.m;
    if (f.extras.wavesPaused || f.extras.invulnerable || f.extras.baseInvulnerable) {
        float px = sx;
        float rowH = 0.0f;
        auto pill = [&](const std::string& label, Color color) {
            const float pg = std::max(12.0f, std::round(0.74f * f.smallFont));
            const float pw = f.hud.textWidth(label, pg) + 16.0f * f.m;
            const float ph = pg + 8.0f * f.m;
            DrawRectangleRec(Rectangle{px, sy, pw, ph}, Color{10, 14, 19, 175});
            DrawRectangleRec(Rectangle{px, sy, std::max(2.0f, std::round(3.0f * f.m)), ph}, color);
            f.hud.text(label, px + 9.0f * f.m, sy + 4.0f * f.m, pg, color);
            px += pw + 8.0f * f.m;
            rowH = std::max(rowH, ph);
        };
        if (f.extras.wavesPaused) pill(Tw("WAVES STOPPED"), f.yellow);
        if (f.extras.invulnerable) pill(Tw("INVULNERABLE"), ARMOR_COL);
        if (f.extras.baseInvulnerable) pill(T("sandbox.base_invulnerable_pill", "BASE INVULNERABLE"), ARMOR_COL);
        sy += rowH + 6.0f * f.m;
    }
    f.hud.occupyTopLeftUntil(sy + 4.0f * f.m);
}

} // namespace

Color streakAccentColor(int kills, double gameTime, Color yellow) {
    const int tier = streakTier(kills);
    if (tier <= 0) return WHITE_COL;
    if (tier >= 12) {
        return streakPrismaticColor(tier, static_cast<float>(gameTime) * 0.95f, false);
    }
    return streakColor(kills, yellow);
}

void drawOverdriveDuelTopRight(const HudFrame& f) {
    if (f.isRange || f.s.overdrive.evacActive || f.extras.scoreboardOpen || !f.s.overdrive.duelActive) return;
    if (f.s.waves.phase != WavePhase::Combat) return;

    const OverdriveWorldState& ow = f.s.overdrive;
    auto kindTitle = [](DuelKind k) -> std::string {
        switch (k) {
        case DuelKind::MeleePsycho: return T("overdrive.duel_kind_melee", "MELEE PSYCHO");
        case DuelKind::Headhunter: return T("overdrive.duel_kind_headhunter", "HEADHUNTER");
        case DuelKind::Demolitionist: return T("overdrive.duel_kind_demo", "DEMOLITIONIST");
        case DuelKind::ParkourKiller: return T("overdrive.duel_kind_parkour", "PARKOUR KILLER");
        case DuelKind::Untouchable: return T("overdrive.duel_kind_untouchable", "UNTOUCHABLE");
        case DuelKind::None: break;
        }
        return "DUEL";
    };
    auto rewardTitle = [](DuelReward r) -> std::string {
        switch (r) {
        case DuelReward::ExtraUpgrade: return T("overdrive.duel_rew_upgrade", "EXTRA UPGRADE");
        case DuelReward::Crown: return T("overdrive.duel_rew_crown", "THE CROWN");
        case DuelReward::FreeSelfRevive: return T("overdrive.duel_rew_self_revive", "FREE SELF-REVIVE");
        case DuelReward::CommanderVexMode: return T("overdrive.duel_rew_vex", "COMMANDER VEX MODE");
        case DuelReward::TacticalNuke: return T("overdrive.duel_rew_nuke", "TACTICAL NUKE");
        case DuelReward::DictatorChoice: return T("overdrive.duel_rew_dictator", "DICTATOR CHOICE");
        case DuelReward::KillTax: return T("overdrive.duel_rew_kill_tax", "KILL TAX");
        case DuelReward::None: break;
        }
        return "REWARD";
    };
    auto kindIcon = [](DuelKind k) -> const char* {
        switch (k) {
        case DuelKind::MeleePsycho: return "knife";
        case DuelKind::Headhunter: return "headshot";
        case DuelKind::Demolitionist: return "explosion";
        case DuelKind::ParkourKiller: return "stat_tempo";
        case DuelKind::Untouchable: return "shield";
        case DuelKind::None: break;
        }
        return "trophy_cup";
    };

    const bool isSolo = (ow.duelSoloTarget > 0);
    const std::string header = Tf(isSolo ? "overdrive.challenge_header" : "overdrive.duel_header",
                                  isSolo ? "CHALLENGE: {0}" : "DUEL: {0}", {kindTitle(ow.duelKind)});
    const std::string prize = Tf("overdrive.duel_prize", "PRIZE: {0}", {rewardTitle(ow.duelReward)});
    char timeBuf[24];
    std::snprintf(timeBuf, sizeof(timeBuf), "%.1f s", std::max(ow.duelRemaining, 0.0f));
    const std::string timerTxt(timeBuf);

    const float m = f.m;
    const float topY = std::max(f.margin + f.smallFont + 16.0f * m, f.hud.topRightUntil());
    const float right = static_cast<float>(f.width) - f.margin;
    const float gHead = 0.82f * f.smallFont;
    const float gSub = 0.72f * f.smallFont;
    const float gRow = 0.76f * f.smallFont;
    const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(f.gameTime) * 9.0f);
    const bool urgent = ow.duelRemaining <= 5.05f;

    const float minW = 278.0f * m;
    const float headW = f.ico.width(kindIcon(ow.duelKind), 16.0f * m) + 8.0f * m +
                        f.hud.textWidth(header, gHead) + 18.0f * m + f.hud.textWidth(timerTxt, gHead) + 24.0f * m;
    const float prizeW = f.hud.textWidth(prize, gSub) + 28.0f * m;
    const float boxW = std::clamp(std::max({minW, headW, prizeW}), minW, 360.0f * m);
    const float bx = right - boxW;

    int rowCount = 0;
    if (!isSolo) {
        for (const DuelLeaderEntry& e : ow.duelTop3) {
            if (e.slot >= 0) ++rowCount;
        }
    }
    const float headH = std::round(42.0f * m);
    const float bodyH = isSolo ? std::round(34.0f * m) : (8.0f * m + static_cast<float>(std::max(rowCount, 1)) * (21.0f * m));
    const float boxH = headH + bodyH + 6.0f * m;

    const Color gold{255, 206, 52, 255};
    const Color borderCol = urgent ? withAlpha(Color{255, 92, 68, 255}, 0.75f + 0.25f * pulse) : withAlpha(gold, 0.80f);
    f.hud.drawRoundedRectAA(Rectangle{bx, topY, boxW, boxH}, 0.08f, std::max(1.2f, 1.4f * m),
                            Color{11, 15, 22, 224}, borderCol);
    DrawRectangleRec(Rectangle{bx + 1.0f, topY + 3.0f * m, std::max(3.0f, 3.5f * m), boxH - 6.0f * m},
                     urgent ? RED_COL : gold);

    const float ix0 = bx + 12.0f * m;
    const float ih = std::round(16.0f * m);
    const float iw = f.ico.drawWithShadow(kindIcon(ow.duelKind), ix0, topY + 7.0f * m, ih, gold);
    f.hud.textOutline(header, ix0 + iw + 7.0f * m, topY + 6.0f * m, gHead, WHITE_COL);
    f.hud.textOutline(timerTxt, right - 10.0f * m - f.hud.textWidth(timerTxt, gHead), topY + 6.0f * m, gHead,
                      urgent ? withAlpha(Color{255, 112, 84, 255}, 0.78f + 0.22f * pulse) : gold);
    f.hud.text(prize, ix0, topY + 24.0f * m, gSub, Color{255, 224, 122, 245});

    DrawRectangleRec(Rectangle{bx + 10.0f * m, topY + headH - 2.0f * m, boxW - 20.0f * m, 1.0f},
                     Color{255, 255, 255, 36});

    const float bodyY = topY + headH + 4.0f * m;
    if (isSolo) {
        const int score = static_cast<int>(ow.duelTop3[0].score);
        const int target = std::max<int>(ow.duelSoloTarget, 1);
        const float ratio = std::clamp(static_cast<float>(score) / static_cast<float>(target), 0.0f, 1.0f);
        const std::string progTxt = T("overdrive.duel_solo_progress", "TARGET PROGRESS");
        const std::string cntTxt = std::to_string(score) + " / " + std::to_string(target);
        f.hud.text(progTxt, ix0, bodyY, gSub, Color{205, 215, 228, 230});
        f.hud.textOutline(cntTxt, right - 10.0f * m - f.hud.textWidth(cntTxt, gRow), bodyY - 1.0f * m, gRow, gold);
        const float barY = bodyY + 18.0f * m;
        const float barW = boxW - 22.0f * m;
        const float barH = 7.0f * m;
        DrawRectangleRec(Rectangle{ix0, barY, barW, barH}, Color{255, 255, 255, 26});
        DrawRectangleRec(Rectangle{ix0, barY, barW * ratio, barH}, ratio >= 1.0f ? GREEN_COL : gold);
    } else {
        auto slotName = [&](int slot) -> std::string {
            if (slot == f.extras.ownSlot) {
                return !f.extras.ownName.empty() ? f.extras.ownName : std::string(T("killfeed.you", "You"));
            }
            for (const TeammateState& tm : f.s.teammates) {
                if (tm.slot == slot && !tm.name.empty()) return tm.name;
            }
            return Tw("Player ") + std::to_string(slot + 1);
        };
        float ry = bodyY;
        for (int i = 0; i < 3; ++i) {
            const DuelLeaderEntry& e = ow.duelTop3[static_cast<std::size_t>(i)];
            if (e.slot < 0) continue;
            const bool isFirst = (i == 0 && e.score > 0);
            const bool isSelf = (e.slot == f.extras.ownSlot);
            const Color rowCol = isFirst ? gold : (isSelf ? Color{135, 224, 255, 255} : WHITE_COL);
            const std::string rankStr = "#" + std::to_string(i + 1);
            const std::string nameStr = slotName(e.slot);
            const std::string scStr = std::to_string(e.score);
            if (isSelf) {
                DrawRectangleRec(Rectangle{bx + 6.0f * m, ry - 1.0f * m, boxW - 12.0f * m, 18.0f * m},
                                 Color{110, 200, 255, 28});
            }
            f.hud.text(rankStr, ix0, ry, gRow, rowCol);
            f.hud.text(nameStr, ix0 + 26.0f * m, ry, gRow, rowCol);
            f.hud.textOutline(scStr, right - 12.0f * m - f.hud.textWidth(scStr, gRow), ry, gRow, rowCol);
            ry += 20.0f * m;
        }
    }

    f.hud.occupyTopRightUntil(topY + boxH + 8.0f * m);
}

void drawHudStatus(const HudFrame& f) {
    if (!f.s.player.dead) {
        drawXpChain(f);
        drawMedals(f);
    }
    drawPlateBreakFlash(f);
    drawHealthAndArmor(f);
    drawAmmoAndWeapons(f);
    drawWaveStatus(f);
    drawScore(f);
    drawOverdriveDuelTopRight(f);
    drawKillFeed(f);
}

void drawHudCenterBanners(const HudFrame& f) {
    drawWaveAnnouncements(f);
    drawStreaks(f);
}

void drawHudHints(const HudFrame& f) {
    drawControlHints(f);
    drawRangeBackHint(f);
    drawSandboxHint(f);
}

} // namespace milly::hud_internal
