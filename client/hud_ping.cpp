// Track C (Co-op & Ping): 2D HUD for 3D pings, screen-edge arrows, distances, and downed pistol.
#include "client/hud_extras.h"

#include "client/icons.h"
#include "client/text.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace milly {

namespace {

struct PingStyle {
    const char* icon = "ping_location";
    const char* textKey = "ping.position";
    const char* textFallback = "Position";
    Color color = {90, 228, 255, 255};
};

PingStyle styleForPing(PingKind kind) {
    switch (kind) {
    case PingKind::Enemy: return {"ping_danger", "ping.enemy", "Enemy", Color{255, 76, 66, 255}};
    case PingKind::Barrel: return {"ping_barrel", "ping.barrel", "Barrel", Color{255, 152, 54, 255}};
    case PingKind::Crate: return {"ping_location", "ping.crate", "Crate", Color{82, 232, 134, 255}};
    case PingKind::LootDrop: return {"ping_loot", "ping.loot", "LootDrop", Color{255, 214, 78, 255}};
    case PingKind::Location: return {"ping_location", "ping.position", "Position", Color{90, 228, 255, 255}};
    }
    return {};
}

std::string playerNameForPing(const HudContext& ctx, int slot) {
    if (!ctx.extras.coopActive && ctx.s.teammates.empty()) return {};
    for (const TeammateState& tm : ctx.s.teammates) {
        if (tm.active && tm.slot == slot) return tm.name;
    }
    return ctx.extras.ownName;
}

} // namespace

void drawHudPing(const HudContext& ctx) {
    const float m = ctx.m;
    const float w = static_cast<float>(ctx.width);
    const float h = static_cast<float>(ctx.height);
    const float aspect = w / std::max(h, 1.0f);
    const float halfTan = std::tan(degToRad(ctx.camera.fovDeg) * 0.5f);
    const Mat4 camPose = cameraTransform(ctx.camera);
    const Vec3 right{camPose.m[0], camPose.m[1], camPose.m[2]};
    const Vec3 up{camPose.m[4], camPose.m[5], camPose.m[6]};
    const Vec3 forward{camPose.m[8], camPose.m[9], camPose.m[10]};

    Icons& ico = icons();

    // 1. Context-sensitive 3D->2D ping markers (in-view or clamped to screen edge with directional arrow).
    for (const WorldPing& ping : ctx.s.pings) {
        const PingStyle style = styleForPing(ping.kind);
        const float fadeIn = std::clamp(ping.age / 0.14f, 0.0f, 1.0f);
        const float fadeOut = std::clamp((ping.duration - ping.age) / 0.55f, 0.0f, 1.0f);
        const float alpha = fadeIn * fadeOut;
        if (alpha <= 0.02f) continue;

        const float dist = length(ping.pos - ctx.camera.eye);
        const int meters = std::max(1, static_cast<int>(std::lround(dist)));
        const std::string distText = Tf("ping.m", "{0} m", {std::to_string(meters)});
        const std::string typeText = T(style.textKey, style.textFallback);
        const std::string playerTag = playerNameForPing(ctx, ping.player);

        const Vec3 d = ping.pos - ctx.camera.eye;
        const float depth = dot(d, forward);
        const float rx = dot(d, right);
        const float ry = dot(d, up);

        bool inView = false;
        float sx = 0.5f * w;
        float sy = 0.5f * h;
        if (depth > 0.08f) {
            const float nx = 0.5f + 0.5f * rx / (depth * halfTan * std::max(aspect, 0.1f));
            const float ny = 0.5f - 0.5f * ry / (depth * halfTan);
            sx = nx * w;
            sy = ny * h;
            inView = (nx >= 0.04f && nx <= 0.96f && ny >= 0.06f && ny <= 0.92f);
        }

        const float pulse = 0.85f + 0.15f * std::sin(static_cast<float>(ctx.gameTime) * 7.5f);
        const Color color = withAlpha(style.color, alpha);
        const Color bg = withAlpha(Color{10, 15, 22, 195}, alpha);

        if (inView) {
            const float iconH = 22.0f * m;
            const float ringR = 17.5f * m;
            const float markerY = sy - 18.0f * m;

            // Pulsing outer SDF ring + dark disc + crisp SVG icon
            ctx.hud.drawCircleAA(Vector2{sx, markerY}, ringR, bg);
            ctx.hud.drawRingAA(Vector2{sx, markerY}, ringR - 2.2f * m, ringR + 1.0f * m, 0.0f, 360.0f,
                               withAlpha(style.color, alpha * pulse));
            ico.drawCentered(style.icon, sx, markerY, iconH, color);

            // Type + distance below as a compact badge
            const std::string line = typeText + " · " + distText;
            const float sz = ctx.smallFont * 0.80f;
            const float tw = ctx.hud.textWidth(line, sz);
            const float padX = 8.0f * m;
            const float pillW = tw + 2.0f * padX;
            const float pillH = sz + 6.0f * m;
            const float pillY = markerY + ringR + 5.0f * m;
            ctx.hud.drawRoundedRectAA(Rectangle{sx - 0.5f * pillW, pillY, pillW, pillH}, 0.28f, 1.2f * m,
                                      bg, withAlpha(style.color, alpha * 0.72f));
            ctx.hud.text(line, sx - 0.5f * tw, pillY + 3.0f * m, sz, withAlpha(Color{245, 248, 252, 255}, alpha));

            // In co-op, subtly show the player's name above the marker
            if (!playerTag.empty()) {
                const float nameSz = ctx.smallFont * 0.68f;
                const float nw = ctx.hud.textWidth(playerTag, nameSz);
                ctx.hud.text(playerTag, sx - 0.5f * nw, markerY - ringR - nameSz - 4.0f * m, nameSz,
                             withAlpha(Color{195, 225, 245, 225}, alpha));
            }
        } else {
            // Outside FOV: clamp to screen edge and draw directional arrow.
            float dirX = rx / std::max(halfTan * aspect, 0.1f);
            float dirY = -ry / std::max(halfTan, 0.1f);
            const float norm = std::hypot(dirX, dirY);
            if (norm > 1.0e-4f) {
                dirX /= norm;
                dirY /= norm;
            } else {
                dirX = 0.0f;
                dirY = 1.0f;
            }
            const float cx = 0.5f * w;
            const float cy = 0.5f * h;
            const float edgeX = 56.0f * m;
            const float edgeY = 66.0f * m;
            const float maxX = std::max(cx - edgeX, 10.0f);
            const float maxY = std::max(cy - edgeY, 10.0f);
            const float tX = std::fabs(dirX) > 1.0e-4f ? maxX / std::fabs(dirX) : 1.0e9f;
            const float tY = std::fabs(dirY) > 1.0e-4f ? maxY / std::fabs(dirY) : 1.0e9f;
            const float scale = std::min(tX, tY);
            const float ex = cx + dirX * scale;
            const float ey = cy + dirY * scale;

            const float r = 16.0f * m;
            ctx.hud.drawCircleAA(Vector2{ex, ey}, r, bg);
            ctx.hud.drawRingAA(Vector2{ex, ey}, r - 2.0f * m, r + 0.8f * m, 0.0f, 360.0f,
                               withAlpha(style.color, alpha * pulse));
            ico.drawCentered(style.icon, ex, ey, 19.0f * m, color);

            // Directional arrow (triangle) on the outer rim of the circle pointing toward the ping
            const float perpX = -dirY;
            const float perpY = dirX;
            const Vector2 tip{ex + dirX * (r + 12.0f * m), ey + dirY * (r + 12.0f * m)};
            const Vector2 leftPt{ex + dirX * (r + 3.0f * m) + perpX * (6.5f * m),
                                 ey + dirY * (r + 3.0f * m) + perpY * (6.5f * m)};
            const Vector2 rightPt{ex + dirX * (r + 3.0f * m) - perpX * (6.5f * m),
                                  ey + dirY * (r + 3.0f * m) - perpY * (6.5f * m)};
            ctx.hud.drawTriangleAA(tip, leftPt, rightPt, color);

            // Distance compactly below the edge badge
            const float sz = ctx.smallFont * 0.72f;
            const float dw = ctx.hud.textWidth(distText, sz);
            ctx.hud.text(distText, ex - 0.5f * dw, ey + r + 4.0f * m, sz, withAlpha(Color{240, 244, 248, 255}, alpha));
        }
    }

    // 2. Last-stand hint for the downed pistol (cleanly above the bleed-out/revive area, without covering the crosshair).
    const PlayerState& s = ctx.s.player;
    if (s.downed && !s.bledOut && !s.dead && isPistol(static_cast<WeaponClass>(ctx.s.weapon.weaponClass))) {
        const std::string title = T("coop_hud.downed_pistol_ready", "Downed – Pistol ready!");
        const float mx = 0.5f * w;
        const float bannerY = 0.365f * h;

        if (ctx.hardcore) {
            // Hardcore: minimalist single-line badge without ammo or extra text.
            const float sz = ctx.smallFont * 0.90f;
            const float tw = ctx.hud.textWidth(title, sz);
            const float boxW = tw + 24.0f * m;
            const float boxH = sz + 12.0f * m;
            ctx.hud.drawRoundedRectAA(Rectangle{mx - 0.5f * boxW, bannerY, boxW, boxH}, 0.25f, 1.4f * m,
                                      Color{18, 12, 12, 165}, Color{255, 195, 75, 190});
            ctx.hud.text(title, mx - 0.5f * tw, bannerY + 6.0f * m, sz, Color{255, 208, 92, 235});
        } else {
            const std::string hint =
                T("coop_hud.shooting_reloading_possible_teammate_can", "Shooting & reloading possible · Teammate can revive you");
            const float titleSz = ctx.mediumFont * 0.78f;
            const float hintSz = ctx.smallFont * 0.84f;
            const float wTitle = ctx.hud.textWidth(title, titleSz);
            const float wHint = ctx.hud.textWidth(hint, hintSz);
            const float boxW = std::max(wTitle, wHint) + 34.0f * m;
            const float boxH = titleSz + hintSz + 22.0f * m;
            const float bx = mx - 0.5f * boxW;

            ctx.hud.drawRoundedRectAA(Rectangle{bx, bannerY, boxW, boxH}, 0.22f, 1.8f * m,
                                      Color{18, 14, 16, 205}, Color{255, 195, 75, 225});
            ctx.hud.text(title, mx - 0.5f * wTitle, bannerY + 7.0f * m, titleSz, Color{255, 212, 95, 255});
            ctx.hud.text(hint, mx - 0.5f * wHint, bannerY + 11.0f * m + titleSz, hintSz,
                         Color{232, 238, 244, 240});
        }
    }
}

} // namespace milly
