// Track B (Events & Killstreaks): 2D HUD for special wave banners, mid-wave mini-contracts
// (HVT + supply crate incl. 3D marker & edge arrow), rare loot prompts & buff timers,
// killstreak bar ([5]/[6]/[7]), UAV radar/wallhack diamonds, team/FF banners & mortar targeter.
#include "client/hud_extras.h"

#include "client/icons.h"
#include "client/scene_extras.h"
#include "client/text.h"
#include "core/fortress.h"
#include "core/game.h"
#include "core/math.h"
#include "core/world.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>

namespace milly {

namespace {

inline constexpr Color EVENT_WHITE{245, 245, 245, 255};
inline constexpr Color EVENT_DARK{10, 14, 20, 214};

struct SpecialInfo {
    const char* icon = "event_blackout";
    std::string name;
    std::string subtitle;
    std::string shortDesc;
    int xpPercent = 25;
    Color accent{255, 72, 58, 255};
};

SpecialInfo specialInfos(SpecialWave w, const Values* values) {
    const SpecialWaveValues def{};
    const SpecialWaveValues& sw = values ? values->specialWaves : def;
    SpecialInfo info;
    switch (w) {
    case SpecialWave::Blackout:
        info.icon = "event_blackout";
        info.xpPercent = static_cast<int>(std::lround(sw.blackoutXpBonus * 100.0f));
        info.name = T("events.blackout", "Blackout");
        info.subtitle = Tf("events.darkness_across_the_site_flashlight", "Darkness across the site – flashlight & emergency lights active (+{0} % XP)",
                           {std::to_string(info.xpPercent)});
        info.shortDesc = T("events.limited_visibility_emergency_lighting", "Limited visibility · Emergency lighting");
        info.accent = Color{255, 68, 56, 255};
        break;
    case SpecialWave::Ambush:
        info.icon = "event_ambush";
        info.xpPercent = static_cast<int>(std::lround(sw.ambushXpBonus * 100.0f));
        info.name = T("events.ambush", "Ambush");
        info.subtitle = Tf("events.fast_assault_troops_attack_in", "Fast assault troops attack in rapid succession (+{0} % XP)",
                           {std::to_string(info.xpPercent)});
        info.shortDesc = T("events.fast_waves_more_rushers", "Fast waves · More Rushers");
        info.accent = Color{255, 152, 52, 255};
        break;
    case SpecialWave::JuggernautDeploy:
        info.icon = "event_juggernaut";
        info.xpPercent = static_cast<int>(std::lround(sw.juggernautXpBonus * 100.0f));
        info.name = T("events.juggernaut_deployment", "Juggernaut Deployment");
        info.subtitle = Tf("events.heavy_juggernaut_units_advance_xp", "Heavy Juggernaut units advance (+{0} % XP)",
                           {std::to_string(info.xpPercent)});
        info.shortDesc = T("events.heavy_armor_high_reward", "Heavy armor · High reward");
        info.accent = Color{255, 206, 62, 255};
        break;
    case SpecialWave::None:
        break;
    }
    return info;
}

Color rarityColor(LootRarity r, int kind) {
    if (kind == LOOT_RENTAL_WEAPON || r == LootRarity::Legendary) return Color{255, 204, 52, 255};
    if (kind == LOOT_BUFF_DAMAGE) return Color{230, 96, 255, 255};
    if (r == LootRarity::Epic) return Color{190, 112, 255, 255};
    return Color{86, 198, 255, 255};
}

std::string rarityName(LootRarity r, int kind) {
    if (kind == LOOT_RENTAL_WEAPON || r == LootRarity::Legendary) return T("events.legendary", "Legendary");
    if (r == LootRarity::Epic) return T("events.epic", "Epic");
    return T("events.rare", "Rare");
}

void drawWorldMarker(const HudContext& ctx, Vec3 worldPos, const char* iconName, const std::string& label,
                     Color color, float pulse, bool subtle = false) {
    const float aspect = static_cast<float>(ctx.width) / std::max(static_cast<float>(ctx.height), 1.0f);
    const float dist = length(worldPos - ctx.camera.eye);
    const std::string distText = std::to_string(static_cast<int>(std::lround(dist))) + " m";

    float px = 0.0f, py = 0.0f;
    const bool inFront = projectPoint(ctx.camera, aspect, worldPos, &px, &py);
    const float margin = (subtle ? 54.0f : 46.0f) * ctx.m;
    const float sx = px * static_cast<float>(ctx.width);
    const float sy = py * static_cast<float>(ctx.height);
    const bool onScreen = inFront && sx >= margin && sx <= static_cast<float>(ctx.width) - margin && sy >= margin &&
                          sy <= static_cast<float>(ctx.height) - margin;

    Icons& ico = icons();
    const float icoH = std::round((subtle ? 16.0f : 24.0f) * ctx.m);

    if (onScreen) {
        if (subtle) {
            // Subtle, aim-friendly HVT marker: fades near screen center / during ADS
            // so the target's head is never obscured; label sits cleanly ABOVE the small marker.
            const float cx = 0.5f * static_cast<float>(ctx.width);
            const float cy = 0.5f * static_cast<float>(ctx.height);
            const float centerDist = std::hypot(sx - cx, sy - cy);
            float alpha = std::clamp((centerDist - 26.0f * ctx.m) / (78.0f * ctx.m), 0.24f, 0.88f);
            if (ctx.s.player.adsRatio > 0.25f) {
                const float adsFade = std::clamp((centerDist - 48.0f * ctx.m) / (110.0f * ctx.m), 0.18f, 1.0f);
                alpha *= adsFade;
            }
            const float r = 9.0f * ctx.m;
            const Color lineColor = withAlpha(color, alpha * (0.86f + 0.14f * pulse));
            const float d = std::max(1.2f, 1.35f * ctx.m);
            const Vector2 top{sx, sy - r};
            const Vector2 right{sx + r, sy};
            const Vector2 bottom{sx, sy + r};
            const Vector2 left{sx - r, sy};
            ctx.hud.drawLineAA(top, right, d, lineColor);
            ctx.hud.drawLineAA(right, bottom, d, lineColor);
            ctx.hud.drawLineAA(bottom, left, d, lineColor);
            ctx.hud.drawLineAA(left, top, d, lineColor);
            ico.drawCentered(iconName, sx, sy, icoH * 0.82f, withAlpha(color, alpha));

            const float g = std::max(12.0f, std::round(0.66f * ctx.smallFont));
            const std::string line = label + " · " + distText;
            const float tw = ctx.hud.textWidth(line, g);
            const float boxH = g + 5.0f * ctx.m;
            const float boxY = sy - r - boxH - 4.0f * ctx.m;
            DrawRectangleRec(Rectangle{sx - 0.5f * tw - 6.0f * ctx.m, boxY, tw + 12.0f * ctx.m, boxH},
                             withAlpha(Color{8, 12, 18, 145}, alpha));
            ctx.hud.text(line, sx - 0.5f * tw, boxY + 2.5f * ctx.m, g,
                         withAlpha(Color{240, 218, 152, 255}, alpha));
        } else {
            // Pulsing diamond frame + icon + label + distance
            const float r = 18.0f * ctx.m * (0.94f + 0.08f * pulse);
            const Vector2 top{sx, sy - r};
            const Vector2 right{sx + r, sy};
            const Vector2 bottom{sx, sy + r};
            const Vector2 left{sx - r, sy};
            const float d = std::max(2.0f, 2.2f * ctx.m);
            ctx.hud.drawLineAA(top, right, d, color);
            ctx.hud.drawLineAA(right, bottom, d, color);
            ctx.hud.drawLineAA(bottom, left, d, color);
            ctx.hud.drawLineAA(left, top, d, color);
            ico.drawCentered(iconName, sx, sy, icoH * 0.85f, color);

            const float g = 0.78f * ctx.smallFont;
            const std::string line = label + " · " + distText;
            const float tw = ctx.hud.textWidth(line, g);
            DrawRectangleRec(Rectangle{sx - 0.5f * tw - 7.0f * ctx.m, sy + r + 4.0f * ctx.m, tw + 14.0f * ctx.m, g + 6.0f * ctx.m},
                             Color{8, 12, 18, 190});
            ctx.hud.text(line, sx - 0.5f * tw, sy + r + 7.0f * ctx.m, g, color);
        }
    } else {
        // Off-screen directional arrow at screen edge
        const float cx = 0.5f * static_cast<float>(ctx.width);
        const float cy = 0.5f * static_cast<float>(ctx.height);
        float dx = sx - cx;
        float dy = sy - cy;
        if (!inFront) {
            dx = -dx;
            dy = -dy;
        }
        const float len = std::hypot(dx, dy);
        if (len < 1.0e-3f) {
            dx = 0.0f;
            dy = -1.0f;
        } else {
            dx /= len;
            dy /= len;
        }
        const float limX = cx - margin;
        const float limY = cy - margin;
        const float scaleX = std::fabs(dx) > 1.0e-4f ? limX / std::fabs(dx) : 1.0e9f;
        const float scaleY = std::fabs(dy) > 1.0e-4f ? limY / std::fabs(dy) : 1.0e9f;
        const float tEdge = std::min(scaleX, scaleY);
        const float ex = cx + dx * tEdge;
        const float ey = cy + dy * tEdge;

        const float tipLen = (subtle ? 10.5f : 15.0f) * ctx.m;
        const float baseLen = (subtle ? 4.0f : 6.0f) * ctx.m;
        const float baseHalfW = (subtle ? 6.0f : 9.0f) * ctx.m;
        const float icoOffset = (subtle ? 13.0f : 16.0f) * ctx.m;
        const float alpha = subtle ? 0.78f : 0.92f;

        const Vector2 tip{ex + dx * tipLen, ey + dy * tipLen};
        const Vector2 baseA{ex - dx * baseLen - dy * baseHalfW, ey - dy * baseLen + dx * baseHalfW};
        const Vector2 baseB{ex - dx * baseLen + dy * baseHalfW, ey - dy * baseLen - dx * baseHalfW};
        ctx.hud.drawTriangleAA(tip, baseA, baseB, withAlpha(color, alpha));
        ico.drawCentered(iconName, ex - dx * icoOffset, ey - dy * icoOffset,
                         icoH * (subtle ? 0.85f : 0.78f), withAlpha(color, alpha));
        const float g = (subtle ? 0.64f : 0.72f) * ctx.smallFont;
        const float tw = ctx.hud.textWidth(distText, g);
        ctx.hud.text(distText, ex - dx * icoOffset - 0.5f * tw,
                     ey - dy * icoOffset + (subtle ? 10.5f : 13.0f) * ctx.m, g, withAlpha(color, alpha));
    }
}

// 0. Subtle blackout, combat overdrive, and v3.0 Chaos Mutator / Mid-Wave Event edge vignettes
void drawEventEdgeGlow(const HudContext& ctx, float pulse) {
    const WaveState& ws = ctx.s.waves;
    const PlayerState& ps = ctx.s.player;
    const OverdriveWorldState& ow = ctx.s.overdrive;
    const float m = ctx.m;
    const float w = static_cast<float>(ctx.width);
    const float h = static_cast<float>(ctx.height);
    if (ws.phase == WavePhase::Combat && isBlackoutActive(ctx.s)) {
        const float strength = ws.bossBlackoutRemaining > 0.0f ? 1.0f : std::clamp(ws.sinceWaveStart / 1.2f, 0.0f, 1.0f);
        const float border = 10.0f * m;
        const Color c = withAlpha(Color{200, 28, 22, 255}, 0.14f * strength * (0.65f + 0.35f * pulse));
        DrawRectangleRec(Rectangle{0.0f, 0.0f, w, border}, c);
        DrawRectangleRec(Rectangle{0.0f, h - border, w, border}, c);
    }
    if (!ps.bledOut && !ps.dead && (ps.overdriveRemaining > 0.05f || (ps.buffMask & (1u << 2)) != 0)) {
        const float border = 8.0f * m;
        const Color gold = withAlpha(Color{255, 204, 48, 255}, 0.22f * (0.6f + 0.4f * pulse));
        DrawRectangleRec(Rectangle{0.0f, 0.0f, w, border}, gold);
        DrawRectangleRec(Rectangle{0.0f, h - border, w, border}, gold);
        DrawRectangleRec(Rectangle{0.0f, 0.0f, border, h}, gold);
        DrawRectangleRec(Rectangle{w - border, 0.0f, border, h}, gold);
    }

    if (ws.phase != WavePhase::Combat || ps.dead || ps.bledOut || ow.evacActive) return;

    const OverdrivePlayerState& op = ps.overdrive;
    // M5 God-Mode Stim: radiant golden border glow
    if (op.godModeRemaining > 0.01f) {
        const float b = 9.0f * m;
        const Color gold = withAlpha(Color{255, 218, 62, 255}, 0.24f * (0.65f + 0.35f * pulse));
        DrawRectangleRec(Rectangle{0.0f, 0.0f, w, b}, gold);
        DrawRectangleRec(Rectangle{0.0f, h - b, w, b}, gold);
        DrawRectangleRec(Rectangle{0.0f, 0.0f, b, h}, gold);
        DrawRectangleRec(Rectangle{w - b, 0.0f, b, h}, gold);
    }

    // M5 Aggro Magnet: crimson target border + top warning chip
    if (op.aggroMagnetRemaining > 0.01f) {
        const float b = 10.0f * m;
        const Color red = withAlpha(Color{255, 52, 58, 255}, 0.28f * (0.55f + 0.45f * pulse));
        DrawRectangleRec(Rectangle{0.0f, 0.0f, w, b}, red);
        DrawRectangleRec(Rectangle{0.0f, h - b, w, b}, red);
        DrawRectangleRec(Rectangle{0.0f, 0.0f, b, h}, red);
        DrawRectangleRec(Rectangle{w - b, 0.0f, b, h}, red);
    }

    // M5 Selfish Deal HUD/radar disruption: amber/magenta glitch scanlines without blocking ADS
    if (op.hudDisruptRemaining > 0.01f) {
        const float t = static_cast<float>(ctx.gameTime);
        const float grid = std::floor(t * 20.0f);
        const float flick = 0.65f + 0.35f * std::sin(t * 37.0f);
        const int step = std::max(7, static_cast<int>(std::round(9.0f * m)));
        const int offset = static_cast<int>(std::fmod(t * 85.0f, static_cast<float>(step)));
        const Color scan = withAlpha(Color{255, 86, 224, 255}, 0.065f * flick);
        for (int y = offset; y < ctx.height; y += step) {
            DrawRectangle(0, y, ctx.width, std::max(1, static_cast<int>(std::round(1.5f * m))), scan);
        }
        for (int i = 0; i < 6; ++i) {
            const float gy = (0.5f + 0.46f * std::sin(grid * 4.3f + static_cast<float>(i) * 9.7f)) * h;
            const float gh = (2.5f + static_cast<float>(i % 3) * 2.0f) * m;
            const float gw = (0.24f + 0.32f * std::fabs(std::cos(grid * 3.1f + static_cast<float>(i)))) * w;
            const float gx = std::clamp(0.5f * (w - gw) + std::sin(grid * 7.1f + i * 4.1f) * 0.24f * w, 0.0f, w - gw);
            const Color gc = (i % 2 == 0) ? Color{255, 86, 224, 255} : Color{255, 198, 52, 255};
            DrawRectangleRec(Rectangle{gx, gy, gw, gh}, withAlpha(gc, 0.16f * flick));
        }
    }

    // Toxic Fog bottom toxic-green vignette + climb prompt when in low fog zone
    if (hasChaosMutator(ow, ChaosMutator::ToxicFog)) {
        const float fogH = ctx.extras.values ? ctx.extras.values->overdrive.toxicFogHeight : 1.0f;
        const float graceDur = ctx.extras.values ? ctx.extras.values->overdrive.toxicFogGrace : 6.0f;
        const bool inLowZone = ps.pos.y < fogH;
        const float boost = inLowZone ? (0.70f + 0.30f * pulse) : 0.42f;
        const float bandH = h * (inLowZone ? 0.15f : 0.10f);
        for (int sIdx = 0; sIdx < 4; ++sIdx) {
            const float frac = 1.0f - static_cast<float>(sIdx) * 0.24f;
            const float layerH = bandH * frac;
            const float layerAlpha = 0.10f * boost * (1.0f - 0.18f * static_cast<float>(sIdx));
            DrawRectangleRec(Rectangle{0.0f, h - layerH, w, layerH},
                             withAlpha(Color{62, 232, 78, 255}, layerAlpha));
        }
        if (inLowZone) {
            const std::string warnTxt =
                (ws.sinceWaveStart < graceDur)
                    ? Tf("overdrive.toxic_fog_grace", "TOXIC FOG IN {0} s  ·  CLIMB TO HIGH GROUND!",
                         {std::to_string(std::max(1, static_cast<int>(std::ceil(graceDur - ws.sinceWaveStart))))})
                    : std::string(T("overdrive.toxic_fog_warning", "TOXIC FOG  ·  GET TO HIGH GROUND!"));
            const Color accent = (ws.sinceWaveStart < graceDur) ? Color{255, 214, 62, 255} : Color{92, 255, 110, 255};
            const float g = 0.88f * ctx.smallFont;
            const float tw = ctx.hud.textWidth(warnTxt, g);
            const float pw = tw + 26.0f * m;
            const float ph = 28.0f * m;
            const float px = 0.5f * w - 0.5f * pw;
            const float py = std::min(h - 94.0f * m, ctx.hud.bottomCenterUntil() - ph - 4.0f * m);
            ctx.hud.drawRoundedRectAA(Rectangle{px, py, pw, ph}, 0.25f, std::max(1.2f, 1.4f * m),
                                    Color{10, 22, 14, 215}, withAlpha(accent, 0.72f + 0.28f * pulse));
            ctx.hud.textOutline(warnTxt, px + 13.0f * m, py + 0.5f * (ph - g), g, accent);
            ctx.hud.occupyBottomCenterUntil(py - 6.0f * m);
        }
    }

    // Bloodlust subtle crimson-amber perimeter pulse
    if (hasChaosMutator(ow, ChaosMutator::Bloodlust)) {
        const float border = 7.0f * m;
        const Color bl = withAlpha(Color{215, 42, 62, 255}, 0.13f * (0.60f + 0.40f * pulse));
        DrawRectangleRec(Rectangle{0.0f, 0.0f, w, border}, bl);
        DrawRectangleRec(Rectangle{0.0f, h - border, w, border}, bl);
        DrawRectangleRec(Rectangle{0.0f, 0.0f, border, h}, bl);
        DrawRectangleRec(Rectangle{w - border, 0.0f, border, h}, bl);
    }

    // Overcharge Fever: pulsing cyan & gold 4-edge vignette
    if (ow.midWaveEvent == MidWaveEvent::OverchargeFever) {
        const float outerB = 10.0f * m;
        const float innerB = 22.0f * m;
        const Color cyan = withAlpha(Color{56, 232, 255, 255}, 0.26f * (0.65f + 0.35f * pulse));
        const Color gold = withAlpha(Color{255, 210, 56, 255}, 0.14f * (0.55f + 0.45f * pulse));
        DrawRectangleRec(Rectangle{0.0f, 0.0f, w, outerB}, cyan);
        DrawRectangleRec(Rectangle{0.0f, h - outerB, w, outerB}, cyan);
        DrawRectangleRec(Rectangle{0.0f, 0.0f, outerB, h}, cyan);
        DrawRectangleRec(Rectangle{w - outerB, 0.0f, outerB, h}, cyan);
        DrawRectangleRec(Rectangle{outerB, outerB, w - 2.0f * outerB, innerB - outerB}, gold);
        DrawRectangleRec(Rectangle{outerB, h - innerB, w - 2.0f * outerB, innerB - outerB}, gold);
    }

    // Turbo Fever: crisp peripheral radial speedlines outside safe center ellipse
    if (ow.midWaveEvent == MidWaveEvent::TurboFever) {
        const float cx = 0.5f * w;
        const float cy = 0.5f * h;
        const float t = static_cast<float>(ctx.gameTime);
        constexpr int LINE_COUNT = 28;
        for (int i = 0; i < LINE_COUNT; ++i) {
            const float ang = (2.0f * PI * static_cast<float>(i)) / static_cast<float>(LINE_COUNT) + 0.09f;
            const float phase = std::fmod(t * 2.4f + static_cast<float>(i) * 0.37f, 1.0f);
            const float ca = std::cos(ang);
            const float sa = std::sin(ang);
            const float rStart = lerp(0.36f, 0.43f, phase);
            const float rEnd = rStart + 0.09f + 0.04f * phase;
            const Vector2 p0{cx + ca * w * rStart, cy + sa * h * rStart};
            const Vector2 p1{cx + ca * w * rEnd, cy + sa * h * rEnd};
            const float lineAlpha = 0.28f * std::sin(PI * phase) * (0.75f + 0.25f * pulse);
            const Color col = (i % 3 == 0) ? Color{150, 236, 255, 255} : Color{245, 250, 255, 255};
            ctx.hud.drawLineAA(p0, p1, std::max(1.4f, 1.8f * m), withAlpha(col, lineAlpha));
        }
    }
}

// 1. Special wave: dramatic countdown banner (intermission) & compact active badge (combat)
void drawSpecialWaveBanner(const HudContext& ctx, float pulse) {
    const WaveState& ws = ctx.s.waves;
    Icons& ico = icons();
    const float m = ctx.m;
    const float cx = 0.5f * static_cast<float>(ctx.width);

    if ((ws.phase == WavePhase::Break || ws.phase == WavePhase::Prep) &&
        ws.specialPreview != SpecialWave::None) {
        const SpecialInfo sp = specialInfos(ws.specialPreview, ctx.extras.values);
        const std::string title = Tf("events.special_wave", "SPECIAL WAVE  ·  {0}", {sp.name});
        const int remSec = std::max(1, static_cast<int>(std::ceil(ws.remaining)));
        const std::string countdown =
            Tf("events.next_wave_in_s", "Next Wave: {0} in {1} s", {sp.name, std::to_string(remSec)});

        const float g1 = 1.02f * ctx.smallFont;
        const float g2 = 0.82f * ctx.smallFont;
        const float icoH = std::round(32.0f * m);
        const float icoW = ico.width(sp.icon, icoH) + 14.0f * m;
        const float textW = std::max(ctx.hud.textWidth(title, g1), ctx.hud.textWidth(sp.subtitle, g2));
        const float rightW = ctx.hud.textWidth(countdown, g2) + 18.0f * m;
        const float padX = 16.0f * m;
        const float boxW =
            std::min(static_cast<float>(ctx.width) - 80.0f * m, padX * 2.0f + 5.0f * m + icoW + textW + 22.0f * m + rightW);
        const float boxH = std::round(62.0f * m);
        const float bx = cx - 0.5f * boxW;
        const float by = ctx.hud.topOccupiedUntil() + 6.0f * m;

        DrawRectangleRec(Rectangle{bx, by, boxW, boxH}, EVENT_DARK);
        DrawRectangleRec(Rectangle{bx, by, std::max(3.5f, 4.5f * m), boxH}, sp.accent);
        DrawRectangleLinesEx(Rectangle{bx, by, boxW, boxH}, std::max(1.2f, 1.4f * m),
                             withAlpha(sp.accent, 0.50f + 0.35f * pulse));

        const float ix = bx + padX + 4.0f * m;
        ico.drawWithShadow(sp.icon, ix, by + 0.5f * (boxH - icoH), icoH, sp.accent);
        const float tx = ix + icoW;
        ctx.hud.text(title, tx, by + 9.0f * m, g1, sp.accent);
        ctx.hud.text(sp.subtitle, tx, by + 13.0f * m + g1, g2, withAlpha(EVENT_WHITE, 0.92f));
        const float cw = ctx.hud.textWidth(countdown, g2);
        ctx.hud.text(countdown, bx + boxW - padX - cw, by + 0.5f * (boxH - g2), g2, Color{255, 224, 130, 255});
        ctx.hud.occupyTopUntil(by + boxH + 6.0f * m);
    } else if (ws.phase == WavePhase::Combat && ws.specialActive != SpecialWave::None) {
        const SpecialInfo sp = specialInfos(ws.specialActive, ctx.extras.values);
        const std::string activeText = Tf("events.active", "ACTIVE: {0}", {sp.name}) + "  ·  +" +
                                       std::to_string(sp.xpPercent) + " % XP";
        const float g = 0.86f * ctx.smallFont;
        const float icoH = std::round(1.12f * g);
        const float padX = 12.0f * m;
        const float pw = padX * 2.0f + 4.0f * m + ico.width(sp.icon, icoH) + 8.0f * m +
                         ctx.hud.textWidth(activeText, g);
        const float ph = std::round(29.0f * m);
        const float px = cx - 0.5f * pw;
        const float py = ctx.hud.topOccupiedUntil() + 3.0f * m;

        DrawRectangleRec(Rectangle{px, py, pw, ph}, Color{12, 16, 22, 204});
        DrawRectangleRec(Rectangle{px, py, std::max(2.5f, 3.5f * m), ph}, sp.accent);
        DrawRectangleLinesEx(Rectangle{px, py, pw, ph}, std::max(1.0f, m), withAlpha(sp.accent, 0.62f));
        float sx = px + padX + 3.0f * m;
        sx += ico.drawWithShadow(sp.icon, sx, py + 0.5f * (ph - icoH), icoH, sp.accent) + 8.0f * m;
        ctx.hud.text(activeText, sx, py + 0.5f * (ph - g), g, sp.accent);
        ctx.hud.occupyTopUntil(py + ph + 4.0f * m);
    }
}

// 2. Mid-wave mini-contract: objective card top-left + 3D world marker
void drawMiniContract(const HudContext& ctx, float pulse) {
    const WaveState& ws = ctx.s.waves;
    if (!ws.contractActive || ws.contractKind == MiniContractKind::None) return;

    Icons& ico = icons();
    const float m = ctx.m;
    const float cx = 0.5f * static_cast<float>(ctx.width);
    const float margin = 26.0f * m;

    const bool isHvt = ws.contractKind == MiniContractKind::Hvt;
    const char* icoName = isHvt ? "mission_hvt" : "mission_supply";
    const Color color = isHvt ? Color{226, 186, 86, 255} : Color{74, 232, 255, 255};
    const std::string header = T("events.mini_objective", "MINI-OBJECTIVE");
    const std::string name = isHvt ? T("events.high_value_target_hvt", "High-Value Target (HVT)")
                                   : T("events.supply_crate", "Supply Crate");
    const std::string info = isHvt ? T("events.take_out_the_marked_high", "Take out the marked High-Value Target!")
                                   : T("events.secure_the_dropped_supply_crate", "Secure the dropped supply crate!");
    const int sec = std::max(0, static_cast<int>(std::ceil(ws.contractRemaining)));
    const std::string timeStr = Tf("events.s_left", "{0} s left", {std::to_string(sec)});

    // Stack cleanly below co-op team cards or sandbox hint (topLeftUntil already accounts for both).
    const float oy = std::max(margin + 4.0f * m, ctx.hud.topLeftUntil());
    const float boxW = (isHvt ? 266.0f : 300.0f) * m;
    const float boxH = (isHvt ? 68.0f : 80.0f) * m;
    const float bx = 36.0f * m;

    DrawRectangleRec(Rectangle{bx, oy, boxW, boxH}, isHvt ? Color{10, 14, 20, 174} : EVENT_DARK);
    DrawRectangleRec(Rectangle{bx, oy, std::max(2.0f, (isHvt ? 2.6f : 3.5f) * m), boxH},
                     isHvt ? withAlpha(color, 0.85f) : color);
    DrawRectangleLinesEx(Rectangle{bx, oy, boxW, boxH}, std::max(1.0f, m),
                         withAlpha(color, isHvt ? 0.30f : 0.48f));

    const float icoH = std::round((isHvt ? 19.0f : 23.0f) * m);
    ico.drawWithShadow(icoName, bx + 11.0f * m, oy + (isHvt ? 8.0f : 10.0f) * m, icoH,
                       isHvt ? withAlpha(color, 0.90f) : color);
    const float tx = bx + 11.0f * m + ico.width(icoName, icoH) + 8.0f * m;
    const float gHead = (isHvt ? 0.64f : 0.72f) * ctx.smallFont;
    const float gName = (isHvt ? 0.82f : 0.88f) * ctx.smallFont;
    const float gInfo = (isHvt ? 0.66f : 0.72f) * ctx.smallFont;
    ctx.hud.text(header, tx, oy + 6.0f * m, gHead, withAlpha(color, isHvt ? 0.82f : 0.92f));
    const float zw = ctx.hud.textWidth(timeStr, gHead);
    ctx.hud.text(timeStr, bx + boxW - 10.0f * m - zw, oy + 6.0f * m, gHead,
                 sec <= 10 ? Color{255, 86, 72, 255} : withAlpha(EVENT_WHITE, 0.88f));
    ctx.hud.text(name, tx, oy + (isHvt ? 20.0f : 23.0f) * m, gName, withAlpha(EVENT_WHITE, 0.95f));
    ctx.hud.text(info, bx + 11.0f * m, oy + (isHvt ? 40.0f : 46.0f) * m, gInfo,
                 withAlpha(EVENT_WHITE, isHvt ? 0.70f : 0.82f));

    // Remaining time progress bar at bottom of card
    const float ratio = std::clamp(ws.contractRemaining / std::max(ws.contractDuration, 1.0f), 0.0f, 1.0f);
    const float barH = (isHvt ? 3.2f : 4.5f) * m;
    const float barY = oy + boxH - barH - 5.0f * m;
    const float barW = boxW - 22.0f * m;
    DrawRectangleRec(Rectangle{bx + 11.0f * m, barY, barW, barH}, Color{0, 0, 0, 145});
    DrawRectangleRec(Rectangle{bx + 11.0f * m, barY, barW * ratio, barH},
                     sec <= 10 ? Color{255, 86, 72, 255} : withAlpha(color, isHvt ? 0.85f : 1.0f));
    ctx.hud.occupyTopLeftUntil(oy + boxH + 8.0f * m);

    // 3D world marker + off-screen edge arrow (intentionally subtle and head-free for HVT)
    float hvtHeight = 2.68f;
    if (isHvt && ws.contractTargetIndex >= 0 &&
        static_cast<std::size_t>(ws.contractTargetIndex) < ctx.s.soldiers.size() &&
        ctx.s.soldiers[static_cast<std::size_t>(ws.contractTargetIndex)].type == EnemyType::Juggernaut) {
        hvtHeight = 2.88f;
    }
    const Vec3 targetPos = ws.contractPos + Vec3{0.0f, isHvt ? hvtHeight : 1.55f, 0.0f};
    drawWorldMarker(ctx, targetPos, icoName, isHvt ? "HVT" : name, color, pulse, isHvt);

    // Supply crate capture progress at screen center (coordinated below crosshair / XP chain)
    if (!isHvt && ws.contractProgress > 0.01f) {
        const float bw = 270.0f * m;
        const float bh = 12.0f * m;
        const float px = cx - 0.5f * bw;
        const float py = std::max(0.5f * static_cast<float>(ctx.height) + 124.0f * m, ctx.hud.belowCrosshairUntil());
        DrawRectangleRec(Rectangle{px - 2.0f, py - 2.0f, bw + 4.0f, bh + 4.0f}, Color{0, 0, 0, 185});
        DrawRectangleRec(Rectangle{px, py, bw * std::clamp(ws.contractProgress, 0.0f, 1.0f), bh}, color);
        const float lw = ctx.hud.textWidth(name, ctx.smallFont);
        ctx.hud.text(name, cx - 0.5f * lw, py + 17.0f * m, ctx.smallFont, color);
        ctx.hud.occupyBelowCrosshairUntil(py + 17.0f * m + ctx.smallFont + 6.0f * m);
    }
}

// 3. [E] interaction prompt (Supply Crate & Rare LootDrop / Loan Weapon)
void drawInteractionPrompt(const HudContext& ctx) {
    const PlayerState& ps = ctx.s.player;
    const WaveState& ws = ctx.s.waves;
    if (ps.downed || ps.bledOut || ps.canRevive) return;

    Icons& ico = icons();
    const float m = ctx.m;
    const float cx = 0.5f * static_cast<float>(ctx.width);
    const std::string keyE = keyFor(ctx.extras, KeyAction::Plate);
    // Keep the [E] interaction prompt anchored below the full 3-line XP chain height
    // so turret/player kills adding or fading XP lines never bounce the tooltip vertically.
    const float xpChainMaxBottom = 0.5f * static_cast<float>(ctx.height) + 38.0f * m + ctx.mediumFont + 4.0f * m +
                                   3.0f * (ctx.smallFont + 2.0f * m) + 10.0f * m;
    const float promptY = std::max(xpChainMaxBottom, ctx.hud.belowCrosshairUntil());

    if (ps.canInteract && ps.interactKind == 6) {
        const std::string hint = Tf("events.loadout_drop_interact", "[{0}] Open Loadout Drop", {keyE});
        const float g = 0.92f * ctx.smallFont;
        const float icoH = std::round(22.0f * m);
        const float tw = ctx.hud.textWidth(hint, g);
        const float bw = 24.0f * m + ico.width("loot_crate", icoH) + 10.0f * m + tw;
        const float bh = 36.0f * m;
        const float bx = cx - 0.5f * bw;
        const Color gold{255, 208, 62, 255};
        DrawRectangleRec(Rectangle{bx, promptY, bw, bh}, Color{14, 18, 24, 228});
        DrawRectangleRec(Rectangle{bx, promptY, std::max(3.0f, 3.5f * m), bh}, gold);
        DrawRectangleLinesEx(Rectangle{bx, promptY, bw, bh}, std::max(1.2f, m), gold);
        float ix = bx + 12.0f * m;
        ix += ico.drawWithShadow("loot_crate", ix, promptY + 0.5f * (bh - icoH), icoH, gold) + 10.0f * m;
        ctx.hud.text(hint, ix, promptY + 0.5f * (bh - g), g, EVENT_WHITE);
        ctx.hud.occupyBelowCrosshairUntil(promptY + bh + 6.0f * m);
    } else if (ps.canInteract && ps.interactKind == 7) {
        std::string hint = Tf("events.fortress_interact", "[{0}] Interact", {keyE});
        std::string subWarn;
        const char* iconName = "gate";
        Color accent{72, 232, 142, 255};

        if (ctx.extras.world && ctx.extras.world->game()) {
            const Map& map = ctx.extras.world->game()->map();
            const FortressValues* fv = ctx.extras.values ? &ctx.extras.values->fortress : nullptr;
            const SectorDef* nearSector = nullptr;
            float bestSecDist = 4.6f;
            for (const SectorDef& sec : map.sectors) {
                if (sec.id < 0 || sec.id >= FORTRESS_SECTOR_COUNT) continue;
                if ((ctx.s.fortress.sectorUnlockedMask & static_cast<std::uint8_t>(1u << sec.id)) != 0u) continue;
                const float dMain = std::hypot(sec.gatePromptPos.x - ps.pos.x, sec.gatePromptPos.z - ps.pos.z);
                const float dGate = std::hypot(sec.gateBlock.center.x - ps.pos.x, sec.gateBlock.center.z - ps.pos.z);
                const float d = std::min(dMain, dGate);
                if (d < bestSecDist) {
                    bestSecDist = d;
                    nearSector = &sec;
                }
            }
            if (nearSector) {
                const std::string sName =
                    (nearSector->nameKey && *nearSector->nameKey) ? std::string(T(nearSector->nameKey, nearSector->name))
                                                                  : std::string(nearSector->name);
                if (ctx.s.fortress.sectorUnlockTokens > 0) {
                    hint = Tf("events.sector_token_unlock", "[{0}] Open {1} (Free Sector Unlock)",
                              {keyE, sName});
                    accent = nearSector->hasBreach ? Color{255, 142, 72, 255} : Color{72, 242, 146, 255};
                    if (nearSector->hasBreach) {
                        subWarn = T("events.sector_high_risk_tag", "HIGH RISK  ·  ACTIVATES BASALT SIEGE BREACH");
                    }
                } else {
                    const int unlockWave = fv ? fv->sectorUnlockWave(nearSector->id) : nearSector->unlockWave;
                    hint = Tf("events.sector_wave_locked", "{0} Gate — Next Sector Unlock Token on Wave {1}",
                              {sName, std::to_string(unlockWave)});
                    accent = nearSector->hasBreach ? Color{255, 118, 72, 255} : Color{160, 178, 196, 255};
                    if (nearSector->hasBreach) {
                        subWarn = T("events.sector_high_risk_tag", "HIGH RISK  ·  ACTIVATES BASALT SIEGE BREACH");
                    }
                }
            } else {
                const PadDef* nearPad = nullptr;
                float bestPadDist = 3.8f;
                for (const PadDef& pd : map.pads) {
                    const float rawDist = std::hypot(pd.pos.x - ps.pos.x, pd.pos.z - ps.pos.z);
                    const float d = isMainBaseWallPadDef(pd.sectorId, pd.padType)
                                        ? std::max(0.0f, rawDist - FORTRESS_MAIN_BASE_WALL_HALF_EXTENT)
                                        : rawDist;
                    if (d < bestPadDist && std::fabs(pd.pos.y - ps.pos.y) <= 2.2f) {
                        bestPadDist = d;
                        nearPad = &pd;
                    }
                }
                if (nearPad && nearPad->padId < FORTRESS_PAD_COUNT) {
                    const FortressPadState& stPad = ctx.s.fortress.pads[nearPad->padId];
                    const bool isMainWall = isMainBaseWallPadDef(nearPad->sectorId, nearPad->padType);
                    if (stPad.active()) {
                        iconName = structureIcon(stPad.kind);
                        const int hpPct = stPad.hpMax > 0.1f
                                              ? static_cast<int>(std::lround(100.0f * stPad.hp / stPad.hpMax))
                                              : 0;
                        const std::string tierLabel =
                            stPad.tier >= FORTRESS_MASTERY_TIER
                                ? (std::to_string(stPad.tier) + " MASTERY")
                                : std::to_string(stPad.tier);
                        const std::string sName =
                            isMainWall
                                ? std::string(T("fortress.struct.steel_barricade.wall_name", "Main Base Perimeter Wall"))
                                : std::string(structureName(stPad.kind));
                        hint = Tf("events.pad_manage_interact", "[{0}] Manage {1} (Lv.{2} · {3}% HP)",
                                  {keyE, sName, tierLabel, std::to_string(hpPct)});
                        accent = stPad.tier >= FORTRESS_MASTERY_TIER ? Color{255, 206, 72, 255}
                                                                     : Color{82, 214, 255, 255};
                    } else {
                        iconName = "fortress_crest";
                        const char* pType = isMainWall
                                                ? T("fortress.pad_wall", "WALL")
                                                : (nearPad->padType == 0
                                                       ? T("fortress.pad_choke", "CHOKE")
                                                       : (nearPad->padType == 1 ? T("fortress.pad_defense", "DEFENSE")
                                                                                : T("fortress.pad_heavy", "HEAVY")));
                        hint = Tf("events.pad_build_interact", "[{0}] Build on {1} Pad #{2}",
                                  {keyE, std::string(pType), std::to_string(nearPad->padId + 1)});
                        accent = nearPad->padType == 0 ? Color{255, 206, 72, 255}
                                                       : (nearPad->padType == 1 ? Color{82, 214, 255, 255}
                                                                                : Color{246, 86, 76, 255});
                    }
                }
            }
        }

        const float g = 0.90f * ctx.smallFont;
        const float gSub = 0.72f * ctx.smallFont;
        const float icoH = std::round(22.0f * m);
        const float tw = std::max(ctx.hud.textWidth(hint, g), subWarn.empty() ? 0.0f : ctx.hud.textWidth(subWarn, gSub));
        const float bw = 26.0f * m + ico.width(iconName, icoH) + 10.0f * m + tw;
        const float bh = subWarn.empty() ? 36.0f * m : 52.0f * m;
        const float bx = cx - 0.5f * bw;
        DrawRectangleRec(Rectangle{bx, promptY, bw, bh}, Color{12, 16, 24, 228});
        DrawRectangleRec(Rectangle{bx, promptY, std::max(3.0f, 3.5f * m), bh}, accent);
        DrawRectangleLinesEx(Rectangle{bx, promptY, bw, bh}, std::max(1.2f, m), withAlpha(accent, 0.85f));
        float ix = bx + 12.0f * m;
        ix += ico.drawWithShadow(iconName, ix, promptY + 0.5f * (bh - icoH), icoH, accent) + 10.0f * m;
        if (subWarn.empty()) {
            ctx.hud.text(hint, ix, promptY + 0.5f * (bh - g), g, EVENT_WHITE);
        } else {
            ctx.hud.text(hint, ix, promptY + 6.0f * m, g, EVENT_WHITE);
            ctx.hud.text(subWarn, ix, promptY + 10.0f * m + g, gSub, Color{255, 118, 86, 255});
        }
        ctx.hud.occupyBelowCrosshairUntil(promptY + bh + 6.0f * m);
    } else if (ps.canInteract && ps.interactKind == 5 && ctx.s.overdrive.crateActive && !ctx.s.overdrive.crateOpening) {
        const std::string hint =
            Tf("overdrive.crate_interact", "[{0}] Open Mystery Crate (Trick or Treat)", {keyE});
        const float g = 0.92f * ctx.smallFont;
        const float icoH = std::round(22.0f * m);
        const float tw = ctx.hud.textWidth(hint, g);
        const float bw = 24.0f * m + ico.width("loot_crate", icoH) + 10.0f * m + tw;
        const float bh = 36.0f * m;
        const float bx = cx - 0.5f * bw;
        const Color gold{255, 208, 42, 255};
        DrawRectangleRec(Rectangle{bx, promptY, bw, bh}, Color{14, 15, 20, 226});
        DrawRectangleLinesEx(Rectangle{bx, promptY, bw, bh}, std::max(1.2f, m), gold);
        float ix = bx + 12.0f * m;
        ix += ico.drawWithShadow("loot_crate", ix, promptY + 0.5f * (bh - icoH), icoH, gold) + 10.0f * m;
        ctx.hud.text(hint, ix, promptY + 0.5f * (bh - g), g, EVENT_WHITE);
        ctx.hud.occupyBelowCrosshairUntil(promptY + bh + 6.0f * m);
    } else if (ps.canInteract && ps.interactKind == 3 && ws.contractActive && ws.contractKind == MiniContractKind::Supply) {
        const std::string hint = Tf("events.secure_supply_crate", "[{0}] Secure supply crate", {keyE});
        const float g = 0.92f * ctx.smallFont;
        const float icoH = std::round(22.0f * m);
        const float tw = ctx.hud.textWidth(hint, g);
        const float bw = 24.0f * m + ico.width("mission_supply", icoH) + 10.0f * m + tw;
        const float bh = 36.0f * m;
        const float bx = cx - 0.5f * bw;
        DrawRectangleRec(Rectangle{bx, promptY, bw, bh}, Color{10, 18, 28, 212});
        DrawRectangleLinesEx(Rectangle{bx, promptY, bw, bh}, std::max(1.2f, m), Color{74, 232, 255, 220});
        float ix = bx + 12.0f * m;
        ix += ico.drawWithShadow("mission_supply", ix, promptY + 0.5f * (bh - icoH), icoH,
                                 Color{74, 232, 255, 255}) + 10.0f * m;
        ctx.hud.text(hint, ix, promptY + 0.5f * (bh - g), g, EVENT_WHITE);
        ctx.hud.occupyBelowCrosshairUntil(promptY + bh + 6.0f * m);
    } else if (ps.canInteract && ps.interactKind == 4) {
        // Find nearest rare loot / loan weapon in range (2.4 m exact as in core; loan weapon takes priority).
        const LootDrop* nearLoot = nullptr;
        float bestDist = 2.4f;
        bool hasLoanCandidate = false;
        for (const LootDrop& l : ctx.s.loot) {
            if (l.kind < LOOT_BUFF_DAMAGE) continue;
            if (std::fabs(l.pos.y - ps.pos.y) > 1.8f) continue;
            const float d = std::hypot(l.pos.x - ps.pos.x, l.pos.z - ps.pos.z);
            if (d >= 2.4f) continue;
            const bool isLoan = (l.kind == LOOT_RENTAL_WEAPON);
            if (isLoan && !hasLoanCandidate) {
                hasLoanCandidate = true;
                bestDist = d;
                nearLoot = &l;
            } else if (isLoan == hasLoanCandidate && d < bestDist) {
                bestDist = d;
                nearLoot = &l;
            }
        }
        if (nearLoot) {
            const Color rf = rarityColor(nearLoot->rarity, nearLoot->kind);
            const std::string rName = rarityName(nearLoot->rarity, nearLoot->kind);
            std::string hint;
            if (nearLoot->kind == LOOT_RENTAL_WEAPON) {
                std::string wName = T("events.loan_weapon", "Loan Weapon");
                if (ctx.extras.values && nearLoot->weapon >= 0 && nearLoot->weapon < WEAPON_COUNT) {
                    wName = Tw(ctx.extras.values->baseWeapon(static_cast<WeaponClass>(nearLoot->weapon)).name);
                }
                hint = Tf("events.loan_weapon_2", "[{0}] Loan Weapon: {1} ({2})", {keyE, wName, rName});
            } else {
                std::string bName = T("events.titan_plates", "Titan Plates");
                if (nearLoot->kind == LOOT_BUFF_SPEED) bName = T("events.adrenaline", "Adrenaline");
                else if (nearLoot->kind == LOOT_BUFF_DAMAGE) bName = T("events.overcharge", "Overcharge");
                hint = Tf("events.pick_up", "[{0}] Pick up {1} ({2})", {keyE, bName, rName});
            }
            const float g = 0.90f * ctx.smallFont;
            const float icoH = std::round(22.0f * m);
            const float tw = ctx.hud.textWidth(hint, g);
            const float bw = 24.0f * m + ico.width("loot_crate", icoH) + 10.0f * m + tw;
            const float bh = 36.0f * m;
            const float bx = cx - 0.5f * bw;
            DrawRectangleRec(Rectangle{bx, promptY, bw, bh}, Color{12, 14, 22, 218});
            DrawRectangleRec(Rectangle{bx, promptY, std::max(3.0f, 3.5f * m), bh}, rf);
            DrawRectangleLinesEx(Rectangle{bx, promptY, bw, bh}, std::max(1.2f, m), withAlpha(rf, 0.78f));
            float ix = bx + 12.0f * m;
            ix += ico.drawWithShadow("loot_crate", ix, promptY + 0.5f * (bh - icoH), icoH, rf) + 10.0f * m;
            ctx.hud.text(hint, ix, promptY + 0.5f * (bh - g), g, rf);
            ctx.hud.occupyBelowCrosshairUntil(promptY + bh + 6.0f * m);
        }
    }
}

// 4. Active buff timers & loan weapon badge (unified vertical Left-Edge Active Status Rail)
void drawBuffChips(const HudContext& ctx) {
    const PlayerState& ps = ctx.s.player;
    if (ps.bledOut || ps.dead) return;

    const float m = ctx.m;
    const float buffMax = ctx.extras.values ? std::max(ctx.extras.values->loot.buffDuration, 1.0f) : 45.0f;

    if (ps.overdriveRemaining > 0.05f || (ps.buffMask & (1u << 2)) != 0) {
        const float rem = ps.overdriveRemaining > 0.05f ? ps.overdriveRemaining : std::min(ps.buffDamageRemaining, ps.buffSpeedRemaining);
        const float maxOd = ctx.extras.values ? std::max(ctx.extras.values->killstreaks.overdriveDuration, 1.0f) : 15.0f;
        const std::string rightTxt = std::to_string(std::max(1, static_cast<int>(std::ceil(rem)))) + " s";
        ctx.hud.drawLeftStatusBar("streak_overdrive", T("events.overdrive", "Overdrive"), rightTxt, rem / maxOd,
                                  Color{255, 208, 54, 255}, m, ctx.smallFont);
    }
    if (ps.buffDamageRemaining > 0.05f) {
        const std::string rightTxt = std::to_string(static_cast<int>(std::ceil(ps.buffDamageRemaining))) + " s";
        ctx.hud.drawLeftStatusBar("loot_crate", T("events.overcharge", "Overcharge"), rightTxt,
                                  ps.buffDamageRemaining / buffMax, Color{230, 96, 255, 255}, m, ctx.smallFont);
    }
    if (ps.buffSpeedRemaining > 0.05f) {
        const std::string rightTxt = std::to_string(static_cast<int>(std::ceil(ps.buffSpeedRemaining))) + " s";
        ctx.hud.drawLeftStatusBar("loot_crate", T("events.adrenaline", "Adrenaline"), rightTxt,
                                  ps.buffSpeedRemaining / buffMax, Color{180, 120, 255, 255}, m, ctx.smallFont);
    }
    if (ps.hasRentalWeapon) {
        ctx.hud.drawLeftStatusBar("loot_crate", T("events.loan_weapon", "Loan Weapon"), {}, -1.0f,
                                  Color{255, 204, 52, 255}, m, ctx.smallFont);
    }
}

// 5. Killstreak stack (right edge, middle)
void drawKillstreakStack(const HudContext& ctx, float pulse) {
    if (ctx.extras.world && ctx.extras.world->scene() == Scene::Fortress) return;
    const GameState& gs = ctx.s;
    const WaveState& ws = gs.waves;
    const PlayerState& ps = gs.player;
    if (ps.bledOut || ps.dead) return;

    Icons& ico = icons();
    const float m = ctx.m;
    const KillstreakValues defKs{};
    const KillstreakValues& ks = ctx.extras.values ? ctx.extras.values->killstreaks : defKs;
    const bool ownUavActive =
        ws.uavRemaining > 0.05f && (!ctx.extras.coopActive || ws.uavOwner == ctx.extras.ownSlot);
    bool ownMortarActive = false;
    for (const MortarTarget& mt : gs.mortarTargets) {
        if (mt.remaining > 0.0f && mt.owner == ctx.extras.ownSlot) {
            ownMortarActive = true;
            break;
        }
    }
    const bool ownOverdriveActive = ps.overdriveRemaining > 0.05f || (ps.buffMask & (1u << 2)) != 0;

    struct StreakSlot {
        KillstreakKind kind;
        const char* icon;
        std::string name;
        std::string key;
        int threshold;
        bool ready;
        bool active;
        Color color;
    };
    static constexpr std::array<KeyAction, KILLSTREAK_SLOTS> STREAK_ACTIONS = {
        KeyAction::Killstreak1,
        KeyAction::Killstreak2,
        KeyAction::Killstreak3,
    };
    std::array<StreakSlot, KILLSTREAK_SLOTS> slots{};
    for (int i = 0; i < KILLSTREAK_SLOTS; ++i) {
        const KillstreakKind kind = ctx.extras.killstreaks[static_cast<std::size_t>(i)];
        const std::string key = keyFor(ctx.extras, STREAK_ACTIONS[static_cast<std::size_t>(i)]);
        const bool ready = (ps.streakReadyMask & static_cast<std::uint8_t>(1u << i)) != 0;
        const int threshold = killstreakKills(ks, kind);
        switch (kind) {
        case KillstreakKind::Uav:
            slots[static_cast<std::size_t>(i)] = {
                kind, "streak_uav", T("events.uav", "UAV"), key, threshold, ready, ownUavActive,
                Color{72, 232, 255, 255}};
            break;
        case KillstreakKind::MortarStrike:
            slots[static_cast<std::size_t>(i)] = {
                kind, "streak_mortar", T("events.mortar", "Mortar"), key, threshold, ready,
                ownMortarActive, Color{255, 132, 54, 255}};
            break;
        case KillstreakKind::Overdrive:
            slots[static_cast<std::size_t>(i)] = {
                kind, "streak_overdrive", T("events.overdrive", "Overdrive"), key, threshold, ready,
                ownOverdriveActive, Color{255, 208, 52, 255}};
            break;
        default: {
            const KillstreakInfo info = killstreakInfo(kind);
            const Color color{static_cast<unsigned char>((info.color >> 16) & 0xFFu),
                              static_cast<unsigned char>((info.color >> 8) & 0xFFu),
                              static_cast<unsigned char>(info.color & 0xFFu), 255};
            slots[static_cast<std::size_t>(i)] = {kind, info.icon, T(info.shortKey, info.shortDefault),
                                                  key, threshold, ready,
                                                  killstreakHudActive(kind, ctx), color};
            break;
        }
        }
    }

    const float slotW = 148.0f * m;
    const float slotH = 40.0f * m;
    const float gap = 6.0f * m;
    const float sx = static_cast<float>(ctx.width) - 36.0f * m - slotW;
    const float stackH = static_cast<float>(KILLSTREAK_SLOTS) * slotH + static_cast<float>(KILLSTREAK_SLOTS - 1) * gap;
    const float headerH = ctx.hardcore ? 0.0f : 24.0f * m;
    const float idealSy = 0.46f * static_cast<float>(ctx.height) - 0.5f * stackH;
    const float minSy = ctx.hud.topRightUntil() + headerH + 10.0f * m;
    // Leave clean breathing room above bottom-right field ring + optional status pill (~44*m).
    const float maxSy = ctx.hud.bottomRightUntil() - stackH - 48.0f * m;
    float sy = std::max(minSy, std::min(idealSy, maxSy));

    // Compact streak counter above the 3 killstreak cards (hidden in hardcore, only ready icons shown).
    if (!ctx.hardcore) {
        const std::string streakStr = Tf("events.streak", "Streak {0}", {std::to_string(ps.killstreak)});
        const float g = 0.76f * ctx.smallFont;
        const float tw = ctx.hud.textWidth(streakStr, g);
        DrawRectangleRec(Rectangle{sx, sy - 24.0f * m, slotW, 20.0f * m}, Color{10, 14, 20, 185});
        ctx.hud.text(streakStr, sx + slotW - tw - 8.0f * m, sy - 22.0f * m, g, Color{255, 224, 128, 255});
    }

    const bool empLocked = ps.empRemaining > 0.01f;
    for (int i = 0; i < KILLSTREAK_SLOTS; ++i) {
        const StreakSlot& st = slots[static_cast<std::size_t>(i)];
        // "TARGETING" / "DEPLOYING": mortar, napalm/A-10 tablet, or sentry placement mode active.
        const bool targetingSlot = (st.kind == KillstreakKind::MortarStrike && ps.mortarAiming) ||
                                   (st.kind == KillstreakKind::Napalm && ps.ksAirstrike.napalmAiming) ||
                                   (st.kind == KillstreakKind::A10Strafe && ps.ksAirstrike.a10Aiming) ||
                                   (st.kind == KillstreakKind::PlayerSentry && ps.ksTurret.sentryPreview);
        if (ctx.hardcore && !st.ready && !st.active && !targetingSlot) {
            sy += slotH + gap;
            continue;
        }
        const Color targetGreen{56, 245, 118, 255};
        const Color empCyan{96, 185, 238, 215};
        const float alpha = empLocked ? 0.42f : ((st.ready || st.active || targetingSlot) ? 1.0f : 0.46f);
        const Color edge = empLocked
                               ? empCyan
                               : (targetingSlot ? targetGreen
                                                : (st.ready ? st.color
                                                            : (st.active ? Color{140, 255, 155, 255}
                                                                         : Color{95, 110, 128, 170})));
        const Color bg = empLocked ? Color{10, 18, 28, 185}
                                   : (targetingSlot ? Color{12, 30, 20, 228}
                                                    : (st.ready ? Color{16, 24, 34, 224} : Color{10, 14, 20, 165}));
        DrawRectangleRec(Rectangle{sx, sy, slotW, slotH}, bg);
        DrawRectangleRec(Rectangle{sx + slotW - std::max(3.0f, 3.5f * m), sy, std::max(3.0f, 3.5f * m), slotH},
                         withAlpha(edge, (!empLocked && (st.ready || targetingSlot)) ? (0.72f + 0.28f * pulse) : alpha));
        DrawRectangleLinesEx(Rectangle{sx, sy, slotW, slotH},
                             (!empLocked && (st.ready || targetingSlot)) ? std::max(1.4f, 1.5f * m) : 1.0f,
                             withAlpha(edge, (!empLocked && (st.ready || targetingSlot)) ? (0.55f + 0.45f * pulse) : 0.35f));

        // Keycap left
        const float gk = 0.72f * ctx.smallFont;
        const std::string cap = "[" + st.key + "]";
        ctx.hud.text(cap, sx + 8.0f * m, sy + 0.5f * (slotH - gk), gk,
                     empLocked ? withAlpha(empCyan, 0.58f)
                               : (targetingSlot ? targetGreen : (st.ready ? st.color : withAlpha(EVENT_WHITE, 0.55f))));

        // Icon
        const float icoH = std::round(22.0f * m);
        const float ix = sx + 36.0f * m;
        ico.drawWithShadow(st.icon, ix, sy + 0.5f * (slotH - icoH), icoH,
                           withAlpha(empLocked ? empCyan
                                               : (targetingSlot ? targetGreen : (st.ready || st.active ? st.color : EVENT_WHITE)),
                                     alpha));

        // Name & progress
        const float tx = ix + ico.width(st.icon, icoH) + 8.0f * m;
        const float gn = 0.78f * ctx.smallFont;
        ctx.hud.text(st.name, tx, sy + 5.0f * m, gn,
                     withAlpha(empLocked ? EVENT_WHITE : (targetingSlot ? targetGreen : (st.ready ? st.color : EVENT_WHITE)),
                               alpha));
        const float subG = 0.66f * ctx.smallFont;
        if (empLocked && (st.ready || st.active || targetingSlot)) {
            ctx.hud.text(T("bosses.emp", "EMP"), tx, sy + 21.0f * m, subG, withAlpha(empCyan, 0.85f));
        } else if (targetingSlot) {
            const char* statusTxt = (st.kind == KillstreakKind::PlayerSentry)
                                        ? T("events.deploying", "DEPLOYING")
                                        : T("events.targeting", "TARGETING");
            ctx.hud.text(statusTxt, tx, sy + 21.0f * m, subG, withAlpha(targetGreen, 0.85f + 0.15f * pulse));
        } else if (st.ready) {
            ctx.hud.text(Tw("READY"), tx, sy + 21.0f * m, subG, withAlpha(st.color, 0.80f + 0.20f * pulse));
        } else if (st.active) {
            ctx.hud.text(Tw("ACTIVE"), tx, sy + 21.0f * m, subG, Color{140, 255, 160, 255});
        } else {
            const int progress = killstreakProgress(ps.killstreak, st.threshold);
            const std::string num = std::to_string(progress) + "/" + std::to_string(st.threshold);
            ctx.hud.text(num, tx, sy + 21.0f * m, subG, withAlpha(EVENT_WHITE, 0.58f));
        }
        sy += slotH + gap;
    }
}

// 6. UAV active: left-edge status bar (with trigger attribution in co-op) + enemy wallhack + compass
void drawUavHud(const HudContext& ctx) {
    const GameState& gs = ctx.s;
    const WaveState& ws = gs.waves;
    const PlayerState& ps = gs.player;
    if (ws.uavRemaining <= 0.05f) return;

    const float m = ctx.m;
    const float cx = 0.5f * static_cast<float>(ctx.width);
    const float t = static_cast<float>(ctx.gameTime);
    const bool empRadarOff = ps.empRemaining > 0.01f || ps.overdrive.hudDisruptRemaining > 0.01f;
    const float uavMax = ctx.extras.values ? std::max(ctx.extras.values->killstreaks.uavDuration, 1.0f) : 25.0f;
    const float ratio = std::clamp(ws.uavRemaining / uavMax, 0.0f, 1.0f);
    const std::string secStr = std::to_string(std::max(1, static_cast<int>(std::ceil(ws.uavRemaining)))) + " s";
    const bool otherUav = ctx.extras.coopActive && ws.uavOwner >= 0 && ws.uavOwner != ctx.extras.ownSlot;
    std::string uavLabel;
    std::string uavRight = secStr;
    if (empRadarOff) {
        uavLabel = T("bosses.emp_no_signal", "EMP · NO SIGNAL");
        uavRight.clear();
    } else if (otherUav) {
        std::string ownerName;
        for (const TeammateState& tm : gs.teammates) {
            if (tm.slot == ws.uavOwner && !tm.name.empty()) {
                ownerName = tm.name;
                break;
            }
        }
        if (ownerName.empty()) ownerName = Tw("Team");
        uavLabel = std::string(T("events.uav", "UAV")) + " (" + ownerName + ")";
    } else {
        uavLabel = T("events.uav", "UAV");
    }
    const Color cyan = empRadarOff ? Color{110, 178, 225, 200} : Color{68, 232, 255, 255};
    ctx.hud.drawLeftStatusBar("streak_uav", uavLabel, uavRight, empRadarOff ? -1.0f : ratio, cyan, m, ctx.smallFont);

    // Enemy wallhack diamonds in view + compass ticks (completely blocked under EMP!)
    if (empRadarOff) return;

    const float aspect = static_cast<float>(ctx.width) / std::max(static_cast<float>(ctx.height), 1.0f);
    const float radarWave = 0.62f + 0.38f * std::sin(t * 4.8f);
    for (std::size_t i = 0; i < gs.soldiers.size(); ++i) {
        const SoldierState& enemy = gs.soldiers[i];
        if (!enemy.alive) continue;
        const bool isHvt = ws.contractActive && ws.contractKind == MiniContractKind::Hvt &&
                           ws.contractTargetIndex == static_cast<int>(i);
        const Color diamondColor =
            isHvt ? withAlpha(Color{226, 186, 86, 255}, 0.72f)
                  : withAlpha(Color{255, 76, 62, 255}, 0.85f * radarWave);

        float sxNorm = 0.0f, syNorm = 0.0f;
        const float diamondY =
            enemy.type == EnemyType::CommanderVex ? (1.25f * std::max(1.0f, enemy.figure.bulk)) : 1.32f;
        if (projectPoint(ctx.camera, aspect, enemy.figure.pos + Vec3{0.0f, diamondY, 0.0f}, &sxNorm, &syNorm)) {
            const float x = sxNorm * static_cast<float>(ctx.width);
            const float y = syNorm * static_cast<float>(ctx.height);
            if (x >= 16.0f && x <= static_cast<float>(ctx.width) - 16.0f && y >= 16.0f &&
                y <= static_cast<float>(ctx.height) - 16.0f) {
                const float dist = std::max(length(enemy.figure.pos - ctx.camera.eye), 2.0f);
                const float rad = std::clamp(220.0f / dist, 7.5f, 18.0f) * m;
                const float thickness = std::max(1.6f, 1.8f * m);
                ctx.hud.drawLineAA({x, y - rad}, {x + rad, y}, thickness, diamondColor);
                ctx.hud.drawLineAA({x + rad, y}, {x, y + rad}, thickness, diamondColor);
                ctx.hud.drawLineAA({x, y + rad}, {x - rad, y}, thickness, diamondColor);
                ctx.hud.drawLineAA({x - rad, y}, {x, y - rad}, thickness, diamondColor);
            }
        }

        // Compass tick aligned directly on the top-center compass bar (except Hardcore)
        if (!ctx.hardcore && (!ctx.extras.settings || ctx.extras.settings->compassEnabled)) {
            const float targetYaw = yawTo(ctx.camera.eye, enemy.figure.pos);
            const float diff = angleDiff(ctx.camera.yaw, targetYaw);
            const float halfCompass = degToRad(70.0f);
            if (std::fabs(diff) <= halfCompass) {
                const float cWidth = ctx.hud.compassWidth() > 1.0f ? ctx.hud.compassWidth() : (440.0f * m);
                const float kx = cx + (diff / halfCompass) * (0.5f * cWidth);
                const float ky = ctx.hud.compassCenterY() > 1.0f ? ctx.hud.compassCenterY() : (48.0f * m);
                ctx.hud.drawCircleAA({kx, ky}, 3.6f * m, diamondColor);
            }
        }
    }
}

// 6b. Co-op team killstreak banner (subtle top-center, clearly shows who triggered it)
void drawTeamStreakBanner(const HudContext& ctx) {
    if (!ctx.extras.coopActive || ctx.extras.teamStreakSince < 0.0f || ctx.extras.teamStreakSince >= 2.6f ||
        ctx.extras.teamStreakKind < 0 || ctx.extras.teamStreakKind >= KILLSTREAK_COUNT || ctx.extras.scoreboardOpen) {
        return;
    }

    const float since = ctx.extras.teamStreakSince;
    const float fadeIn = std::clamp(since / 0.14f, 0.0f, 1.0f);
    const float fadeOut = 1.0f - std::clamp((since - 2.10f) / 0.50f, 0.0f, 1.0f);
    const float alpha = fadeIn * fadeOut;
    if (alpha <= 0.01f) return;

    Icons& ico = icons();
    const float m = ctx.m;
    const float cx = 0.5f * static_cast<float>(ctx.width);

    const char* icoName = ctx.extras.teamStreakKind == 0
                              ? "streak_uav"
                              : (ctx.extras.teamStreakKind == 1 ? "streak_mortar" : "streak_overdrive");
    std::string streakName = ctx.extras.teamStreakKind == 0
                                 ? T("events.uav", "UAV")
                                 : (ctx.extras.teamStreakKind == 1
                                        ? T("events.mortar_strike", "Mortar Strike")
                                        : T("events.combat_overdrive", "Combat Overdrive"));
    Color accent = ctx.extras.teamStreakKind == 0
                       ? Color{72, 232, 255, 255}
                       : (ctx.extras.teamStreakKind == 1 ? Color{255, 168, 66, 255} : Color{255, 208, 52, 255});
    if (ctx.extras.teamStreakKind >= static_cast<int>(KillstreakKind::JammerPulse)) {
        const KillstreakInfo ki = killstreakInfo(static_cast<KillstreakKind>(ctx.extras.teamStreakKind));
        icoName = ki.icon;
        streakName = T(ki.nameKey, ki.nameDefault);
        accent = Color{static_cast<unsigned char>((ki.color >> 16) & 0xFFu),
                       static_cast<unsigned char>((ki.color >> 8) & 0xFFu),
                       static_cast<unsigned char>(ki.color & 0xFFu), 255};
    }
    const std::string textStr = Tf("events.activated", "{0} activated {1}",
                                   {ctx.extras.teamStreakName.empty() ? std::string(Tw("Team")) : ctx.extras.teamStreakName,
                                    streakName});
    const float g = 0.78f * ctx.smallFont;
    const float icoH = std::round(17.0f * m);
    const float pw = 22.0f * m + ico.width(icoName, icoH) + 8.0f * m + ctx.hud.textWidth(textStr, g);
    const float ph = 26.0f * m;
    const float px = cx - 0.5f * pw;
    const float py = ctx.hud.topOccupiedUntil() + 3.0f * m;
    DrawRectangleRec(Rectangle{px, py, pw, ph}, withAlpha(Color{10, 15, 22, 204}, alpha));
    DrawRectangleRec(Rectangle{px, py, std::max(2.5f, 3.0f * m), ph}, withAlpha(accent, alpha));
    DrawRectangleLinesEx(Rectangle{px, py, pw, ph}, 1.0f, withAlpha(accent, 0.55f * alpha));
    float ix = px + 10.0f * m;
    ix += ico.drawWithShadow(icoName, ix, py + 0.5f * (ph - icoH), icoH, withAlpha(accent, alpha)) + 8.0f * m;
    ctx.hud.text(textStr, ix, py + 0.5f * (ph - g), g, withAlpha(EVENT_WHITE, 0.94f * alpha));
    ctx.hud.occupyTopUntil(py + ph + 4.0f * m);
}

// 6c. Hardcore co-op friendly-fire warning banner (visible even in minimal HUD!)
void drawFriendlyFireBanner(const HudContext& ctx) {
    if (!ctx.extras.coopActive || ctx.extras.friendlyFireSince < 0.0f || ctx.extras.scoreboardOpen) return;

    const float duration = ctx.extras.friendlyFireDowned ? 3.0f : 2.1f;
    const float since = ctx.extras.friendlyFireSince;
    if (since >= duration) return;

    const float fadeIn = std::clamp(since / 0.10f, 0.0f, 1.0f);
    const float fadeOut = 1.0f - std::clamp((since - (duration - 0.45f)) / 0.45f, 0.0f, 1.0f);
    const float alpha = fadeIn * fadeOut;
    if (alpha <= 0.01f) return;

    Icons& ico = icons();
    const float m = ctx.m;
    const float cx = 0.5f * static_cast<float>(ctx.width);
    const bool victim = ctx.extras.friendlyFireAsVictim;
    const bool downed = ctx.extras.friendlyFireDowned;
    const std::string name = ctx.extras.friendlyFireName.empty() ? std::string(Tw("Teammate")) : ctx.extras.friendlyFireName;
    const std::string title = victim ? T("hardcore.self_hit", "SELF-HIT!")
                                     : T("hardcore.friendly_fire_2", "FRIENDLY FIRE!");
    const std::string sub = victim
                                ? (downed ? Tf("hardcore.downed_by_through_friendly_fire", "Downed by {0} through Friendly Fire!", {name})
                                          : Tf("hardcore.hit_by_friendly_fire", "Hit by {0} (Friendly Fire)", {name}))
                                : (downed ? Tf("hardcore.downed_by_friendly_fire", "{0} downed by Friendly Fire!", {name})
                                          : Tf("hardcore.careful_you_hit", "Careful! You hit {0}!", {name}));
    const Color accent = (victim || downed) ? Color{255, 68, 56, 255} : Color{255, 168, 52, 255};
    const Color bg = (victim || downed) ? Color{44, 10, 10, 224} : Color{38, 22, 8, 220};
    const float g1 = 0.96f * ctx.smallFont;
    const float g2 = 0.76f * ctx.smallFont;
    const float icoH = std::round(22.0f * m);
    const float icoW = ico.width("hardcore", icoH) + 10.0f * m;
    const float textW = std::max(ctx.hud.textWidth(title, g1), ctx.hud.textWidth(sub, g2));
    const float boxW = std::max(280.0f * m, 28.0f * m + icoW + textW);
    const float boxH = std::round(48.0f * m);
    const float bx = cx - 0.5f * boxW;
    const float by = ctx.hud.topOccupiedUntil() + 5.0f * m;
    DrawRectangleRec(Rectangle{bx, by, boxW, boxH}, withAlpha(bg, alpha));
    DrawRectangleRec(Rectangle{bx, by, std::max(3.0f, 4.0f * m), boxH}, withAlpha(accent, alpha));
    DrawRectangleLinesEx(Rectangle{bx, by, boxW, boxH}, std::max(1.2f, 1.4f * m), withAlpha(accent, 0.78f * alpha));
    const float ix = bx + 13.0f * m;
    ico.drawWithShadow("hardcore", ix, by + 0.5f * (boxH - icoH), icoH, withAlpha(accent, alpha));
    ctx.hud.text(title, ix + icoW, by + 6.0f * m, g1, withAlpha(accent, alpha));
    ctx.hud.text(sub, ix + icoW, by + 9.0f * m + g1, g2, withAlpha(Color{255, 236, 226, 255}, 0.95f * alpha));
    ctx.hud.occupyTopUntil(by + boxH + 5.0f * m);
}

// 7. Mortar danger warning: only when genuinely in danger (VEX, own strike, or Hardcore FF)
void drawMortarDanger(const HudContext& ctx) {
    const float m = ctx.m;
    const float cx = 0.5f * static_cast<float>(ctx.width);
    const float t = static_cast<float>(ctx.gameTime);
    for (const MortarTarget& mt : ctx.s.mortarTargets) {
        if (mt.remaining <= 0.0f) continue;
        const bool danger = (mt.owner < 0) || (mt.owner == ctx.extras.ownSlot) || ctx.s.waves.hardcore;
        if (!danger) continue;
        const float d = std::hypot(mt.pos.x - ctx.camera.eye.x, mt.pos.z - ctx.camera.eye.z);
        if (d <= mt.radius + 2.5f) {
            const std::string warn = T("events.mortar_impact", "MORTAR IMPACT!");
            const float g = 1.05f * ctx.smallFont;
            const float tw = ctx.hud.textWidth(warn, g);
            const float bw = tw + 30.0f * m;
            const float bh = 34.0f * m;
            const float bx = cx - 0.5f * bw;
            const float by = std::min(0.5f * static_cast<float>(ctx.height) - 110.0f * m,
                                      ctx.hud.aboveCrosshairUntil() - bh);
            const float pWarn = 0.55f + 0.45f * std::sin(t * 16.0f);
            DrawRectangleRec(Rectangle{bx, by, bw, bh}, withAlpha(Color{150, 18, 14, 225}, pWarn));
            DrawRectangleLinesEx(Rectangle{bx, by, bw, bh}, std::max(1.5f, 1.8f * m), Color{255, 195, 72, 255});
            ctx.hud.text(warn, cx - 0.5f * tw, by + 0.5f * (bh - g), g, Color{255, 232, 140, 255});
            ctx.hud.occupyAboveCrosshairUntil(by - 6.0f * m);
            break;
        }
    }
}

// 8. Mortar targeter laser HUD (laser reticle, distance, roof warning & control bar)
void drawMortarTargeter(const HudContext& ctx) {
    const PlayerState& ps = ctx.s.player;
    if (ps.dead || ps.downed || ps.bledOut || !ps.mortarAiming || ps.ksAirstrike.napalmAiming ||
        ps.ksAirstrike.a10Aiming) {
        return;
    }

    Icons& ico = icons();
    const float m = ctx.m;
    const float cx = 0.5f * static_cast<float>(ctx.width);
    const float cy = 0.5f * static_cast<float>(ctx.height);
    const float margin = 26.0f * m;
    const float t = static_cast<float>(ctx.gameTime);

    bool valid = ps.mortarTargetValid;
    bool roofBlocked = ps.mortarRoofBlocked;
    float distance = valid ? length(ps.mortarTargetPos - ctx.camera.eye) : 0.0f;
    if (ctx.extras.world) {
        const MortarPreview mp = computeMortarPreview(*ctx.extras.world, ctx.s, ctx.camera);
        valid = mp.valid;
        roofBlocked = mp.roofBlocked;
        distance = mp.distance;
    }

    const Color targetGreen{60, 250, 122, 255};
    const Color warnOrange{255, 174, 42, 255};
    const Color activeColor = !valid ? Color{150, 220, 175, 185} : (roofBlocked ? warnOrange : targetGreen);

    // Central laser reticle (ring + 4 outer ticks + center dot)
    const float r = 16.0f * m;
    const float thickness = std::max(1.5f, 1.8f * m);
    ctx.hud.drawRingAA(Vector2{cx, cy}, r - thickness, r, 0.0f, 360.0f, withAlpha(activeColor, 0.90f));
    const float tickIn = r + 3.0f * m;
    const float tickOut = r + 9.0f * m;
    ctx.hud.drawLineAA({cx - tickOut, cy}, {cx - tickIn, cy}, thickness, activeColor);
    ctx.hud.drawLineAA({cx + tickIn, cy}, {cx + tickOut, cy}, thickness, activeColor);
    ctx.hud.drawLineAA({cx, cy - tickOut}, {cx, cy - tickIn}, thickness, activeColor);
    ctx.hud.drawLineAA({cx, cy + tickIn}, {cx, cy + tickOut}, thickness, activeColor);
    ctx.hud.drawCircleAA(Vector2{cx, cy}, 2.4f * m, activeColor);

    if (valid) {
        const std::string distTxt = std::to_string(static_cast<int>(std::lround(distance))) + " m";
        const float gd = 0.80f * ctx.smallFont;
        const float dw = ctx.hud.textWidth(distTxt, gd);
        const float dx = cx + tickOut + 14.0f * m;
        const float dy = cy - 0.5f * gd;
        DrawRectangleRec(Rectangle{dx - 6.0f * m, dy - 3.0f * m, dw + 12.0f * m, gd + 6.0f * m}, Color{8, 14, 12, 175});
        ctx.hud.text(distTxt, dx, dy, gd, activeColor);
    } else {
        const std::string hint = T("events.mark_a_ground_target_point", "Mark a ground target point");
        const float gh = 0.84f * ctx.smallFont;
        const float tw = ctx.hud.textWidth(hint, gh);
        const float bw = tw + 22.0f * m;
        const float bh = 28.0f * m;
        DrawRectangleRec(Rectangle{cx - 0.5f * bw, cy + 44.0f * m, bw, bh}, Color{10, 16, 14, 196});
        DrawRectangleLinesEx(Rectangle{cx - 0.5f * bw, cy + 44.0f * m, bw, bh}, 1.2f, withAlpha(activeColor, 0.65f));
        ctx.hud.text(hint, cx - 0.5f * tw, cy + 44.0f * m + 0.5f * (bh - gh), gh, EVENT_WHITE);
    }

    if (valid && roofBlocked) {
        const std::string roofWarn = T("events.no_clear_sky_roof_in", "NO CLEAR SKY – roof in the way");
        const float gw = 0.90f * ctx.smallFont;
        const float tw = ctx.hud.textWidth(roofWarn, gw);
        const float bw = tw + 28.0f * m;
        const float bh = 32.0f * m;
        const float bx = cx - 0.5f * bw;
        const float by = cy - 68.0f * m;
        const float pRoof = 0.72f + 0.28f * std::sin(t * 9.0f);
        DrawRectangleRec(Rectangle{bx, by, bw, bh}, Color{28, 18, 8, 220});
        DrawRectangleRec(Rectangle{bx, by, std::max(3.0f, 3.5f * m), bh}, warnOrange);
        DrawRectangleLinesEx(Rectangle{bx, by, bw, bh}, std::max(1.3f, 1.5f * m), withAlpha(warnOrange, pRoof));
        ctx.hud.text(roofWarn, cx - 0.5f * tw, by + 0.5f * (bh - gw), gw, Color{255, 212, 118, 255});
    }

    // Control bar bottom-center
    const std::string kFire = keyFor(ctx.extras, KeyAction::Fire);
    const std::string kZoom = keyFor(ctx.extras, KeyAction::Aim);
    KeyAction mortarCancelAction = KeyAction::Weapon1;
    static constexpr std::array<KeyAction, KILLSTREAK_SLOTS> STREAK_ACTIONS = {
        KeyAction::Killstreak1,
        KeyAction::Killstreak2,
        KeyAction::Killstreak3,
    };
    for (int i = 0; i < KILLSTREAK_SLOTS; ++i) {
        if (ctx.extras.killstreaks[static_cast<std::size_t>(i)] == KillstreakKind::MortarStrike) {
            mortarCancelAction = STREAK_ACTIONS[static_cast<std::size_t>(i)];
            break;
        }
    }
    const std::string kCancel = keyFor(ctx.extras, mortarCancelAction);
    const std::string ctrlTxt =
        Tf("events.call_in_zoom_cancel", "[{0}] Call in  ·  [{1}] Zoom  ·  [{2}] Cancel", {kFire, kZoom, kCancel});
    const float gb = 0.86f * ctx.smallFont;
    const float icoH = std::round(20.0f * m);
    const float tw = ctx.hud.textWidth(ctrlTxt, gb);
    const float bw = 26.0f * m + ico.width("streak_mortar", icoH) + 10.0f * m + tw;
    const float bh = 34.0f * m;
    const float bx = cx - 0.5f * bw;
    const float by = std::min(static_cast<float>(ctx.height) - margin - 86.0f * m,
                              ctx.hud.bottomCenterUntil() - bh);
    const Color frame = roofBlocked ? warnOrange : targetGreen;
    ctx.hud.drawRoundedRectAA(Rectangle{bx, by, bw, bh}, 0.25f, 1.6f * m, Color{10, 18, 14, 210},
                              withAlpha(frame, 0.85f));
    float ix = bx + 11.0f * m;
    ix += ico.drawWithShadow("streak_mortar", ix, by + 0.5f * (bh - icoH), icoH, frame) + 10.0f * m;
    ctx.hud.text(ctrlTxt, ix, by + 0.5f * (bh - gb), gb, EVENT_WHITE);
    ctx.hud.occupyBottomCenterUntil(by - 8.0f * m);
}

// --- v3.0 Overdrive Hazard Banner (NO red — strictly black & yellow hazard tape!) ---
void drawOverdriveHazardBanner(const HudContext& ctx, float pulse) {
    const float since = ctx.extras.overdriveEngagedSince;
    const int kind = ctx.extras.overdriveEngagedKind;
    const float tStart = (kind == 1) ? 1.0f : 0.0f;
    const float tEnd = (kind == 1) ? 5.2f : 3.4f;
    if (kind <= 0 || since < tStart || since >= tEnd) return;

    const float m = ctx.m;
    const float cx = 0.5f * static_cast<float>(ctx.width);
    const float localT = since - tStart;
    const float duration = tEnd - tStart;
    const float alpha = smoothstep(localT / 0.16f) * (1.0f - smoothstep((localT - (duration - 0.55f)) / 0.55f));
    if (alpha <= 0.01f) return;

    const std::string title =
        (kind == 1) ? std::string(T("overdrive.banner_title", "OVERDRIVE ACTIVE // SAFETIES OFF"))
                    : std::string(T("overdrive.banner_continue", "OVERDRIVE CONTINUES // ESCALATING"));
    const std::string sub = T("overdrive.banner_sub", "Chaos Mutators, Run-Upgrades, Mystery Crates & Duels unlocked");

    const float gTitle = 1.12f * ctx.mediumFont;
    const float gSub = 0.88f * ctx.smallFont;
    const float textW = std::max(ctx.hud.textWidth(title, gTitle), ctx.hud.textWidth(sub, gSub));
    const float boxW = std::min(static_cast<float>(ctx.width) - 80.0f * m, std::max(540.0f * m, textW + 74.0f * m));
    const float stripeH = std::round(7.0f * m);
    const float boxH = std::round(86.0f * m);
    const float bx = cx - 0.5f * boxW;
    const float by = ctx.hud.topOccupiedUntil() + 10.0f * m;

    const Color hazBlack{12, 13, 16, 255};
    const Color hazYellow{255, 208, 28, 255};
    const Color hazGoldBright{255, 232, 112, 255};

    DrawRectangleRec(Rectangle{bx, by, boxW, boxH}, withAlpha(hazBlack, 0.94f * alpha));
    // Black-and-yellow hazard stripes on top and bottom border strips (strictly no red)
    const float segW = 18.0f * m;
    const int nSeg = static_cast<int>(std::ceil(boxW / segW));
    for (int i = 0; i < nSeg; ++i) {
        const float sx = bx + static_cast<float>(i) * segW;
        const float sw = std::min(segW, bx + boxW - sx);
        const Color col = (i % 2 == 0) ? hazYellow : hazBlack;
        DrawRectangleRec(Rectangle{sx, by, sw, stripeH}, withAlpha(col, 0.96f * alpha));
        DrawRectangleRec(Rectangle{sx, by + boxH - stripeH, sw, stripeH}, withAlpha(col, 0.96f * alpha));
    }
    DrawRectangleLinesEx(Rectangle{bx, by, boxW, boxH}, std::max(1.5f, 1.8f * m),
                         withAlpha(hazYellow, (0.78f + 0.22f * pulse) * alpha));

    const float twTitle = ctx.hud.textWidth(title, gTitle);
    const float twSub = ctx.hud.textWidth(sub, gSub);
    ctx.hud.textOutline(title, cx - 0.5f * twTitle, by + stripeH + 10.0f * m, gTitle, withAlpha(hazGoldBright, alpha));
    ctx.hud.text(sub, cx - 0.5f * twSub, by + stripeH + 15.0f * m + gTitle, gSub, withAlpha(EVENT_WHITE, 0.92f * alpha));
    ctx.hud.occupyTopUntil(by + boxH + 8.0f * m);
}

// --- v3.0 Evacuate vs. Overdrive 20s Top-Center Tactical Vote Panel ([F5] / [F6]) ---
void drawOverdriveVoteStrip(const HudContext& ctx, float pulse) {
    const OverdriveWorldState& ow = ctx.s.overdrive;
    if (!ow.evacVoteActive || ctx.s.waves.phase != WavePhase::Break || ctx.s.player.dead) return;

    Icons& ico = icons();
    const float m = ctx.m;
    const float cx = 0.5f * static_cast<float>(ctx.width);
    const int remSec = std::max(1, static_cast<int>(std::ceil(ow.evacVoteRemaining)));
    const float voteDur = ctx.extras.values ? std::max(ctx.extras.values->overdrive.voteDuration, 1.0f) : 20.0f;
    const float frac = std::clamp(ow.evacVoteRemaining / voteDur, 0.0f, 1.0f);
    const bool continuing = ow.active;
    const bool urgent = remSec <= 5;

    const int ownSlot = std::clamp<int>(ctx.extras.ownSlot, 0, MAX_COOP_PLAYERS - 1);
    const std::uint16_t ownBit = ctx.extras.coopActive ? static_cast<std::uint16_t>(1u << ownSlot) : 1u;
    const bool votedEvac = (ow.voteEvacMask & ownBit) != 0u;
    const bool votedOd = (ow.voteOverdriveMask & ownBit) != 0u;

    int evacCount = 0;
    int odCount = 0;
    if (ctx.extras.coopActive) {
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            const std::uint16_t b = static_cast<std::uint16_t>(1u << p);
            if ((ow.voteEvacMask & b) != 0u) ++evacCount;
            if ((ow.voteOverdriveMask & b) != 0u) ++odCount;
        }
    }

    const int step = ctx.extras.values ? std::max(ctx.extras.values->overdrive.voteEveryWaves, 1) : 5;
    const int fromW = ctx.extras.values ? ctx.extras.values->overdrive.fromWave : 7;
    const int xpBase = ctx.extras.values ? ctx.extras.values->overdrive.evacXpBase : 1500;
    const int xpStep = ctx.extras.values ? ctx.extras.values->overdrive.evacXpStep : 1500;
    const int evacXp = xpBase + std::max((ctx.s.waves.wave - fromW) / step, 0) * xpStep;

    const std::string keyEvac = keyFor(ctx.extras, KeyAction::OverdriveChoice1);
    const std::string keyOd = keyFor(ctx.extras, KeyAction::OverdriveChoice2);
    const std::string windowTitle = T("overdrive.vote_window_title", "EXTRACTION WINDOW");
    const bool showCoopVote = ctx.extras.coopActive && !ctx.extras.onlineSolo && !ctx.s.teammates.empty();
    const std::string tieHint = showCoopVote
                                    ? std::string(T("overdrive.vote_tie_coop", "Majority wins · Tie/timeout -> Overdrive"))
                                    : std::string(T("overdrive.vote_tie_solo", "Choose your next objective"));
    const std::string evacTitle = T("overdrive.vote_evac_title", "EVACUATE");
    const std::string evacSub = T("overdrive.vote_evac_hold", "Hold Central Yard 45s");
    const std::string evacCta = T("overdrive.vote_evac_cta", "Evacuate & Cash Out");
    const std::string odTitle = continuing ? std::string(T("overdrive.vote_continue_title", "CONTINUE OVERDRIVE"))
                                           : std::string(T("overdrive.vote_overdrive_title", "ENGAGE OVERDRIVE"));
    const std::string odSub = T("overdrive.vote_overdrive_sub", "Chaos Mutators, Upgrades, Crates & Duels");
    const std::string odCta = continuing ? std::string(T("overdrive.vote_continue_cta", "Keep Escalating"))
                                         : std::string(T("overdrive.vote_overdrive_cta", "Push Into Chaos"));
    const std::string votedLabel = T("overdrive.vote_voted", "VOTED");
    const std::string orLabel = T("overdrive.vote_or", "OR");

    const Color hazBlack{12, 13, 16, 255};
    const Color hazYellow{255, 208, 28, 255};
    const Color hazGoldBright{255, 228, 118, 255};
    const Color emerald{72, 240, 148, 255};

    const float panelW = std::min(static_cast<float>(ctx.width) - 64.0f * m, std::round(760.0f * m));
    const float headerH = std::round(36.0f * m);
    const float progH = std::max(3.0f, 3.5f * m);
    const float pad = 12.0f * m;
    const float cardH = std::round(112.0f * m);
    const float cardGap = 22.0f * m;
    const float panelH = headerH + progH + pad + cardH + pad;
    const float bx = cx - 0.5f * panelW;
    const float by = ctx.hud.topOccupiedUntil() + 12.0f * m;

    // Soft outer ambient glow + unified dark tactical frame
    ctx.hud.drawRoundedRectAA(Rectangle{bx - 4.0f * m, by - 4.0f * m, panelW + 8.0f * m, panelH + 8.0f * m},
                            0.09f, 0.0f, withAlpha(hazYellow, 0.09f + 0.06f * pulse), BLANK);
    ctx.hud.drawRoundedRectAA(Rectangle{bx, by, panelW, panelH}, 0.08f, std::max(1.2f, 1.5f * m),
                            Color{10, 14, 21, 240}, withAlpha(hazYellow, 0.55f + 0.15f * pulse));

    // Header band + 4px top hazard stripe
    DrawRectangleRec(Rectangle{bx + 2.0f * m, by + 2.0f * m, panelW - 4.0f * m, headerH - 2.0f * m},
                     Color{16, 20, 30, 248});
    const float topStripeH = std::round(4.0f * m);
    const float segW = 14.0f * m;
    const int nSegTop = static_cast<int>(std::ceil((panelW - 8.0f * m) / segW));
    for (int i = 0; i < nSegTop; ++i) {
        const float sx = bx + 4.0f * m + static_cast<float>(i) * segW;
        const float sw = std::min(segW, bx + panelW - 4.0f * m - sx);
        if (sw <= 0.0f) break;
        DrawRectangleRec(Rectangle{sx, by + 1.0f, sw, topStripeH}, (i % 2 == 0) ? hazYellow : hazBlack);
    }

    const float gHead = 0.94f * ctx.smallFont;
    const float gHint = 0.78f * ctx.smallFont;
    const float hdrIcoH = std::round(16.0f * m);
    const float hdrMidY = by + topStripeH + 0.5f * (headerH - topStripeH);
    float hx = bx + 14.0f * m;
    hx += ico.drawWithShadow("warning", hx, hdrMidY - 0.5f * hdrIcoH, hdrIcoH, hazYellow) + 8.0f * m;
    ctx.hud.textOutline(windowTitle, hx, hdrMidY - 0.5f * gHead, gHead, hazGoldBright);
    hx += ctx.hud.textWidth(windowTitle, gHead) + 10.0f * m;
    const std::string sepHint = "·  " + tieHint;
    ctx.hud.text(sepHint, hx, hdrMidY - 0.5f * gHint, gHint, Color{198, 208, 222, 235});

    // Right countdown pill inside header
    const std::string timerTxt = std::to_string(remSec) + " s";
    const float gTimer = 0.94f * ctx.smallFont;
    const float tPillH = std::round(22.0f * m);
    const float tPillW = std::max(54.0f * m, ctx.hud.textWidth(timerTxt, gTimer) + 18.0f * m);
    const Rectangle timerRect{bx + panelW - 12.0f * m - tPillW, hdrMidY - 0.5f * tPillH, tPillW, tPillH};
    const Color timerCol = urgent ? withAlpha(hazGoldBright, 0.76f + 0.24f * pulse) : hazYellow;
    ctx.hud.drawRoundedRectAA(timerRect, 0.30f, std::max(1.2f, 1.3f * m),
                            withAlpha(hazYellow, urgent ? (0.22f + 0.14f * pulse) : 0.13f), timerCol);
    ctx.hud.textOutline(timerTxt, timerRect.x + 0.5f * (timerRect.width - ctx.hud.textWidth(timerTxt, gTimer)),
                        timerRect.y + 0.5f * (timerRect.height - gTimer), gTimer, urgent ? hazGoldBright : EVENT_WHITE);

    // Full-width live countdown bar below header
    const float progY = by + headerH;
    DrawRectangleRec(Rectangle{bx + 2.0f * m, progY, panelW - 4.0f * m, progH}, Color{255, 255, 255, 22});
    DrawRectangleRec(Rectangle{bx + 2.0f * m, progY, (panelW - 4.0f * m) * frac, progH},
                     withAlpha(urgent ? hazGoldBright : hazYellow, urgent ? (0.78f + 0.22f * pulse) : 0.92f));

    // Centered vertical divider + OR pill between the two option cards
    const float cyCard = by + headerH + progH + pad;
    const float cardW = 0.5f * (panelW - 2.0f * pad - cardGap);
    const float divX = cx;
    DrawLineEx({divX, cyCard + 6.0f * m}, {divX, cyCard + cardH - 6.0f * m}, std::max(1.0f, 1.2f * m),
               Color{255, 255, 255, 34});
    const float gOr = 0.72f * ctx.smallFont;
    const float orW = std::max(26.0f * m, ctx.hud.textWidth(orLabel, gOr) + 12.0f * m);
    const float orH = std::round(22.0f * m);
    const Rectangle orRect{divX - 0.5f * orW, cyCard + 0.5f * (cardH - orH), orW, orH};
    ctx.hud.drawRoundedRectAA(orRect, 0.36f, std::max(1.0f, 1.2f * m), Color{16, 20, 30, 248},
                            Color{255, 255, 255, 68});
    ctx.hud.text(orLabel, orRect.x + 0.5f * (orRect.width - ctx.hud.textWidth(orLabel, gOr)),
                 orRect.y + 0.5f * (orRect.height - gOr), gOr, Color{198, 208, 222, 235});

    auto drawChoiceCard = [&](float x, const char* iconName, const std::string& keyStr, const std::string& title,
                              const std::string& sub, const std::string& ctaText, Color accent, bool selected,
                              int votes, bool isOverdriveCard, int xpReward) {
        const Color cardFill = selected ? Color{20, 30, 28, 242} : Color{14, 18, 26, 236};
        const Color cardBorder = selected ? accent : withAlpha(accent, 0.55f + 0.14f * pulse);
        const float borderThick = selected ? std::max(1.8f, 2.2f * m) : std::max(1.2f, 1.4f * m);
        ctx.hud.drawRoundedRectAA(Rectangle{x, cyCard, cardW, cardH}, 0.14f, borderThick, cardFill, cardBorder);

        // Subtle warm top tint inside card + crisp left accent bar
        DrawRectangleRec(Rectangle{x + 4.0f * m, cyCard + 2.0f * m, cardW - 8.0f * m, cardH * 0.45f},
                         withAlpha(accent, selected ? 0.15f : 0.08f));
        if (isOverdriveCard) {
            const float cStripeH = std::round(3.0f * m);
            const float cSegW = 12.0f * m;
            const int nC = static_cast<int>(std::ceil((cardW - 8.0f * m) / cSegW));
            for (int i = 0; i < nC; ++i) {
                const float sx = x + 4.0f * m + static_cast<float>(i) * cSegW;
                const float sw = std::min(cSegW, x + cardW - 4.0f * m - sx);
                if (sw <= 0.0f) break;
                DrawRectangleRec(Rectangle{sx, cyCard + 1.0f, sw, cStripeH}, (i % 2 == 0) ? hazYellow : hazBlack);
            }
        }
        DrawRectangleRec(Rectangle{x + 1.5f * m, cyCard + 6.0f * m, std::max(3.5f, 4.0f * m), cardH - 12.0f * m},
                         accent);

        // Left icon medallion (44x44 * m, matching WaveRisk)
        const float cardPad = 12.0f * m;
        const float medSize = std::round(44.0f * m);
        const float medX = x + cardPad + 2.0f * m;
        const float medY = cyCard + (isOverdriveCard ? 12.0f : 10.0f) * m;
        ctx.hud.drawRoundedRectAA(Rectangle{medX, medY, medSize, medSize}, 0.24f, std::max(1.0f, 1.3f * m),
                                withAlpha(accent, selected ? 0.24f : 0.14f), withAlpha(accent, 0.70f));
        const float icoH = std::round(26.0f * m);
        const float icoW = ico.width(iconName, icoH);
        ico.drawWithShadow(iconName, medX + 0.5f * (medSize - icoW), medY + 0.5f * (medSize - icoH), icoH, accent);

        const float textX = medX + medSize + 12.0f * m;
        const float rightLim = x + cardW - cardPad;

        // Optional XP reward pill on the title row (Evacuate card)
        float titleRightLim = rightLim;
        if (xpReward > 0) {
            const std::string xpTxt = "+" + std::to_string(xpReward) + " XP";
            const float gXp = 0.78f * ctx.smallFont;
            const float xpIcoH = std::round(13.0f * m);
            const float xpPillW = ico.width("xp", xpIcoH) + 5.0f * m + ctx.hud.textWidth(xpTxt, gXp) + 14.0f * m;
            const float xpPillH = std::round(gXp + 7.0f * m);
            const Rectangle xpRect{rightLim - xpPillW, medY - 1.0f * m, xpPillW, xpPillH};
            ctx.hud.drawRoundedRectAA(xpRect, 0.30f, std::max(1.0f, m), withAlpha(accent, 0.16f),
                                    withAlpha(accent, 0.55f));
            float xx = xpRect.x + 7.0f * m;
            xx += ico.drawWithShadow("xp", xx, xpRect.y + 0.5f * (xpRect.height - xpIcoH), xpIcoH, accent) + 5.0f * m;
            ctx.hud.text(xpTxt, xx, xpRect.y + 0.5f * (xpRect.height - gXp), gXp, accent);
            titleRightLim = xpRect.x - 8.0f * m;
        }

        // Title (auto-clamped font size so it never overflows into XP pill or edge)
        float gTitle = 1.06f * ctx.smallFont;
        const float availTitleW = std::max(60.0f * m, titleRightLim - textX);
        const float rawTitleW = ctx.hud.textWidth(title, gTitle);
        if (rawTitleW > availTitleW && rawTitleW > 1.0f) gTitle *= availTitleW / rawTitleW;
        ctx.hud.textOutline(title, textX, medY + 2.0f * m, gTitle, selected ? accent : EVENT_WHITE);

        // Subtitle (auto-clamped so it fits inside card cleanly)
        float gSub = 0.78f * ctx.smallFont;
        const float availSubW = std::max(60.0f * m, rightLim - textX);
        const float rawSubW = ctx.hud.textWidth(sub, gSub);
        if (rawSubW > availSubW && rawSubW > 1.0f) gSub *= availSubW / rawSubW;
        ctx.hud.text(sub, textX, medY + gTitle + 8.0f * m, gSub, Color{206, 214, 226, 238});

        // Bottom tactical CTA bar across card width
        const float ctaH = std::round(32.0f * m);
        const float ctaX = x + cardPad;
        const float ctaW = cardW - 2.0f * cardPad;
        const float ctaY = cyCard + cardH - ctaH - 9.0f * m;
        ctx.hud.drawRoundedRectAA(Rectangle{ctaX, ctaY, ctaW, ctaH}, 0.22f, std::max(1.2f, 1.4f * m),
                                withAlpha(accent, selected ? 0.24f : 0.13f),
                                selected ? accent : withAlpha(accent, 0.72f));

        // Left keycap [F5] / [F6]
        const float gKey = 0.86f * ctx.smallFont;
        const float keyH = std::round(ctaH - 8.0f * m);
        const float keyW = std::max(ctx.hud.textWidth(keyStr, gKey) + 12.0f * m, keyH + 10.0f * m);
        const Rectangle kr{ctaX + 6.0f * m, ctaY + 0.5f * (ctaH - keyH), keyW, keyH};
        ctx.hud.drawRoundedRectAA(kr, 0.24f, std::max(1.2f, 1.4f * m), Color{18, 22, 30, 246}, accent);
        ctx.hud.textNoShadow(keyStr, kr.x + 0.5f * (kr.width - ctx.hud.textWidth(keyStr, gKey)),
                             kr.y + 0.5f * (kr.height - gKey), gKey, accent);

        // Co-op vote counter pill on right side of CTA bar
        float ctaRightLim = ctaX + ctaW - 8.0f * m;
        if (showCoopVote) {
            const std::string vTxt = std::to_string(votes);
            const float vw = std::max(24.0f * m, ctx.hud.textWidth(vTxt, gKey) + 12.0f * m);
            const Rectangle vr{ctaX + ctaW - vw - 6.0f * m, ctaY + 0.5f * (ctaH - keyH), vw, keyH};
            ctx.hud.drawRoundedRectAA(vr, 0.28f, std::max(1.0f, 1.2f * m), withAlpha(accent, 0.20f), accent);
            ctx.hud.textOutline(vTxt, vr.x + 0.5f * (vr.width - ctx.hud.textWidth(vTxt, gKey)),
                                vr.y + 0.5f * (vr.height - gKey), gKey, accent);
            ctaRightLim = vr.x - 8.0f * m;
        }

        // Center-left CTA label (or check + VOTED when selected)
        float cxLabel = kr.x + kr.width + 10.0f * m;
        const float gCta = 0.86f * ctx.smallFont;
        if (selected) {
            const float chkH = std::round(15.0f * m);
            cxLabel += ico.drawWithShadow("check", cxLabel, ctaY + 0.5f * (ctaH - chkH), chkH, accent) + 6.0f * m;
            ctx.hud.textOutline(votedLabel, cxLabel, ctaY + 0.5f * (ctaH - gCta), gCta, accent);
        } else {
            float effG = gCta;
            const float availCta = std::max(40.0f * m, ctaRightLim - cxLabel);
            const float rawCtaW = ctx.hud.textWidth(ctaText, effG);
            if (rawCtaW > availCta && rawCtaW > 1.0f) effG *= availCta / rawCtaW;
            ctx.hud.textOutline(ctaText, cxLabel, ctaY + 0.5f * (ctaH - effG), effG, EVENT_WHITE);
        }
    };

    const float leftCardX = bx + pad;
    const float rightCardX = leftCardX + cardW + cardGap;
    drawChoiceCard(leftCardX, "trophy", keyEvac, evacTitle, evacSub, evacCta, emerald, votedEvac, evacCount, false,
                   evacXp);
    drawChoiceCard(rightCardX, "streak_overdrive", keyOd, odTitle, odSub, odCta, hazYellow, votedOd, odCount, true, 0);

    ctx.hud.occupyTopUntil(by + panelH + 8.0f * m);
}

// --- v3.0 Option A: Central Yard Extraction Status & 3D World Marker ---
void drawOverdriveEvacHud(const HudContext& ctx, float pulse) {
    const OverdriveWorldState& ow = ctx.s.overdrive;
    if (!ow.evacActive) return;

    const float m = ctx.m;
    const float cx = 0.5f * static_cast<float>(ctx.width);
    const Color accent = ow.evacHolding ? Color{76, 245, 148, 255} : Color{255, 198, 52, 255};

    drawWorldMarker(ctx, ow.evacZonePos + Vec3{0.0f, 2.2f, 0.0f}, "wave",
                    T("overdrive.evac_zone_marker", "EVAC ZONE"), accent, pulse, false);

    if (ctx.s.player.dead) return;
    const float evacDur = ctx.extras.values ? std::max(ctx.extras.values->overdrive.evacDuration, 1.0f) : 45.0f;
    const float progress = std::clamp(1.0f - ow.evacRemaining / evacDur, 0.0f, 1.0f);
    const std::string statusTxt =
        ow.evacHolding ? std::string(T("overdrive.evac_holding", "HOLDING LANDING ZONE  ·  DEFEND AGAINST RUSHERS"))
                       : std::string(T("overdrive.evac_paused", "ENTER CENTRAL YARD LANDING ZONE  ·  TIMER PAUSED"));
    const std::string timeTxt = formatSeconds(ow.evacRemaining) + " s";

    const float gStatus = 0.90f * ctx.smallFont;
    const float boxW = std::min(static_cast<float>(ctx.width) - 100.0f * m,
                                std::max(460.0f * m, ctx.hud.textWidth(statusTxt, gStatus) + ctx.hud.textWidth(timeTxt, gStatus) + 56.0f * m));
    const float boxH = std::round(44.0f * m);
    const float bx = cx - 0.5f * boxW;
    const float by = ctx.hud.topOccupiedUntil() + 6.0f * m;

    ctx.hud.drawRoundedRectAA(Rectangle{bx, by, boxW, boxH}, 0.22f, std::max(1.3f, 1.5f * m),
                            Color{12, 16, 22, 224}, withAlpha(accent, ow.evacHolding ? 0.85f : (0.58f + 0.36f * pulse)));
    DrawRectangleRec(Rectangle{bx + 1.0f, by + 4.0f * m, std::max(3.0f, 3.5f * m), boxH - 8.0f * m}, accent);

    ctx.hud.textOutline(statusTxt, bx + 14.0f * m, by + 7.0f * m, gStatus, accent);
    ctx.hud.textOutline(timeTxt, bx + boxW - 14.0f * m - ctx.hud.textWidth(timeTxt, gStatus), by + 7.0f * m,
                        gStatus, EVENT_WHITE);

    const float barX = bx + 14.0f * m;
    const float barY = by + boxH - 12.0f * m;
    const float barW = boxW - 28.0f * m;
    const float barH = std::max(4.0f, 5.5f * m);
    DrawRectangleRec(Rectangle{barX, barY, barW, barH}, Color{255, 255, 255, 34});
    DrawRectangleRec(Rectangle{barX, barY, barW * progress, barH}, accent);
    ctx.hud.occupyTopUntil(by + boxH + 6.0f * m);
}

struct MutatorDisplay {
    const char* icon = "warning";
    std::string name;
    std::string tag;
    Color accent{255, 208, 48, 255};
};

MutatorDisplay describeMutator(ChaosMutator mut) {
    MutatorDisplay d;
    switch (mut) {
    case ChaosMutator::ToxicFog:
        d.icon = "warning";
        d.name = T("overdrive.mut_toxic_fog", "Toxic Fog");
        d.tag = T("overdrive.mut_toxic_fog_tag", "HIGH GROUND");
        d.accent = Color{84, 240, 96, 255};
        break;
    case ChaosMutator::WeaponRoulette:
        d.icon = "weapon_assault_rifle";
        d.name = T("overdrive.mut_roulette", "Weapon Roulette");
        d.tag = T("overdrive.mut_roulette_tag", "20s / 4 KILLS");
        d.accent = Color{255, 198, 52, 255};
        break;
    case ChaosMutator::ChainReaction:
        d.icon = "headshot";
        d.name = T("overdrive.mut_chain_reaction", "Chain Reaction");
        d.tag = T("overdrive.mut_chain_reaction_tag", "HEADSHOT BLASTS");
        d.accent = Color{255, 138, 44, 255};
        break;
    case ChaosMutator::OneShotFiesta:
        d.icon = "kill";
        d.name = T("overdrive.mut_one_shot", "One-Shot Fiesta");
        d.tag = T("overdrive.mut_one_shot_tag", "GLASS CANNON");
        d.accent = Color{255, 76, 68, 255};
        break;
    case ChaosMutator::Bloodlust:
        d.icon = "health";
        d.name = T("overdrive.mut_bloodlust", "Bloodlust");
        d.tag = T("overdrive.mut_bloodlust_tag", "KILL TO HEAL");
        d.accent = Color{240, 64, 108, 255};
        break;
    case ChaosMutator::ArtilleryPanic:
        d.icon = "streak_mortar";
        d.name = T("overdrive.mut_artillery", "Artillery Panic");
        d.tag = T("overdrive.mut_artillery_tag", "BARRAGES HIT ALL");
        d.accent = Color{255, 96, 48, 255};
        break;
    case ChaosMutator::None:
        break;
    }
    return d;
}

struct MidWaveDisplay {
    const char* icon = "streak_overdrive";
    std::string name;
    std::string sub;
    Color accent{76, 236, 255, 255};
    float duration = 15.0f;
};

MidWaveDisplay describeMidWave(MidWaveEvent ev, const Values* values) {
    MidWaveDisplay d;
    const OverdriveValues* od = values ? &values->overdrive : nullptr;
    switch (ev) {
    case MidWaveEvent::OverchargeFever:
        d.icon = "streak_overdrive";
        d.name = T("overdrive.mid_overcharge", "OVERCHARGE FEVER");
        d.sub = T("overdrive.mid_overcharge_sub", "No reloads · Infinite grenades · 2x enemy spawns");
        d.accent = Color{68, 234, 255, 255};
        d.duration = od ? std::max(od->overchargeDuration, 1.0f) : 15.0f;
        break;
    case MidWaveEvent::TurboFever:
        d.icon = "stat_tempo";
        d.name = T("overdrive.mid_turbo", "TURBO FEVER");
        d.sub = T("overdrive.mid_turbo_sub", "160% speed, fire rate & reload for players and enemies");
        d.accent = Color{218, 244, 255, 255};
        d.duration = od ? std::max(od->turboDuration, 1.0f) : 20.0f;
        break;
    case MidWaveEvent::MiniInvasion:
        d.icon = "enemy_juggernaut";
        d.name = T("overdrive.mid_mini", "MINI-INVASION");
        d.sub = T("overdrive.mid_mini_sub", "Mini-scale Juggernauts or Bombers incoming");
        d.accent = Color{255, 196, 52, 255};
        d.duration = od ? std::max(od->miniDuration, 1.0f) : 15.0f;
        break;
    case MidWaveEvent::None:
        break;
    }
    return d;
}

// --- v3.0 M3 Left-Edge Status Rail: Chaos Mutators & Mid-Wave Events ---
void drawOverdriveStatusRail(const HudContext& ctx) {
    const OverdriveWorldState& ow = ctx.s.overdrive;
    if (ctx.s.waves.phase != WavePhase::Combat || ow.evacActive || ctx.s.player.dead || ctx.s.player.bledOut) return;

    const float m = ctx.m;
    const float font = 0.78f * ctx.smallFont;
    for (ChaosMutator mut : ow.mutators) {
        if (mut == ChaosMutator::None) continue;
        const MutatorDisplay d = describeMutator(mut);
        ctx.hud.drawLeftStatusBar(d.icon, d.name, d.tag, -1.0f, d.accent, m, font);
    }
    if (ow.midWaveEvent != MidWaveEvent::None) {
        const MidWaveDisplay d = describeMidWave(ow.midWaveEvent, ctx.extras.values);
        const float ratio = std::clamp(ow.midWaveRemaining / std::max(d.duration, 1.0f), 0.0f, 1.0f);
        ctx.hud.drawLeftStatusBar(d.icon, d.name, formatSeconds(ow.midWaveRemaining) + " s", ratio, d.accent, m, font);
    }
    const OverdrivePlayerState& op = ctx.s.player.overdrive;
    const OverdriveValues* od = ctx.extras.values ? &ctx.extras.values->overdrive : nullptr;
    if (op.godModeRemaining > 0.01f) {
        const float maxDur = od ? std::max(od->godModeDuration, 1.0f) : 20.0f;
        ctx.hud.drawLeftStatusBar("streak_overdrive", T("overdrive.mystery_god_mode", "GOD-MODE STIM"),
                                  formatSeconds(op.godModeRemaining) + " s",
                                  std::clamp(op.godModeRemaining / maxDur, 0.0f, 1.0f), Color{255, 222, 64, 255}, m, font);
    }
    if (op.tempWeapon == OverdriveTempWeapon::ForbiddenMinigun) {
        ctx.hud.drawLeftStatusBar("weapon_minigun", T("overdrive.temp_forbidden_minigun", "EXPLOSIVE M134"),
                                  T("overdrive.crate_wave_tag", "WAVE"), -1.0f, Color{255, 204, 48, 255}, m, font);
    } else if (op.tempWeapon == OverdriveTempWeapon::ForbiddenRpg) {
        ctx.hud.drawLeftStatusBar("weapon_rpg", T("overdrive.temp_forbidden_rpg", "QUAD-SALVO RPG"),
                                  T("overdrive.crate_wave_tag", "WAVE"), -1.0f, Color{255, 168, 44, 255}, m, font);
    } else if (op.tempWeapon == OverdriveTempWeapon::PeaShooter) {
        const float maxDur = od ? std::max(od->peaShooterDuration, 1.0f) : 20.0f;
        ctx.hud.drawLeftStatusBar("weapon_pistol", T("overdrive.temp_pea_shooter", "PEA SHOOTER"),
                                  formatSeconds(op.tempWeaponRemaining) + " s",
                                  std::clamp(op.tempWeaponRemaining / maxDur, 0.0f, 1.0f), Color{132, 242, 74, 255},
                                  m, font);
    }
    if (op.aggroMagnetRemaining > 0.01f) {
        const float maxDur = od ? std::max(od->aggroDuration, 1.0f) : 15.0f;
        ctx.hud.drawLeftStatusBar("target", T("overdrive.mystery_aggro_magnet", "AGGRO MAGNET"),
                                  formatSeconds(op.aggroMagnetRemaining) + " s",
                                  std::clamp(op.aggroMagnetRemaining / maxDur, 0.0f, 1.0f), Color{255, 68, 68, 255}, m,
                                  font);
    }
    if (op.hudDisruptRemaining > 0.01f) {
        const float maxDur = od ? std::max(od->selfishHudDisruptDuration, 1.0f) : 15.0f;
        ctx.hud.drawLeftStatusBar("warning", T("overdrive.mystery_hud_disrupt", "HUD DISRUPTED"),
                                  formatSeconds(op.hudDisruptRemaining) + " s",
                                  std::clamp(op.hudDisruptRemaining / maxDur, 0.0f, 1.0f), Color{255, 86, 224, 255},
                                  m, font);
    }
    if (op.crownStacks > 0) {
        const int pct = static_cast<int>(std::lround((od ? od->crownDamageBonus : 0.15f) * 100.0f)) *
                        static_cast<int>(op.crownStacks);
        ctx.hud.drawLeftStatusBar("profile_head_crown",
                                  Tf("overdrive.rail_crown", "CROWN x{0}", {std::to_string(op.crownStacks)}),
                                  Tf("overdrive.rail_crown_tag", "+{0}% DMG/ROF", {std::to_string(pct)}), -1.0f,
                                  Color{255, 214, 58, 255}, m, font);
    }
    if (op.freeSelfRevive) {
        ctx.hud.drawLeftStatusBar("field_medic", T("overdrive.rail_self_revive", "SELF-REVIVE"),
                                  T("overdrive.rail_ready", "READY"), -1.0f, Color{84, 244, 168, 255}, m, font);
    }
    if (op.tempWeapon == OverdriveTempWeapon::VexCannon) {
        const float maxDur = od ? std::max(od->vexModeDuration, 1.0f) : 30.0f;
        ctx.hud.drawLeftStatusBar("weapon_lmg", T("overdrive.rail_vex_mode", "VEX HEAVY CANNON"),
                                  formatSeconds(op.tempWeaponRemaining) + " s",
                                  std::clamp(op.tempWeaponRemaining / maxDur, 0.0f, 1.0f), Color{255, 118, 48, 255}, m,
                                  font);
    }
    if (op.killTaxActive) {
        ctx.hud.drawLeftStatusBar("xp", T("overdrive.rail_kill_tax", "KILL TAX"),
                                  T("overdrive.rail_active", "ACTIVE"), -1.0f, Color{102, 222, 255, 255}, m, font);
    }
}

struct MysteryDisplay {
    const char* icon = "loot_crate";
    std::string name;
    std::string desc;
    Color accent{255, 212, 46, 255};
    bool isTrick = false;
};

MysteryDisplay describeMysteryOutcome(MysteryOutcome oc) {
    MysteryDisplay d;
    switch (oc) {
    case MysteryOutcome::ForbiddenMinigun:
        d.icon = "weapon_minigun";
        d.name = T("overdrive.mystery_minigun_name", "THE FORBIDDEN MINIGUN");
        d.desc = T("overdrive.mystery_minigun_desc", "Explosive M134 · Infinite ammo this wave");
        d.accent = Color{255, 212, 46, 255};
        break;
    case MysteryOutcome::ForbiddenRpg:
        d.icon = "weapon_rpg";
        d.name = T("overdrive.mystery_rpg_name", "THE FORBIDDEN RPG");
        d.desc = T("overdrive.mystery_rpg_desc", "4x-salvo RPG-7 · Infinite ammo this wave");
        d.accent = Color{255, 178, 42, 255};
        break;
    case MysteryOutcome::GodModeStim:
        d.icon = "streak_overdrive";
        d.name = T("overdrive.mystery_god_name", "GOD-MODE STIM");
        d.desc = T("overdrive.mystery_god_desc", "20s invulnerability · 2x speed · No reloads");
        d.accent = Color{255, 228, 84, 255};
        break;
    case MysteryOutcome::InstantUpgrade:
        d.icon = "loot_crate";
        d.name = T("overdrive.mystery_upgrade_name", "INSTANT UPGRADE");
        d.desc = T("overdrive.mystery_upgrade_desc", "Opener claims an immediate Run-Upgrade card pick");
        d.accent = Color{76, 238, 162, 255};
        break;
    case MysteryOutcome::HonorDrop:
        d.icon = "streak_mortar";
        d.name = T("overdrive.mystery_honor_name", "HONOR DROP");
        d.desc = T("overdrive.mystery_honor_desc", "Full armor & free airstrike for the team");
        d.accent = Color{74, 232, 255, 255};
        break;
    case MysteryOutcome::ClownTrap:
        d.icon = "profile_face_clown_nose";
        d.name = T("overdrive.mystery_clown_name", "CLOWN TRAP!");
        d.desc = T("overdrive.mystery_clown_desc", "Smoke ambush · Enraged Bombers or Mini-Rushers incoming");
        d.accent = Color{255, 86, 214, 255};
        d.isTrick = true;
        break;
    case MysteryOutcome::AggroMagnet:
        d.icon = "target";
        d.name = T("overdrive.mystery_aggro_name", "AGGRO MAGNET!");
        d.desc = T("overdrive.mystery_aggro_desc", "15s red bullseye · Every enemy hunts the opener");
        d.accent = Color{255, 68, 68, 255};
        d.isTrick = true;
        break;
    case MysteryOutcome::SelfishDeal:
        d.icon = "warning";
        d.name = T("overdrive.mystery_selfish_name", "SELFISH DEAL!");
        d.desc = T("overdrive.mystery_selfish_desc", "Opener takes Forbidden Weapon · Team flashed & jammed");
        d.accent = Color{255, 118, 52, 255};
        d.isTrick = true;
        break;
    case MysteryOutcome::PeaShooter:
        d.icon = "weapon_pistol";
        d.name = T("overdrive.mystery_pea_name", "PEA SHOOTER!");
        d.desc = T("overdrive.mystery_pea_desc", "20s tiny 0.55x 1-shot pistol · Good luck!");
        d.accent = Color{132, 242, 74, 255};
        d.isTrick = true;
        break;
    case MysteryOutcome::None:
        break;
    }
    return d;
}

void drawOverdriveMysteryCrateHud(const HudContext& ctx, float pulse) {
    const OverdriveWorldState& ow = ctx.s.overdrive;
    if (ctx.s.waves.phase != WavePhase::Combat || ow.evacActive || !ow.crateActive || ctx.extras.scoreboardOpen) {
        return;
    }

    const float m = ctx.m;
    const float w = static_cast<float>(ctx.width);
    const float h = static_cast<float>(ctx.height);
    const float aspect = w / std::max(h, 1.0f);
    const float dist = length(ow.cratePos - ctx.camera.eye);
    const Vec3 markerWorld = ow.cratePos + Vec3{0.0f, 1.55f, 0.0f};
    const Vec3 forward = lookDirection(ctx.camera.yaw, ctx.camera.pitch);
    const Vec3 toCrate = markerWorld - ctx.camera.eye;
    const bool inFront = dot(toCrate, forward) > 0.05f;

    float sxNorm = 0.5f, syNorm = 0.5f;
    float mx = 0.5f * w, my = 0.5f * h;
    if (inFront && projectPoint(ctx.camera, aspect, markerWorld, &sxNorm, &syNorm)) {
        mx = sxNorm * w;
        my = syNorm * h;
    } else {
        const Vec3 right = normalized(cross(forward, Vec3{0.0f, 1.0f, 0.0f}));
        const Vec3 up = cross(right, forward);
        const float px = dot(toCrate, right);
        const float py = -dot(toCrate, up);
        const float norm = std::max(std::hypot(px, py), 1.0e-4f);
        mx = 0.5f * w + (px / norm) * (0.44f * w);
        my = 0.5f * h + (py / norm) * (0.42f * h);
    }

    const float padX = 48.0f * m;
    const float padY = 82.0f * m;
    const bool clamped = mx < padX || mx > w - padX || my < padY || my > h - padY || !inFront;
    mx = std::clamp(mx, padX, w - padX);
    my = std::clamp(my, padY, h - padY);

    const Color gold = ow.crateOpening
                           ? (((static_cast<int>(ctx.gameTime * 10.0) & 1) != 0) ? Color{255, 86, 224, 255}
                                                                                : Color{255, 224, 72, 255})
                           : Color{255, 212, 46, 255};
    const float r = (clamped ? 18.0f : 20.0f) * m;
    const Vector2 pts[4]{{mx, my - r}, {mx + r, my}, {mx, my + r}, {mx - r, my}};
    DrawTriangle(pts[0], pts[3], pts[2], Color{14, 15, 20, 228});
    DrawTriangle(pts[0], pts[2], pts[1], Color{14, 15, 20, 228});
    const float th = std::max(1.8f, 2.0f * m);
    for (int i = 0; i < 4; ++i) {
        ctx.hud.drawLineAA(pts[i], pts[(i + 1) % 4], th, withAlpha(gold, 0.72f + 0.28f * pulse));
    }
    const float gQ = 1.04f * ctx.smallFont;
    const float qw = ctx.hud.textWidth("?", gQ);
    ctx.hud.textOutline("?", mx - 0.5f * qw, my - 0.54f * gQ, gQ, gold);

    const std::string sub = ow.crateOpening ? (formatSeconds(ow.crateRouletteRemaining) + " s")
                                            : (std::to_string(static_cast<int>(std::lround(dist))) + " m");
    const float gD = 0.74f * ctx.smallFont;
    const float dw = ctx.hud.textWidth(sub, gD);
    ctx.hud.textOutline(sub, mx - 0.5f * dw, my + r + 3.0f * m, gD, EVENT_WHITE);
}

void drawOverdriveMysteryBanner(const HudContext& ctx, float pulse) {
    if (ctx.s.waves.phase != WavePhase::Combat || ctx.s.overdrive.evacActive || ctx.extras.scoreboardOpen) return;
    const float m = ctx.m;
    const float cx = 0.5f * static_cast<float>(ctx.width);
    Icons& ico = icons();

    if (ctx.extras.mysteryOutcomeSince >= 0.0f && ctx.extras.mysteryOutcomeSince < 3.6f &&
        ctx.extras.mysteryOutcomeKind > 0) {
        const auto oc = static_cast<MysteryOutcome>(ctx.extras.mysteryOutcomeKind);
        const MysteryDisplay d = describeMysteryOutcome(oc);
        const float t = ctx.extras.mysteryOutcomeSince;
        const float alpha = smoothstep(t / 0.03f) * (1.0f - smoothstep((t - 3.0f) / 0.6f));
        if (alpha <= 0.01f) return;

        std::string openerTag;
        if (ctx.extras.coopActive && ctx.extras.mysteryOutcomePlayer >= 0) {
            if (ctx.extras.mysteryOutcomePlayer == ctx.extras.ownSlot) {
                openerTag = ctx.extras.ownName.empty() ? std::string(T("killfeed.you", "You")) : ctx.extras.ownName;
            } else {
                for (const TeammateState& tm : ctx.s.teammates) {
                    if (tm.slot == ctx.extras.mysteryOutcomePlayer && !tm.name.empty()) {
                        openerTag = tm.name;
                        break;
                    }
                }
            }
        }
        const std::string kindLbl =
            d.isTrick ? std::string(T("overdrive.mystery_trick", "TRICK"))
                      : std::string(T("overdrive.mystery_treat", "JACKPOT"));
        const std::string header = openerTag.empty() ? (kindLbl + "  ·  " + d.name)
                                                     : (openerTag + "  ·  " + kindLbl + ": " + d.name);

        const float g1 = 0.98f * ctx.smallFont;
        const float g2 = 0.78f * ctx.smallFont;
        const float icoH = std::round(26.0f * m);
        const float textW = std::max(ctx.hud.textWidth(header, g1), ctx.hud.textWidth(d.desc, g2));
        const float boxW = std::min(static_cast<float>(ctx.width) - 80.0f * m,
                                    std::max(380.0f * m, 36.0f * m + ico.width(d.icon, icoH) + 14.0f * m + textW));
        const float boxH = std::round(54.0f * m);
        const float bx = cx - 0.5f * boxW;
        const float by = ctx.hud.topOccupiedUntil() + 6.0f * m;

        DrawRectangleRec(Rectangle{bx, by, boxW, boxH}, withAlpha(Color{14, 15, 22, 230}, alpha));
        DrawRectangleRec(Rectangle{bx, by, std::max(3.5f, 4.5f * m), boxH}, withAlpha(d.accent, alpha));
        DrawRectangleLinesEx(Rectangle{bx, by, boxW, boxH}, std::max(1.2f, 1.5f * m),
                             withAlpha(d.accent, (0.68f + 0.32f * pulse) * alpha));
        const float ix = bx + 14.0f * m;
        ico.drawWithShadow(d.icon, ix, by + 0.5f * (boxH - icoH), icoH, withAlpha(d.accent, alpha));
        const float tx = ix + ico.width(d.icon, icoH) + 12.0f * m;
        ctx.hud.textOutline(header, tx, by + 6.0f * m, g1, withAlpha(d.accent, alpha));
        ctx.hud.text(d.desc, tx, by + 10.0f * m + g1, g2, withAlpha(EVENT_WHITE, 0.92f * alpha));
        ctx.hud.occupyTopUntil(by + boxH + 6.0f * m);
    } else if (ctx.extras.mysterySpawnSince >= 0.0f && ctx.extras.mysterySpawnSince < 2.6f &&
               ctx.s.overdrive.crateActive) {
        const float t = ctx.extras.mysterySpawnSince;
        const float alpha = smoothstep(t / 0.14f) * (1.0f - smoothstep((t - 2.0f) / 0.6f));
        if (alpha <= 0.01f) return;
        const std::string line = T("overdrive.mystery_spawned", "MYSTERY CRATE DROPPED  ·  FIND THE GOLD BEAM");
        const float g = 0.88f * ctx.smallFont;
        const float icoH = std::round(20.0f * m);
        const float bw = ico.width("loot_crate", icoH) + 10.0f * m + ctx.hud.textWidth(line, g) + 28.0f * m;
        const float bh = std::round(34.0f * m);
        const float bx = cx - 0.5f * bw;
        const float by = ctx.hud.topOccupiedUntil() + 6.0f * m;
        const Color gold{255, 212, 46, 255};
        DrawRectangleRec(Rectangle{bx, by, bw, bh}, withAlpha(Color{14, 15, 22, 224}, alpha));
        DrawRectangleLinesEx(Rectangle{bx, by, bw, bh}, 1.3f, withAlpha(gold, 0.85f * alpha));
        float ix = bx + 12.0f * m;
        ix += ico.drawWithShadow("loot_crate", ix, by + 0.5f * (bh - icoH), icoH, withAlpha(gold, alpha)) + 10.0f * m;
        ctx.hud.textOutline(line, ix, by + 0.5f * (bh - g), g, withAlpha(gold, alpha));
        ctx.hud.occupyTopUntil(by + bh + 6.0f * m);
    }
}

// --- v3.0 M4 Run-Upgrades Metadata, Top-Center 1-of-3 Draft Cards & Left Rail ---
struct UpgradeDisplay {
    const char* icon = "streak_overdrive";
    std::string name;
    std::string desc;
    Color accent{255, 208, 48, 255};
    bool coopOnly = false;
};

std::string fmtUpgradeNum(float v) {
    const int rounded = static_cast<int>(std::lround(v));
    if (std::abs(v - static_cast<float>(rounded)) < 0.04f) {
        return std::to_string(rounded);
    }
    char buf[24];
    std::snprintf(buf, sizeof(buf), "%.1f", v);
    return buf;
}

UpgradeDisplay describeRunUpgrade(RunUpgrade u, int targetTier, const Values* values) {
    UpgradeDisplay d;
    const int t = std::clamp(targetTier, 1, RUN_UPGRADE_MAX_TIER);
    const OverdriveValues* od = values ? &values->overdrive : nullptr;
    auto tierF = [&](float t1, float t2, float t3) { return t == 1 ? t1 : (t == 2 ? t2 : t3); };
    auto tierI = [&](int t1, int t2, int t3) { return t == 1 ? t1 : (t == 2 ? t2 : t3); };

    switch (u) {
    case RunUpgrade::Multishot: {
        d.icon = "slot_barrel";
        d.name = T("overdrive.upg_multishot", "Multishot");
        d.desc = Tf("overdrive.upg_multishot_desc", "+{0} extra projectiles per shot at 0 ammo cost",
                    {std::to_string(t)});
        d.accent = Color{255, 202, 56, 255};
        break;
    }
    case RunUpgrade::ChainLightning: {
        d.icon = "streak_jammer_pulse";
        d.name = T("overdrive.upg_chain_lightning", "Chain Lightning");
        const int jumps = t + 1;
        const float dmg = od ? tierF(od->chainLightningDmgT1, od->chainLightningDmgT2, od->chainLightningDmgT3)
                             : tierF(45.0f, 70.0f, 100.0f);
        d.desc = Tf("overdrive.upg_chain_lightning_desc", "Hits arc to {0} nearby foes for {1} shock dmg",
                    {std::to_string(jumps), fmtUpgradeNum(dmg)});
        d.accent = Color{72, 224, 255, 255};
        break;
    }
    case RunUpgrade::EndlessRush: {
        d.icon = "stat_fire_rate";
        d.name = T("overdrive.upg_endless_rush", "Endless Rush");
        const float rof = od ? tierF(od->endlessRushRofT1, od->endlessRushRofT2, od->endlessRushRofT3)
                             : tierF(0.10f, 0.15f, 0.20f);
        d.desc = Tf("overdrive.upg_endless_rush_desc", "Kills refill 100% mag + {0}% stackable fire rate (3s)",
                    {fmtUpgradeNum(rof * 100.0f)});
        d.accent = Color{255, 168, 52, 255};
        break;
    }
    case RunUpgrade::FireTrail: {
        d.icon = "grenade_molotov";
        d.name = T("overdrive.upg_fire_trail", "Fire Trail");
        const float dps = od ? tierF(od->fireTrailDpsT1, od->fireTrailDpsT2, od->fireTrailDpsT3)
                             : tierF(25.0f, 40.0f, 60.0f);
        const float dur = od ? tierF(od->fireTrailDurationT1, od->fireTrailDurationT2, od->fireTrailDurationT3)
                             : tierF(3.0f, 4.5f, 6.0f);
        d.desc = Tf("overdrive.upg_fire_trail_desc", "Sprint & slide leave flames ({0} DPS, {1}s)",
                    {fmtUpgradeNum(dps), fmtUpgradeNum(dur)});
        d.accent = Color{255, 104, 48, 255};
        break;
    }
    case RunUpgrade::EmergencyNuke: {
        d.icon = "explosion";
        d.name = T("overdrive.upg_emergency_nuke", "Emergency Nuke");
        const float rad = od ? tierF(od->emergencyNukeRadiusT1, od->emergencyNukeRadiusT2, od->emergencyNukeRadiusT3)
                             : tierF(8.0f, 10.0f, 12.0f);
        const float dmg = od ? tierF(od->emergencyNukeDmgT1, od->emergencyNukeDmgT2, od->emergencyNukeDmgT3)
                             : tierF(160.0f, 240.0f, 340.0f);
        d.desc = Tf("overdrive.upg_emergency_nuke_desc", "Armor break blasts {0}m shockwave ({1} dmg)",
                    {fmtUpgradeNum(rad), fmtUpgradeNum(dmg)});
        d.accent = Color{255, 218, 68, 255};
        break;
    }
    case RunUpgrade::KamikazeReload: {
        d.icon = "grenade_frag";
        d.name = T("overdrive.upg_kamikaze_reload", "Kamikaze Reload");
        const float dmg = od ? tierF(od->kamikazeDmgT1, od->kamikazeDmgT2, od->kamikazeDmgT3)
                             : tierF(120.0f, 175.0f, 240.0f);
        d.desc = Tf("overdrive.upg_kamikaze_reload_desc", "Reloading throws a free live frag ({0} dmg)",
                    {fmtUpgradeNum(dmg)});
        d.accent = Color{134, 242, 114, 255};
        break;
    }
    case RunUpgrade::VampireArmor: {
        d.icon = "plate";
        d.name = T("overdrive.upg_vampire_armor", "Vampire Armor");
        const float share = od ? tierF(od->vampireArmorT1, od->vampireArmorT2, od->vampireArmorT3)
                               : tierF(0.20f, 0.30f, 0.40f);
        d.desc = Tf("overdrive.upg_vampire_armor_desc", "Headshot kills restore {0}% max armor",
                    {fmtUpgradeNum(share * 100.0f)});
        d.accent = Color{102, 208, 255, 255};
        break;
    }
    case RunUpgrade::ClusterGrenades: {
        d.icon = "underbarrel_grenade_launcher";
        d.name = T("overdrive.upg_cluster_grenades", "Cluster Grenades");
        const int cnt = od ? tierI(od->clusterCountT1, od->clusterCountT2, od->clusterCountT3) : tierI(3, 4, 5);
        d.desc = Tf("overdrive.upg_cluster_grenades_desc", "Explosives split into {0} mini-grenades",
                    {std::to_string(cnt)});
        d.accent = Color{255, 146, 62, 255};
        break;
    }
    case RunUpgrade::FocusFire: {
        d.icon = "target";
        d.name = T("overdrive.upg_focus_fire", "Focus Fire");
        d.coopOnly = true;
        const float mult = od ? tierF(od->focusFireMultT1, od->focusFireMultT2, od->focusFireMultT3)
                              : tierF(3.0f, 3.5f, 4.0f);
        d.desc = Tf("overdrive.upg_focus_fire_desc", "Team-focused foes take {0}x dmg + explode on death",
                    {fmtUpgradeNum(mult)});
        d.accent = Color{240, 108, 232, 255};
        break;
    }
    case RunUpgrade::MedicNova: {
        d.icon = "revive";
        d.name = T("overdrive.upg_medic_nova", "Medic Nova");
        d.coopOnly = true;
        const float rad = od ? tierF(od->medicNovaRadiusT1, od->medicNovaRadiusT2, od->medicNovaRadiusT3)
                             : tierF(6.0f, 8.0f, 10.0f);
        const int healPct = t * 25;
        d.desc = Tf("overdrive.upg_medic_nova_desc", "Revives blast a {0}m nova + shield & {1}% heal",
                    {fmtUpgradeNum(rad), std::to_string(healPct)});
        d.accent = Color{84, 244, 168, 255};
        break;
    }
    case RunUpgrade::SacrificeBuff: {
        d.icon = "streak_overdrive";
        d.name = T("overdrive.upg_sacrifice_buff", "Sacrifice Buff");
        d.coopOnly = true;
        const float rof = od ? tierF(od->sacrificeRofT1, od->sacrificeRofT2, od->sacrificeRofT3)
                             : tierF(0.50f, 0.75f, 1.00f);
        d.desc = Tf("overdrive.upg_sacrifice_buff_desc", "+{0}% fire rate while any teammate is downed",
                    {fmtUpgradeNum(rof * 100.0f)});
        d.accent = Color{255, 88, 122, 255};
        break;
    }
    }
    return d;
}

void drawOverdriveUpgradePrompt(const HudContext& ctx, float pulse) {
    const OverdriveWorldState& ow = ctx.s.overdrive;
    const OverdrivePlayerState& op = ctx.s.player.overdrive;
    if (op.promptKind != OverdrivePromptKind::UpgradeCards || ow.evacVoteActive || ctx.s.player.dead) return;

    int count = 0;
    for (int k = 0; k < 3; ++k) {
        if (op.promptOptions[static_cast<std::size_t>(k)] < static_cast<std::uint8_t>(RUN_UPGRADE_COUNT)) ++count;
    }
    if (count <= 0) return;

    Icons& ico = icons();
    const float m = ctx.m;
    const float cx = 0.5f * static_cast<float>(ctx.width);
    const int remSec = std::max(1, static_cast<int>(std::ceil(op.promptRemaining)));
    const float pickDur = ctx.extras.values ? std::max(ctx.extras.values->overdrive.upgradePickDuration, 1.0f) : 15.0f;
    const float frac = std::clamp(op.promptRemaining / pickDur, 0.0f, 1.0f);
    const bool urgent = remSec <= 4;

    const Color hazBlack{12, 13, 16, 255};
    const Color hazYellow{255, 208, 28, 255};
    const Color hazGoldBright{255, 228, 118, 255};

    const std::string title = T("overdrive.upgrade_draft_title", "RUN UPGRADE  ·  CHOOSE 1 OF 3");
    const std::string sub = T("overdrive.upgrade_draft_sub", "Active for this run · Auto-picks on timeout");
    const std::string ctaTxt = T("overdrive.upgrade_select_cta", "SELECT");
    const std::string keys[3] = {
        keyFor(ctx.extras, KeyAction::OverdriveChoice1),
        keyFor(ctx.extras, KeyAction::OverdriveChoice2),
        keyFor(ctx.extras, KeyAction::OverdriveChoice3),
    };

    const float panelW = std::min(static_cast<float>(ctx.width) - 56.0f * m,
                                  count >= 3 ? std::round(920.0f * m) : std::round(640.0f * m));
    const float headerH = std::round(36.0f * m);
    const float progH = std::max(3.0f, 3.5f * m);
    const float pad = 12.0f * m;
    const float cardGap = 14.0f * m;
    const float cardH = std::round(136.0f * m);
    const float panelH = headerH + progH + pad + cardH + pad;
    const float bx = cx - 0.5f * panelW;
    const float by = ctx.hud.topOccupiedUntil() + 10.0f * m;

    // Unified dark tactical frame matching the Extraction Window design language
    ctx.hud.drawRoundedRectAA(Rectangle{bx - 4.0f * m, by - 4.0f * m, panelW + 8.0f * m, panelH + 8.0f * m},
                            0.08f, 0.0f, withAlpha(hazYellow, 0.09f + 0.06f * pulse), BLANK);
    ctx.hud.drawRoundedRectAA(Rectangle{bx, by, panelW, panelH}, 0.07f, std::max(1.2f, 1.5f * m),
                            Color{10, 14, 21, 242}, withAlpha(hazYellow, 0.58f + 0.16f * pulse));

    DrawRectangleRec(Rectangle{bx + 2.0f * m, by + 2.0f * m, panelW - 4.0f * m, headerH - 2.0f * m},
                     Color{16, 20, 30, 248});
    const float topStripeH = std::round(4.0f * m);
    const float segW = 14.0f * m;
    const int nSegTop = static_cast<int>(std::ceil((panelW - 8.0f * m) / segW));
    for (int i = 0; i < nSegTop; ++i) {
        const float sx = bx + 4.0f * m + static_cast<float>(i) * segW;
        const float sw = std::min(segW, bx + panelW - 4.0f * m - sx);
        if (sw <= 0.0f) break;
        DrawRectangleRec(Rectangle{sx, by + 1.0f, sw, topStripeH}, (i % 2 == 0) ? hazYellow : hazBlack);
    }

    const float gHead = 0.92f * ctx.smallFont;
    const float gHint = 0.76f * ctx.smallFont;
    const float hdrIcoH = std::round(16.0f * m);
    const float hdrMidY = by + topStripeH + 0.5f * (headerH - topStripeH);
    float hx = bx + 14.0f * m;
    hx += ico.drawWithShadow("streak_overdrive", hx, hdrMidY - 0.5f * hdrIcoH, hdrIcoH, hazYellow) + 8.0f * m;
    ctx.hud.textOutline(title, hx, hdrMidY - 0.5f * gHead, gHead, hazGoldBright);
    hx += ctx.hud.textWidth(title, gHead) + 10.0f * m;

    const std::string timerTxt = std::to_string(remSec) + " s";
    const float gTimer = 0.92f * ctx.smallFont;
    const float tPillH = std::round(22.0f * m);
    const float tPillW = std::max(52.0f * m, ctx.hud.textWidth(timerTxt, gTimer) + 18.0f * m);
    const Rectangle timerRect{bx + panelW - 12.0f * m - tPillW, hdrMidY - 0.5f * tPillH, tPillW, tPillH};
    const std::string sepSub = "·  " + sub;
    if (hx + ctx.hud.textWidth(sepSub, gHint) < timerRect.x - 10.0f * m) {
        ctx.hud.text(sepSub, hx, hdrMidY - 0.5f * gHint, gHint, Color{198, 208, 222, 235});
    }

    const Color timerCol = urgent ? withAlpha(hazGoldBright, 0.76f + 0.24f * pulse) : hazYellow;
    ctx.hud.drawRoundedRectAA(timerRect, 0.30f, std::max(1.2f, 1.3f * m),
                            withAlpha(hazYellow, urgent ? (0.22f + 0.14f * pulse) : 0.13f), timerCol);
    ctx.hud.textOutline(timerTxt, timerRect.x + 0.5f * (timerRect.width - ctx.hud.textWidth(timerTxt, gTimer)),
                        timerRect.y + 0.5f * (timerRect.height - gTimer), gTimer, urgent ? hazGoldBright : EVENT_WHITE);

    const float progY = by + headerH;
    DrawRectangleRec(Rectangle{bx + 2.0f * m, progY, panelW - 4.0f * m, progH}, Color{255, 255, 255, 22});
    DrawRectangleRec(Rectangle{bx + 2.0f * m, progY, (panelW - 4.0f * m) * frac, progH},
                     withAlpha(urgent ? hazGoldBright : hazYellow, urgent ? (0.78f + 0.22f * pulse) : 0.92f));

    const float cyCard = by + headerH + progH + pad;
    const float cardW = (panelW - 2.0f * pad - static_cast<float>(count - 1) * cardGap) / static_cast<float>(count);
    int drawn = 0;
    for (int k = 0; k < 3; ++k) {
        const std::uint8_t raw = op.promptOptions[static_cast<std::size_t>(k)];
        if (raw >= static_cast<std::uint8_t>(RUN_UPGRADE_COUNT)) continue;

        const auto u = static_cast<RunUpgrade>(raw);
        const int curTier = std::clamp<int>(op.upgradeTiers[static_cast<std::size_t>(raw)], 0, RUN_UPGRADE_MAX_TIER);
        const int nextTier = std::clamp(curTier + 1, 1, RUN_UPGRADE_MAX_TIER);
        const UpgradeDisplay d = describeRunUpgrade(u, nextTier, ctx.extras.values);
        const float x = bx + pad + static_cast<float>(drawn++) * (cardW + cardGap);

        ctx.hud.drawRoundedRectAA(Rectangle{x, cyCard, cardW, cardH}, 0.12f, std::max(1.2f, 1.4f * m),
                                Color{14, 18, 26, 238}, withAlpha(d.accent, 0.58f + 0.14f * pulse));
        DrawRectangleRec(Rectangle{x + 4.0f * m, cyCard + 2.0f * m, cardW - 8.0f * m, cardH * 0.42f},
                         withAlpha(d.accent, 0.09f));
        DrawRectangleRec(Rectangle{x + 1.5f * m, cyCard + 6.0f * m, std::max(3.5f, 4.0f * m), cardH - 12.0f * m},
                         d.accent);

        const float cardPad = 11.0f * m;
        const float medSize = std::round(38.0f * m);
        const float medX = x + cardPad + 2.0f * m;
        const float medY = cyCard + 10.0f * m;
        ctx.hud.drawRoundedRectAA(Rectangle{medX, medY, medSize, medSize}, 0.24f, std::max(1.0f, 1.2f * m),
                                withAlpha(d.accent, 0.16f), withAlpha(d.accent, 0.72f));
        const float icoH = std::round(22.0f * m);
        const float icoW = ico.width(d.icon, icoH);
        ico.drawWithShadow(d.icon, medX + 0.5f * (medSize - icoW), medY + 0.5f * (medSize - icoH), icoH, d.accent);

        // Tier pill + 3 tier pips on top-right
        const std::string tierLabel =
            (curTier == 0) ? std::string(T("overdrive.upgrade_tier_new", "TIER 1"))
                           : Tf("overdrive.upgrade_tier_up", "T{0} -> T{1}",
                                {std::to_string(curTier), std::to_string(nextTier)});
        const float gTier = 0.72f * ctx.smallFont;
        const float tPW = std::max(42.0f * m, ctx.hud.textWidth(tierLabel, gTier) + 12.0f * m);
        const float tPH = std::round(gTier + 6.0f * m);
        const Rectangle tRect{x + cardW - cardPad - tPW, medY, tPW, tPH};
        ctx.hud.drawRoundedRectAA(tRect, 0.30f, 1.0f, withAlpha(d.accent, 0.18f), withAlpha(d.accent, 0.65f));
        ctx.hud.text(tierLabel, tRect.x + 0.5f * (tRect.width - ctx.hud.textWidth(tierLabel, gTier)),
                     tRect.y + 0.5f * (tRect.height - gTier), gTier, d.accent);

        // 3 tier indicator pips right below the tier badge
        const float pipW = 10.0f * m;
        const float pipH = 3.5f * m;
        const float pipGap = 3.0f * m;
        const float pipX0 = x + cardW - cardPad - (3.0f * pipW + 2.0f * pipGap);
        const float pipY = tRect.y + tRect.height + 4.0f * m;
        for (int p = 0; p < RUN_UPGRADE_MAX_TIER; ++p) {
            Color pCol = Color{255, 255, 255, 38};
            if (p < curTier) pCol = d.accent;
            else if (p == curTier) pCol = withAlpha(d.accent, 0.50f + 0.50f * pulse);
            DrawRectangleRec(Rectangle{pipX0 + static_cast<float>(p) * (pipW + pipGap), pipY, pipW, pipH}, pCol);
        }

        const float textX = medX + medSize + 10.0f * m;
        const float titleRightLim = tRect.x - 8.0f * m;
        float gTitle = 0.96f * ctx.smallFont;
        const float availTitleW = std::max(50.0f * m, titleRightLim - textX);
        const float rawTitleW = ctx.hud.textWidth(d.name, gTitle);
        if (rawTitleW > availTitleW && rawTitleW > 1.0f) gTitle *= availTitleW / rawTitleW;
        ctx.hud.textOutline(d.name, textX, medY + 2.0f * m, gTitle, EVENT_WHITE);

        if (d.coopOnly) {
            const std::string coopTag = T("overdrive.upgrade_coop_tag", "CO-OP");
            const float gTag = 0.66f * ctx.smallFont;
            ctx.hud.text(coopTag, textX, medY + gTitle + 5.0f * m, gTag, d.accent);
        }

        // Description line(s) across full inner width below icon medallion
        const float ctaH = std::round(30.0f * m);
        const float ctaY = cyCard + cardH - ctaH - 9.0f * m;
        const float descX = x + cardPad + 2.0f * m;
        const float descW = cardW - 2.0f * cardPad - 4.0f * m;
        const float descY0 = medY + medSize + 8.0f * m;
        const float gDesc = 0.76f * ctx.smallFont;
        // Split at space into 1 or 2 crisp lines so text never clips horizontally
        std::string line1 = d.desc;
        std::string line2;
        if (ctx.hud.textWidth(line1, gDesc) > descW) {
            std::size_t bestSplit = std::string::npos;
            for (std::size_t pos = 0; (pos = d.desc.find(' ', pos)) != std::string::npos; ++pos) {
                if (ctx.hud.textWidth(d.desc.substr(0, pos), gDesc) <= descW) bestSplit = pos;
                else break;
            }
            if (bestSplit != std::string::npos) {
                line1 = d.desc.substr(0, bestSplit);
                line2 = d.desc.substr(bestSplit + 1);
            }
        }
        ctx.hud.text(line1, descX, descY0, gDesc, Color{212, 220, 232, 240});
        if (!line2.empty() && descY0 + gDesc + 3.0f * m + gDesc < ctaY - 2.0f * m) {
            float g2 = gDesc;
            const float raw2 = ctx.hud.textWidth(line2, g2);
            if (raw2 > descW && raw2 > 1.0f) g2 *= descW / raw2;
            ctx.hud.text(line2, descX, descY0 + gDesc + 3.0f * m, g2, Color{212, 220, 232, 240});
        }

        // Bottom CTA bar with [F5]/[F6]/[F7] keycap
        const float ctaX = x + cardPad;
        const float ctaW = cardW - 2.0f * cardPad;
        ctx.hud.drawRoundedRectAA(Rectangle{ctaX, ctaY, ctaW, ctaH}, 0.22f, std::max(1.2f, 1.3f * m),
                                withAlpha(d.accent, 0.14f), withAlpha(d.accent, 0.74f));
        const float gKey = 0.84f * ctx.smallFont;
        const float keyH = std::round(ctaH - 8.0f * m);
        const float keyW = std::max(ctx.hud.textWidth(keys[k], gKey) + 12.0f * m, keyH + 10.0f * m);
        const Rectangle kr{ctaX + 6.0f * m, ctaY + 0.5f * (ctaH - keyH), keyW, keyH};
        ctx.hud.drawRoundedRectAA(kr, 0.24f, std::max(1.2f, 1.3f * m), Color{18, 22, 30, 246}, d.accent);
        ctx.hud.textNoShadow(keys[k], kr.x + 0.5f * (kr.width - ctx.hud.textWidth(keys[k], gKey)),
                             kr.y + 0.5f * (kr.height - gKey), gKey, d.accent);
        ctx.hud.textOutline(ctaTxt, kr.x + kr.width + 10.0f * m, ctaY + 0.5f * (ctaH - gKey), gKey, EVENT_WHITE);
    }

    ctx.hud.occupyTopUntil(by + panelH + 8.0f * m);
}

void drawOverdriveUpgradesRail(const HudContext& ctx) {
    const OverdrivePlayerState& op = ctx.s.player.overdrive;
    if (ctx.s.player.dead || ctx.s.player.bledOut || totalUpgradeTiers(op) <= 0) return;

    const float m = ctx.m;
    const float font = 0.74f * ctx.smallFont;
    for (int i = 0; i < RUN_UPGRADE_COUNT; ++i) {
        const int t = std::clamp<int>(op.upgradeTiers[static_cast<std::size_t>(i)], 0, RUN_UPGRADE_MAX_TIER);
        if (t <= 0) continue;
        const UpgradeDisplay d = describeRunUpgrade(static_cast<RunUpgrade>(i), t, ctx.extras.values);
        const std::string tag = "T" + std::to_string(t);
        ctx.hud.drawLeftStatusBar(d.icon, d.name, tag, -1.0f, d.accent, m, font);
    }
}

// --- v3.0 M3 Top-Center Announcements & Weapon Roulette Swap Toast ---
void drawOverdriveM3Banners(const HudContext& ctx, float pulse) {
    if (ctx.s.waves.phase != WavePhase::Combat || ctx.s.overdrive.evacActive || ctx.extras.scoreboardOpen) return;
    const float m = ctx.m;
    const float cx = 0.5f * static_cast<float>(ctx.width);
    Icons& ico = icons();

    // 1. Mid-Wave Event adrenaline banner (highest priority, 3.2 s)
    if (ctx.extras.midWaveStartSince >= 0.0f && ctx.extras.midWaveStartSince < 3.2f &&
        ctx.extras.midWaveStartKind > 0) {
        const auto ev = static_cast<MidWaveEvent>(ctx.extras.midWaveStartKind);
        const MidWaveDisplay d = describeMidWave(ev, ctx.extras.values);
        const float t = ctx.extras.midWaveStartSince;
        const float alpha = smoothstep(t / 0.14f) * (1.0f - smoothstep((t - 2.65f) / 0.55f));
        if (alpha > 0.01f) {
            const float g1 = 1.02f * ctx.smallFont;
            const float g2 = 0.80f * ctx.smallFont;
            const float icoH = std::round(28.0f * m);
            const float textW = std::max(ctx.hud.textWidth(d.name, g1), ctx.hud.textWidth(d.sub, g2));
            const float boxW = std::min(static_cast<float>(ctx.width) - 80.0f * m,
                                        std::max(380.0f * m, 36.0f * m + ico.width(d.icon, icoH) + 14.0f * m + textW));
            const float boxH = std::round(56.0f * m);
            const float bx = cx - 0.5f * boxW;
            const float by = ctx.hud.topOccupiedUntil() + 6.0f * m;

            DrawRectangleRec(Rectangle{bx, by, boxW, boxH}, withAlpha(Color{10, 14, 22, 224}, alpha));
            DrawRectangleRec(Rectangle{bx, by, std::max(3.5f, 4.5f * m), boxH}, withAlpha(d.accent, alpha));
            DrawRectangleLinesEx(Rectangle{bx, by, boxW, boxH}, std::max(1.2f, 1.5f * m),
                                 withAlpha(d.accent, (0.62f + 0.38f * pulse) * alpha));
            const float ix = bx + 14.0f * m;
            ico.drawWithShadow(d.icon, ix, by + 0.5f * (boxH - icoH), icoH, withAlpha(d.accent, alpha));
            const float tx = ix + ico.width(d.icon, icoH) + 12.0f * m;
            ctx.hud.textOutline(d.name, tx, by + 7.0f * m, g1, withAlpha(d.accent, alpha));
            ctx.hud.text(d.sub, tx, by + 11.0f * m + g1, g2, withAlpha(EVENT_WHITE, 0.92f * alpha));
            ctx.hud.occupyTopUntil(by + boxH + 6.0f * m);
        }
    } else if (ctx.extras.mutatorAnnounceSince >= 0.0f && ctx.extras.mutatorAnnounceSince < 3.5f &&
               ctx.extras.mutatorAnnounceCode != 0) {
        // 2. Chaos Mutator / Double Chaos wave announcement (3.5 s)
        const auto m0 = static_cast<ChaosMutator>(ctx.extras.mutatorAnnounceCode & 0xFF);
        const auto m1 = static_cast<ChaosMutator>((ctx.extras.mutatorAnnounceCode >> 8) & 0xFF);
        if (m0 != ChaosMutator::None) {
            const MutatorDisplay d0 = describeMutator(m0);
            const bool dbl = (m1 != ChaosMutator::None);
            const MutatorDisplay d1 = describeMutator(m1);
            const std::string header = dbl ? std::string(T("overdrive.banner_double_chaos", "DOUBLE CHAOS MUTATORS"))
                                           : std::string(T("overdrive.banner_chaos_mutator", "CHAOS MUTATOR"));
            const std::string sub = dbl ? (d0.name + "  +  " + d1.name) : (d0.name + "  ·  " + d0.tag);
            const float t = ctx.extras.mutatorAnnounceSince;
            const float alpha = smoothstep(t / 0.14f) * (1.0f - smoothstep((t - 2.95f) / 0.55f));
            if (alpha > 0.01f) {
                const float g1 = 0.88f * ctx.smallFont;
                const float g2 = 1.00f * ctx.smallFont;
                const float icoH = std::round(26.0f * m);
                const float textW = std::max(ctx.hud.textWidth(header, g1), ctx.hud.textWidth(sub, g2));
                const float boxW = std::min(static_cast<float>(ctx.width) - 80.0f * m,
                                            std::max(340.0f * m, 36.0f * m + ico.width(d0.icon, icoH) + 14.0f * m + textW));
                const float boxH = std::round(54.0f * m);
                const float bx = cx - 0.5f * boxW;
                const float by = ctx.hud.topOccupiedUntil() + 6.0f * m;

                DrawRectangleRec(Rectangle{bx, by, boxW, boxH}, withAlpha(Color{14, 15, 20, 224}, alpha));
                DrawRectangleRec(Rectangle{bx, by, std::max(3.5f, 4.5f * m), boxH}, withAlpha(d0.accent, alpha));
                DrawRectangleLinesEx(Rectangle{bx, by, boxW, boxH}, std::max(1.2f, 1.5f * m),
                                     withAlpha(d0.accent, 0.78f * alpha));
                const float ix = bx + 14.0f * m;
                ico.drawWithShadow(d0.icon, ix, by + 0.5f * (boxH - icoH), icoH, withAlpha(d0.accent, alpha));
                const float tx = ix + ico.width(d0.icon, icoH) + 12.0f * m;
                ctx.hud.text(header, tx, by + 6.0f * m, g1, withAlpha(d0.accent, 0.95f * alpha));
                ctx.hud.textOutline(sub, tx, by + 9.0f * m + g1, g2, withAlpha(EVENT_WHITE, alpha));
                ctx.hud.occupyTopUntil(by + boxH + 6.0f * m);
            }
        }
    }

    // 3. Brief Weapon Roulette swap toast above bottom-center when weapon swaps mid-wave
    if (ctx.extras.rouletteSwapSince >= 0.0f && ctx.extras.rouletteSwapSince < 2.1f &&
        ctx.extras.rouletteSwapWeapon >= 0 && ctx.extras.rouletteSwapWeapon < WEAPON_COUNT && ctx.extras.values) {
        const float t = ctx.extras.rouletteSwapSince;
        const float alpha = smoothstep(t / 0.10f) * (1.0f - smoothstep((t - 1.65f) / 0.45f));
        if (alpha > 0.01f) {
            const std::string wName = Tw(ctx.extras.values->baseWeapon(static_cast<WeaponClass>(ctx.extras.rouletteSwapWeapon)).name);
            const std::string line = Tf("overdrive.roulette_swapped", "WEAPON ROULETTE  ->  {0}", {wName});
            const float g = 0.84f * ctx.smallFont;
            const float tw = ctx.hud.textWidth(line, g);
            const float pw = tw + 24.0f * m;
            const float ph = 26.0f * m;
            const float px = cx - 0.5f * pw;
            const float py = std::max(0.5f * static_cast<float>(ctx.height) + 126.0f * m, ctx.hud.belowCrosshairUntil());
            DrawRectangleRec(Rectangle{px, py, pw, ph}, withAlpha(Color{16, 18, 26, 214}, alpha));
            DrawRectangleLinesEx(Rectangle{px, py, pw, ph}, 1.2f, withAlpha(Color{255, 204, 52, 255}, 0.85f * alpha));
            ctx.hud.textOutline(line, px + 12.0f * m, py + 0.5f * (ph - g), g, withAlpha(Color{255, 224, 110, 255}, alpha));
            ctx.hud.occupyBelowCrosshairUntil(py + ph + 4.0f * m);
        }
    }
}

void drawOverdriveUpgradeToast(const HudContext& ctx) {
    if (ctx.s.overdrive.evacActive || ctx.extras.scoreboardOpen) return;
    if (ctx.extras.upgradeToastSince < 0.0f || ctx.extras.upgradeToastSince >= 2.6f) return;

    const int uIdx = ctx.extras.upgradeToastCode & 0xFF;
    const int uTier = (ctx.extras.upgradeToastCode >> 8) & 0xFF;
    if (uIdx < 0 || uIdx >= RUN_UPGRADE_COUNT) return;

    const float m = ctx.m;
    const float cx = 0.5f * static_cast<float>(ctx.width);
    Icons& ico = icons();
    const UpgradeDisplay d = describeRunUpgrade(static_cast<RunUpgrade>(uIdx), std::max(uTier, 1), ctx.extras.values);
    const std::string line = ctx.extras.upgradeToastLost
                                 ? Tf("overdrive.upgrade_lost", "BLEEDOUT PENALTY  ·  LOST 1 TIER OF {0}", {d.name})
                                 : Tf("overdrive.upgrade_acquired", "UPGRADE ACQUIRED  ·  {0} T{1}",
                                      {d.name, std::to_string(std::max(uTier, 1))});
    const Color accent = ctx.extras.upgradeToastLost ? Color{255, 84, 72, 255} : d.accent;
    const float t = ctx.extras.upgradeToastSince;
    const float alpha = smoothstep(t / 0.12f) * (1.0f - smoothstep((t - 2.05f) / 0.55f));
    if (alpha <= 0.01f) return;

    const float g = 0.86f * ctx.smallFont;
    const float icoH = std::round(16.0f * m);
    const char* icoName = ctx.extras.upgradeToastLost ? "warning" : d.icon;
    const float pw = ico.width(icoName, icoH) + 8.0f * m + ctx.hud.textWidth(line, g) + 24.0f * m;
    const float ph = 28.0f * m;
    const float px = cx - 0.5f * pw;
    const float py = std::max(0.5f * static_cast<float>(ctx.height) + 126.0f * m, ctx.hud.belowCrosshairUntil());
    DrawRectangleRec(Rectangle{px, py, pw, ph}, withAlpha(Color{14, 18, 26, 224}, alpha));
    DrawRectangleLinesEx(Rectangle{px, py, pw, ph}, 1.2f, withAlpha(accent, 0.88f * alpha));
    float ix = px + 10.0f * m;
    ix += ico.drawWithShadow(icoName, ix, py + 0.5f * (ph - icoH), icoH, withAlpha(accent, alpha)) + 8.0f * m;
    ctx.hud.textOutline(line, ix, py + 0.5f * (ph - g), g, withAlpha(accent, alpha));
    ctx.hud.occupyBelowCrosshairUntil(py + ph + 4.0f * m);
}

void drawOverdriveDuelBanner(const HudContext& ctx, float pulse) {
    if (ctx.s.waves.phase != WavePhase::Combat || ctx.s.overdrive.evacActive || ctx.extras.scoreboardOpen) return;
    const float m = ctx.m;
    const float cx = 0.5f * static_cast<float>(ctx.width);
    Icons& ico = icons();

    auto duelKindDesc = [](DuelKind k) -> std::string {
        switch (k) {
        case DuelKind::MeleePsycho: return T("overdrive.duel_kind_melee_desc", "Score melee knife kills");
        case DuelKind::Headhunter: return T("overdrive.duel_kind_headhunter_desc", "Score headshot kills");
        case DuelKind::Demolitionist: return T("overdrive.duel_kind_demo_desc", "Score explosive & grenade kills");
        case DuelKind::ParkourKiller: return T("overdrive.duel_kind_parkour_desc", "Score kills while sliding, airborne, or mantling");
        case DuelKind::Untouchable: return T("overdrive.duel_kind_untouchable_desc", "Score kills without taking damage (resets on hit)");
        case DuelKind::None: break;
        }
        return {};
    };
    auto duelKindLabel = [](DuelKind k) -> std::string {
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
    auto rewardLabel = [](DuelReward r) -> std::string {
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
        return {};
    };
    auto rewardDesc = [](DuelReward r) -> std::string {
        switch (r) {
        case DuelReward::ExtraUpgrade: return T("overdrive.duel_rew_upgrade_desc", "Immediate 1-of-3 Run-Upgrade card choice");
        case DuelReward::Crown: return T("overdrive.duel_rew_crown_desc", "Floating 3D crown · +15% DMG & ROF (lost on bleedout)");
        case DuelReward::FreeSelfRevive: return T("overdrive.duel_rew_self_revive_desc", "Automatic stand-up + shockwave on fatal hit");
        case DuelReward::CommanderVexMode: return T("overdrive.duel_rew_vex_desc", "30s VEX Heavy Cannon + 500 bonus armor");
        case DuelReward::TacticalNuke: return T("overdrive.duel_rew_nuke_desc", "Press [F5] to clear 90% of wave & strip VEX shield");
        case DuelReward::DictatorChoice: return T("overdrive.duel_rew_dictator_desc", "Pick next wave's Chaos Mutator");
        case DuelReward::KillTax: return T("overdrive.duel_rew_kill_tax_desc", "Teammates' kills heal & refill your mag next wave");
        case DuelReward::None: break;
        }
        return {};
    };

    auto drawBannerBox = [&](const char* icon, const std::string& head, const std::string& sub, Color accent, float t,
                             float dur) {
        const float alpha = smoothstep(t / 0.03f) * (1.0f - smoothstep((t - (dur - 0.55f)) / 0.55f));
        if (alpha <= 0.01f) return;
        const float g1 = 0.96f * ctx.smallFont;
        const float g2 = 0.78f * ctx.smallFont;
        const float icoH = std::round(24.0f * m);
        const float textW = std::max(ctx.hud.textWidth(head, g1), ctx.hud.textWidth(sub, g2));
        const float boxW = std::min(static_cast<float>(ctx.width) - 80.0f * m,
                                    std::max(380.0f * m, 36.0f * m + ico.width(icon, icoH) + 14.0f * m + textW));
        const float boxH = std::round(52.0f * m);
        const float bx = cx - 0.5f * boxW;
        const float by = ctx.hud.topOccupiedUntil() + 6.0f * m;
        DrawRectangleRec(Rectangle{bx, by, boxW, boxH}, withAlpha(Color{13, 16, 24, 232}, alpha));
        DrawRectangleRec(Rectangle{bx, by, std::max(3.5f, 4.5f * m), boxH}, withAlpha(accent, alpha));
        DrawRectangleLinesEx(Rectangle{bx, by, boxW, boxH}, std::max(1.2f, 1.5f * m),
                             withAlpha(accent, (0.68f + 0.32f * pulse) * alpha));
        const float ix = bx + 14.0f * m;
        ico.drawWithShadow(icon, ix, by + 0.5f * (boxH - icoH), icoH, withAlpha(accent, alpha));
        const float tx = ix + ico.width(icon, icoH) + 12.0f * m;
        ctx.hud.textOutline(head, tx, by + 6.0f * m, g1, withAlpha(accent, alpha));
        ctx.hud.text(sub, tx, by + 10.0f * m + g1, g2, withAlpha(EVENT_WHITE, 0.92f * alpha));
        ctx.hud.occupyTopUntil(by + boxH + 6.0f * m);
    };

    if (ctx.extras.nukeDetonateSince >= 0.0f && ctx.extras.nukeDetonateSince < 2.8f) {
        drawBannerBox("streak_mortar",
                      Tf("overdrive.nuke_detonated_banner", "TACTICAL NUKE DETONATED  ·  {0} HOSTILES VAPORIZED",
                         {std::to_string(ctx.extras.nukeDetonateKills)}),
                      T("overdrive.nuke_detonated_sub", "Orbital strike impact confirmed"),
                      Color{255, 198, 56, 255}, ctx.extras.nukeDetonateSince, 2.8f);
    }
    if (ctx.extras.duelEndSince >= 0.0f && ctx.extras.duelEndSince < 3.4f && ctx.extras.duelEndReward > 0) {
        const auto rew = static_cast<DuelReward>(ctx.extras.duelEndReward);
        const std::string rName = rewardLabel(rew);
        const std::string head = ctx.extras.duelEndSolo
                                     ? (ctx.extras.duelEndWon
                                            ? Tf("overdrive.duel_solo_won_banner", "CHALLENGE CLEARED  ·  PRIZE: {0}",
                                                 {rName})
                                            : Tf("overdrive.duel_solo_lost_banner",
                                                 "CHALLENGE FAILED  ·  PRIZE FORFEIT ({0})", {rName}))
                                     : (ctx.extras.duelEndWon
                                            ? Tf("overdrive.duel_winner_banner", "DUEL WINNER: {0}  ·  PRIZE: {1}",
                                                 {ctx.extras.duelEndWinner.empty() ? std::string("Player 1")
                                                                                   : ctx.extras.duelEndWinner,
                                                  rName})
                                            : Tf("overdrive.duel_draw_banner",
                                                 "DUEL DRAW  ·  NO WINNER — PRIZE FORFEIT ({0})", {rName}));
        drawBannerBox(ctx.extras.duelEndWon ? "trophy_cup" : "warning", head, rewardDesc(rew),
                      ctx.extras.duelEndWon ? Color{255, 212, 52, 255} : Color{255, 92, 74, 255},
                      ctx.extras.duelEndSince, 3.4f);
    } else if (ctx.extras.duelStartSince >= 0.0f && ctx.extras.duelStartSince < 3.2f && ctx.extras.duelStartKind > 0) {
        const auto dk = static_cast<DuelKind>(ctx.extras.duelStartKind);
        const auto dr = static_cast<DuelReward>(ctx.extras.duelStartReward);
        const bool isSolo = (ctx.s.overdrive.duelSoloTarget > 0);
        const std::string head = Tf(isSolo ? "overdrive.challenge_header" : "overdrive.duel_header",
                                    isSolo ? "CHALLENGE: {0}" : "DUEL: {0}", {duelKindLabel(dk)}) +
                                 "  ·  " + Tf("overdrive.duel_prize", "PRIZE: {0}", {rewardLabel(dr)});
        drawBannerBox("trophy_cup", head, duelKindDesc(dk), Color{255, 208, 48, 255}, ctx.extras.duelStartSince, 3.2f);
    }
    if (ctx.extras.dictatorChosenSince >= 0.0f && ctx.extras.dictatorChosenSince < 2.6f &&
        ctx.extras.dictatorChosenMutator > 0) {
        const auto mChosen = static_cast<ChaosMutator>(ctx.extras.dictatorChosenMutator);
        const MutatorDisplay md = describeMutator(mChosen);
        drawBannerBox(md.icon,
                      Tf("overdrive.dictator_chosen_banner", "DICTATOR DECREE  ·  NEXT WAVE: {0}", {md.name}),
                      md.tag, md.accent, ctx.extras.dictatorChosenSince, 2.6f);
    }
}

void drawOverdriveDictatorPrompt(const HudContext& ctx, float pulse) {
    const OverdriveWorldState& ow = ctx.s.overdrive;
    const OverdrivePlayerState& op = ctx.s.player.overdrive;
    if (op.promptKind != OverdrivePromptKind::DictatorMutator || ow.evacVoteActive || ctx.s.player.dead) return;

    Icons& ico = icons();
    const float m = ctx.m;
    const float cx = 0.5f * static_cast<float>(ctx.width);
    const int remSec = std::max(1, static_cast<int>(std::ceil(op.promptRemaining)));
    const float pickDur = ctx.extras.values ? std::max(ctx.extras.values->overdrive.upgradePickDuration, 1.0f) : 15.0f;
    const float frac = std::clamp(op.promptRemaining / pickDur, 0.0f, 1.0f);
    const bool urgent = remSec <= 4;

    const Color hazGold{255, 198, 42, 255};
    const Color hazBright{255, 228, 118, 255};
    const std::string title = T("overdrive.dictator_title", "DICTATOR CHOICE  ·  PICK NEXT WAVE MUTATOR");
    const std::string sub = T("overdrive.dictator_sub", "Next wave's first Chaos Mutator · Auto-picks on timeout");
    const std::string ctaTxt = T("overdrive.upgrade_select_cta", "SELECT");
    const std::string keys[2] = {
        keyFor(ctx.extras, KeyAction::OverdriveChoice1),
        keyFor(ctx.extras, KeyAction::OverdriveChoice2),
    };

    const float panelW = std::min(static_cast<float>(ctx.width) - 56.0f * m, std::round(680.0f * m));
    const float headerH = std::round(36.0f * m);
    const float progH = std::max(3.0f, 3.5f * m);
    const float pad = 12.0f * m;
    const float cardGap = 14.0f * m;
    const float cardH = std::round(124.0f * m);
    const float panelH = headerH + progH + pad + cardH + pad;
    const float bx = cx - 0.5f * panelW;
    const float by = ctx.hud.topOccupiedUntil() + 10.0f * m;

    ctx.hud.drawRoundedRectAA(Rectangle{bx, by, panelW, panelH}, 0.07f, std::max(1.2f, 1.5f * m),
                            Color{10, 14, 21, 242}, withAlpha(hazGold, 0.60f + 0.16f * pulse));
    DrawRectangleRec(Rectangle{bx + 2.0f * m, by + 2.0f * m, panelW - 4.0f * m, headerH - 2.0f * m},
                     Color{18, 20, 30, 248});

    const float gHead = 0.90f * ctx.smallFont;
    const float hdrIcoH = std::round(16.0f * m);
    const float hdrMidY = by + 0.5f * headerH;
    float hx = bx + 14.0f * m;
    hx += ico.drawWithShadow("profile_head_crown", hx, hdrMidY - 0.5f * hdrIcoH, hdrIcoH, hazGold) + 8.0f * m;
    ctx.hud.textOutline(title, hx, hdrMidY - 0.5f * gHead, gHead, hazBright);

    const std::string timerTxt = std::to_string(remSec) + " s";
    const float gTimer = 0.90f * ctx.smallFont;
    const float tPillW = std::max(52.0f * m, ctx.hud.textWidth(timerTxt, gTimer) + 18.0f * m);
    const float tPillH = std::round(22.0f * m);
    const Rectangle timerRect{bx + panelW - 12.0f * m - tPillW, hdrMidY - 0.5f * tPillH, tPillW, tPillH};
    ctx.hud.drawRoundedRectAA(timerRect, 0.30f, std::max(1.2f, 1.3f * m),
                            withAlpha(hazGold, urgent ? 0.24f : 0.14f),
                            urgent ? Color{255, 76, 68, 255} : hazGold);
    ctx.hud.textOutline(timerTxt, timerRect.x + 0.5f * (timerRect.width - ctx.hud.textWidth(timerTxt, gTimer)),
                        timerRect.y + 0.5f * (timerRect.height - gTimer), gTimer, EVENT_WHITE);

    const float progY = by + headerH;
    DrawRectangleRec(Rectangle{bx + 2.0f * m, progY, panelW - 4.0f * m, progH}, Color{255, 255, 255, 22});
    DrawRectangleRec(Rectangle{bx + 2.0f * m, progY, (panelW - 4.0f * m) * frac, progH}, hazGold);

    const float cyCard = by + headerH + progH + pad;
    const float cardW = (panelW - 2.0f * pad - cardGap) * 0.5f;
    for (int k = 0; k < 2; ++k) {
        const auto mut = static_cast<ChaosMutator>(op.promptOptions[static_cast<std::size_t>(k)]);
        const MutatorDisplay d = describeMutator(mut);
        const float x = bx + pad + static_cast<float>(k) * (cardW + cardGap);

        ctx.hud.drawRoundedRectAA(Rectangle{x, cyCard, cardW, cardH}, 0.12f, std::max(1.2f, 1.4f * m),
                                Color{14, 18, 26, 238}, withAlpha(d.accent, 0.62f + 0.16f * pulse));
        DrawRectangleRec(Rectangle{x + 1.5f * m, cyCard + 6.0f * m, std::max(3.5f, 4.0f * m), cardH - 12.0f * m},
                         d.accent);

        const float cardPad = 12.0f * m;
        const float medSize = std::round(36.0f * m);
        const float medY = cyCard + 11.0f * m;
        ctx.hud.drawRoundedRectAA(Rectangle{x + cardPad, medY, medSize, medSize}, 0.24f, 1.2f,
                                withAlpha(d.accent, 0.16f), withAlpha(d.accent, 0.72f));
        float icoH = std::round(21.0f * m);
        const float maxW = medSize - 8.0f * m;
        if (const float rawW = ico.width(d.icon, icoH); rawW > maxW && rawW > 1.0f) {
            icoH *= maxW / rawW;
        }
        const float icoW = ico.width(d.icon, icoH);
        ico.drawWithShadow(d.icon, x + cardPad + 0.5f * (medSize - icoW), medY + 0.5f * (medSize - icoH), icoH, d.accent);

        const float tx = x + cardPad + medSize + 10.0f * m;
        ctx.hud.textOutline(d.name, tx, medY + 1.0f * m, 0.96f * ctx.smallFont, EVENT_WHITE);
        ctx.hud.text(d.tag, tx, medY + 21.0f * m, 0.72f * ctx.smallFont, d.accent);
        ctx.hud.text(sub, x + cardPad, cyCard + 54.0f * m, 0.68f * ctx.smallFont, Color{198, 206, 218, 215});

        const float ctaH = std::round(28.0f * m);
        const float ctaY = cyCard + cardH - ctaH - 9.0f * m;
        const float ctaW = cardW - 2.0f * cardPad;
        ctx.hud.drawRoundedRectAA(Rectangle{x + cardPad, ctaY, ctaW, ctaH}, 0.22f, 1.2f,
                                withAlpha(d.accent, 0.14f), withAlpha(d.accent, 0.74f));
        const float gKey = 0.82f * ctx.smallFont;
        const float keyH = std::round(ctaH - 8.0f * m);
        const float keyW = std::max(ctx.hud.textWidth(keys[k], gKey) + 12.0f * m, keyH + 10.0f * m);
        const Rectangle kr{x + cardPad + 6.0f * m, ctaY + 0.5f * (ctaH - keyH), keyW, keyH};
        ctx.hud.drawRoundedRectAA(kr, 0.24f, 1.2f, Color{18, 22, 30, 246}, d.accent);
        ctx.hud.textNoShadow(keys[k], kr.x + 0.5f * (kr.width - ctx.hud.textWidth(keys[k], gKey)),
                             kr.y + 0.5f * (kr.height - gKey), gKey, d.accent);
        ctx.hud.textOutline(ctaTxt, kr.x + kr.width + 10.0f * m, ctaY + 0.5f * (ctaH - gKey), gKey, EVENT_WHITE);
    }

    ctx.hud.occupyTopUntil(by + panelH + 8.0f * m);
}

void drawOverdriveNukePrompt(const HudContext& ctx, float pulse) {
    const OverdriveWorldState& ow = ctx.s.overdrive;
    const OverdrivePlayerState& op = ctx.s.player.overdrive;
    if (!op.tacticalNukeArmed || ow.evacVoteActive || op.promptKind != OverdrivePromptKind::None ||
        ctx.s.player.dead || ctx.s.player.bledOut || ctx.extras.scoreboardOpen) {
        return;
    }

    const float m = ctx.m;
    const float cx = 0.5f * static_cast<float>(ctx.width);
    Icons& ico = icons();
    const std::string key = Tf("overdrive.nuke_prompt_key", "[{0}]", {keyFor(ctx.extras, KeyAction::OverdriveChoice1)});
    const std::string lbl = T("overdrive.nuke_prompt_label", "TACTICAL NUKE ARMED  ·  DETONATE AIRSTRIKE");
    const Color hazGold{255, 206, 48, 255};
    const Color hazRed{255, 92, 64, 255};
    const float g = 0.84f * ctx.smallFont;
    const float icoH = std::round(17.0f * m);
    const float pw = 14.0f * m + ico.width("streak_mortar", icoH) + 8.0f * m + ctx.hud.textWidth(key, g) + 8.0f * m +
                     ctx.hud.textWidth(lbl, g) + 14.0f * m;
    const float ph = std::round(30.0f * m);
    const float px = cx - 0.5f * pw;
    const float py = std::max(0.5f * static_cast<float>(ctx.height) + 126.0f * m, ctx.hud.belowCrosshairUntil());

    ctx.hud.drawRoundedRectAA(Rectangle{px, py, pw, ph}, 0.25f, std::max(1.2f, 1.4f * m),
                            Color{18, 14, 16, 228}, withAlpha(hazRed, 0.72f + 0.28f * pulse));
    float ix = px + 11.0f * m;
    ix += ico.drawWithShadow("streak_mortar", ix, py + 0.5f * (ph - icoH), icoH, hazGold) + 8.0f * m;
    ctx.hud.textOutline(key, ix, py + 0.5f * (ph - g), g, hazGold);
    ix += ctx.hud.textWidth(key, g) + 8.0f * m;
    ctx.hud.textOutline(lbl, ix, py + 0.5f * (ph - g), g, EVENT_WHITE);
    ctx.hud.occupyBelowCrosshairUntil(py + ph + 5.0f * m);
}

// --- v4.0 Operation Fortress: Cash Popups, Loadout Drop Markers & Sector/Online Banners ---
void drawFortressHudExtras(const HudContext& ctx, float pulse) {
    if (ctx.isRange || ctx.s.pvp.active || ctx.s.waves.phase == WavePhase::Off) return;
    if (!ctx.extras.world || ctx.extras.world->scene() != Scene::Fortress) return;
    const float m = ctx.m;
    const float cx = 0.5f * static_cast<float>(ctx.width);
    Icons& ico = icons();

    // 1. Animated +$ / -$ cash popups floating below top-right score/cash bar
    if (!ctx.extras.cashPopups.empty() && !ctx.extras.scoreboardOpen) {
        const float rightX = static_cast<float>(ctx.width) - 36.0f * m;
        const float baseY = std::max(58.0f * m, ctx.hud.topRightUntil() + 2.0f * m);
        int idx = 0;
        for (auto it = ctx.extras.cashPopups.rbegin(); it != ctx.extras.cashPopups.rend() && idx < 5; ++it, ++idx) {
            const float age = it->age;
            constexpr float LIFE = 1.65f;
            if (age < 0.0f || age >= LIFE || it->amount == 0) continue;
            const float fadeIn = smoothstep(age / 0.10f);
            const float fadeOut = 1.0f - smoothstep((age - (LIFE - 0.45f)) / 0.45f);
            const float alpha = fadeIn * fadeOut;
            if (alpha <= 0.01f) continue;

            const bool gain = it->amount > 0;
            const bool bigGain = it->amount >= 200;
            const std::string txt = (gain ? "+$" : "-$") + std::to_string(std::abs(it->amount));
            const float g = (bigGain ? 1.02f : 0.88f) * ctx.smallFont;
            const float tw = ctx.hud.textWidth(txt, g);
            const float lift = age * 22.0f * m;
            const float py = baseY + static_cast<float>(idx) * 22.0f * m - lift * 0.45f;
            const Color col = gain ? (bigGain ? Color{255, 224, 92, 255} : Color{72, 240, 144, 255})
                                   : Color{255, 108, 96, 255};
            ctx.hud.textOutline(txt, rightX - tw, py, g, withAlpha(col, alpha));
        }
    }

    // 2. 3D world marker for landed Warzone Loadout Drop crates
    {
        const int slot = std::clamp<int>(ctx.extras.ownSlot, 0, MAX_COOP_PLAYERS - 1);
        const std::uint16_t ownBit = static_cast<std::uint16_t>(1u << slot);
        for (const WorldObject& obj : ctx.s.worldObjects) {
            if (obj.kind != WorldObjectKind::LoadoutDrop) continue;
            if ((obj.usedMask & ownBit) != 0u) continue;
            drawWorldMarker(ctx, obj.pos + Vec3{0.0f, 1.55f, 0.0f}, "loot_crate",
                            T("fortress.loadout_drop_marker", "LOADOUT DROP"), Color{255, 208, 62, 255}, pulse, false);
        }
    }

    // 3. Wave 3 "FORTIFICATION ONLINE" tactical gold/amber crest banner
    if (ctx.extras.fortressOnlineSince >= 0.0f && ctx.extras.fortressOnlineSince < 4.6f && !ctx.extras.scoreboardOpen) {
        const float t = ctx.extras.fortressOnlineSince;
        const float slide = smoothstep(t / 0.22f);
        const float alpha = slide * (1.0f - smoothstep((t - 3.95f) / 0.65f));
        if (alpha > 0.01f) {
            const std::string title = T("fortress.online_banner_title", "FORTIFICATION ONLINE");
            const std::string sub = T("fortress.online_banner_sub",
                                      "Starter pads & North Bastion Base unlocked  ·  Open Shop [B]");
            const std::string hint = T("fortress.online_banner_hint",
                                       "Build at pads [E] anytime or manage all turrets in Base-Command HQ");
            const Color gold{246, 192, 58, 255};
            const Color goldBright{255, 224, 122, 255};
            const float g1 = 1.10f * ctx.mediumFont;
            const float g2 = 0.84f * ctx.smallFont;
            const float g3 = 0.72f * ctx.smallFont;
            const float crestH = std::round(34.0f * m);
            const float crestPad = crestH + 22.0f * m;
            const float maxTxtW = std::max({ctx.hud.textWidth(title, g1), ctx.hud.textWidth(sub, g2),
                                            ctx.hud.textWidth(hint, g3)});
            const float bw = std::min(static_cast<float>(ctx.width) - 70.0f * m, maxTxtW + crestPad * 2.0f + 36.0f * m);
            const float bh = std::round(86.0f * m);
            const float bx = cx - 0.5f * bw;
            const float by = ctx.hud.topOccupiedUntil() + 8.0f * m - (1.0f - slide) * 14.0f * m;

            // Armored steel panel with double gold top/bottom trim & corner brackets
            DrawRectangleRec(Rectangle{bx, by, bw, bh}, withAlpha(Color{11, 15, 22, 238}, alpha));
            DrawRectangleRec(Rectangle{bx, by, bw, std::max(2.5f, 3.0f * m)}, withAlpha(gold, alpha));
            DrawRectangleRec(Rectangle{bx, by + bh - std::max(2.5f, 3.0f * m), bw, std::max(2.5f, 3.0f * m)},
                             withAlpha(gold, alpha));
            DrawRectangleLinesEx(Rectangle{bx, by, bw, bh}, std::max(1.2f, 1.4f * m),
                                 withAlpha(gold, (0.55f + 0.40f * pulse) * alpha));
            // Subtle warm inner glow strip under top gold trim
            DrawRectangleRec(Rectangle{bx + 3.0f * m, by + 3.0f * m, bw - 6.0f * m, 18.0f * m},
                             withAlpha(gold, 0.08f * (0.7f + 0.3f * pulse) * alpha));

            // Left & right armored fortress crest medallions
            const float crestCy = by + 0.5f * bh;
            const float crestR = 23.0f * m;
            for (float crestCx : {bx + 16.0f * m + crestR, bx + bw - 16.0f * m - crestR}) {
                ctx.hud.drawCircleAA(Vector2{crestCx, crestCy}, crestR, withAlpha(Color{18, 22, 30, 235}, alpha));
                ctx.hud.drawRingAA(Vector2{crestCx, crestCy}, crestR - 2.2f * m, crestR + 0.6f * m, 0.0f, 360.0f,
                                   withAlpha(gold, (0.78f + 0.22f * pulse) * alpha));
                ico.drawCentered("fortress_crest", crestCx, crestCy, crestH * 0.74f, withAlpha(goldBright, alpha));
            }

            ctx.hud.textOutline(title, cx - 0.5f * ctx.hud.textWidth(title, g1), by + 10.0f * m, g1,
                                withAlpha(goldBright, alpha));
            ctx.hud.text(sub, cx - 0.5f * ctx.hud.textWidth(sub, g2), by + 13.0f * m + g1, g2,
                         withAlpha(EVENT_WHITE, 0.95f * alpha));
            ctx.hud.text(hint, cx - 0.5f * ctx.hud.textWidth(hint, g3), by + 17.0f * m + g1 + g2, g3,
                         withAlpha(gold, 0.85f * alpha));
            ctx.hud.occupyTopUntil(by + bh + 6.0f * m);
        }
    }

    // 4. Sector unlocked toast banner
    if (ctx.extras.fortressSectorUnlockSince >= 0.0f && ctx.extras.fortressSectorUnlockSince < 3.4f &&
        ctx.extras.fortressSectorUnlockId >= 0 && ctx.extras.fortressSectorUnlockId < FORTRESS_SECTOR_COUNT &&
        !ctx.extras.scoreboardOpen) {
        const float t = ctx.extras.fortressSectorUnlockSince;
        const float alpha = smoothstep(t / 0.14f) * (1.0f - smoothstep((t - 2.8f) / 0.6f));
        if (alpha > 0.01f) {
            const int sid = ctx.extras.fortressSectorUnlockId;
            static constexpr const char* SEC_KEYS[FORTRESS_SECTOR_COUNT] = {
                "fortress.sector.north", "fortress.sector.west", "fortress.sector.east", "fortress.sector.south"};
            static constexpr const char* SEC_DEFS[FORTRESS_SECTOR_COUNT] = {
                "North Bastion", "West Command Yard", "East Artillery Deck", "South Fortress"};
            const std::string sName = T(SEC_KEYS[sid], SEC_DEFS[sid]);
            const bool breach = sid >= 2;
            const std::string title = Tf("fortress.sector_unlocked_banner", "SECTOR UNLOCKED  ·  {0}", {sName});
            const std::string sub = breach ? std::string(T("fortress.sector_breach_active",
                                                           "Outpost online & Basalt Siege Breach active — hold the sector!"))
                                           : std::string(T("fortress.sector_safe_active",
                                                           "Outpost online (4,000 HP) — if it falls, you lose this sector & its pads."));
            const Color accent = breach ? Color{255, 118, 68, 255} : Color{72, 238, 144, 255};
            const float g1 = 0.96f * ctx.smallFont;
            const float g2 = 0.78f * ctx.smallFont;
            const float icoH = std::round(22.0f * m);
            const float bw = std::min(static_cast<float>(ctx.width) - 80.0f * m,
                                      std::max(ctx.hud.textWidth(title, g1), ctx.hud.textWidth(sub, g2)) +
                                          ico.width("gate", icoH) + 46.0f * m);
            const float bh = std::round(54.0f * m);
            const float bx = cx - 0.5f * bw;
            const float by = ctx.hud.topOccupiedUntil() + 6.0f * m;
            DrawRectangleRec(Rectangle{bx, by, bw, bh}, withAlpha(Color{12, 18, 24, 230}, alpha));
            DrawRectangleRec(Rectangle{bx, by, std::max(3.5f, 4.0f * m), bh}, withAlpha(accent, alpha));
            DrawRectangleLinesEx(Rectangle{bx, by, bw, bh}, 1.3f, withAlpha(accent, 0.85f * alpha));
            const float ix = bx + 14.0f * m;
            ico.drawWithShadow("gate", ix, by + 0.5f * (bh - icoH), icoH, withAlpha(accent, alpha));
            const float tx = ix + ico.width("gate", icoH) + 12.0f * m;
            ctx.hud.textOutline(title, tx, by + 7.0f * m, g1, withAlpha(accent, alpha));
            ctx.hud.text(sub, tx, by + 11.0f * m + g1, g2, withAlpha(EVENT_WHITE, 0.92f * alpha));
            ctx.hud.occupyTopUntil(by + bh + 6.0f * m);
        }
    }

    // 5. M4 Basalt Siege & Defendable Sector Base tactical radio warnings + Flawless Defense Bonus toast
    {
        struct PadSnap {
            bool active = false;
            StructureKind kind = StructureKind::None;
            float hp = 0.0f;
            bool emp = false;
            float rebuild = 0.0f;
            double lastAttackAlertTime = -100.0;
        };
        struct BaseSnap {
            float hp = 0.0f;
            double lastAttackAlertTime = -100.0;
            bool warned50 = false;
            bool warned25 = false;
        };
        struct ActiveAlert {
            int priority = 0; // 1 = Turret Attack, 2 = EMP / Base Attack, 3 = Destroyed / Base Critical, 4 = Base Destroyed
            double startTime = -100.0;
            float duration = 3.5f;
            std::string text;
            Color accent{255, 76, 62, 255};
        };
        struct FlawlessToast {
            double startTime = -100.0;
            int baseCount = 0;
            int totalCash = 0;
        };
        struct Tracker {
            double lastGameTime = -100.0;
            std::uint64_t lastEventTick = 0;
            WavePhase prevPhase = WavePhase::Off;
            std::uint8_t prevUnlockedMask = 0;
            std::uint8_t prevDamagedWaveMask = 0;
            bool prevBaseDestroyed = false;
            std::array<PadSnap, FORTRESS_PAD_COUNT> prev{};
            std::array<BaseSnap, FORTRESS_SECTOR_COUNT> basePrev{};
            ActiveAlert alert{};
            FlawlessToast flawless{};
            bool initialized = false;
        };
        static Tracker tr;

        const double now = ctx.gameTime;
        if (!tr.initialized || now < tr.lastGameTime - 0.5 || ctx.s.waves.phase == WavePhase::Prep) {
            tr = Tracker{};
            tr.initialized = true;
            tr.prevPhase = ctx.s.waves.phase;
            tr.prevUnlockedMask = ctx.s.fortress.sectorUnlockedMask;
            tr.prevDamagedWaveMask = ctx.s.fortress.baseDamagedWaveMask;
            tr.prevBaseDestroyed = ctx.s.fortress.baseDestroyed;
            for (int i = 0; i < FORTRESS_PAD_COUNT; ++i) {
                const FortressPadState& p = ctx.s.fortress.pads[static_cast<std::size_t>(i)];
                tr.prev[static_cast<std::size_t>(i)] = {
                    p.active(), p.kind, p.hp, (p.fxBits & PAD_FX_EMP) != 0u, p.rebuildCooldown, -100.0};
            }
            for (int sid = 0; sid < FORTRESS_SECTOR_COUNT; ++sid) {
                tr.basePrev[static_cast<std::size_t>(sid)].hp = ctx.s.fortress.baseHp[static_cast<std::size_t>(sid)];
            }
        }
        tr.lastGameTime = now;

        static constexpr const char* SEC_KEYS[FORTRESS_SECTOR_COUNT] = {
            "fortress.sector.north", "fortress.sector.west", "fortress.sector.east", "fortress.sector.south"};
        static constexpr const char* SEC_DEFS[FORTRESS_SECTOR_COUNT] = {
            "North Bastion", "West Command Yard", "East Artillery Deck", "South Fortress"};
        auto sectorShortName = [&](int sid) -> std::string {
            if (sid >= 0 && sid < FORTRESS_SECTOR_COUNT) {
                return T(SEC_KEYS[sid], SEC_DEFS[sid]);
            }
            return T("sector.central", "Central Yard");
        };

        auto sectorLabelForPad = [&](int padId) -> std::string {
            int secId = -1;
            if (ctx.extras.world && ctx.extras.world->game()) {
                for (const PadDef& pd : ctx.extras.world->game()->map().pads) {
                    if (static_cast<int>(pd.padId) == padId) {
                        secId = pd.sectorId;
                        break;
                    }
                }
            }
            return sectorShortName(secId);
        };

        auto pushAlert = [&](int prio, float dur, std::string msg, Color col) {
            const bool curActive = (now - tr.alert.startTime) < static_cast<double>(tr.alert.duration);
            if (!curActive || prio >= tr.alert.priority || (now - tr.alert.startTime) > 1.4) {
                tr.alert = {prio, now, dur, std::move(msg), col};
            }
        };

        // Check EventKind::FortressPad & EventKind::FortressSector events from latest world tick
        if (ctx.extras.world && ctx.extras.world->state().tick != tr.lastEventTick) {
            tr.lastEventTick = ctx.extras.world->state().tick;
            int tickFlawlessCount = 0;
            for (const Event& ev : ctx.extras.world->events()) {
                if (ev.kind == EventKind::FortressSector) {
                    const int sid = ev.value & 0x0F;
                    const int subtype = ev.value & 0xF0;
                    if (subtype == FORTRESS_SEC_EV_VICTORY) {
                        pushAlert(4, 5.5f,
                                  T("fortress.alert_victory", "WAVE 20 CLEARED — COMMANDER VEX DEFEATED!"),
                                  Color{255, 214, 72, 255});
                    } else if (subtype == FORTRESS_SEC_EV_TOKEN_GRANTED) {
                        pushAlert(2, 4.2f,
                                  T("fortress.alert_token_granted",
                                    "SECTOR UNLOCK READY — Choose your next sector at any Gate [E] or Base HQ [B]!"),
                                  Color{72, 238, 146, 255});
                    } else if (subtype == FORTRESS_SEC_EV_BASE_DESTROYED) {
                        if (sid == FORTRESS_MAIN_BASE_ID) {
                            pushAlert(4, 5.0f,
                                      T("fortress.alert_main_base_destroyed", "MAIN BASE DESTROYED — MISSION FAILED!"),
                                      Color{255, 52, 44, 255});
                        } else {
                            pushAlert(3, 4.6f,
                                      Tf("fortress.alert_outpost_lost",
                                         "{0} OUTPOST LOST — Sector & build pads overrun!",
                                         {sectorShortName(sid)}),
                                      Color{255, 78, 52, 255});
                        }
                    } else if (subtype == FORTRESS_SEC_EV_BASE_ATTACK) {
                        if (sid == FORTRESS_MAIN_BASE_ID) {
                            const float hp = ctx.s.fortress.mainBaseHp;
                            const float hpMax = std::max(ctx.s.fortress.mainBaseHpMax,
                                                         ctx.extras.values ? ctx.extras.values->fortress.mainBaseHpMax : 6000.0f);
                            const int hpPct = hpMax > 0.1f ? std::clamp(static_cast<int>(std::lround(100.0f * hp / hpMax)), 1, 99) : 50;
                            if (hpPct <= 30) {
                                pushAlert(3, 4.0f,
                                          Tf("fortress.alert_main_base_critical", "CRITICAL: MAIN BASE AT {0}% HP!",
                                             {std::to_string(hpPct)}),
                                          Color{255, 58, 48, 255});
                            } else {
                                pushAlert(2, 3.6f,
                                          Tf("fortress.alert_main_base_under_attack", "MAIN BASE UNDER ATTACK! ({0}% HP)",
                                             {std::to_string(hpPct)}),
                                          Color{255, 112, 52, 255});
                            }
                        } else if (sid >= 0 && sid < FORTRESS_SECTOR_COUNT) {
                            BaseSnap& bs = tr.basePrev[static_cast<std::size_t>(sid)];
                            if ((now - bs.lastAttackAlertTime) >= 4.5) {
                                bs.lastAttackAlertTime = now;
                                const float hp = ctx.s.fortress.baseHp[static_cast<std::size_t>(sid)];
                                const float hpMax = std::max(ctx.s.fortress.baseHpMax[static_cast<std::size_t>(sid)],
                                                             ctx.extras.values ? ctx.extras.values->fortress.baseHpMax : 4000.0f);
                                const int hpPct = hpMax > 0.1f ? std::clamp(static_cast<int>(std::lround(100.0f * hp / hpMax)), 1, 99) : 50;
                                if (hpPct <= 30) {
                                    pushAlert(3, 4.0f,
                                              Tf("fortress.alert_base_critical", "CRITICAL: {0} OUTPOST AT {1}% HP!",
                                                 {sectorShortName(sid), std::to_string(hpPct)}),
                                              Color{255, 58, 48, 255});
                                } else {
                                    pushAlert(2, 3.6f,
                                              Tf("fortress.alert_base_under_attack", "{0} OUTPOST UNDER ATTACK! ({1}% HP)",
                                                 {sectorShortName(sid), std::to_string(hpPct)}),
                                              Color{255, 112, 52, 255});
                                }
                            }
                        }
                    } else if (subtype == FORTRESS_SEC_EV_FLAWLESS_BONUS) {
                        ++tickFlawlessCount;
                    }
                    continue;
                }
                if (ev.kind != EventKind::FortressPad) continue;
                const int padId = ev.value & 31;
                const int action = (ev.value >> 5) & 7;
                if (padId < 0 || padId >= FORTRESS_PAD_COUNT) continue;
                const FortressPadState& p = ctx.s.fortress.pads[static_cast<std::size_t>(padId)];
                PadSnap& ps = tr.prev[static_cast<std::size_t>(padId)];
                const StructureKind sk = p.active() ? p.kind : ps.kind;
                const std::string sName = sk != StructureKind::None
                                              ? std::string(T((std::string("fortress.struct.") + structureId(sk) + ".name").c_str(),
                                                              structureName(sk)))
                                              : std::string(T("fortress.alert_structure_fallback", "Structure"));
                const std::string secName = sectorLabelForPad(padId);
                if (action == FORTRESS_PAD_EV_COLLAPSE) {
                    pushAlert(3, 4.0f,
                              Tf("fortress.alert_destroyed", "{0} {1} DESTROYED!", {secName, sName}),
                              Color{255, 62, 52, 255});
                } else if (action == FORTRESS_PAD_EV_EMP) {
                    pushAlert(2, 3.6f,
                              Tf("fortress.alert_emp", "{0} {1} EMP DISABLED!", {secName, sName}),
                              Color{98, 214, 255, 255});
                } else if (action == FORTRESS_PAD_EV_UNDER_ATTACK && (now - ps.lastAttackAlertTime) >= 6.0) {
                    ps.lastAttackAlertTime = now;
                    const int hpPct = p.hpMax > 0.1f
                                          ? std::clamp(static_cast<int>(std::lround(100.0f * p.hp / p.hpMax)), 1, 99)
                                          : 50;
                    pushAlert(1, 3.4f,
                              Tf("fortress.alert_under_attack", "{0} {1} UNDER ATTACK! ({2}% HP)",
                                 {secName, sName, std::to_string(hpPct)}),
                              Color{255, 138, 52, 255});
                }
            }
            if (tickFlawlessCount > 0) {
                const int perBase = ctx.extras.values ? ctx.extras.values->fortress.baseFlawlessBonus : 150;
                tr.flawless = {now, tickFlawlessCount, tickFlawlessCount * perBase};
            }
        }

        // Also detect Sector Base transitions directly from FortressWorldState (works seamlessly in Co-op snapshots too!)
        if (ctx.s.fortress.baseDestroyed && !tr.prevBaseDestroyed) {
            pushAlert(4, 5.0f, T("fortress.alert_base_destroyed", "SECTOR BASE DESTROYED — MISSION FAILED!"),
                      Color{255, 52, 44, 255});
        }
        tr.prevBaseDestroyed = ctx.s.fortress.baseDestroyed;

        if (tr.prevPhase == WavePhase::Combat && ctx.s.waves.phase == WavePhase::Break &&
            (now - tr.flawless.startTime) > 1.0 && !ctx.s.fortress.baseDestroyed) {
            int untouched = 0;
            for (int sid = 0; sid < FORTRESS_SECTOR_COUNT; ++sid) {
                const std::uint8_t bit = static_cast<std::uint8_t>(1u << sid);
                if ((tr.prevUnlockedMask & bit) == 0u) continue;
                if (ctx.s.fortress.baseHp[static_cast<std::size_t>(sid)] <= 0.01f) continue;
                if ((tr.prevDamagedWaveMask & bit) == 0u) ++untouched;
            }
            if (untouched > 0) {
                const int perBase = ctx.extras.values ? ctx.extras.values->fortress.baseFlawlessBonus : 150;
                tr.flawless = {now, untouched, untouched * perBase};
            }
        }
        tr.prevPhase = ctx.s.waves.phase;
        tr.prevUnlockedMask = ctx.s.fortress.sectorUnlockedMask;
        tr.prevDamagedWaveMask = ctx.s.fortress.baseDamagedWaveMask;

        if (ctx.s.waves.phase == WavePhase::Combat) {
            const float defMaxHp = ctx.extras.values ? ctx.extras.values->fortress.baseHpMax : 4000.0f;
            for (int sid = 0; sid < FORTRESS_SECTOR_COUNT; ++sid) {
                const std::uint8_t bit = static_cast<std::uint8_t>(1u << sid);
                if ((ctx.s.fortress.sectorUnlockedMask & bit) == 0u) continue;
                const float hp = ctx.s.fortress.baseHp[static_cast<std::size_t>(sid)];
                const float hpMax = std::max(ctx.s.fortress.baseHpMax[static_cast<std::size_t>(sid)], defMaxHp);
                const float ratio = hpMax > 0.1f ? std::clamp(hp / hpMax, 0.0f, 1.0f) : 1.0f;
                const int hpPct = std::clamp(static_cast<int>(std::lround(ratio * 100.0f)), 0, 100);
                BaseSnap& bs = tr.basePrev[static_cast<std::size_t>(sid)];
                const bool hitNow = (ctx.s.fortress.baseHitFlashMask & bit) != 0u || (bs.hp > 0.1f && hp < bs.hp - 1.0f);
                if (ratio > 0.55f) bs.warned50 = false;
                if (ratio > 0.30f) bs.warned25 = false;
                if (hp > 0.01f && ratio <= 0.25f && !bs.warned25) {
                    bs.warned25 = true;
                    bs.lastAttackAlertTime = now;
                    pushAlert(3, 4.2f,
                              Tf("fortress.alert_base_critical", "CRITICAL: {0} BASE AT {1}% HP!",
                                 {sectorShortName(sid), std::to_string(hpPct)}),
                              Color{255, 52, 44, 255});
                } else if (hp > 0.01f && ratio <= 0.50f && !bs.warned50) {
                    bs.warned50 = true;
                    bs.lastAttackAlertTime = now;
                    pushAlert(3, 3.8f,
                              Tf("fortress.alert_base_critical", "CRITICAL: {0} BASE AT {1}% HP!",
                                 {sectorShortName(sid), std::to_string(hpPct)}),
                              Color{255, 138, 48, 255});
                } else if (hp > 0.01f && hitNow && (now - bs.lastAttackAlertTime) >= 4.5) {
                    bs.lastAttackAlertTime = now;
                    pushAlert(2, 3.6f,
                              Tf("fortress.alert_base_under_attack", "{0} BASE UNDER ATTACK! ({1}% HP)",
                                 {sectorShortName(sid), std::to_string(hpPct)}),
                              Color{255, 112, 52, 255});
                }
                bs.hp = hp;
            }
        }

        // Render Flawless Base Defense Bonus toast on wave clear
        const float flawAge = static_cast<float>(now - tr.flawless.startTime);
        if (!ctx.extras.scoreboardOpen && tr.flawless.baseCount > 0 && flawAge >= 0.0f && flawAge < 3.8f) {
            const float alpha = smoothstep(flawAge / 0.15f) * (1.0f - smoothstep((flawAge - 3.15f) / 0.65f));
            if (alpha > 0.01f) {
                const Color emerald{72, 236, 146, 255};
                const std::string title = Tf("fortress.flawless_banner_title", "FLAWLESS BASE DEFENSE  +{0}",
                                             {"$" + std::to_string(tr.flawless.totalCash)});
                const std::string sub =
                    Tf("fortress.flawless_banner_sub", "{0} untouched Sector Base(s) awarded Defense Bonus!",
                       {std::to_string(tr.flawless.baseCount)});
                const float g1 = 0.94f * ctx.smallFont;
                const float g2 = 0.74f * ctx.smallFont;
                const float icoH = std::round(22.0f * m);
                const float bw = std::min(static_cast<float>(ctx.width) - 80.0f * m,
                                          std::max(ctx.hud.textWidth(title, g1), ctx.hud.textWidth(sub, g2)) +
                                              ico.width("fortress_crest", icoH) + 46.0f * m);
                const float bh = std::round(50.0f * m);
                const float bx = cx - 0.5f * bw;
                const float by = ctx.hud.topOccupiedUntil() + 5.0f * m;
                DrawRectangleRec(Rectangle{bx, by, bw, bh}, withAlpha(Color{10, 24, 18, 232}, alpha));
                DrawRectangleRec(Rectangle{bx, by, std::max(3.5f, 4.0f * m), bh}, withAlpha(emerald, alpha));
                DrawRectangleLinesEx(Rectangle{bx, by, bw, bh}, 1.3f, withAlpha(emerald, 0.85f * alpha));
                const float ix = bx + 14.0f * m;
                ico.drawWithShadow("fortress_crest", ix, by + 0.5f * (bh - icoH), icoH, withAlpha(emerald, alpha));
                const float tx = ix + ico.width("fortress_crest", icoH) + 12.0f * m;
                ctx.hud.textOutline(title, tx, by + 6.0f * m, g1, withAlpha(emerald, alpha));
                ctx.hud.text(sub, tx, by + 10.0f * m + g1, g2, withAlpha(EVENT_WHITE, 0.92f * alpha));
                ctx.hud.occupyTopUntil(by + bh + 5.0f * m);
            }
        }

        // Also detect transitions directly from FortressWorldState pads (works seamlessly in Co-op snapshots too)
        if (ctx.s.waves.phase == WavePhase::Combat) {
            for (int i = 0; i < FORTRESS_PAD_COUNT; ++i) {
                const FortressPadState& p = ctx.s.fortress.pads[static_cast<std::size_t>(i)];
                PadSnap& ps = tr.prev[static_cast<std::size_t>(i)];
                const bool empNow = p.active() && (p.fxBits & PAD_FX_EMP) != 0u;
                const bool hitNow = p.active() && ((p.fxBits & PAD_FX_HIT_FLASH) != 0u ||
                                                   (ps.active && p.hp < ps.hp - 1.5f));
                const bool collapsedNow = (ps.active && !p.active() && p.rebuildCooldown > 0.1f) ||
                                          (!p.active() && p.rebuildCooldown > ps.rebuild + 0.5f);
                if (collapsedNow) {
                    const StructureKind sk = ps.kind;
                    const std::string sName = sk != StructureKind::None
                                                  ? std::string(T((std::string("fortress.struct.") + structureId(sk) + ".name").c_str(),
                                                                  structureName(sk)))
                                                  : std::string(T("fortress.alert_structure_fallback", "Structure"));
                    pushAlert(3, 4.0f,
                              Tf("fortress.alert_destroyed", "{0} {1} DESTROYED!", {sectorLabelForPad(i), sName}),
                              Color{255, 62, 52, 255});
                } else if (empNow && !ps.emp) {
                    const std::string sName = T((std::string("fortress.struct.") + structureId(p.kind) + ".name").c_str(),
                                                structureName(p.kind));
                    pushAlert(2, 3.6f,
                              Tf("fortress.alert_emp", "{0} {1} EMP DISABLED!", {sectorLabelForPad(i), sName}),
                              Color{98, 214, 255, 255});
                } else if (hitNow && (now - ps.lastAttackAlertTime) >= 6.0) {
                    ps.lastAttackAlertTime = now;
                    const int hpPct = p.hpMax > 0.1f
                                          ? std::clamp(static_cast<int>(std::lround(100.0f * p.hp / p.hpMax)), 1, 99)
                                          : 50;
                    const std::string sName = T((std::string("fortress.struct.") + structureId(p.kind) + ".name").c_str(),
                                                structureName(p.kind));
                    pushAlert(1, 3.4f,
                              Tf("fortress.alert_under_attack", "{0} {1} UNDER ATTACK! ({2}% HP)",
                                 {sectorLabelForPad(i), sName, std::to_string(hpPct)}),
                              Color{255, 138, 52, 255});
                }
                ps.active = p.active();
                if (p.active()) ps.kind = p.kind;
                ps.hp = p.hp;
                ps.emp = empNow;
                ps.rebuild = p.rebuildCooldown;
            }
        }

        const float age = static_cast<float>(now - tr.alert.startTime);
        if (!ctx.extras.scoreboardOpen && age >= 0.0f && age < tr.alert.duration && !tr.alert.text.empty()) {
            const float fadeIn = smoothstep(age / 0.12f);
            const float fadeOut = 1.0f - smoothstep((age - (tr.alert.duration - 0.55f)) / 0.55f);
            const float alpha = fadeIn * fadeOut;
            if (alpha > 0.01f) {
                const float g = 0.88f * ctx.smallFont;
                const float icoH = std::round(19.0f * m);
                const float tw = ctx.hud.textWidth(tr.alert.text, g);
                const float bw = std::min(static_cast<float>(ctx.width) - 80.0f * m,
                                          ico.width("warning", icoH) + tw + 42.0f * m);
                const float bh = std::round(34.0f * m);
                const float bx = cx - 0.5f * bw;
                const float by = ctx.hud.topOccupiedUntil() + 5.0f * m;
                const float blink = 0.65f + 0.35f * std::sin(static_cast<float>(now) * 12.0f);

                DrawRectangleRec(Rectangle{bx, by, bw, bh}, withAlpha(Color{16, 12, 16, 228}, alpha));
                DrawRectangleRec(Rectangle{bx, by, std::max(3.5f, 4.0f * m), bh},
                                 withAlpha(tr.alert.accent, alpha * blink));
                DrawRectangleLinesEx(Rectangle{bx, by, bw, bh}, 1.3f,
                                     withAlpha(tr.alert.accent, (0.55f + 0.40f * blink) * alpha));
                const float ix = bx + 13.0f * m;
                ico.drawWithShadow("warning", ix, by + 0.5f * (bh - icoH), icoH,
                                   withAlpha(tr.alert.accent, alpha * blink));
                const float tx = ix + ico.width("warning", icoH) + 10.0f * m;
                ctx.hud.textOutline(tr.alert.text, tx, by + 0.5f * (bh - g), g,
                                    withAlpha(tr.alert.priority >= 3 ? tr.alert.accent : EVENT_WHITE, alpha));
                ctx.hud.occupyTopUntil(by + bh + 5.0f * m);
            }
        }
    }
}

} // namespace

void drawHudEvents(const HudContext& ctx) {
    if (ctx.isRange) return;
    const WaveState& ws = ctx.s.waves;
    if (ws.phase == WavePhase::Off || ws.phase == WavePhase::End) return;

    const bool isFortress = ctx.extras.world && ctx.extras.world->scene() == Scene::Fortress;
    const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(ctx.gameTime) * 5.2f);
    drawEventEdgeGlow(ctx, pulse);
    if (isFortress) {
        drawFortressHudExtras(ctx, pulse);
    } else {
        drawOverdriveHazardBanner(ctx, pulse);
        drawOverdriveEvacHud(ctx, pulse);
        drawOverdriveMysteryBanner(ctx, pulse);
        drawOverdriveDuelBanner(ctx, pulse);
        drawOverdriveM3Banners(ctx, pulse);
        drawOverdriveUpgradeToast(ctx);
        drawOverdriveMysteryCrateHud(ctx, pulse);
    }
    drawSpecialWaveBanner(ctx, pulse);
    drawMiniContract(ctx, pulse);
    drawInteractionPrompt(ctx);
    if (!isFortress) {
        drawOverdriveVoteStrip(ctx, pulse);
        drawOverdriveUpgradePrompt(ctx, pulse);
        drawOverdriveDictatorPrompt(ctx, pulse);
        drawOverdriveNukePrompt(ctx, pulse);
    }
    drawBuffChips(ctx);
    if (!isFortress) {
        drawOverdriveStatusRail(ctx);
        drawOverdriveUpgradesRail(ctx);
        drawKillstreakStack(ctx, pulse);
        drawUavHud(ctx);
        drawTeamStreakBanner(ctx);
    }
    drawFriendlyFireBanner(ctx);
    if (!isFortress) {
        drawMortarDanger(ctx);
        drawMortarTargeter(ctx);
    }
}

} // namespace milly
