// Track B (Events & Killstreaks): 2D HUD for special wave banners, mid-wave mini-contracts
// (HVT + supply crate incl. 3D marker & edge arrow), rare loot prompts & buff timers,
// killstreak bar ([5]/[6]/[7]), UAV radar/wallhack diamonds, team/FF banners & mortar targeter.
#include "client/hud_extras.h"

#include "client/icons.h"
#include "client/scene_extras.h"
#include "client/text.h"
#include "core/math.h"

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

// 0. Subtle blackout or overdrive edge glow
void drawEventEdgeGlow(const HudContext& ctx, float pulse) {
    const WaveState& ws = ctx.s.waves;
    const PlayerState& ps = ctx.s.player;
    const float m = ctx.m;
    if (ws.phase == WavePhase::Combat && isBlackoutActive(ctx.s)) {
        const float strength = ws.bossBlackoutRemaining > 0.0f ? 1.0f : std::clamp(ws.sinceWaveStart / 1.2f, 0.0f, 1.0f);
        const float border = 10.0f * m;
        const Color c = withAlpha(Color{200, 28, 22, 255}, 0.14f * strength * (0.65f + 0.35f * pulse));
        DrawRectangleRec(Rectangle{0.0f, 0.0f, static_cast<float>(ctx.width), border}, c);
        DrawRectangleRec(Rectangle{0.0f, static_cast<float>(ctx.height) - border, static_cast<float>(ctx.width), border}, c);
    }
    if (!ps.bledOut && !ps.dead && (ps.overdriveRemaining > 0.05f || (ps.buffMask & (1u << 2)) != 0)) {
        const float border = 8.0f * m;
        const Color gold = withAlpha(Color{255, 204, 48, 255}, 0.22f * (0.6f + 0.4f * pulse));
        DrawRectangleRec(Rectangle{0.0f, 0.0f, static_cast<float>(ctx.width), border}, gold);
        DrawRectangleRec(Rectangle{0.0f, static_cast<float>(ctx.height) - border, static_cast<float>(ctx.width), border}, gold);
        DrawRectangleRec(Rectangle{0.0f, 0.0f, border, static_cast<float>(ctx.height)}, gold);
        DrawRectangleRec(Rectangle{static_cast<float>(ctx.width) - border, 0.0f, border, static_cast<float>(ctx.height)}, gold);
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

    // In co-op, stack cleanly below team cards; in sandbox, below the sandbox badge.
    float oy = std::max(margin + 4.0f * m, ctx.hud.topLeftUntil());
    if (ctx.extras.sandbox && !ctx.extras.coopActive) {
        oy = std::max(oy, 92.0f * m);
    }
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

    // 3D world marker + off-screen edge arrow (intentionally subtle and head-free for HVT)
    float hvtHeight = 2.68f;
    if (isHvt && ws.contractTargetIndex >= 0 &&
        static_cast<std::size_t>(ws.contractTargetIndex) < ctx.s.soldiers.size() &&
        ctx.s.soldiers[static_cast<std::size_t>(ws.contractTargetIndex)].type == EnemyType::Juggernaut) {
        hvtHeight = 2.88f;
    }
    const Vec3 targetPos = ws.contractPos + Vec3{0.0f, isHvt ? hvtHeight : 1.55f, 0.0f};
    drawWorldMarker(ctx, targetPos, icoName, isHvt ? "HVT" : name, color, pulse, isHvt);

    // Supply crate capture progress at screen center
    if (!isHvt && ws.contractProgress > 0.01f) {
        const float bw = 270.0f * m;
        const float bh = 12.0f * m;
        const float px = cx - 0.5f * bw;
        const float py = 0.5f * static_cast<float>(ctx.height) + 124.0f * m;
        DrawRectangleRec(Rectangle{px - 2.0f, py - 2.0f, bw + 4.0f, bh + 4.0f}, Color{0, 0, 0, 185});
        DrawRectangleRec(Rectangle{px, py, bw * std::clamp(ws.contractProgress, 0.0f, 1.0f), bh}, color);
        const float lw = ctx.hud.textWidth(name, ctx.smallFont);
        ctx.hud.text(name, cx - 0.5f * lw, py + 17.0f * m, ctx.smallFont, color);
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
    const float promptY = 0.5f * static_cast<float>(ctx.height) + 86.0f * m;

    if (ps.canInteract && ps.interactKind == 3 && ws.contractActive && ws.contractKind == MiniContractKind::Supply) {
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
        }
    }
}

// 4. Active buff timers & loan weapon badge (bottom-left above HP/Armor/Stim)
void drawBuffChips(const HudContext& ctx) {
    const PlayerState& ps = ctx.s.player;
    if (ps.bledOut || ps.dead) return;

    Icons& ico = icons();
    const float m = ctx.m;
    float bx = 36.0f * m;
    const float chipH = 30.0f * m;
    const float by = ctx.hud.bottomLeftUntil() - chipH;
    const float g = 0.78f * ctx.smallFont;
    const float icoH = std::round(17.0f * m);
    const float buffMax = ctx.extras.values ? std::max(ctx.extras.values->loot.buffDuration, 1.0f) : 45.0f;
    bool chipDrawn = false;

    auto drawBuffChip = [&](const char* icoName, const std::string& textStr, float ratio, Color color) {
        chipDrawn = true;
        const float bw = 18.0f * m + ico.width(icoName, icoH) + 7.0f * m + ctx.hud.textWidth(textStr, g);
        DrawRectangleRec(Rectangle{bx, by, bw, chipH}, Color{10, 14, 20, 208});
        DrawRectangleRec(Rectangle{bx, by, std::max(2.5f, 3.0f * m), chipH}, color);
        DrawRectangleLinesEx(Rectangle{bx, by, bw, chipH}, 1.0f, withAlpha(color, 0.65f));
        float ix = bx + 9.0f * m;
        ix += ico.drawWithShadow(icoName, ix, by + 0.5f * (chipH - icoH) - 2.0f * m, icoH, color) + 7.0f * m;
        ctx.hud.text(textStr, ix, by + 0.5f * (chipH - g) - 2.0f * m, g, color);
        if (ratio >= 0.0f) {
            DrawRectangleRec(Rectangle{bx + 3.0f * m, by + chipH - 4.0f * m,
                                       (bw - 6.0f * m) * std::clamp(ratio, 0.0f, 1.0f), 3.0f * m},
                             color);
        }
        bx += bw + 8.0f * m;
    };

    if (ps.overdriveRemaining > 0.05f || (ps.buffMask & (1u << 2)) != 0) {
        const float rem = ps.overdriveRemaining > 0.05f ? ps.overdriveRemaining : std::min(ps.buffDamageRemaining, ps.buffSpeedRemaining);
        const float maxOd = ctx.extras.values ? std::max(ctx.extras.values->killstreaks.overdriveDuration, 1.0f) : 15.0f;
        const std::string txt = Tf("events.active_s", "{0} ACTIVE  ·  {1} s",
                                   {T("events.overdrive", "Overdrive"),
                                    std::to_string(std::max(1, static_cast<int>(std::ceil(rem))))});
        drawBuffChip("streak_overdrive", txt, rem / maxOd, Color{255, 208, 54, 255});
    }
    if (ps.buffDamageRemaining > 0.05f) {
        const std::string txt = Tf("events.s", "{0}  {1} s",
                                   {T("events.overcharge", "Overcharge"),
                                    std::to_string(static_cast<int>(std::ceil(ps.buffDamageRemaining)))});
        drawBuffChip("loot_crate", txt, ps.buffDamageRemaining / buffMax, Color{230, 96, 255, 255});
    }
    if (ps.buffSpeedRemaining > 0.05f) {
        const std::string txt = Tf("events.s", "{0}  {1} s",
                                   {T("events.adrenaline", "Adrenaline"),
                                    std::to_string(static_cast<int>(std::ceil(ps.buffSpeedRemaining)))});
        drawBuffChip("loot_crate", txt, ps.buffSpeedRemaining / buffMax, Color{180, 120, 255, 255});
    }
    if (ps.hasRentalWeapon) {
        drawBuffChip("loot_crate", T("events.loan_weapon", "Loan Weapon"), -1.0f, Color{255, 204, 52, 255});
    }
    if (chipDrawn) ctx.hud.occupyBottomLeftUntil(by - 8.0f * m);
}

// 5. Killstreak stack (right edge, middle)
void drawKillstreakStack(const HudContext& ctx, float pulse) {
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
    float sy = 0.46f * static_cast<float>(ctx.height) - 1.5f * (slotH + gap);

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
        // "TARGETING" / "DEPLOYING": mortar, napalm targeter, or sentry placement mode active.
        const bool targetingSlot = (st.kind == KillstreakKind::MortarStrike && ps.mortarAiming) ||
                                   (st.kind == KillstreakKind::Napalm && ps.ksAirstrike.napalmAiming) ||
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

// 6. UAV active: timer bar (with trigger attribution in co-op) + enemy wallhack + compass
void drawUavHud(const HudContext& ctx) {
    const GameState& gs = ctx.s;
    const WaveState& ws = gs.waves;
    const PlayerState& ps = gs.player;
    if (ws.uavRemaining <= 0.05f) return;

    Icons& ico = icons();
    const float m = ctx.m;
    const float cx = 0.5f * static_cast<float>(ctx.width);
    const float t = static_cast<float>(ctx.gameTime);
    const bool empRadarOff = ps.empRemaining > 0.01f;
    const float uavMax = ctx.extras.values ? std::max(ctx.extras.values->killstreaks.uavDuration, 1.0f) : 25.0f;
    const float ratio = std::clamp(ws.uavRemaining / uavMax, 0.0f, 1.0f);
    const std::string secStr = std::to_string(std::max(1, static_cast<int>(std::ceil(ws.uavRemaining))));
    const bool otherUav = ctx.extras.coopActive && ws.uavOwner >= 0 && ws.uavOwner != ctx.extras.ownSlot;
    std::string uavText;
    if (empRadarOff) {
        uavText = T("bosses.emp_no_signal", "EMP · NO SIGNAL");
    } else if (otherUav) {
        std::string ownerName;
        for (const TeammateState& tm : gs.teammates) {
            if (tm.slot == ws.uavOwner && !tm.name.empty()) {
                ownerName = tm.name;
                break;
            }
        }
        if (ownerName.empty()) ownerName = Tw("Team");
        uavText = Tf("events.team_uav_s", "TEAM UAV ({0})  ·  {1} s", {ownerName, secStr});
    } else {
        uavText = Tf("events.active_s", "{0} ACTIVE  ·  {1} s", {T("events.uav", "UAV"), secStr});
    }
    const float g = 0.80f * ctx.smallFont;
    const float icoH = std::round(18.0f * m);
    const float pw = 22.0f * m + ico.width("streak_uav", icoH) + 8.0f * m + ctx.hud.textWidth(uavText, g);
    const float ph = 28.0f * m;
    const float px = cx - 0.5f * pw;
    const float py = ctx.hud.topOccupiedUntil() + 3.0f * m;
    const Color cyan = empRadarOff ? Color{110, 178, 225, 200} : Color{68, 232, 255, 255};
    DrawRectangleRec(Rectangle{px, py, pw, ph}, Color{8, 18, 26, 206});
    DrawRectangleLinesEx(Rectangle{px, py, pw, ph}, 1.0f, withAlpha(cyan, 0.70f));
    float ix = px + 10.0f * m;
    ix += ico.drawWithShadow("streak_uav", ix, py + 0.5f * (ph - icoH) - 1.5f * m, icoH, cyan) + 8.0f * m;
    ctx.hud.text(uavText, ix, py + 0.5f * (ph - g) - 1.5f * m, g, cyan);
    DrawRectangleRec(Rectangle{px + 2.0f * m, py + ph - 4.0f * m, (pw - 4.0f * m) * ratio, 3.0f * m}, cyan);
    ctx.hud.occupyTopUntil(py + ph + 4.0f * m);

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

        // Compass tick top-center (except Hardcore)
        if (!ctx.hardcore) {
            const float targetYaw = yawTo(ctx.camera.eye, enemy.figure.pos);
            const float diff = angleDiff(ctx.camera.yaw, targetYaw);
            const float halfCompass = degToRad(72.0f);
            if (std::fabs(diff) <= halfCompass) {
                const float cWidth = 340.0f * m;
                const float kx = cx + (diff / halfCompass) * (0.5f * cWidth);
                const float ky = 22.0f * m;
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
            const float by = 0.5f * static_cast<float>(ctx.height) - 110.0f * m;
            const float pWarn = 0.55f + 0.45f * std::sin(t * 16.0f);
            DrawRectangleRec(Rectangle{bx, by, bw, bh}, withAlpha(Color{150, 18, 14, 225}, pWarn));
            DrawRectangleLinesEx(Rectangle{bx, by, bw, bh}, std::max(1.5f, 1.8f * m), Color{255, 195, 72, 255});
            ctx.hud.text(warn, cx - 0.5f * tw, by + 0.5f * (bh - g), g, Color{255, 232, 140, 255});
            break;
        }
    }
}

// 8. Mortar targeter laser HUD (laser reticle, distance, roof warning & control bar)
void drawMortarTargeter(const HudContext& ctx) {
    const PlayerState& ps = ctx.s.player;
    if (ps.dead || ps.downed || ps.bledOut || !ps.mortarAiming) return;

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
    const std::string kCancel = keyFor(ctx.extras, KeyAction::Aim);
    const std::string ctrlTxt =
        Tf("events.call_in_cancel", "[{0}] Call in  ·  [{1}] Cancel", {kFire, kCancel});
    const float gb = 0.86f * ctx.smallFont;
    const float icoH = std::round(20.0f * m);
    const float tw = ctx.hud.textWidth(ctrlTxt, gb);
    const float bw = 26.0f * m + ico.width("streak_mortar", icoH) + 10.0f * m + tw;
    const float bh = 34.0f * m;
    const float bx = cx - 0.5f * bw;
    const float by = static_cast<float>(ctx.height) - margin - (ps.hasC4Active ? 162.0f : 86.0f) * m;
    const Color frame = roofBlocked ? warnOrange : targetGreen;
    ctx.hud.drawRoundedRectAA(Rectangle{bx, by, bw, bh}, 0.25f, 1.6f * m, Color{10, 18, 14, 210},
                              withAlpha(frame, 0.85f));
    float ix = bx + 11.0f * m;
    ix += ico.drawWithShadow("streak_mortar", ix, by + 0.5f * (bh - icoH), icoH, frame) + 10.0f * m;
    ctx.hud.text(ctrlTxt, ix, by + 0.5f * (bh - gb), gb, EVENT_WHITE);
}

} // namespace

void drawHudEvents(const HudContext& ctx) {
    if (ctx.isRange) return;
    const WaveState& ws = ctx.s.waves;
    if (ws.phase == WavePhase::Off || ws.phase == WavePhase::End) return;

    const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(ctx.gameTime) * 5.2f);
    drawEventEdgeGlow(ctx, pulse);
    drawSpecialWaveBanner(ctx, pulse);
    drawMiniContract(ctx, pulse);
    drawInteractionPrompt(ctx);
    drawBuffChips(ctx);
    drawKillstreakStack(ctx, pulse);
    drawUavHud(ctx);
    drawTeamStreakBanner(ctx);
    drawFriendlyFireBanner(ctx);
    drawMortarDanger(ctx);
    drawMortarTargeter(ctx);
}

} // namespace milly
