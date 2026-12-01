// Boss & VEX HUD: Phase-1 boss nameplates, sentry bars, EMP disruption, sentry priority target,
// Phantom stun, weak-point callouts, and Commander VEX (health bar, banners, victory buff, subtitles).
#include "client/hud_extras.h"

#include "client/icons.h"
#include "client/text.h"
#include "core/math.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace milly {

namespace {

inline constexpr Color BOSS_WHITE{245, 248, 252, 255};
inline constexpr Color VEX_WHITE{246, 248, 252, 255};
inline constexpr Color VEX_DARK{10, 13, 19, 224};

// --- Boss Offensive Phase 1 --------------------------------------------------

// 1a. Compact boss nameplates (name, HP bar & weak-point status).
// Fades softly near screen center / during ADS so headshots are never obscured.
void drawBossNameplates(const HudContext& ctx) {
    const GameState& gs = ctx.s;
    const PlayerState& ps = gs.player;
    Icons& ico = icons();
    const float m = ctx.m;
    const float w = static_cast<float>(ctx.width);
    const float h = static_cast<float>(ctx.height);
    const float cx = 0.5f * w;
    const float cy = 0.5f * h;
    const float aspect = w / std::max(h, 1.0f);

    for (const SoldierState& e : gs.soldiers) {
        if (!e.alive || e.dummy || !isBossEnemy(e.type)) continue;
        const float dist = length(e.figure.pos - ctx.camera.eye);
        if (dist > 34.0f) continue;

        const float headY = e.type == EnemyType::CommanderVex
                                ? (2.20f * std::max(1.0f, e.figure.bulk))
                                : (e.type == EnemyType::Juggernaut ? 2.44f
                                : (e.type == EnemyType::Pyro ? 2.34f : 2.24f));
        float px = 0.0f, py = 0.0f;
        if (!projectPoint(ctx.camera, aspect, e.figure.pos + Vec3{0.0f, headY, 0.0f}, &px, &py)) continue;
        const float sx = px * w;
        const float sy = py * h;
        if (sx < 50.0f * m || sx > w - 50.0f * m || sy < 40.0f * m || sy > h - 60.0f * m) continue;

        const float centerDist = std::hypot(sx - cx, sy - cy);
        // Near center of view or just hit -> visible; fade out softly near edges.
        const float viewRadius = 0.44f * w;
        if (centerDist > viewRadius && e.hitFlash <= 0.01f) continue;

        float alpha = std::clamp(1.0f - (dist - 22.0f) / 12.0f, 0.40f, 0.92f);
        if (ps.adsRatio > 0.30f && centerDist < 110.0f * m) {
            alpha *= std::clamp((centerDist - 30.0f * m) / (80.0f * m), 0.22f, 1.0f);
        }

        const char* icon = "enemy_juggernaut";
        std::string name = T("sandbox.juggernaut", "Juggernaut");
        Color accent{255, 206, 72, 255};
        std::string extraStatus;
        Color extraColor = BOSS_WHITE;
        float miniBar = -1.0f;
        if (e.type == EnemyType::Pyro) {
            icon = "enemy_pyro";
            name = T("bosses.pyro", "Pyro");
            accent = Color{255, 138, 52, 255};
            extraStatus = e.tankIntact ? T("bosses.tank_intact", "Tank intact")
                                       : T("bosses.tank_destroyed_2", "Tank destroyed");
            extraColor = e.tankIntact ? Color{255, 162, 68, 255} : Color{168, 174, 184, 215};
        } else if (e.type == EnemyType::Phantom) {
            icon = "enemy_phantom";
            name = T("bosses.phantom", "Phantom");
            accent = Color{96, 245, 200, 255};
        } else if (e.type == EnemyType::Technician) {
            icon = "enemy_technician";
            name = T("bosses.technician", "Technician");
            accent = Color{88, 198, 255, 255};
            extraStatus = e.droneActive ? T("bosses.shield_drone", "Shield Drone")
                                        : T("bosses.drone_destroyed_2", "Drone destroyed");
            extraColor = e.droneActive ? Color{102, 226, 255, 255} : Color{255, 136, 118, 220};
            if (e.droneActive) miniBar = std::clamp(e.droneHpFraction, 0.0f, 1.0f);
        } else if (e.type == EnemyType::CommanderVex) {
            if (gs.vex.active) continue; // Commander VEX uses the large top-of-screen boss health bar.
            icon = "enemy_vex";
            name = T("bosses.commander_vex", "Commander VEX");
            accent = Color{255, 68, 52, 255};
        }

        const float gName = std::max(12.0f, std::round(0.68f * ctx.smallFont));
        const float gSub = std::max(10.5f, std::round(0.56f * ctx.smallFont));
        const float icoH = std::round(13.5f * m);
        const float hpRatio = std::clamp(e.health / std::max(e.maxHealth, 1.0f), 0.0f, 1.0f);
        const float headW = ico.width(icon, icoH) + 5.0f * m + ctx.hud.textWidth(name, gName);
        const float subW = extraStatus.empty() ? 0.0f : ctx.hud.textWidth(extraStatus, gSub);
        const float boxW = std::max({104.0f * m, headW + 16.0f * m, subW + 16.0f * m});
        const float boxH = (extraStatus.empty() ? 27.0f : (miniBar >= 0.0f ? 42.0f : 38.0f)) * m;
        const float bx = sx - 0.5f * boxW;
        const float by = sy - boxH - 4.0f * m;

        DrawRectangleRec(Rectangle{bx, by, boxW, boxH}, withAlpha(Color{9, 13, 19, 178}, alpha));
        DrawRectangleRec(Rectangle{bx, by, std::max(2.0f, 2.5f * m), boxH}, withAlpha(accent, alpha));
        DrawRectangleLinesEx(Rectangle{bx, by, boxW, boxH}, 1.0f, withAlpha(accent, 0.45f * alpha));

        float ix = bx + 7.0f * m;
        ix += ico.drawWithShadow(icon, ix, by + 3.5f * m, icoH, withAlpha(accent, alpha)) + 5.0f * m;
        ctx.hud.text(name, ix, by + 3.0f * m, gName, withAlpha(BOSS_WHITE, alpha));

        const float barX = bx + 7.0f * m;
        const float barY = by + 18.5f * m;
        const float barW = boxW - 14.0f * m;
        const float barH = std::max(3.5f, 4.0f * m);
        DrawRectangleRec(Rectangle{barX, barY, barW, barH}, withAlpha(Color{0, 0, 0, 175}, alpha));
        DrawRectangleRec(Rectangle{barX, barY, barW * hpRatio, barH}, withAlpha(accent, alpha));

        if (!extraStatus.empty()) {
            const float subY = barY + barH + 3.0f * m;
            ctx.hud.text(extraStatus, barX, subY, gSub, withAlpha(extraColor, alpha));
            if (miniBar >= 0.0f) {
                const float dY = subY + gSub + 2.0f * m;
                DrawRectangleRec(Rectangle{barX, dY, barW, std::max(2.0f, 2.5f * m)}, withAlpha(Color{0, 0, 0, 160}, alpha));
                DrawRectangleRec(Rectangle{barX, dY, barW * miniBar, std::max(2.0f, 2.5f * m)},
                                 withAlpha(Color{102, 226, 255, 255}, alpha));
            }
        }
    }
}

// 1b. Active Sentry Guns: subtle borderless micro-HP bar (only when damaged, hit, or aimed near).
void drawSentryBars(const HudContext& ctx) {
    const PlayerState& ps = ctx.s.player;
    const float m = ctx.m;
    const float w = static_cast<float>(ctx.width);
    const float h = static_cast<float>(ctx.height);
    const float cx = 0.5f * w;
    const float cy = 0.5f * h;
    const float aspect = w / std::max(h, 1.0f);

    for (const SentryState& sg : ctx.s.sentries) {
        if (sg.health <= 0.0f) continue;
        const bool prio = sg.prioActive;
        const float dist = length(sg.pos - ctx.camera.eye);
        const float maxDist = prio ? 26.0f : 22.0f;
        if (dist > maxDist) continue;
        float px = 0.0f, py = 0.0f;
        if (!projectPoint(ctx.camera, aspect, sg.pos + Vec3{0.0f, SENTRY_HEIGHT + 0.22f, 0.0f}, &px, &py)) continue;
        const float sx = px * w;
        const float sy = py * h;
        if (sx < 36.0f * m || sx > w - 36.0f * m || sy < 36.0f * m || sy > h - 36.0f * m) continue;

        const float hpRatio = std::clamp(sg.health / std::max(sg.healthMax, 1.0f), 0.0f, 1.0f);
        const float centerDist = std::hypot(sx - cx, sy - cy);
        const bool damaged = hpRatio < 0.995f;
        const bool hit = sg.hitFlash > 0.01f;
        const bool aimedAt = centerDist <= 110.0f * m && dist <= 18.0f;
        if (!damaged && !hit && !aimedAt) continue;
        if (!hit && centerDist > 0.34f * w) continue;

        const float distFactor = std::clamp(1.0f - (dist - 6.0f) / std::max(maxDist - 6.0f, 1.0f), 0.0f, 1.0f);
        float alpha = (damaged || hit) ? (0.42f + 0.36f * distFactor) : (0.28f + 0.34f * distFactor);
        if (!damaged && !hit && ps.adsRatio > 0.30f && centerDist < 70.0f * m) {
            alpha *= 0.65f;
        }
        const Color sColor = prio ? Color{255, 72, 62, 255} : Color{255, 152, 74, 255};
        const float barW = (28.0f + 14.0f * distFactor) * m;
        const float barH = std::max(2.5f, 3.2f * m);
        const float bx = sx - 0.5f * barW;
        const float by = sy - barH;
        DrawRectangleRec(Rectangle{bx - 1.0f, by - 1.0f, barW + 2.0f, barH + 2.0f},
                         withAlpha(Color{8, 10, 14, 150}, alpha));
        DrawRectangleRec(Rectangle{bx, by, barW * hpRatio, barH}, withAlpha(sColor, alpha));
    }
}

// 2. EMP Disruption (Technician): scanlines, glitch bars, HUD interference & warning banner
void drawEmpDisruption(const HudContext& ctx) {
    const PlayerState& ps = ctx.s.player;
    if (ps.dead || ps.bledOut || ps.empRemaining <= 0.01f) return;

    Icons& ico = icons();
    const float m = ctx.m;
    const float w = static_cast<float>(ctx.width);
    const float h = static_cast<float>(ctx.height);
    const float cx = 0.5f * w;
    const float margin = 26.0f * m;
    const float t = static_cast<float>(ctx.gameTime);

    const float empStrength = std::clamp(ps.empRemaining / 0.70f, 0.0f, 1.0f);
    const float empGrid = std::floor(t * 22.0f);
    const float flicker = 0.72f + 0.28f * std::sin(t * 43.0f);
    const Color cyan{68, 224, 255, 255};
    const Color blue{26, 128, 225, 255};

    // Subtle bluish-electric tint + scanlines across the whole screen
    DrawRectangle(0, 0, ctx.width, ctx.height, withAlpha(blue, 0.075f * empStrength * flicker));
    const int step = std::max(6, static_cast<int>(std::round(8.0f * m)));
    const int offset = static_cast<int>(std::fmod(t * 95.0f, static_cast<float>(step)));
    const Color scanColor = withAlpha(Color{130, 235, 255, 255}, 0.075f * empStrength);
    for (int y = offset; y < ctx.height; y += step) {
        DrawRectangle(0, y, ctx.width, std::max(1, static_cast<int>(std::round(1.5f * m))), scanColor);
    }

    // Deterministic horizontal glitch bars (cyan / white / violet)
    for (int i = 0; i < 8; ++i) {
        const float hSeed = std::sin(empGrid * 4.17f + static_cast<float>(i) * 11.31f);
        const float yNorm = 0.5f + 0.46f * hSeed;
        const float gy = yNorm * h;
        const float gh = (2.5f + static_cast<float>((i * 5) % 4) * 2.2f) * m;
        const float xShift = std::cos(empGrid * 6.7f + static_cast<float>(i) * 5.9f) * 0.22f * w;
        const float gw = (0.28f + 0.35f * std::fabs(std::sin(empGrid * 2.3f + static_cast<float>(i)))) * w;
        const float gx = std::clamp(0.5f * (w - gw) + xShift, 0.0f, w - gw);
        const Color gColor = (i % 3 == 0) ? Color{185, 248, 255, 255}
                                          : ((i % 3 == 1) ? cyan : Color{158, 122, 255, 255});
        DrawRectangleRec(Rectangle{gx, gy, gw, gh}, withAlpha(gColor, (0.14f + 0.14f * empStrength) * flicker));
    }

    // Subtle HUD interference flicker over the bottom HUD corners (health & ammo)
    const float cornerW = 340.0f * m;
    const float cornerH = 120.0f * m;
    for (int i = 0; i < 4; ++i) {
        const float dy = std::fabs(std::sin(empGrid * 8.3f + static_cast<float>(i) * 3.7f)) * cornerH;
        const float sh = (3.0f + static_cast<float>(i % 2) * 3.0f) * m;
        DrawRectangleRec(Rectangle{margin, h - margin - cornerH + dy, cornerW * (0.55f + 0.45f * (i % 2)), sh},
                         withAlpha(cyan, 0.18f * empStrength * flicker));
        DrawRectangleRec(Rectangle{w - margin - cornerW, h - margin - cornerH + (cornerH - dy), cornerW * (0.60f + 0.35f * ((i + 1) % 2)), sh},
                         withAlpha(cyan, 0.18f * empStrength * flicker));
    }

    // Electric edge vignette & jagged blue/cyan lightning lines at screen edges
    const int edgeVig = static_cast<int>(0.085f * h);
    const Color empEdge = withAlpha(cyan, 0.22f * empStrength * flicker);
    const Color empClear{68, 224, 255, 0};
    DrawRectangleGradientV(0, 0, ctx.width, edgeVig, empEdge, empClear);
    DrawRectangleGradientV(0, ctx.height - edgeVig, ctx.width, edgeVig, empClear, empEdge);
    DrawRectangleGradientH(0, 0, edgeVig, ctx.height, empEdge, empClear);
    DrawRectangleGradientH(ctx.width - edgeVig, 0, edgeVig, ctx.height, empClear, empEdge);

    for (int b = 0; b < 6; ++b) {
        const bool left = (b % 2 == 0);
        const float baseY = (0.14f + 0.14f * static_cast<float>(b)) * h;
        const float startX = left ? 0.0f : w;
        const float dirX = left ? 1.0f : -1.0f;
        Vector2 prev{startX, baseY};
        for (int seg = 1; seg <= 4; ++seg) {
            const float dx = (14.0f + 12.0f * std::fabs(std::sin(empGrid * 3.9f + static_cast<float>(b * 5 + seg)))) * m;
            const float dy = std::cos(empGrid * 7.1f + static_cast<float>(b * 3 + seg * 7)) * 18.0f * m;
            const Vector2 next{prev.x + dirX * dx, prev.y + dy};
            ctx.hud.drawLineAA(prev, next, (2.4f - 0.35f * static_cast<float>(seg)) * m,
                               withAlpha(seg % 2 == 0 ? Color{185, 250, 255, 255} : cyan,
                                         0.65f * empStrength * flicker));
            prev = next;
        }
    }

    // EMP DISRUPTION warning card top-center (cleanly below topOccupiedUntil)
    const int tenths = std::max(1, static_cast<int>(std::ceil(ps.empRemaining * 10.0f)));
    const std::string timeStr = std::to_string(tenths / 10) + "," + std::to_string(tenths % 10);
    const std::string title = T("bosses.emp_disruption", "EMP DISRUPTION");
    const std::string sub = Tf("bosses.optics_hud_gadgets_disrupted_s", "Optics, HUD & gadgets disrupted  ·  {0} s", {timeStr});
    const float g1 = 0.98f * ctx.smallFont;
    const float g2 = 0.78f * ctx.smallFont;
    const float icoH = std::round(24.0f * m);
    const float icoW = ico.width("warning", icoH) + 10.0f * m;
    const float textW = std::max(ctx.hud.textWidth(title, g1), ctx.hud.textWidth(sub, g2));
    const float padX = 16.0f * m;
    const float boxW = std::max(270.0f * m, padX * 2.0f + 5.0f * m + icoW + textW);
    const float boxH = std::round(54.0f * m);
    const float glitchX = std::sin(empGrid * 17.3f) * 3.0f * m * empStrength;
    const float bx = cx - 0.5f * boxW + glitchX;
    const float by = std::max(margin, ctx.hud.topOccupiedUntil() + 6.0f * m);

    DrawRectangleRec(Rectangle{bx, by, boxW, boxH}, Color{6, 16, 26, 224});
    DrawRectangleRec(Rectangle{bx, by, std::max(3.5f, 4.0f * m), boxH}, cyan);
    DrawRectangleLinesEx(Rectangle{bx, by, boxW, boxH}, std::max(1.3f, 1.5f * m), withAlpha(cyan, 0.65f + 0.35f * flicker));
    const float ix = bx + padX + 3.0f * m;
    ico.drawWithShadow("warning", ix, by + 0.5f * (boxH - icoH) - 2.0f * m, icoH, cyan);
    ctx.hud.text(title, ix + icoW, by + 7.0f * m, g1, Color{155, 242, 255, 255});
    ctx.hud.text(sub, ix + icoW, by + 10.0f * m + g1, g2, withAlpha(BOSS_WHITE, 0.90f));
    const float maxEmp = ctx.extras.values ? std::max(ctx.extras.values->technician.empDuration, 0.5f) : 2.5f;
    const float empRatio = std::clamp(ps.empRemaining / maxEmp, 0.0f, 1.0f);
    DrawRectangleRec(Rectangle{bx + 4.0f * m, by + boxH - 4.0f * m, (boxW - 8.0f * m) * empRatio, 3.5f * m}, cyan);
    ctx.hud.occupyTopUntil(by + boxH + 6.0f * m);
}

// 3. Technician aggro twist: SENTRY PRIORITY TARGET! (red warning frame + banner)
void drawSentryPriorityTarget(const HudContext& ctx) {
    const PlayerState& ps = ctx.s.player;
    if (ps.dead || ps.bledOut || !ps.sentryLockActive) return;

    Icons& ico = icons();
    const float m = ctx.m;
    const float w = static_cast<float>(ctx.width);
    const float h = static_cast<float>(ctx.height);
    const float cx = 0.5f * w;
    const float margin = 26.0f * m;
    const float t = static_cast<float>(ctx.gameTime);

    const float redPulse = 0.55f + 0.45f * std::sin(t * 11.5f);
    const Color alarmRed{255, 48, 42, 255};
    const Color alarmBright{255, 206, 118, 255};

    // Red warning frame at screen edges + tactical target-lock corners
    const int vig = static_cast<int>(0.085f * h);
    const Color edgeOuter = withAlpha(alarmRed, 0.32f * redPulse);
    const Color edgeInner{255, 48, 42, 0};
    DrawRectangleGradientV(0, 0, ctx.width, vig, edgeOuter, edgeInner);
    DrawRectangleGradientV(0, ctx.height - vig, ctx.width, vig, edgeInner, edgeOuter);
    DrawRectangleGradientH(0, 0, vig, ctx.height, edgeOuter, edgeInner);
    DrawRectangleGradientH(ctx.width - vig, 0, vig, ctx.height, edgeInner, edgeOuter);

    const float cornerPad = 22.0f * m;
    const float cornerLen = 38.0f * m;
    const float cornerThick = std::max(2.5f, 3.0f * m);
    const Color cornerColor = withAlpha(alarmRed, 0.65f + 0.35f * redPulse);
    // Top-left, top-right, bottom-left, bottom-right
    DrawRectangleRec(Rectangle{cornerPad, cornerPad, cornerLen, cornerThick}, cornerColor);
    DrawRectangleRec(Rectangle{cornerPad, cornerPad, cornerThick, cornerLen}, cornerColor);
    DrawRectangleRec(Rectangle{w - cornerPad - cornerLen, cornerPad, cornerLen, cornerThick}, cornerColor);
    DrawRectangleRec(Rectangle{w - cornerPad - cornerThick, cornerPad, cornerThick, cornerLen}, cornerColor);
    DrawRectangleRec(Rectangle{cornerPad, h - cornerPad - cornerThick, cornerLen, cornerThick}, cornerColor);
    DrawRectangleRec(Rectangle{cornerPad, h - cornerPad - cornerLen, cornerThick, cornerLen}, cornerColor);
    DrawRectangleRec(Rectangle{w - cornerPad - cornerLen, h - cornerPad - cornerThick, cornerLen, cornerThick}, cornerColor);
    DrawRectangleRec(Rectangle{w - cornerPad - cornerThick, h - cornerPad - cornerLen, cornerThick, cornerLen}, cornerColor);

    // Prominent warning banner top-center
    const std::string title = T("bosses.sentry_priority_target", "SENTRY PRIORITY TARGET!");
    const std::string sub = T("bosses.all_active_sentry_guns_are", "All active Sentry Guns are targeting you!");
    const float g1 = 1.00f * ctx.smallFont;
    const float g2 = 0.78f * ctx.smallFont;
    const float icoH = std::round(24.0f * m);
    const float icoW = ico.width("target", icoH) + 10.0f * m;
    const float textW = std::max(ctx.hud.textWidth(title, g1), ctx.hud.textWidth(sub, g2));
    const float padX = 16.0f * m;
    const float boxW = std::max(310.0f * m, padX * 2.0f + 5.0f * m + icoW + textW);
    const float boxH = std::round(52.0f * m);
    const float bx = cx - 0.5f * boxW;
    const float by = std::max(margin, ctx.hud.topOccupiedUntil() + 6.0f * m);

    DrawRectangleRec(Rectangle{bx, by, boxW, boxH}, Color{34, 8, 10, 228});
    DrawRectangleRec(Rectangle{bx, by, std::max(3.5f, 4.5f * m), boxH}, alarmRed);
    DrawRectangleLinesEx(Rectangle{bx, by, boxW, boxH}, std::max(1.5f, 1.8f * m), withAlpha(alarmRed, 0.70f + 0.30f * redPulse));
    const float ix = bx + padX + 4.0f * m;
    ico.drawWithShadow("target", ix, by + 0.5f * (boxH - icoH), icoH, alarmRed);
    ctx.hud.text(title, ix + icoW, by + 7.0f * m, g1, Color{255, 112, 98, 255});
    ctx.hud.text(sub, ix + icoW, by + 10.0f * m + g1, g2, alarmBright);
    ctx.hud.occupyTopUntil(by + boxH + 6.0f * m);
}

// 4. Phantom stun (0.5 s stun after teleport ambush): edge vignette, flash & "STUNNED"
void drawPhantomStun(const HudContext& ctx) {
    const PlayerState& ps = ctx.s.player;
    if (ps.dead || ps.bledOut || ps.stunRemaining <= 0.01f) return;

    const float m = ctx.m;
    const float w = static_cast<float>(ctx.width);
    const float h = static_cast<float>(ctx.height);
    const float cx = 0.5f * w;
    const float cy = 0.5f * h;

    const float stunMax = ctx.extras.values ? std::max(ctx.extras.values->phantom.stunDuration, 0.2f) : 0.5f;
    const float ratio = std::clamp(ps.stunRemaining / stunMax, 0.0f, 1.0f);
    const float flash = std::clamp((ratio - 0.65f) / 0.35f, 0.0f, 1.0f);

    // Brief shock flash + dark disorientation vignette on all edges
    if (flash > 0.01f) {
        DrawRectangle(0, 0, ctx.width, ctx.height, withAlpha(Color{195, 255, 240, 255}, 0.20f * flash));
    }
    const int vig = static_cast<int>(0.20f * h);
    const Color edgeDark = withAlpha(Color{10, 28, 34, 255}, 0.78f * ratio);
    const Color edgeClear{10, 28, 34, 0};
    DrawRectangleGradientV(0, 0, ctx.width, vig, edgeDark, edgeClear);
    DrawRectangleGradientV(0, ctx.height - vig, ctx.width, vig, edgeClear, edgeDark);
    DrawRectangleGradientH(0, 0, vig, ctx.height, edgeDark, edgeClear);
    DrawRectangleGradientH(ctx.width - vig, 0, vig, ctx.height, edgeClear, edgeDark);

    // Disorientation double ring around screen center (leaves center clear to see the katana attack!)
    const float rRing = (0.14f + 0.04f * (1.0f - ratio)) * h;
    const Color shockCyan = withAlpha(Color{110, 250, 212, 255}, 0.42f * ratio);
    ctx.hud.drawRingAA(Vector2{cx, cy}, rRing, rRing + 4.0f * m, 0.0f, 360.0f, shockCyan, 2.5f * m);
    ctx.hud.drawRingAA(Vector2{cx, cy}, rRing + 10.0f * m, rRing + 12.5f * m, 0.0f, 360.0f,
                       withAlpha(Color{230, 255, 248, 255}, 0.25f * ratio), 1.5f * m);

    // Crisp "STUNNED" prompt above crosshair
    const std::string title = T("bosses.stunned", "STUNNED");
    const std::string sub = T("bosses.phantom_ambush", "Phantom Ambush!");
    const float g1 = 1.15f * ctx.mediumFont;
    const float g2 = 0.88f * ctx.smallFont;
    const float tw1 = ctx.hud.textWidth(title, g1);
    const float tw2 = ctx.hud.textWidth(sub, g2);
    const float boxW = std::max(tw1, tw2) + 42.0f * m;
    const float boxH = g1 + g2 + 26.0f * m;
    const float bx = cx - 0.5f * boxW;
    const float by = cy - 155.0f * m - 0.5f * boxH;
    const Color accent{96, 245, 200, 255};
    ctx.hud.drawRoundedRectAA(Rectangle{bx, by, boxW, boxH}, 0.22f, std::max(1.5f, 1.8f * m),
                              withAlpha(Color{8, 20, 24, 224}, 0.85f + 0.15f * ratio),
                              withAlpha(accent, 0.90f));
    ctx.hud.textOutline(title, cx - 0.5f * tw1, by + 8.0f * m, g1, accent);
    ctx.hud.text(sub, cx - 0.5f * tw2, by + 11.0f * m + g1, g2, BOSS_WHITE);
    DrawRectangleRec(Rectangle{bx + 12.0f * m, by + boxH - 6.0f * m, (boxW - 24.0f * m) * ratio, 3.5f * m}, accent);
}

void drawWeakPointBanner(const HudContext& ctx, float since, const std::string& title, const std::string& info,
                         Color color, float yOffset) {
    if (since < 0.0f || since >= 3.0f) return;
    const float fadeIn = std::clamp(since / 0.14f, 0.0f, 1.0f);
    const float fadeOut = 1.0f - std::clamp((since - 2.35f) / 0.65f, 0.0f, 1.0f);
    const float alpha = fadeIn * fadeOut;
    if (alpha <= 0.01f) return;

    Icons& ico = icons();
    const float m = ctx.m;
    const float cx = 0.5f * static_cast<float>(ctx.width);
    const float cy = 0.5f * static_cast<float>(ctx.height);
    const float g1 = 1.02f * ctx.smallFont;
    const float g2 = 0.80f * ctx.smallFont;
    const float icoH = std::round(24.0f * m);
    const float icoW = ico.width("explosion", icoH) + 10.0f * m;
    const float textW = std::max(ctx.hud.textWidth(title, g1), ctx.hud.textWidth(info, g2));
    const float padX = 16.0f * m;
    const float boxW = padX * 2.0f + 5.0f * m + icoW + textW;
    const float boxH = std::round(50.0f * m);
    const float bx = cx - 0.5f * boxW;
    const float by = cy - 196.0f * m + yOffset - (1.0f - fadeIn) * 14.0f * m;

    DrawRectangleRec(Rectangle{bx, by, boxW, boxH}, withAlpha(Color{14, 14, 20, 224}, alpha));
    DrawRectangleRec(Rectangle{bx, by, std::max(3.5f, 4.0f * m), boxH}, withAlpha(color, alpha));
    DrawRectangleLinesEx(Rectangle{bx, by, boxW, boxH}, std::max(1.2f, 1.4f * m), withAlpha(color, 0.82f * alpha));
    const float ix = bx + padX + 3.0f * m;
    ico.drawWithShadow("explosion", ix, by + 0.5f * (boxH - icoH), icoH, withAlpha(color, alpha));
    ctx.hud.textOutline(title, ix + icoW, by + 6.0f * m, g1, withAlpha(color, alpha));
    ctx.hud.text(info, ix + icoW, by + 9.0f * m + g1, g2, withAlpha(BOSS_WHITE, 0.92f * alpha));
}

// 5. Weak-point callouts: "TANK DESTROYED!" (Pyro) & "DRONE DESTROYED!" (Technician)
void drawWeakPointCallouts(const HudContext& ctx) {
    float calloutY = 0.0f;
    if (ctx.extras.tankDestroyedSince >= 0.0f && ctx.extras.tankDestroyedSince < 3.0f) {
        drawWeakPointBanner(ctx, ctx.extras.tankDestroyedSince, T("bosses.tank_destroyed", "TANK DESTROYED!"),
                            T("bosses.pyro_staggered_flamethrower_down", "Pyro staggered · Flamethrower down"),
                            Color{255, 148, 52, 255}, calloutY);
        calloutY -= 58.0f * ctx.m;
    }
    if (ctx.extras.droneDestroyedSince >= 0.0f && ctx.extras.droneDestroyedSince < 3.0f) {
        drawWeakPointBanner(ctx, ctx.extras.droneDestroyedSince, T("bosses.drone_destroyed", "DRONE DESTROYED!"),
                            T("bosses.technician_vulnerable_sentry", "Technician vulnerable · Sentry aggro triggered!"),
                            ctx.extras.droneSelfDestroyed ? Color{255, 84, 68, 255} : Color{88, 212, 255, 255},
                            calloutY);
    }
}

// --- Phase 2 BIG BOSS: Commander VEX ----------------------------------------

std::string vexBuffText(VexBuffKind kind) {
    switch (kind) {
    case VexBuffKind::Damage: return T("vex.k_25_damage", "+25 % Damage");
    case VexBuffKind::Speed: return T("vex.k_20_movement_speed", "+20 % Movement Speed");
    case VexBuffKind::FireRate: return T("vex.k_20_fire_rate", "+20 % Fire Rate");
    case VexBuffKind::Reload: return T("vex.k_30_reload_speed", "+30 % Reload Speed");
    case VexBuffKind::None: break;
    }
    return T("vex.combat_bonus", "Combat Bonus");
}

std::string vexBodyguardName(int type) {
    switch (static_cast<EnemyType>(type)) {
    case EnemyType::Pyro: return T("bosses.pyro", "Pyro");
    case EnemyType::Phantom: return T("bosses.phantom", "Phantom");
    case EnemyType::Technician: return T("bosses.technician", "Technician");
    case EnemyType::Juggernaut: return T("sandbox.juggernaut", "Juggernaut");
    default: return T("bosses.boss", "BOSS");
    }
}

std::string vexModuleName(int part) {
    if (part == PART_VEX_ROCKET_POD) return T("vex.missiles", "MISSILES");
    if (part == PART_VEX_MODULE_LEFT) return T("vex.power_l", "POWER L");
    if (part == PART_VEX_MODULE_RIGHT) return T("vex.power_r", "POWER R");
    if (part == PART_VEX_ARMOR) return T("vex.armor", "ARMOR");
    return T("vex.commander_vex", "Commander VEX");
}

std::string vexSubtitleText(int line) {
    switch (line) {
    case 1: return T("vex.commander_vex_on_the_ground", "Commander VEX on the ground. Eliminate them.");
    case 2: return T("vex.enough_games_purging_armor_siege", "Enough games. Purging armor. Siege protocol active.");
    case 3: return T("vex.overdrive_engaged_i_will_crush", "Overdrive engaged. I will crush you myself!");
    case 4: return T("vex.target_locked_nowhere_to_hide", "Target locked. Nowhere to hide.");
    case 5: return T("vex.missiles_away", "Missiles away.");
    case 6: return T("vex.cut_the_power_fight_in", "Cut the power. Fight in the dark.");
    case 7: return T("vex.shields_at_maximum", "Shields at maximum.");
    case 8: return T("vex.critical_hit_that_won_t", "Critical hit... that won't save you.");
    case 9: return T("vex.escort_unit_deploy_finish_them", "Escort unit, deploy! Finish them!");
    case 10: return T("vex.reactor_failing_impossible", "Reactor... failing... impossible!");
    default: return {};
    }
}

// 1. Sleek, modern boss health bar at the top of the screen
void drawVexHealthBar(const HudContext& ctx, float pulse) {
    const VexState& vx = ctx.s.vex;
    if (!vx.active || ctx.extras.scoreboardOpen) return;

    Icons& ico = icons();
    const float m = ctx.m;
    const float w = static_cast<float>(ctx.width);
    const float cx = 0.5f * w;
    const float margin = 26.0f * m;

    const int phase = std::clamp<int>(vx.phase, 1, 3);
    Color phaseColor{255, 188, 104, 255};
    Color hpColor{226, 56, 44, 255};
    std::string phaseLabel = T("vex.phase_1", "PHASE 1");
    if (phase == 2) {
        phaseColor = Color{118, 234, 255, 255};
        hpColor = Color{240, 102, 42, 255};
        phaseLabel = T("vex.phase_2_shield_missiles", "PHASE 2 · SHIELD & MISSILES");
    } else if (phase >= 3) {
        phaseColor = Color{255, 102, 90, 255};
        hpColor = Color{255, 38, 46, 255};
        phaseLabel = T("vex.phase_3_overdrive", "PHASE 3 · OVERDRIVE");
    }

    const bool showShield = vx.shieldActive || vx.shield > 0.5f;
    const float barW = std::min(w - 140.0f * m, 680.0f * m);
    const float barX = cx - 0.5f * barW;
    const float headY = std::max(margin, ctx.hud.topOccupiedUntil() + 8.0f * m);

    // Large, comfortably readable header row directly above the bar (icon + name + phase left, HP right)
    const float icoH = std::round(22.0f * m);
    const float gName = std::max(15.0f, std::round(23.0f * m));
    const float gHp = std::max(14.5f, std::round(21.0f * m));
    float gPhase = std::max(12.5f, std::round(16.5f * m));
    const float headH = std::max({icoH, gName, gHp});

    const std::string bossName = T("vex.commander_vex", "Commander VEX");
    const float hpMax = std::max(vx.healthMax, 1.0f);
    const float hpRatio = std::clamp(vx.health / hpMax, 0.0f, 1.0f);
    const int hpNowInt = std::max(0, static_cast<int>(std::ceil(vx.health)));
    const int hpMaxInt = std::max(1, static_cast<int>(std::lround(hpMax)));
    const std::string hpStr = std::to_string(hpNowInt) + " / " + std::to_string(hpMaxInt);
    const float hpW = ctx.hud.textWidth(hpStr, gHp);
    const float hpX = barX + barW - hpW;

    // Subtle dark readability scrim behind bar & header (no clunky box)
    const float hpH = std::max(10.0f, std::round(14.0f * m));
    const float shieldGap = showShield ? std::max(2.0f, std::round(2.5f * m)) : 0.0f;
    const float shieldH = showShield ? std::max(5.0f, std::round(6.5f * m)) : 0.0f;
    const float gMod = std::max(12.5f, std::round(15.5f * m));
    const float hpY = headY + headH + 5.0f * m;
    const float underBarY = hpY + hpH + shieldGap + shieldH;
    const float modY = underBarY + 7.0f * m;
    const float totalBottom = modY + gMod;
    DrawRectangleGradientV(static_cast<int>(barX - 20.0f * m), static_cast<int>(headY - 7.0f * m),
                           static_cast<int>(barW + 40.0f * m),
                           static_cast<int>((totalBottom - headY) + 16.0f * m), Color{8, 11, 16, 162},
                           Color{8, 11, 16, 40});

    // Left: icon + large name + colored phase accent text
    float lx = barX;
    lx += ico.drawWithShadow("enemy_vex", lx, headY + 0.5f * (headH - icoH), icoH, phaseColor) + 9.0f * m;
    ctx.hud.textOutline(bossName, lx, headY + 0.5f * (headH - gName), gName, VEX_WHITE);
    lx += ctx.hud.textWidth(bossName, gName) + 12.0f * m;

    const std::string phaseWithSep = std::string("·  ") + phaseLabel;
    const float phaseFree = hpX - lx - 14.0f * m;
    const float phaseW = ctx.hud.textWidth(phaseWithSep, gPhase);
    if (phaseFree > 30.0f * m) {
        if (phaseW > phaseFree && phaseW > 1.0f) {
            gPhase = std::max(11.0f, gPhase * (phaseFree / phaseW));
        }
        ctx.hud.textOutline(phaseWithSep, lx, headY + 0.5f * (headH - gPhase) + 1.0f * m, gPhase, phaseColor);
    }

    // Right-aligned: large, crisp HP numbers
    ctx.hud.textOutline(hpStr, hpX, headY + 0.5f * (headH - gHp), gHp, VEX_WHITE);

    // Sleek HP bar with subtle shadow and 33% / 66% phase ticks
    if (phase >= 3 || vx.overheated) {
        DrawRectangleRec(Rectangle{barX - 2.0f * m, hpY - 2.0f * m, barW + 4.0f * m, hpH + 4.0f * m},
                         withAlpha(phaseColor, 0.18f + 0.14f * pulse));
    }
    DrawRectangleRec(Rectangle{barX, hpY + 2.0f * m, barW, hpH}, Color{0, 0, 0, 120});
    DrawRectangleRec(Rectangle{barX, hpY, barW, hpH}, Color{VEX_DARK.r, VEX_DARK.g, VEX_DARK.b, 212});
    if (hpRatio > 0.001f) {
        const Color fill =
            (phase >= 3 || vx.overheated)
                ? Color{255, static_cast<unsigned char>(38.0f + 22.0f * pulse), 46, 255}
                : hpColor;
        DrawRectangleRec(Rectangle{barX, hpY, barW * hpRatio, hpH}, fill);
        DrawRectangleRec(Rectangle{barX, hpY, barW * hpRatio, std::max(1.5f, 2.2f * m)}, Color{255, 236, 220, 92});
    }
    DrawRectangleLinesEx(Rectangle{barX, hpY, barW, hpH}, 1.0f, Color{255, 255, 255, 68});

    // Two high-contrast phase divider ticks at 33% and 66%
    const float p3Thresh =
        ctx.extras.values ? std::clamp(ctx.extras.values->commanderVex.phase3Threshold, 0.05f, 0.85f) : 0.33f;
    const float p2Thresh =
        ctx.extras.values ? std::clamp(ctx.extras.values->commanderVex.phase2Threshold, 0.10f, 0.90f) : 0.66f;
    const float thresholds[2] = {p3Thresh, p2Thresh};
    for (int i = 0; i < 2; ++i) {
        const float tx = std::round(barX + barW * thresholds[i]);
        DrawRectangleRec(Rectangle{tx - 2.0f * m, hpY - 1.5f * m, 4.0f * m, hpH + 3.0f * m}, Color{8, 10, 14, 235});
        DrawRectangleRec(Rectangle{tx - 0.9f * m, hpY - 2.0f * m, 1.8f * m, hpH + 4.0f * m}, Color{255, 234, 174, 242});
    }

    // Glowing cyan shield strip flush below the HP bar
    if (showShield) {
        const float sy = hpY + hpH + shieldGap;
        const float sMax = std::max(vx.shieldMax, 1.0f);
        const float sRatio = std::clamp(vx.shield / sMax, 0.0f, 1.0f);
        const Color cyan{66, 226, 255, 255};
        DrawRectangleRec(Rectangle{barX, sy, barW, shieldH}, Color{8, 18, 28, 212});
        if (sRatio > 0.001f) {
            DrawRectangleRec(Rectangle{barX, sy, barW * sRatio, shieldH}, withAlpha(cyan, 0.88f + 0.12f * pulse));
            DrawRectangleRec(Rectangle{barX, sy, barW * sRatio, std::max(1.0f, 1.5f * m)}, Color{220, 252, 255, 160});
        }
        DrawRectangleLinesEx(Rectangle{barX, sy, barW, shieldH}, 1.0f, withAlpha(cyan, 0.72f));
    }

    // Airy, readable single-line module status bar below the bar:
    // ● MISSILES   ● POWER L   ● POWER R   ● ARMOR  (+ right SHIELD 2400 when active)
    struct ModuleEntry {
        std::uint8_t bit;
        std::string label;
        Color color;
    };
    const ModuleEntry modules[4] = {
        {0x01u, T("vex.missiles", "MISSILES"), Color{255, 146, 64, 255}},
        {0x02u, T("vex.power_l", "POWER L"), Color{78, 222, 255, 255}},
        {0x04u, T("vex.power_r", "POWER R"), Color{78, 222, 255, 255}},
        {0x08u, T("vex.armor", "ARMOR"), Color{250, 210, 86, 255}},
    };

    std::string shieldText;
    float shieldTextW = 0.0f;
    if (showShield) {
        shieldText = std::string(T("vex.shield", "SHIELD")) + " " +
                     std::to_string(std::max(0, static_cast<int>(std::ceil(vx.shield))));
        shieldTextW = ctx.hud.textWidth(shieldText, gMod);
    }

    const float dotR = std::max(3.0f, 3.8f * m);
    const float dotGap = 6.0f * m;
    float itemGap = 18.0f * m;
    float gModCur = gMod;
    auto calcModTotal = [&](float g, float gap) {
        float sum = 0.0f;
        for (int i = 0; i < 4; ++i) {
            sum += dotR * 2.0f + dotGap + ctx.hud.textWidth(modules[i].label, g);
            if (i < 3) sum += gap;
        }
        return sum;
    };
    const float modFree = showShield ? (barW - shieldTextW - 18.0f * m) : barW;
    float modTotalW = calcModTotal(gModCur, itemGap);
    if (modTotalW > modFree && modTotalW > 1.0f) {
        itemGap = 11.0f * m;
        modTotalW = calcModTotal(gModCur, itemGap);
        if (modTotalW > modFree && modTotalW > 1.0f) {
            gModCur = std::max(11.0f, gModCur * (modFree / modTotalW));
            modTotalW = calcModTotal(gModCur, itemGap);
        }
    }

    float mxMod = showShield ? barX : (cx - 0.5f * modTotalW);
    const float midModY = modY + 0.5f * gModCur;
    for (int i = 0; i < 4; ++i) {
        const bool intact = (vx.moduleMask & modules[i].bit) != 0u;
        const Color dotColor = intact ? modules[i].color : Color{112, 118, 130, 155};
        ctx.hud.drawCircleAA(Vector2{mxMod + dotR, midModY}, dotR, dotColor);
        mxMod += dotR * 2.0f + dotGap;
        const float tw = ctx.hud.textWidth(modules[i].label, gModCur);
        if (intact) {
            ctx.hud.textOutline(modules[i].label, mxMod, modY, gModCur, VEX_WHITE);
        } else {
            ctx.hud.text(modules[i].label, mxMod, modY, gModCur, Color{156, 162, 174, 178});
            ctx.hud.drawLineAA(Vector2{mxMod - 1.5f * m, midModY}, Vector2{mxMod + tw + 1.5f * m, midModY},
                               std::max(1.3f, 1.5f * m), Color{226, 72, 64, 212});
        }
        mxMod += tw + itemGap;
    }
    if (showShield) {
        ctx.hud.textOutline(shieldText, barX + barW - shieldTextW, modY, gMod, Color{130, 238, 255, 255});
    }

    ctx.hud.occupyTopUntil(totalBottom + 8.0f * m);
}

// 2. VEX power-outage hack badge (when VEX blacks out the arena)
void drawVexBlackoutBadge(const HudContext& ctx, float pulse) {
    if (ctx.s.waves.bossBlackoutRemaining <= 0.05f || ctx.extras.scoreboardOpen) return;

    Icons& ico = icons();
    const float m = ctx.m;
    const float cx = 0.5f * static_cast<float>(ctx.width);
    const int sec = std::max(1, static_cast<int>(std::ceil(ctx.s.waves.bossBlackoutRemaining)));
    const std::string hackTxt = T("vex.vex_power_outage_hack", "VEX POWER OUTAGE HACK") +
                                std::string("  ·  ") + std::to_string(sec) + " s";
    const float g = std::max(12.0f, std::round(0.80f * ctx.smallFont));
    const float icoH = std::round(1.12f * g);
    const float padX = 12.0f * m;
    const float pw = padX * 2.0f + 4.0f * m + ico.width("event_blackout", icoH) + 8.0f * m +
                     ctx.hud.textWidth(hackTxt, g);
    const float ph = std::round(28.0f * m);
    const float px = cx - 0.5f * pw;
    const float py = ctx.hud.topOccupiedUntil() + 3.0f * m;
    const Color red{255, 68, 56, 255};
    DrawRectangleRec(Rectangle{px, py, pw, ph}, Color{24, 10, 12, 218});
    DrawRectangleRec(Rectangle{px, py, std::max(3.0f, 3.5f * m), ph}, red);
    DrawRectangleLinesEx(Rectangle{px, py, pw, ph}, std::max(1.1f, 1.2f * m), withAlpha(red, 0.58f + 0.38f * pulse));
    float ix = px + padX + 3.0f * m;
    ix += ico.drawWithShadow("event_blackout", ix, py + 0.5f * (ph - icoH), icoH, red) + 8.0f * m;
    ctx.hud.text(hackTxt, ix, py + 0.5f * (ph - g), g, Color{255, 198, 178, 255});
    ctx.hud.occupyTopUntil(py + ph + 4.0f * m);
}

// 3. Visual announcement, bodyguard, phase-change, shield-break, module, and victory banners
void drawVexBannerList(const HudContext& ctx, float pulse) {
    if (ctx.extras.scoreboardOpen) return;

    const VexState& vx = ctx.s.vex;
    const PlayerState& ps = ctx.s.player;
    Icons& ico = icons();
    const float m = ctx.m;
    const float w = static_cast<float>(ctx.width);
    const float h = static_cast<float>(ctx.height);
    const float cx = 0.5f * w;
    const float cy = 0.5f * h;

    float bannerY = std::max(ctx.hud.topOccupiedUntil() + 10.0f * m, 0.21f * h);
    const float maxBannerY = cy - 46.0f * m;

    auto drawVexBanner = [&](const char* icoName, const std::string& title, const std::string& sub, Color color,
                             float alpha, bool largeTitle) {
        if (alpha <= 0.01f || bannerY > maxBannerY) return;
        const float g1 = largeTitle ? (1.12f * ctx.mediumFont) : (0.98f * ctx.smallFont);
        const float g2 = std::max(12.0f, (largeTitle ? 0.86f : 0.78f) * ctx.smallFont);
        const float icoH = std::round((largeTitle ? 32.0f : 22.0f) * m);
        const float icoW = icoName ? (ico.width(icoName, icoH) + 12.0f * m) : 0.0f;
        const float textW = std::max(ctx.hud.textWidth(title, g1),
                                     sub.empty() ? 0.0f : ctx.hud.textWidth(sub, g2));
        const float padX = (largeTitle ? 22.0f : 16.0f) * m;
        const float boxW = std::min(w - 80.0f * m, std::max((largeTitle ? 420.0f : 310.0f) * m, padX * 2.0f + 5.0f * m + icoW + textW));
        const float boxH = std::round((sub.empty() ? (g1 + 18.0f * m) : (g1 + g2 + (largeTitle ? 26.0f : 20.0f) * m)));
        const float bx = cx - 0.5f * boxW;
        const float by = bannerY;

        ctx.hud.drawRoundedRectAA(Rectangle{bx, by, boxW, boxH}, 0.14f, std::max(1.3f, 1.5f * m),
                                  withAlpha(Color{14, 12, 18, 228}, alpha),
                                  withAlpha(color, 0.82f * alpha));
        DrawRectangleRec(Rectangle{bx + 1.0f, by + 4.0f * m, std::max(3.5f, 4.5f * m), boxH - 8.0f * m},
                         withAlpha(color, alpha));

        const float contentW = icoW + textW;
        float ix = bx + 0.5f * (boxW - contentW);
        if (icoName) {
            ico.drawWithShadow(icoName, ix, by + 0.5f * (boxH - icoH), icoH, withAlpha(color, alpha));
            ix += icoW;
        }
        if (sub.empty()) {
            ctx.hud.textOutline(title, ix, by + 0.5f * (boxH - g1), g1, withAlpha(color, alpha));
        } else {
            const float topPad = (largeTitle ? 10.0f : 8.0f) * m;
            ctx.hud.textOutline(title, ix, by + topPad, g1, withAlpha(color, alpha));
            ctx.hud.text(sub, ix, by + topPad + g1 + 4.0f * m, g2, withAlpha(VEX_WHITE, 0.94f * alpha));
        }
        bannerY += boxH + 8.0f * m;
    };

    // 3a. Boss announcement (at least 6.0 s after VexAnnounced incl. 4.5 s lead-in before descent, plus while landingActive)
    const bool showAnn = vx.landingActive || (ctx.extras.vexAnnounceSince >= 0.0f && ctx.extras.vexAnnounceSince < 6.0f);
    if (showAnn) {
        float alpha = 1.0f;
        if (!vx.landingActive) {
            const float sTime = ctx.extras.vexAnnounceSince;
            alpha = std::clamp(sTime / 0.22f, 0.0f, 1.0f) * (1.0f - std::clamp((sTime - 5.15f) / 0.85f, 0.0f, 1.0f));
        }
        if (!vx.active && alpha > 0.01f) {
            // Dramatic red warning edge glow during the 4.5 s calm before the storm (before descent)
            const float border = 10.0f * m;
            const Color warnGlow = withAlpha(Color{235, 42, 34, 255}, 0.16f * alpha * (0.62f + 0.38f * pulse));
            DrawRectangleRec(Rectangle{0.0f, 0.0f, w, border}, warnGlow);
            DrawRectangleRec(Rectangle{0.0f, h - border, w, border}, warnGlow);
        }
        drawVexBanner("enemy_vex", T("vex.commander_vex_2", "COMMANDER VEX"),
                      T("vex.heavy_exo_suit_inbound_hold", "Heavy exo-suit inbound – hold position!"),
                      Color{255, 68, 52, 255}, alpha, true);
    }

    // 3b. Bodyguard callout (4.2 s after VexBodyguardCall)
    if (ctx.extras.vexBodyguardSince >= 0.0f && ctx.extras.vexBodyguardSince < 4.2f) {
        const float sTime = ctx.extras.vexBodyguardSince;
        const float alpha = std::clamp(sTime / 0.15f, 0.0f, 1.0f) * (1.0f - std::clamp((sTime - 3.5f) / 0.7f, 0.0f, 1.0f));
        const std::string sub = Tf("vex.commander_vex_calls_for_reinforcements", "Commander VEX calls for reinforcements: {0}",
                                   {vexBodyguardName(ctx.extras.vexBodyguardType)});
        drawVexBanner("enemy_vex", T("vex.bodyguards_requested", "BODYGUARDS REQUESTED!"), sub,
                      Color{255, 178, 56, 255}, alpha, false);
    }

    // 3c. Phase change (3.4 s)
    if (ctx.extras.vexPhaseChangeSince >= 0.0f && ctx.extras.vexPhaseChangeSince < 3.4f &&
        ctx.extras.vexPhaseChangeNum >= 2) {
        const float sTime = ctx.extras.vexPhaseChangeSince;
        const float alpha = std::clamp(sTime / 0.15f, 0.0f, 1.0f) * (1.0f - std::clamp((sTime - 2.75f) / 0.65f, 0.0f, 1.0f));
        const bool p3 = ctx.extras.vexPhaseChangeNum >= 3;
        const std::string title = p3 ? T("vex.phase_3_overdrive_active", "PHASE 3 – OVERDRIVE ACTIVE!")
                                     : T("vex.phase_2_armor_shed", "PHASE 2 – ARMOR SHED!");
        drawVexBanner("enemy_vex", title, {}, p3 ? Color{255, 58, 48, 255} : Color{78, 214, 255, 255}, alpha, false);
    }

    // 3d. Shield break (2.8 s)
    if (ctx.extras.vexShieldBreakSince >= 0.0f && ctx.extras.vexShieldBreakSince < 2.8f) {
        const float sTime = ctx.extras.vexShieldBreakSince;
        const float alpha = std::clamp(sTime / 0.12f, 0.0f, 1.0f) * (1.0f - std::clamp((sTime - 2.2f) / 0.6f, 0.0f, 1.0f));
        drawVexBanner("explosion", T("vex.shield_broken", "SHIELD BROKEN!"), {}, Color{72, 226, 255, 255},
                      alpha, false);
    }

    // 3e. Module destroyed (3.0 s)
    if (ctx.extras.vexModuleDestroyedSince >= 0.0f && ctx.extras.vexModuleDestroyedSince < 3.0f) {
        const float sTime = ctx.extras.vexModuleDestroyedSince;
        const float alpha = std::clamp(sTime / 0.12f, 0.0f, 1.0f) * (1.0f - std::clamp((sTime - 2.35f) / 0.65f, 0.0f, 1.0f));
        const std::string title = Tf("vex.module_destroyed", "MODULE DESTROYED: {0}",
                                     {vexModuleName(ctx.extras.vexModuleDestroyedPart)});
        drawVexBanner("explosion", title, {}, Color{255, 166, 58, 255}, alpha, false);
    }

    // 3f. Commander VEX defeated (4.5 s)
    if (ctx.extras.vexDefeatedSince >= 0.0f && ctx.extras.vexDefeatedSince < 4.5f) {
        const float sTime = ctx.extras.vexDefeatedSince;
        const float alpha = std::clamp(sTime / 0.18f, 0.0f, 1.0f) * (1.0f - std::clamp((sTime - 3.7f) / 0.8f, 0.0f, 1.0f));
        const VexBuffKind bKind = ctx.extras.vexDefeatedBuff > 0 ? static_cast<VexBuffKind>(ctx.extras.vexDefeatedBuff)
                                                                 : ps.vexBuffKind;
        const std::string sub = Tf("vex.k_2_wave_victory_buff_active", "2-Wave victory buff active: {0}", {vexBuffText(bKind)});
        drawVexBanner("enemy_vex", T("vex.commander_vex_defeated", "COMMANDER VEX DEFEATED!"), sub,
                      Color{255, 208, 66, 255}, alpha, true);
    }
}

// 4. 2-wave victory buff HUD card (stacked bottom-left above bottomLeftUntil())
void drawVexVictoryBuffCard(const HudContext& ctx, float pulse) {
    const PlayerState& ps = ctx.s.player;
    if (ps.dead || ps.bledOut || ctx.extras.scoreboardOpen || ps.vexBuffKind == VexBuffKind::None || ps.vexBuffWaves <= 0) {
        return;
    }

    Icons& ico = icons();
    const float m = ctx.m;
    const Color gold{255, 206, 68, 255};
    const Color goldLight{255, 234, 150, 255};
    const std::string header = T("vex.vex_victory_buff", "VEX VICTORY BUFF");
    const std::string valueTxt = vexBuffText(ps.vexBuffKind);
    const std::string wavesTxt =
        (ps.vexBuffWaves == 1)
            ? T("vex.k_1_wave_left", "1 wave left")
            : Tf("vex.waves_left", "{0} waves left", {std::to_string(static_cast<int>(ps.vexBuffWaves))});

    const float gHead = std::max(11.0f, std::round(0.68f * ctx.smallFont));
    const float gVal = std::max(13.0f, std::round(0.90f * ctx.smallFont));
    const float gWave = std::max(10.5f, std::round(0.66f * ctx.smallFont));
    const float icoH = std::round(24.0f * m);
    const float icoW = ico.width("enemy_vex", icoH) + 10.0f * m;
    const float line1W = ctx.hud.textWidth(header, gHead) + 14.0f * m + ctx.hud.textWidth(wavesTxt, gWave) + 12.0f * m;
    const float line2W = ctx.hud.textWidth(valueTxt, gVal);
    const float boxW = std::max(276.0f * m, 24.0f * m + icoW + std::max(line1W, line2W));
    const float boxH = std::round(50.0f * m);
    const float bx = 36.0f * m;
    const float by = ctx.hud.bottomLeftUntil() - boxH;

    ctx.hud.drawRoundedRectAA(Rectangle{bx, by, boxW, boxH}, 0.16f, std::max(1.3f, 1.4f * m),
                              Color{16, 15, 10, 224}, withAlpha(gold, 0.72f + 0.22f * pulse));
    DrawRectangleRec(Rectangle{bx + 1.0f, by + 4.0f * m, std::max(3.5f, 4.0f * m), boxH - 8.0f * m}, gold);

    const float ix = bx + 12.0f * m;
    ico.drawWithShadow("enemy_vex", ix, by + 0.5f * (boxH - icoH), icoH, gold);
    const float tx = ix + icoW;
    ctx.hud.text(header, tx, by + 7.0f * m, gHead, goldLight);

    // Wave badge top-right inside card
    const float pillW = ctx.hud.textWidth(wavesTxt, gWave) + 10.0f * m;
    const float pillH = gWave + 5.0f * m;
    const float pillX = bx + boxW - 10.0f * m - pillW;
    const float pillY = by + 5.0f * m;
    DrawRectangleRec(Rectangle{pillX, pillY, pillW, pillH}, withAlpha(gold, 0.20f));
    DrawRectangleLinesEx(Rectangle{pillX, pillY, pillW, pillH}, 1.0f, withAlpha(gold, 0.65f));
    ctx.hud.text(wavesTxt, pillX + 5.0f * m, pillY + 2.5f * m, gWave, goldLight);

    ctx.hud.textOutline(valueTxt, tx, by + 23.0f * m, gVal, VEX_WHITE);
    ctx.hud.occupyBottomLeftUntil(by - 8.0f * m);
}

// 5. VEX subtitles in campaign style: clean "VEX: ..." bottom-center
void drawVexSubtitles(const HudContext& ctx) {
    const PlayerState& ps = ctx.s.player;
    const bool subtitlesOn = !ctx.extras.settings || ctx.extras.settings->subtitles;
    const float uSince = ctx.extras.vexSubtitleSince;
    const float uDur = ctx.extras.vexSubtitleDuration;
    if (ctx.extras.scoreboardOpen || !subtitlesOn || ctx.extras.vexSubtitleLine < 1 ||
        ctx.extras.vexSubtitleLine > 10 || uSince < 0.0f || uDur <= 0.2f || uSince >= uDur) {
        return;
    }

    const std::string line = vexSubtitleText(ctx.extras.vexSubtitleLine);
    if (line.empty()) return;

    auto smooth = [](float v) {
        v = std::clamp(v, 0.0f, 1.0f);
        return v * v * (3.0f - 2.0f * v);
    };
    const float fadeIn = smooth(uSince / 0.12f);
    const float fadeOut = 1.0f - smooth((uSince - std::max(0.2f, uDur - 0.40f)) / 0.40f);
    const float alpha = fadeIn * fadeOut;
    if (alpha <= 0.01f) return;

    const float m = ctx.m;
    const float w = static_cast<float>(ctx.width);
    const float h = static_cast<float>(ctx.height);
    const float cx = 0.5f * w;
    const Color SPEAKER_RED{255, 46, 40, 255};
    const std::string speaker = std::string(T("vex.vex", "VEX")) + ":";
    const float g = std::max(16.0f, std::round(1.22f * ctx.smallFont));
    const float speakerW = ctx.hud.textWidthExtraBold(speaker, g);
    const float spaceW = ctx.hud.textWidthRegular(" ", g);
    const float maxLineW = std::max(220.0f, std::min(w - 120.0f * m, 980.0f * m));

    // Word-wrap into lines (like movie subtitles); line 1 starts after "VEX: ".
    std::vector<std::string> lines;
    std::vector<float> lineWidths;
    {
        std::string cur;
        float lead = speakerW + spaceW;
        std::size_t pos = 0;
        while (pos < line.size()) {
            std::size_t end = line.find(' ', pos);
            if (end == std::string::npos) end = line.size();
            const std::string word = line.substr(pos, end - pos);
            pos = end + 1;
            if (word.empty()) continue;
            const std::string probe = cur.empty() ? word : cur + " " + word;
            if (!cur.empty() && lead + ctx.hud.textWidthRegular(probe, g) > maxLineW) {
                lines.push_back(cur);
                lineWidths.push_back(lead + ctx.hud.textWidthRegular(cur, g));
                cur = word;
                lead = 0.0f;
            } else {
                cur = probe;
            }
        }
        lines.push_back(cur);
        lineWidths.push_back(lead + ctx.hud.textWidthRegular(cur, g));
    }

    float blockW = 0.0f;
    for (float lw : lineWidths) blockW = std::max(blockW, lw);
    const float lineH = std::round(1.24f * g);
    const float padX = std::round(14.0f * m);
    const float padY = std::round(6.0f * m);
    const float boxW = std::round(blockW + 2.0f * padX);
    const float boxH = std::round(2.0f * padY + g + static_cast<float>(lines.size() - 1) * lineH);

    // First (or only) line centered at the lower-quarter mark (75% height);
    // additional lines grow upward. Above reload/ammo hints (up to ~68% height) is clear.
    float bottomY = 0.75f * h + 0.5f * (2.0f * padY + g);
    if (ps.bledOut) {
        bottomY = std::min(bottomY, h - 150.0f * m);
    } else if (ps.mortarAiming) {
        bottomY = std::min(bottomY, h - (ps.hasC4Active ? 198.0f : 122.0f) * m);
    }
    const float bx = std::round(cx - 0.5f * boxW);
    const float by = std::round(bottomY - boxH);
    ctx.hud.drawRoundedRectAA(Rectangle{bx, by, boxW, boxH}, 0.18f, 0.0f,
                              withAlpha(Color{0, 0, 0, 135}, alpha), Color{0, 0, 0, 0});

    float ty = by + padY;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        float tx = std::round(cx - 0.5f * lineWidths[i]);
        if (i == 0) {
            ctx.hud.textExtraBold(speaker, tx, ty, g, withAlpha(SPEAKER_RED, alpha));
            tx += speakerW + spaceW;
        }
        ctx.hud.textRegular(lines[i], tx, ty, g, withAlpha(VEX_WHITE, alpha));
        ty += lineH;
    }
}

} // namespace

void drawHudBosses(const HudContext& ctx) {
    if (ctx.isRange) return;
    if (ctx.s.waves.phase == WavePhase::End) return;

    if (!ctx.hardcore && !ctx.extras.scoreboardOpen) {
        drawBossNameplates(ctx);
        drawSentryBars(ctx);
    }
    drawEmpDisruption(ctx);
    drawSentryPriorityTarget(ctx);
    drawPhantomStun(ctx);
    drawWeakPointCallouts(ctx);
}

void drawHudVex(const HudContext& ctx) {
    if (ctx.isRange) return;
    if (ctx.s.waves.phase == WavePhase::End) return;

    const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(ctx.gameTime) * 6.5f);
    drawVexHealthBar(ctx, pulse);
    drawVexBlackoutBadge(ctx, pulse);
    drawVexBannerList(ctx, pulse);
    drawVexVictoryBuffCard(ctx, pulse);
    drawVexSubtitles(ctx);
}

} // namespace milly
