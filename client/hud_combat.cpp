// Combat HUD: optics (scope, thermal, red dot, holo), sniper breath,
// damage numbers, damage vignette, directional/grenade/last-3-enemies indicators,
// crosshair, progress ring, and hitmarker.
#include "client/hud_internal.h"

#include "client/scene_frame.h"
#include "client/style.h"
#include "client/text.h"
#include "core/math.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace milly::hud_internal {

namespace {

// Damage number without unnecessary decimals: "28" or "22,4".
std::string damageText(float damage) {
    const int tenths = static_cast<int>(std::lround(damage * 10.0f));
    std::string text = std::to_string(tenths / 10);
    if (tenths % 10 != 0) text += "," + std::to_string(tenths % 10);
    return text;
}

// --- Scope and Thermal: circular view with dark vignette and reticle (also in 1st-person spectator mode) ---
void drawScope(const HudFrame& f) {
    if (f.opticImage <= 0.01f) return;

    const WeaponValues& viewWeapon = f.hwValues;
    const bool thermal = viewWeapon.optic == OpticKind::Thermal;
    const float baseRadius = 0.44f * static_cast<float>(f.height);
    // Smooth vignette pull-in on ADS instead of hard pop,
    // incl. seamless eye-relief parallax directly in the SDF shader.
    const float radius = baseRadius * lerp(1.35f, 1.0f, smoothstep(f.opticImage));
    Vector2 parallax{0.0f, 0.0f};
    if (!f.spectatorView || f.hasFullSpectator) {
        const float maxPar = 16.0f * f.m * smoothstep(f.opticImage);
        parallax.x = std::clamp(-f.ha.swayYaw * 110.0f * f.m, -maxPar, maxPar);
        parallax.y = std::clamp(f.ha.swayPitch * 110.0f * f.m + std::sin(f.hw.pumpRatio * PI) * 10.0f * f.m,
                                -maxPar, maxPar);
    }
    f.hud.drawOpticVignetteAA(Vector2{f.cx, f.cy}, radius, f.width, f.height, f.opticImage, parallax);
    if (thermal && f.empActive) {
        // Thermal optic under EMP: completely out -> dense deterministic static/noise + "EMP · NO SIGNAL"
        f.hud.drawCircleAA(Vector2{f.cx, f.cy}, radius, Color{12, 18, 24, 244});
        const int bands = 28;
        for (int i = 0; i < bands; ++i) {
            const float yRel = -0.94f + 1.88f * (static_cast<float>(i) / static_cast<float>(bands - 1));
            const float sy = f.cy + yRel * radius;
            const float halfW = std::sqrt(std::max(0.0f, radius * radius - (sy - f.cy) * (sy - f.cy)));
            if (halfW < 4.0f) continue;
            const float noise = 0.5f + 0.5f * std::sin(f.empTick * 5.7f + static_cast<float>(i) * 9.13f);
            const float sh = std::max(2.0f, (2.5f + 3.5f * noise) * f.m);
            const Color c = (i % 4 == 0) ? Color{85, 225, 255, 255} : Color{155, 175, 190, 255};
            DrawRectangleRec(Rectangle{f.cx - halfW, sy - 0.5f * sh, 2.0f * halfW, sh},
                             withAlpha(c, (0.14f + 0.32f * noise) * f.opticImage));
        }
        for (int i = 0; i < 42; ++i) {
            const float a1 = std::sin(f.empTick * 11.3f + static_cast<float>(i) * 4.71f);
            const float a2 = std::cos(f.empTick * 7.9f + static_cast<float>(i) * 6.23f);
            const float sx = f.cx + a1 * 0.72f * radius;
            const float sy = f.cy + a2 * 0.72f * radius;
            if ((sx - f.cx) * (sx - f.cx) + (sy - f.cy) * (sy - f.cy) > radius * radius * 0.85f) continue;
            const float sb = (12.0f + 28.0f * std::fabs(a2)) * f.m;
            const float sh = (3.0f + 4.0f * std::fabs(a1)) * f.m;
            DrawRectangleRec(Rectangle{sx - 0.5f * sb, sy - 0.5f * sh, sb, sh},
                             withAlpha(i % 3 == 0 ? Color{70, 235, 255, 255} : WHITE_COL, 0.35f * f.opticImage));
        }
        const std::string noSig = T("bosses.emp_no_signal", "EMP · NO SIGNAL");
        const float sg = std::max(14.0f, 1.05f * f.mediumFont);
        f.hud.text(noSig, f.cx - 0.5f * f.hud.textWidth(noSig, sg), f.cy - 0.5f * sg, sg,
                   withAlpha(Color{110, 240, 255, 255}, 0.92f * f.opticImage));
    } else {
        const float ox = f.cx + (f.empActive ? f.empJitterX * 0.65f : 0.0f);
        const float oy = f.cy + (f.empActive ? f.empJitterY * 0.65f : 0.0f);
        // Reticle: thin lines with center gap, plus holdover ticks.
        const float opticAlpha = f.opticImage * (f.empDropout ? 0.35f : 1.0f);
        const Color line = withAlpha(thermal ? Color{235, 235, 235, 255} : Color{10, 10, 10, 255}, opticAlpha);
        const float thick = std::max(2.0f, 2.0f * f.m), thin = std::max(1.0f, 1.2f * f.m);
        const float gap = 0.035f * radius;
        DrawRectangleRec(Rectangle{ox - radius, oy - 0.5f * thick, radius * 0.55f, thick}, line);
        DrawRectangleRec(Rectangle{ox + radius * 0.45f, oy - 0.5f * thick, radius * 0.55f, thick}, line);
        DrawRectangleRec(Rectangle{ox - 0.5f * thick, oy + radius * 0.45f, thick, radius * 0.55f}, line);
        DrawRectangleRec(Rectangle{ox - radius * 0.45f, oy - 0.5f * thin, radius * 0.45f - gap, thin}, line);
        DrawRectangleRec(Rectangle{ox + gap, oy - 0.5f * thin, radius * 0.45f - gap, thin}, line);
        DrawRectangleRec(Rectangle{ox - 0.5f * thin, oy + gap, thin, radius * 0.45f - gap}, line);
        DrawRectangleRec(Rectangle{ox - 0.5f * thin, oy - radius * 0.30f, thin, radius * 0.30f - gap}, line);
        for (int i = 1; i <= 4; ++i) { // ticks below center
            const float y = oy + 0.07f * radius * static_cast<float>(i);
            const float half = (0.030f - 0.004f * static_cast<float>(i)) * radius;
            DrawRectangleRec(Rectangle{ox - half, y - 0.5f * thin, 2.0f * half, thin}, line);
        }
        f.hud.drawCircleAA(
            Vector2{ox, oy}, std::max(2.0f, 2.2f * f.m),
            withAlpha(f.empActive ? Color{80, 235, 255, 255} : (thermal ? Color{255, 255, 255, 255} : RED_COL), opticAlpha));
        if (f.empActive) {
            // Electronic interference bands inside scope glass during EMP
            for (int i = 0; i < 6; ++i) {
                const float ny = std::sin(f.empTick * 3.1f + static_cast<float>(i) * 2.17f) * 0.82f;
                const float sy = f.cy + ny * radius;
                const float halfW = std::sqrt(std::max(0.0f, radius * radius - (sy - f.cy) * (sy - f.cy)));
                const float sh = std::max(2.0f, (2.0f + static_cast<float>(i % 3) * 1.5f) * f.m);
                DrawRectangleRec(Rectangle{f.cx - halfW, sy, 2.0f * halfW, sh},
                                 withAlpha(Color{95, 225, 255, 255}, (0.14f + 0.14f * f.empStrength) * f.opticImage));
            }
        }
        const std::string zoom = TextFormat("%.1fx", viewWeapon.zoom > 0.0f ? viewWeapon.zoom : 1.0f);
        f.hud.text(zoom, f.cx + 0.55f * baseRadius, f.cy + 0.62f * baseRadius, f.smallFont,
                   withAlpha(thermal ? WHITE_COL : Color{200, 200, 200, 255}, 0.8f * opticAlpha));
    }
}

// --- Sniper breath bar: below center while aiming a swaying weapon ---
void drawSniperBreath(const HudFrame& f) {
    const WeaponValues& viewWeapon = f.hwValues;
    const float viewAdsRatio = f.hs.adsRatio;
    if (!f.sightActive || (f.spectatorHud && !f.hasFullSpectator) || viewWeapon.sway <= 0.0f || viewAdsRatio <= 0.5f) {
        return;
    }

    const float visible = smoothstep((viewAdsRatio - 0.5f) / 0.3f);
    const float w = 120.0f * f.m, h = std::max(3.0f, 5.0f * f.m);
    // Right below center, next to the vertical line (clear of hint text and ammo).
    const float r = 0.44f * static_cast<float>(f.height);
    const float x = f.cx + 0.10f * r, y = f.cy + 0.22f * r;
    const Color color = f.hs.holdingBreath     ? Color{120, 190, 255, 255}
                        : f.hs.breathExhausted > 0.0f ? Color{230, 70, 60, 255}
                                                  : Color{225, 225, 225, 255};
    DrawRectangleRec(Rectangle{x - 1.0f, y - 1.0f, w + 2.0f, h + 2.0f}, withAlpha(Color{0, 0, 0, 255}, 0.55f * visible));
    DrawRectangleRec(Rectangle{x, y, w * std::clamp(f.hs.breath, 0.0f, 1.0f), h}, withAlpha(color, 0.85f * visible));
    if (!f.spectatorHud && !f.hs.holdingBreath && f.hs.breathExhausted <= 0.0f) {
        const int sprintCode = f.e ? f.e->keys[static_cast<std::size_t>(KeyAction::Sprint)] : defaultKey(KeyAction::Sprint);
        const std::string breathText = Tf("hud.hold_breath", "{0}: Hold Breath", {keyDisplayName(sprintCode)});
        f.hud.text(breathText, x, y + h + 4.0f * f.m, f.smallFont, withAlpha(Color{210, 210, 210, 255}, 0.6f * visible));
    }
}

// --- Red Dot and Holo: illuminated reticle at screen center when aiming (off under EMP!) ---
void drawRedDotAndHolo(const HudFrame& f) {
    const WeaponValues& viewWeapon = f.hwValues;
    if (!f.sightActive || f.empActive || (viewWeapon.optic != OpticKind::RedDot && viewWeapon.optic != OpticKind::Holo)) {
        return;
    }

    const float dotVisible =
        smoothstep((f.hs.adsRatio - 0.55f) / 0.35f) * ((!f.spectatorView || f.hasFullSpectator) && f.hw.reloading ? 0.0f : 1.0f);
    if (dotVisible <= 0.01f) return;

    const float empDotAlpha = f.empActive ? (f.empDropout ? 0.14f : (0.65f + 0.35f * (1.0f - f.empStrength))) : 1.0f;
    const float rx = f.cx + f.empJitterX;
    const float ry = f.cy + f.empJitterY;
    const Color bright = withAlpha(Color{255, 40, 30, 255}, dotVisible * empDotAlpha);
    if (viewWeapon.optic == OpticKind::Holo) {
        // Open-bottom ring with lower arc + 4 ticks + center dot and lower holdover dot.
        // (raylib measures angles clockwise from "right": 90 deg is down.)
        constexpr float HOLO_RADIUS = 10.0f;
        const float r = HOLO_RADIUS * f.m;
        const float thickness = std::max(1.5f, 0.11f * r);
        const Vector2 center{rx, ry};
        if (f.empActive && !f.empDropout) {
            const Color ghost = withAlpha(Color{70, 225, 255, 255}, dotVisible * 0.45f * f.empStrength);
            f.hud.drawRingAA(Vector2{rx - f.empJitterX * 1.5f, ry}, r - 0.5f * thickness, r + 0.5f * thickness, 125.0f, 415.0f, ghost);
        }
        f.hud.drawRingAA(center, r - 0.5f * thickness, r + 0.5f * thickness, 125.0f, 415.0f, bright);
        f.hud.drawRingAA(center, r - 0.5f * thickness, r + 0.5f * thickness, 77.0f, 103.0f, bright);
        for (int i = 0; i < 4; ++i) { // four short ticks on the ring
            const float wx = i == 0 ? 1.0f : (i == 1 ? -1.0f : 0.0f), wy = i == 2 ? 1.0f : (i == 3 ? -1.0f : 0.0f);
            f.hud.drawLineAA(Vector2{rx + wx * r, ry + wy * r}, Vector2{rx + wx * 1.24f * r, ry + wy * 1.24f * r},
                             thickness, bright);
        }
        const float dot = std::max(1.2f, 0.07f * r);
        f.hud.drawCircleAA(center, dot, bright);
        // Keep the two dots separated at lower resolutions (1920x1080).
        f.hud.drawCircleAA(Vector2{rx, ry + std::max(0.31f * r, 2.0f * dot + 1.6f)}, dot, bright);
    } else {
        // Sharp opaque square dot aligned to pixel grid.
        const float d = std::max(3.0f, std::round(3.0f * f.m));
        if (f.empActive && !f.empDropout) {
            DrawRectangleRec(Rectangle{std::floor(rx - f.empJitterX * 1.6f - 0.5f * d), std::floor(ry - 0.5f * d), d, d},
                             withAlpha(Color{70, 225, 255, 255}, dotVisible * 0.55f * f.empStrength));
        }
        DrawRectangleRec(Rectangle{std::floor(rx - 0.5f * d), std::floor(ry - 0.5f * d), d, d}, bright);
    }
}

// --- Damage numbers (always in firing range, in wave mode if enabled in settings) ---
void drawDamageNumbers(const HudFrame& f) {
    if (!f.isRange && !(f.e && f.e->damageNumbers)) return;

    for (const DamageNumber& num : f.s.hud.numbers) {
        float bx = 0.0f, by = 0.0f;
        if (!projectPoint(f.camera, f.aspectRatio, num.pos + Vec3{0.0f, 0.15f + 0.5f * num.age, 0.0f}, &bx, &by)) {
            continue;
        }
        const float alpha = 1.0f - smoothstep((num.age - 0.7f) / 0.4f);
        const float size = (num.kill ? 1.25f : 1.0f) * f.mediumFont * (1.0f + 0.35f * (1.0f - smoothstep(num.age / 0.12f)));
        const std::string content = damageText(num.damage);
        const Color color = num.burn ? FIRE_COL : (num.kill ? RED_COL : (num.head ? f.yellow : WHITE_COL));
        // Offset numbers on different targets slightly so they don't overlap at distance.
        const float step = static_cast<float>((num.target < 0 ? 0 : num.target) % 4);
        f.hud.text(content, bx * static_cast<float>(f.width) - 0.5f * f.hud.textWidth(content, size),
                   by * static_cast<float>(f.height) - size * (1.0f + 0.9f * step), size,
                   withAlpha(color, alpha));
    }
}

// --- Red flash and vignette on damage and low health ---
void drawDamageVignette(const HudFrame& f) {
    const float loss = 1.0f - f.hs.health / std::max(f.hs.healthMax, 1.0f);
    const float redEdge =
        std::clamp((loss - 0.25f) * 0.9f, 0.0f, 0.6f) + (f.spectatorHud ? 0.0f : 0.30f * f.s.hud.damageFlash);
    if (redEdge <= 0.01f || !f.hudActive || f.hs.dead) return;

    const Color outer = withAlpha(Color{190, 0, 0, 255}, redEdge);
    const Color inner = Color{190, 0, 0, 0};
    const int thickness = static_cast<int>(0.20f * static_cast<float>(f.height));
    DrawRectangleGradientV(0, 0, f.width, thickness, outer, inner);
    DrawRectangleGradientV(0, f.height - thickness, f.width, thickness, inner, outer);
    DrawRectangleGradientH(0, 0, thickness, f.height, outer, inner);
    DrawRectangleGradientH(f.width - thickness, 0, thickness, f.height, inner, outer);
}

// --- Damage direction & detection arcs (disabled under EMP or Selfish Deal disruption) ---
void drawDamageAndDetectArcs(const HudFrame& f) {
    if (f.empActive || f.hs.overdrive.hudDisruptRemaining > 0.01f) return;

    for (const DamageIndicator& dmg : f.s.hud.damage) {
        const float d = angleDiff(f.cameraYaw, dmg.yaw); // positive = shooter is to the left
        // Screen: top = ahead, left = left of player. raylib measures angles clockwise from "right".
        const float screenAngle = std::atan2(-std::cos(d), -std::sin(d)) * 180.0f / PI;
        const float alpha = 0.85f * (1.0f - smoothstep(dmg.age / 1.2f));
        const float radius = 0.17f * static_cast<float>(f.height);
        f.hud.drawRingAA(Vector2{f.cx, f.cy}, radius, radius + 14.0f * f.m, screenAngle - 16.0f, screenAngle + 16.0f,
                         withAlpha(RED_COL, alpha));
    }

    // --- Detected: yellow arc toward the enemy that just spotted you ---
    for (const DamageIndicator& mark : f.s.hud.detected) {
        const float d = angleDiff(f.cameraYaw, mark.yaw);
        const float screenAngle = std::atan2(-std::cos(d), -std::sin(d)) * 180.0f / PI;
        const float alpha = 0.9f * (1.0f - smoothstep((mark.age - 0.8f) / 0.7f));
        const float radius = 0.21f * static_cast<float>(f.height);
        f.hud.drawRingAA(Vector2{f.cx, f.cy}, radius, radius + 9.0f * f.m, screenAngle - 9.0f, screenAngle + 9.0f,
                         withAlpha(f.yellow, alpha));
    }
}

// --- Grenade warning: an enemy grenade is nearby ---
void drawGrenadeWarning(const HudFrame& f) {
    bool warning = false;
    for (const Grenade& g : f.s.grenades) {
        // Only enemy hand grenades get the HUD warning; Grenadier launcher rounds and Phantom shurikens
        // are telegraphed by sound, trail, and projectile.
        if (!g.fromEnemy || g.kind == GRENADE_LAUNCHER || g.kind == GRENADE_SHURIKEN || !f.hudActive || f.hs.dead) continue;
        const Vec3 d3 = g.pos - f.hs.pos;
        const float dist = length(d3);
        if (dist > 10.0f) continue;
        warning = true;
        const float d = angleDiff(f.cameraYaw, std::atan2(d3.x, d3.z));
        const float screen = std::atan2(-std::cos(d), -std::sin(d));
        const float r = 0.26f * static_cast<float>(f.height);
        const Vector2 p{f.cx + std::cos(screen) * r, f.cy + std::sin(screen) * r};
        const float blink = 0.65f + 0.35f * std::sin(static_cast<float>(f.gameTime) * 18.0f);
        f.hud.drawCircleAA(p, 17.0f * f.m, withAlpha(Color{40, 20, 10, 200}, blink));
        f.hud.drawRingAA(p, 15.0f * f.m, 18.0f * f.m, 0.0f, 360.0f, withAlpha(RED_COL, blink));
        f.hud.text("!", p.x - 0.5f * f.hud.textWidth("!", f.mediumFont), p.y - 0.55f * f.mediumFont, f.mediumFont,
                   withAlpha(f.yellow, blink));
    }
    if (warning) {
        const std::string t = Tw("Grenade!");
        const float gy = f.cy - 120.0f * f.m;
        f.hud.text(t, f.cx - 0.5f * f.hud.textWidth(t, f.mediumFont), gy, f.mediumFont, RED_COL);
        f.hud.occupyAboveCrosshairUntil(gy - 8.0f * f.m);
    }
}

// --- Last 3 enemies: small, clear arrow indicator (in view above enemy, off-screen on ring; hidden in hardcore & during Commander VEX) ---
void drawLastThreeEnemies(const HudFrame& f) {
    const bool vexAnnounceActive =
        f.extras.vexAnnounceSince >= 0.0f && f.extras.vexAnnounceSince < 5.0f &&
        !(f.extras.vexDefeatedSince >= 0.0f && f.extras.vexDefeatedSince < f.extras.vexAnnounceSince);
    if (f.hc || !f.hudActive || f.hs.dead || f.extras.scoreboardOpen || f.s.vex.active || f.s.vex.landingActive ||
        vexAnnounceActive || f.s.waves.phase != WavePhase::Combat || f.s.waves.left <= 0 || f.s.waves.left > 3) {
        return;
    }

    int alive = 0;
    bool vexAlive = false;
    for (const SoldierState& e : f.s.soldiers) {
        if (!e.alive || e.dummy) continue;
        if (e.type == EnemyType::CommanderVex) {
            vexAlive = true;
            break;
        }
        ++alive;
    }
    if (vexAlive || alive <= 0 || alive > 3) return;

    const Mat4 camMat = cameraTransform(f.camera);
    const Vec3 camRight{camMat.m[0], camMat.m[1], camMat.m[2]};
    const Vec3 camUp{camMat.m[4], camMat.m[5], camMat.m[6]};
    const Vec3 camFwd{camMat.m[8], camMat.m[9], camMat.m[10]};
    const float halfTan = std::tan(degToRad(f.camera.fovDeg) * 0.5f);
    const float aspect = std::max(f.aspectRatio, 0.1f);
    const float edgeMarginX = 64.0f * f.m;
    const float edgeMarginY = 64.0f * f.m;
    const float rxRing = std::min(0.37f * static_cast<float>(f.width), 0.43f * static_cast<float>(f.width) - 70.0f * f.m);
    const float ryRing = 0.35f * static_cast<float>(f.height);
    const Color arrowColor{255, 114, 62, 238};
    const Color arrowBorder{12, 16, 22, 200};
    const Color distColor{255, 228, 205, 230};
    const float distG = std::max(13.0f, std::round(0.74f * f.smallFont));

    for (const SoldierState& e : f.s.soldiers) {
        if (!e.alive || e.dummy) continue;
        const float headY = e.type == EnemyType::CommanderVex
                                ? (2.22f * std::max(1.0f, e.figure.bulk))
                                : (e.type == EnemyType::Juggernaut ? 2.26f
                                : (e.type == EnemyType::Pyro ? 2.18f : 2.08f));
        const Vec3 targetPos = e.figure.pos + Vec3{0.0f, headY, 0.0f};
        const float dist = length(e.figure.pos - f.hs.pos);
        const std::string distText = std::to_string(static_cast<int>(std::lround(dist))) + "m";
        const Vec3 d = targetPos - f.camera.eye;
        const float rx = dot(d, camRight);
        const float ry = dot(d, camUp);
        const float rz = dot(d, camFwd);

        bool onScreen = false;
        float sx = 0.0f, sy = 0.0f;
        if (rz > 0.1f) {
            const float nx = rx / (rz * halfTan * aspect);
            const float ny = ry / (rz * halfTan);
            sx = (0.5f + 0.5f * nx) * static_cast<float>(f.width);
            sy = (0.5f - 0.5f * ny) * static_cast<float>(f.height);
            if (sx >= edgeMarginX && sx <= static_cast<float>(f.width) - edgeMarginX &&
                sy >= edgeMarginY && sy <= static_cast<float>(f.height) - edgeMarginY) {
                onScreen = true;
            }
        }

        if (onScreen) {
            // In view: small downward arrow above enemy (visible through walls) + distance.
            const float centerDist = std::hypot(sx - f.cx, sy - f.cy);
            const float alpha = std::clamp((centerDist - 18.0f * f.m) / (48.0f * f.m), 0.30f, 1.0f);
            const float halfW = 6.5f * f.m;
            const float hArrow = 9.0f * f.m;
            const float tipY = sy - 6.0f * f.m;
            f.hud.drawTriangleAA(Vector2{sx, tipY + 2.0f * f.m},
                                 Vector2{sx - halfW - 2.0f * f.m, tipY - hArrow - 1.5f * f.m},
                                 Vector2{sx + halfW + 2.0f * f.m, tipY - hArrow - 1.5f * f.m},
                                 withAlpha(arrowBorder, alpha));
            f.hud.drawTriangleAA(Vector2{sx, tipY},
                                 Vector2{sx - halfW, tipY - hArrow},
                                 Vector2{sx + halfW, tipY - hArrow},
                                 withAlpha(arrowColor, alpha));
            const float tw = f.hud.textWidth(distText, distG);
            f.hud.text(distText, sx - 0.5f * tw, tipY - hArrow - distG - 3.0f * f.m, distG, withAlpha(distColor, alpha));
        } else {
            // Off-screen (left, right, top, bottom, behind camera):
            // Sharp directional arrow on an elliptical HUD ring.
            float dirX = 0.0f, dirY = 1.0f;
            if (rz > 0.05f) {
                dirX = rx / (rz * halfTan * aspect);
                dirY = -ry / (rz * halfTan);
            } else {
                dirX = rx / aspect;
                dirY = -ry;
                if (std::hypot(dirX, dirY) < 0.25f * std::fabs(rz)) {
                    dirY = std::max(dirY, 0.35f * std::fabs(rz));
                }
            }
            const float len = std::hypot(dirX, dirY);
            if (len > 1.0e-4f) {
                dirX /= len;
                dirY /= len;
            } else {
                dirX = 0.0f;
                dirY = 1.0f;
            }
            const Vector2 pos{f.cx + dirX * rxRing, f.cy + dirY * ryRing};
            const Vector2 fwd{dirX, dirY};
            const Vector2 perp{-dirY, dirX};
            const float lFront = 11.5f * f.m;
            const float lBack = 6.5f * f.m;
            const float halfW = 7.5f * f.m;
            const Vector2 tipS{pos.x + fwd.x * (lFront + 2.2f * f.m), pos.y + fwd.y * (lFront + 2.2f * f.m)};
            const Vector2 lS{pos.x - fwd.x * (lBack + 1.6f * f.m) + perp.x * (halfW + 2.2f * f.m),
                             pos.y - fwd.y * (lBack + 1.6f * f.m) + perp.y * (halfW + 2.2f * f.m)};
            const Vector2 rS{pos.x - fwd.x * (lBack + 1.6f * f.m) - perp.x * (halfW + 2.2f * f.m),
                             pos.y - fwd.y * (lBack + 1.6f * f.m) - perp.y * (halfW + 2.2f * f.m)};
            f.hud.drawTriangleAA(tipS, lS, rS, arrowBorder);
            const Vector2 tip{pos.x + fwd.x * lFront, pos.y + fwd.y * lFront};
            const Vector2 lP{pos.x - fwd.x * lBack + perp.x * halfW, pos.y - fwd.y * lBack + perp.y * halfW};
            const Vector2 rP{pos.x - fwd.x * lBack - perp.x * halfW, pos.y - fwd.y * lBack - perp.y * halfW};
            f.hud.drawTriangleAA(tip, lP, rP, arrowColor);
            const float tw = f.hud.textWidth(distText, distG);
            const Vector2 txtPos{pos.x - fwd.x * (21.0f * f.m), pos.y - fwd.y * (21.0f * f.m)};
            f.hud.text(distText, txtPos.x - 0.5f * tw, txtPos.y - 0.5f * distG, distG, distColor);
        }
    }
}

// --- Crosshair: always dynamic for normal weapons; fixed spread-accurate reticle for Juggernaut Minigun (off in hardcore) ---
void drawCrosshair(const HudFrame& f) {
    const bool juggernautSuit = f.hs.ksJuggernaut.suitActive;
    const bool forbiddenMinigun = !juggernautSuit && f.hs.overdrive.tempWeapon == OverdriveTempWeapon::ForbiddenMinigun;
    const bool akimbo = !juggernautSuit && !forbiddenMinigun && !f.hs.knifeEquipped && f.hw.akimbo;
    const float chAds = (juggernautSuit || forbiddenMinigun || akimbo) ? 0.0f : f.hs.adsRatio;
    const float chSprint = juggernautSuit ? 0.0f : f.hs.sprintRatio;
    const float chSpread =
        (f.spectatorView && !f.hasFullSpectator) ? 1.6f : (f.hs.knifeEquipped ? 1.1f : f.hw.spreadDeg);
    const float visible = (1.0f - smoothstep(chAds * 1.7f)) * (1.0f - 0.75f * smoothstep(chSprint)) *
                          ((!f.spectatorView || f.hasFullSpectator) && !juggernautSuit && f.hw.reloading ? 0.45f : 1.0f) *
                          ((!f.spectatorView || f.hasFullSpectator) &&
                                   (f.hs.mantling || f.hs.mortarAiming || f.hs.ksAirstrike.napalmAiming)
                               ? 0.0f
                               : 1.0f) *
                          (1.0f - f.opticImage);
    if (f.hc || visible <= 0.02f) return;

    const int chShape = f.e ? f.e->crosshairShape : CROSSHAIR_CROSS;
    const int chColor = f.e ? f.e->crosshairColor : 0;
    const float chSize = f.e ? f.e->crosshairSize : 1.0f;
    const bool chDot = f.e ? f.e->crosshairDot : true;
    const bool chOutline = f.e ? f.e->crosshairOutline : true;
    const float chOutlineThick = chOutline ? (f.e ? std::clamp(f.e->crosshairOutlineThickness, 0.5f, 3.0f) : 1.0f) : 0.0f;
    const unsigned int hex = crosshairColorRgb(chColor);
    const Color baseColor = hexColor(hex);
    const float halfFov = std::tan(degToRad(std::max(f.fovDeg, 1.0f)) * 0.5f);
    const float chVisible = visible * (f.empDropout ? 0.28f : (f.empActive ? 0.85f : 1.0f));
    const Color chTint =
        f.empActive
            ? Color{static_cast<unsigned char>(lerp(static_cast<float>(baseColor.r), 85.0f, 0.45f * f.empStrength)),
                    static_cast<unsigned char>(lerp(static_cast<float>(baseColor.g), 232.0f, 0.45f * f.empStrength)),
                    static_cast<unsigned char>(lerp(static_cast<float>(baseColor.b), 255.0f, 0.45f * f.empStrength)),
                    255}
            : baseColor;
    const Color color = withAlpha(chTint, 0.9f * chVisible);
    const Color dark = withAlpha(SHADOW_COL, 0.7f * chVisible);
    const float chX = f.cx + f.empJitterX;
    const float chY = f.cy + f.empJitterY;
    auto bar = [&](float x, float y, float w, float h) {
        if (chOutlineThick > 0.0f) {
            DrawRectangleRec(
                Rectangle{x - chOutlineThick, y - chOutlineThick, w + 2.0f * chOutlineThick, h + 2.0f * chOutlineThick},
                dark);
        }
        DrawRectangleRec(Rectangle{x, y, w, h}, color);
    };

    // Juggernaut Killstreak: fixed (non-dynamic) reticle whose radius matches the Minigun's actual configured spread.
    if (juggernautSuit) {
        const float juggSpreadDeg =
            f.extras.values ? std::max(f.extras.values->killstreaks.juggernaut.spread, 0.1f) : 1.3f;
        const float radius = std::max(6.0f * f.m, std::tan(degToRad(juggSpreadDeg)) / halfFov * f.cy);
        const float thickness = std::max(2.0f, std::round(2.0f * f.m));
        const float tickLen = std::round(6.0f * f.m);
        if (chOutlineThick > 0.0f) {
            f.hud.drawRingAA(Vector2{chX, chY}, std::max(0.5f, radius - 0.5f * thickness - chOutlineThick),
                             radius + 0.5f * thickness + chOutlineThick, 0.0f, 360.0f, dark);
        }
        f.hud.drawRingAA(Vector2{chX, chY}, std::max(0.5f, radius - 0.5f * thickness),
                         radius + 0.5f * thickness, 0.0f, 360.0f, color);
        // Four short outer cardinal ticks anchored directly at the spread ring boundary.
        bar(chX - radius - tickLen, chY - 0.5f * thickness, tickLen, thickness);
        bar(chX + radius, chY - 0.5f * thickness, tickLen, thickness);
        bar(chX - 0.5f * thickness, chY - radius - tickLen, thickness, tickLen);
        bar(chX - 0.5f * thickness, chY + radius, thickness, tickLen);
        const float dot = std::max(2.5f, std::round(2.6f * f.m));
        bar(chX - 0.5f * dot, chY - 0.5f * dot, dot, dot);
        return;
    }

    // Akimbo: wide, dynamic hip-fire dual-bracket reticle responding to spread, laser tightening,
    // movement, and independent left/right firing bloom (clearly distinct from ADS-capable weapons).
    if (akimbo) {
        const float radius = std::max(10.0f * f.m, std::tan(degToRad(chSpread)) / halfFov * f.cy);
        const float thickness = std::max(2.0f, std::round(2.1f * f.m * (0.65f + 0.35f * chSize)));
        const float tickLen = std::round(8.0f * f.m * chSize);
        const float halfArcDeg = std::clamp(1100.0f * f.m / std::max(radius, 14.0f), 14.0f, 36.0f);
        const float leftFlash = (!f.spectatorView || f.hasFullSpectator) ? std::clamp(f.hw.muzzleFlashLeft, 0.0f, 1.0f) : 0.0f;
        const float rightFlash = (!f.spectatorView || f.hasFullSpectator) ? std::clamp(f.hw.muzzleFlash, 0.0f, 1.0f) : 0.0f;
        const float rLeft = radius + 2.5f * f.m * leftFlash;
        const float rRight = radius + 2.5f * f.m * rightFlash;
        const float arcAlpha = chShape == CROSSHAIR_DOT ? 0.55f : 1.0f;
        const Color leftColor = withAlpha(lighten(chTint, 0.35f * leftFlash),
                                          std::min(1.0f, (0.88f + 0.12f * leftFlash) * arcAlpha * chVisible));
        const Color rightColor = withAlpha(lighten(chTint, 0.35f * rightFlash),
                                           std::min(1.0f, (0.88f + 0.12f * rightFlash) * arcAlpha * chVisible));
        const Color arcDark = withAlpha(SHADOW_COL, 0.70f * arcAlpha * chVisible);
        const Vector2 center{chX, chY};

        // Draw outlines first so bracket-to-wing junctions stay seamless.
        if (chOutlineThick > 0.0f) {
            const float padLeft = (chOutlineThick / std::max(rLeft, 8.0f)) * (180.0f / PI);
            const float padRight = (chOutlineThick / std::max(rRight, 8.0f)) * (180.0f / PI);
            f.hud.drawRingAA(center, std::max(0.5f, rLeft - 0.5f * thickness - chOutlineThick),
                             rLeft + 0.5f * thickness + chOutlineThick,
                             180.0f - halfArcDeg - padLeft, 180.0f + halfArcDeg + padLeft, arcDark);
            f.hud.drawRingAA(center, std::max(0.5f, rRight - 0.5f * thickness - chOutlineThick),
                             rRight + 0.5f * thickness + chOutlineThick,
                             -halfArcDeg - padRight, halfArcDeg + padRight, arcDark);
            DrawRectangleRec(Rectangle{chX - rLeft - tickLen - chOutlineThick,
                                       chY - 0.5f * thickness - chOutlineThick,
                                       tickLen + 2.0f * chOutlineThick, thickness + 2.0f * chOutlineThick},
                             arcDark);
            DrawRectangleRec(Rectangle{chX + rRight - chOutlineThick,
                                       chY - 0.5f * thickness - chOutlineThick,
                                       tickLen + 2.0f * chOutlineThick, thickness + 2.0f * chOutlineThick},
                             arcDark);
        }
        // Curved left & right brackets + outer horizontal alignment wings.
        f.hud.drawRingAA(center, std::max(0.5f, rLeft - 0.5f * thickness), rLeft + 0.5f * thickness,
                         180.0f - halfArcDeg, 180.0f + halfArcDeg, leftColor);
        f.hud.drawRingAA(center, std::max(0.5f, rRight - 0.5f * thickness), rRight + 0.5f * thickness,
                         -halfArcDeg, halfArcDeg, rightColor);
        DrawRectangleRec(Rectangle{chX - rLeft - tickLen, chY - 0.5f * thickness, tickLen, thickness}, leftColor);
        DrawRectangleRec(Rectangle{chX + rRight, chY - 0.5f * thickness, tickLen, thickness}, rightColor);
        if (chDot || chShape == CROSSHAIR_DOT) {
            const float dot = chShape == CROSSHAIR_DOT ? std::max(3.0f, std::round(3.2f * f.m * chSize))
                                                       : std::max(2.0f, thickness);
            bar(chX - 0.5f * dot, chY - 0.5f * dot, dot, dot);
        }
        return;
    }

    const float gap = std::max(5.0f * f.m, std::tan(degToRad(chSpread)) / halfFov * f.cy);
    const float len = 11.0f * f.m * chSize;
    const float thickness = std::max(2.0f, std::round(2.2f * f.m * (0.65f + 0.35f * chSize)));
    if (chShape == CROSSHAIR_CROSS || chShape == CROSSHAIR_T_SHAPE) {
        bar(chX - gap - len, chY - 0.5f * thickness, len, thickness);
        bar(chX + gap, chY - 0.5f * thickness, len, thickness);
        if (chShape == CROSSHAIR_CROSS) bar(chX - 0.5f * thickness, chY - gap - len, thickness, len);
        bar(chX - 0.5f * thickness, chY + gap, thickness, len);
        if (chDot) bar(chX - 0.5f * thickness, chY - 0.5f * thickness, thickness, thickness);
    } else if (chShape == CROSSHAIR_DOT) {
        const float dot = std::max(3.0f, std::round(3.2f * f.m * chSize));
        bar(chX - 0.5f * dot, chY - 0.5f * dot, dot, dot);
    } else if (chShape == CROSSHAIR_CIRCLE) {
        const float r = std::max(4.0f * f.m, gap + 0.35f * len);
        if (chOutlineThick > 0.0f) {
            f.hud.drawRingAA(Vector2{chX, chY}, std::max(0.5f, r - 0.5f * thickness - chOutlineThick),
                             r + 0.5f * thickness + chOutlineThick, 0.0f, 360.0f, dark);
        }
        f.hud.drawRingAA(Vector2{chX, chY}, std::max(0.5f, r - 0.5f * thickness), r + 0.5f * thickness, 0.0f, 360.0f, color);
        if (chDot) bar(chX - 0.5f * thickness, chY - 0.5f * thickness, thickness, thickness);
    }
}

// --- Thin progress ring at crosshair (reload, plate, revive; in hardcore only revive) ---
void drawProgressRing(const HudFrame& f) {
    if ((f.s.player.dead && !(f.spectatorView && f.hasFullSpectator)) || f.hs.dead ||
        (f.e && !f.e->progressRing) || f.opticImage >= 0.5f) {
        return;
    }

    float ringRatio = 0.0f;
    Color ringColor = WHITE_COL;
    if (f.hs.revivingRatio > 0.01f) {
        ringRatio = std::clamp(f.hs.revivingRatio, 0.0f, 1.0f);
        ringColor = Color{90, 220, 255, 240};
    } else if (!f.hc && f.hs.plateRatio > 0.01f) {
        ringRatio = std::clamp(f.hs.plateRatio, 0.0f, 1.0f);
        ringColor = withAlpha(ARMOR_COL, 0.94f);
    } else if (!f.hc && f.hw.reloading && f.hw.reloadRatio > 0.01f && !f.hs.ksJuggernaut.suitActive) {
        ringRatio = std::clamp(f.hw.reloadRatio, 0.0f, 1.0f);
        ringColor = withAlpha(WHITE_COL, 0.94f);
    }
    if (ringRatio <= 0.01f) return;

    const float rInner = 21.0f * f.m;
    const float rOuter = 23.6f * f.m;
    f.hud.drawRingAA(Vector2{f.cx, f.cy}, rInner - 1.2f * f.m, rOuter + 1.2f * f.m, 0.0f, 360.0f,
                     Color{0, 0, 0, 135}, 0.9f * f.m);
    f.hud.drawRingAA(Vector2{f.cx, f.cy}, rInner, rOuter, -90.0f, -90.0f + 360.0f * ringRatio, ringColor);
}

// --- Hitmarker: compact, crisp (white hit, yellow head, blue armor, red/streak-tinted kill) ---
void drawHitmarker(const HudFrame& f) {
    const HudState& ds = f.s.hud;
    if (f.s.player.dead || (f.e && !f.e->hitmarkerEnabled) || ds.hitmarker <= 0.0f) return;

    const float t = ds.hitmarker;
    const float alpha = std::min(1.0f, t * 2.0f);
    const float inner = (ds.hitmarkerKill ? 5.0f + 2.0f * t : 4.5f + 1.5f * t) * f.m;
    const float len = (ds.hitmarkerKill ? 8.5f : (ds.hitmarkerHead ? 7.0f : 6.0f)) * f.m;
    const float thickness = (ds.hitmarkerKill ? 1.9f : 1.6f) * f.m;
    // Blue on armor or helmet hits (bullet deals reduced damage there); at 6+ kill streak, tint kill hitmarker to tier color.
    const Color base = ds.hitmarkerKill
                           ? (ds.streak >= 6 ? streakAccentColor(ds.streak, f.gameTime, f.accent) : RED_COL)
                           : (ds.hitmarkerArmor ? ARMOR_COL : (ds.hitmarkerHead ? f.yellow : WHITE_COL));
    const Color color = withAlpha(base, alpha);
    const Color dark = withAlpha(Color{0, 0, 0, 115}, alpha);
    const float shadowThickness = thickness + 1.2f * f.m;
    for (int i = 0; i < 4; ++i) {
        const float sx = (i & 1) ? 1.0f : -1.0f, sy = (i & 2) ? 1.0f : -1.0f;
        const Vector2 from{f.cx + sx * inner, f.cy + sy * inner};
        const Vector2 to{f.cx + sx * (inner + len), f.cy + sy * (inner + len)};
        f.hud.drawLineAA(from, to, thickness, color, shadowThickness, dark);
        // Headshot (and headshot kill): crisp second outer tick instead of oversized bars.
        if (ds.hitmarkerHead) {
            const float gap = inner + len + 2.4f * f.m;
            const float shortLen = 3.0f * f.m;
            const Vector2 v2{f.cx + sx * gap, f.cy + sy * gap};
            const Vector2 b2{f.cx + sx * (gap + shortLen), f.cy + sy * (gap + shortLen)};
            f.hud.drawLineAA(v2, b2, thickness, color, shadowThickness, dark);
        }
    }
}

} // namespace

void drawHudCombat(const HudFrame& f) {
    drawScope(f);
    drawSniperBreath(f);
    drawRedDotAndHolo(f);
    drawDamageNumbers(f);
    drawDamageVignette(f);
    drawDamageAndDetectArcs(f);
    drawGrenadeWarning(f);
    drawLastThreeEnemies(f);
    if (!f.s.player.dead || f.spectatorView) {
        drawCrosshair(f);
        drawProgressRing(f);
        drawHitmarker(f);
    }
}

} // namespace milly::hud_internal
