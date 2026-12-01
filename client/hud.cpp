#include "client/hud.h"

#include "client/font.h"
#include "client/hud_extras.h"
#include "client/hud_internal.h"
#include "client/icons.h"
#include "client/scene_frame.h"
#include "client/style.h"
#include "client/text.h"
#include "core/math.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace milly {

namespace {

using hud_internal::hexColor;
using hud_internal::lighten;
using hud_internal::RED_COL;
using hud_internal::SHADOW_COL;
using hud_internal::WHITE_COL;

// Analytical SDF fragment shader for all curved/diagonal 2D HUD shapes (reload ring, medals,
// scope, holo sight, circle crosshair, hitmarkers, damage arcs, keycaps, triangles).
// Because the HUD is drawn on finalTex_ (without MSAA), this shader provides pixel-exact AA at any resolution.
const char* const HUD_SHAPE_FS = R"GLSL(
#version 330
in vec2 fragTexCoord;
in vec4 fragColor;
out vec4 finalColor;

uniform int uMode;
uniform vec2 uSize;
uniform vec4 uP1;
uniform vec4 uP2;
uniform vec4 uColor2;

const float PI = 3.14159265359;

vec4 over(vec4 dst, vec4 src) {
    float a = src.a + dst.a * (1.0 - src.a);
    vec3 rgb = (a > 1e-5) ? (src.rgb * src.a + dst.rgb * dst.a * (1.0 - src.a)) / a : vec3(0.0);
    return vec4(rgb, a);
}

float sdHexPointy(vec2 p, float R) {
    float h = R * 0.866025404;
    const vec3 k = vec3(-0.866025404, 0.5, 0.577350269);
    vec2 hp = abs(p.yx);
    hp -= 2.0 * min(dot(k.xy, hp), 0.0) * k.xy;
    hp -= vec2(clamp(hp.x, -k.z * h, k.z * h), h);
    return length(hp) * sign(hp.y);
}

float sdTriangle(vec2 p, vec2 p0, vec2 p1, vec2 p2) {
    vec2 e0 = p1 - p0, e1 = p2 - p1, e2 = p0 - p2;
    vec2 v0 = p - p0, v1 = p - p1, v2 = p - p2;
    vec2 pq0 = v0 - e0 * clamp(dot(v0, e0) / max(dot(e0, e0), 1e-6), 0.0, 1.0);
    vec2 pq1 = v1 - e1 * clamp(dot(v1, e1) / max(dot(e1, e1), 1e-6), 0.0, 1.0);
    vec2 pq2 = v2 - e2 * clamp(dot(v2, e2) / max(dot(e2, e2), 1e-6), 0.0, 1.0);
    float s = sign(e0.x * e2.y - e0.y * e2.x);
    vec2 d = min(min(vec2(dot(pq0, pq0), s * (v0.x * e0.y - v0.y * e0.x)),
                     vec2(dot(pq1, pq1), s * (v1.x * e1.y - v1.y * e1.x))),
                     vec2(dot(pq2, pq2), s * (v2.x * e2.y - v2.y * e2.x)));
    return -sqrt(d.x) * sign(d.y);
}

void main() {
    vec2 p = (fragTexCoord - 0.5) * uSize;
    float aa = 0.72;
    vec4 outCol = vec4(0.0);

    if (uMode == 0) {
        // Ring / Circle / Arc: uP1 = (rIn, rOut, startRad, sweepRad), uP2.x = softness
        float rIn = uP1.x;
        float rOut = uP1.y;
        float startRad = uP1.z;
        float sweep = uP1.w;
        float r = length(p);
        float dRad = (rIn > 0.001) ? max(rIn - r, r - rOut) : (r - rOut);
        float d = dRad;
        if (sweep < 2.0 * PI - 0.001) {
            float halfA = max(0.0005, 0.5 * sweep);
            float mid = startRad + halfA;
            float cm = cos(mid), sm = sin(mid);
            vec2 q = vec2(cm * p.x + sm * p.y, -sm * p.x + cm * p.y);
            q.y = abs(q.y);
            float ang = atan(q.y, q.x);
            vec2 sc = vec2(cos(halfA), sin(halfA));
            float proj = clamp(dot(q, sc), rIn, rOut);
            float dCap = length(q - proj * sc);
            d = (ang > halfA) ? dCap : (dRad > 0.0 ? dRad : max(dRad, -dCap));
        }
        float w = max(aa, uP2.x);
        float alpha = 1.0 - smoothstep(-w, w, d);
        outCol = vec4(fragColor.rgb, fragColor.a * alpha);
    } else if (uMode == 1) {
        // Medal hexagon: uP1 = (R, borderThickness, shadowWidth, alpha)
        float R = uP1.x;
        float border = uP1.y;
        float shadow = uP1.z;
        float alpha = uP1.w;
        float d = sdHexPointy(p, R);
        float dSh = sdHexPointy(p - vec2(0.0, 0.35 * shadow), R);
        float aSh = (1.0 - smoothstep(-aa, shadow + aa, dSh)) * 0.62 * alpha;
        vec4 col = vec4(0.0, 0.0, 0.0, aSh);
        float aFill = (1.0 - smoothstep(-aa, aa, d)) * fragColor.a;
        float light = clamp(1.0 - 0.14 * (p.y / max(R, 1.0)), 0.86, 1.12);
        col = over(col, vec4(clamp(fragColor.rgb * light, 0.0, 1.0), aFill));
        if (border > 0.01 && uColor2.a > 0.001) {
            float dBorder = abs(d + 0.35 * border) - 0.5 * border;
            float aBorder = (1.0 - smoothstep(-aa, aa, dBorder)) * uColor2.a;
            col = over(col, vec4(uColor2.rgb, aBorder));
        }
        outCol = col;
    } else if (uMode == 2) {
        // Rounded rectangle: uP1 = (halfW, halfH, cornerRadius, borderThickness)
        vec2 b = uP1.xy;
        float rad = min(uP1.z, min(b.x, b.y));
        float border = uP1.w;
        vec2 q = abs(p) - (b - rad);
        float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - rad;
        vec4 col = vec4(fragColor.rgb, (1.0 - smoothstep(-aa, aa, d)) * fragColor.a);
        if (border > 0.01 && uColor2.a > 0.001) {
            float dBorder = abs(d + 0.5 * border) - 0.5 * border;
            float aBorder = (1.0 - smoothstep(-aa, aa, dBorder)) * uColor2.a;
            col = over(col, vec4(uColor2.rgb, aBorder));
        }
        outCol = col;
    } else if (uMode == 3) {
        // Crisp line with optional shadow: uP1 = (ax, ay, bx, by), uP2 = (thickness, shadowThickness, 0, 0)
        vec2 a = uP1.xy, b = uP1.zw;
        vec2 ab = b - a;
        float len = max(length(ab), 0.001);
        vec2 dir = ab / len;
        vec2 perp = vec2(-dir.y, dir.x);
        vec2 rel = p - 0.5 * (a + b);
        vec2 loc = vec2(abs(dot(rel, dir)), abs(dot(rel, perp)));
        vec4 col = vec4(0.0);
        if (uP2.y > 0.01 && uColor2.a > 0.001) {
            float extra = 0.5 * (uP2.y - uP2.x);
            vec2 qs = loc - vec2(0.5 * len + extra, 0.5 * uP2.y);
            float ds = length(max(qs, 0.0)) + min(max(qs.x, qs.y), 0.0);
            col = vec4(uColor2.rgb, (1.0 - smoothstep(-aa, aa, ds)) * uColor2.a);
        }
        vec2 q = loc - vec2(0.5 * len, 0.5 * uP2.x);
        float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0);
        col = over(col, vec4(fragColor.rgb, (1.0 - smoothstep(-aa, aa, d)) * fragColor.a));
        outCol = col;
    } else if (uMode == 4) {
        // Scope vignette: uP1 = (radius, alpha, parallaxX, parallaxY)
        float R = uP1.x;
        float alpha = uP1.y;
        float r = length(p);
        float outer = smoothstep(R - aa, R + aa, r);
        // Continuous eye-relief shadow directly in the vignette (no clipped extra ring, no flicker).
        float rPar = length(p - uP1.zw);
        float t = clamp((rPar - 0.85 * R) / max(0.15 * R, 1.0), 0.0, 1.0);
        float vign = t * t * (3.0 - 2.0 * t) * 0.78;
        outCol = vec4(0.0, 0.0, 0.0, max(outer, vign) * alpha);
    } else if (uMode == 5) {
        // Crisp triangle: uP1 = (v0.x, v0.y, v1.x, v1.y), uP2 = (v2.x, v2.y, 0, 0)
        float d = sdTriangle(p, uP1.xy, uP1.zw, uP2.xy);
        float alpha = 1.0 - smoothstep(-aa, aa, d);
        outCol = vec4(fragColor.rgb, fragColor.a * alpha);
    }

    if (outCol.a <= 0.001) discard;
    finalColor = outCol;
}
)GLSL";

float doubleStrikeOffset(float size) {
    return std::max(0.75f, size * 0.035f);
}

const TeammateState* findSpectatorTarget(const GameState& gs, const HudExtras& extras) {
    if (!extras.coopActive || !gs.player.bledOut) return nullptr;
    std::vector<const TeammateState*> alive;
    for (const TeammateState& tm : gs.teammates) {
        if (tm.active && !tm.bledOut && !tm.dead) alive.push_back(&tm);
    }
    if (alive.empty()) return nullptr;
    const int n = static_cast<int>(alive.size());
    const int idx = ((extras.spectatorIndex % n) + n) % n;
    return alive[static_cast<std::size_t>(idx)];
}

void fillSpectatorFallback(const TeammateState& target, PlayerState& ps, WeaponState& ws) {
    ps.pos = target.pos;
    ps.eyeHeight = target.downed ? 0.65f : 1.65f;
    ps.yaw = target.yaw;
    ps.pitch = target.pitch;
    ps.crouchRatio = target.crouchRatio;
    ps.sprintRatio = target.sprintRatio;
    ps.adsRatio = target.adsRatio;
    ps.onGround = target.onGround;
    ps.sliding = target.sliding;
    ps.mantling = target.mantling;
    ps.downed = target.downed;
    ps.bleedoutRemaining = target.bleedoutRemaining;
    ps.reviveProgress = target.reviveProgress;
    ps.reviveShieldRemaining = target.reviveShieldRemaining;
    ps.health = target.health;
    ps.healthMax = target.healthMax;
    ps.armor = target.armor;
    ps.armorMax = target.armorMax;
    ps.sparePlates = target.sparePlates;
    ps.knifeEquipped = target.knifeEquipped;
    ws.weaponClass = target.activeWeaponKind;
    ws.laserOn = target.laserOn;
}

// --- Modular HUD extensions (Tracks A, B, C, Bosses, VEX, Field/KS) ---
void drawHudExtensions(const hud_internal::HudFrame& f) {
    const PlayerState& ps = f.s.player;
    const WaveState& ws = f.s.waves;
    if ((ps.dead && !f.spectatorHud) || ws.phase == WavePhase::End) return;

    if (f.hasFullSpectator) {
        GameState hudGs = f.s;
        hudGs.player = f.s.spectator.player;
        hudGs.weapon = f.s.spectator.weapon;
        hudGs.stowedWeapon = f.s.spectator.stowedWeapon;
        hudGs.weaponSlots = f.s.spectator.weaponSlots;
        hudGs.weaponCount = f.s.spectator.weaponCount;
        hudGs.activeWeapon = f.s.spectator.activeWeapon;
        hudGs.view = f.s.spectator.view;
        HudExtras hudExtras = f.extras;
        hudExtras.ownSlot = static_cast<std::int8_t>(f.s.spectator.slot);
        hudExtras.killstreaks = f.extras.spectatorKillstreaks;
        const HudContext hudCtx{f.hud,   hudGs,       f.hwValues,   f.camera, hudExtras, f.width,  f.height,
                                f.m,     f.smallFont, f.mediumFont, f.largeFont, f.gameTime, f.isRange, ws.hardcore};
        drawHudEquipment(hudCtx);
        drawHudEvents(hudCtx);
        drawHudVex(hudCtx);
        drawHudPing(hudCtx);
        drawHudBosses(hudCtx);
        drawHudFieldKs(hudCtx);
    } else {
        const HudContext hudCtx{f.hud,   f.s,         f.hwValues,   f.camera, f.extras, f.width,  f.height,
                                f.m,     f.smallFont, f.mediumFont, f.largeFont, f.gameTime, f.isRange, ws.hardcore};
        if (!ps.dead) drawHudEquipment(hudCtx);
        drawHudEvents(hudCtx);
        drawHudVex(hudCtx);
        drawHudPing(hudCtx);
        drawHudBosses(hudCtx);
        drawHudFieldKs(hudCtx);
    }
}

// --- Death & Flashbang (topmost layer) ---
void drawHudDeathAndFlash(const hud_internal::HudFrame& f) {
    const PlayerState& ps = f.s.player;
    const WaveState& ws = f.s.waves;
    if (ps.dead && ws.phase == WavePhase::Off) {
        DrawRectangle(0, 0, f.width, f.height, Color{20, 0, 0, 120});
        const std::string top = Tw("You went down");
        const std::string bottom =
            Tw("Respawn in ") + std::to_string(static_cast<int>(std::ceil(std::max(ps.restartRemaining, 0.0f)))) + " …";
        f.hud.text(top, f.cx - 0.5f * f.hud.textWidth(top, f.largeFont), f.cy - f.largeFont, f.largeFont, RED_COL);
        f.hud.text(bottom, f.cx - 0.5f * f.hud.textWidth(bottom, f.mediumFont), f.cy + 12.0f * f.m, f.mediumFont, WHITE_COL);
    } else if (ps.dead && (!f.extras.coopActive || ws.phase == WavePhase::End)) {
        // Wave mode: match is over; results screen appears as an overlay.
        DrawRectangle(0, 0, f.width, f.height, Color{20, 0, 0, 140});
        const std::string top = Tw("Match over");
        f.hud.text(top, f.cx - 0.5f * f.hud.textWidth(top, f.largeFont), 0.16f * static_cast<float>(f.height), f.largeFont, RED_COL);
    }

    // --- Flashbang: white screen that slowly fades out ---
    if (f.s.hud.flashblind > 0.0f) {
        const float white = std::clamp(f.s.hud.flashblind / 1.2f, 0.0f, 1.0f);
        DrawRectangle(0, 0, f.width, f.height, withAlpha(Color{255, 255, 250, 255}, 0.97f * white));
    }
}

} // namespace

namespace hud_internal {

// Weapon icon: `weapon_<id>.svg`.
const char* weaponIcon(int weaponClass) {
    static std::string names[WEAPON_COUNT];
    if (weaponClass < 0 || weaponClass >= WEAPON_COUNT) weaponClass = 0;
    std::string& name = names[static_cast<std::size_t>(weaponClass)];
    if (name.empty()) name = std::string("weapon_") + weaponId(static_cast<WeaponClass>(weaponClass));
    return name.c_str();
}

std::string keyShort(const HudFrame& f, KeyAction action) {
    return keyShortName(f.e ? f.e->keys[static_cast<std::size_t>(action)] : defaultKey(action));
}

float keycapWidth(const HudFrame& f, const std::string& t, float sz) {
    return std::round(std::max(f.hud.textWidth(t, sz) + 0.64f * sz, 1.3f * sz));
}

// Small keycap (for hints like [E]); returns its width.
float drawKeycap(const HudFrame& f, const std::string& t, float x, float y, float sz, float alpha) {
    const float tw = f.hud.textWidth(t, sz);
    const float w = std::max(tw + 0.64f * sz, 1.3f * sz), h = std::round(1.24f * sz);
    const Rectangle r{std::round(x), std::round(y), std::round(w), h};
    f.hud.drawRoundedRectAA(r, 0.3f, std::max(1.0f, std::round(1.3f * f.m)),
                            withAlpha(Color{12, 16, 21, 205}, alpha),
                            withAlpha(Color{232, 236, 240, 150}, alpha));
    f.hud.textNoShadow(t, r.x + 0.5f * (r.width - tw), r.y + 0.12f * sz, sz, withAlpha(WHITE_COL, alpha));
    return r.width;
}

} // namespace hud_internal

void Hud::start(int frameHeight, int fontCandidate) {
    shutdown();
    loadedHeight_ = frameHeight;
    scale_ = static_cast<float>(frameHeight) / 1080.0f;
    // Some fonts appear smaller at the same pixel size; scale keeps the HUD equally legible.
    const float comp = !fontFile(fontCandidate, true).empty() ? fontFamily(fontCandidate).scale : 1.0f;
    smallSize_ = std::round(21.0f * scale_ * comp);
    mediumSize_ = std::round(30.0f * scale_ * comp);
    largeSize_ = std::round(58.0f * scale_ * comp);

    // Bundled font (bold weights for HUD). If missing, fall back to raylib default.
    // Codepoints 32..255 cover German umlauts.
    const std::string path = fontFile(fontCandidate, true);
    if (!path.empty()) {
        std::vector<int> chars;
        for (int c = 32; c <= 255; ++c) {
            if (c < 127 || c > 160) chars.push_back(c); // non-printable gap in between
        }
        chars.push_back(0x2026); // ellipsis
        for (int c : {0x2013, 0x201E, 0x201C}) chars.push_back(c); // – „ “
        // Native small/medium HUD font (kill feed, scoreboard, keycaps, XP, medal names).
        const int smallPx = std::clamp(static_cast<int>(std::round(mediumSize_ * 1.15f)), 24, 64);
        fontSmall_ = LoadFontEx(path.c_str(), smallPx, chars.data(), static_cast<int>(chars.size()));
        customFontSmall_ = fontSmall_.texture.id != 0 && fontSmall_.glyphCount > 0;
        if (customFontSmall_) {
            GenTextureMipmaps(&fontSmall_.texture);
            SetTextureFilter(fontSmall_.texture, TEXTURE_FILTER_TRILINEAR);
        }
        font_ = LoadFontEx(path.c_str(), static_cast<int>(largeSize_), chars.data(), static_cast<int>(chars.size()));
        customFont_ = font_.texture.id != 0 && font_.glyphCount > 0;
        if (customFont_) {
            GenTextureMipmaps(&font_.texture);
            SetTextureFilter(font_.texture, TEXTURE_FILTER_TRILINEAR);
        }
        // High-res title font (up to ~240 px at 1440p) for large banners ("WAVE X", countdown, checkpoints, streaks).
        const int titlePx = std::clamp(static_cast<int>(std::round(largeSize_ * 3.0f)), 140, 256);
        fontLarge_ = LoadFontEx(path.c_str(), titlePx, chars.data(), static_cast<int>(chars.size()));
        customFontLarge_ = fontLarge_.texture.id != 0 && fontLarge_.glyphCount > 0;
        if (customFontLarge_) {
            GenTextureMipmaps(&fontLarge_.texture);
            SetTextureFilter(fontLarge_.texture, TEXTURE_FILTER_TRILINEAR);
        }
        // Regular weight of the same family for subtitle body text (speaker stays bold).
        const std::string pathRegular = fontFile(fontCandidate, false);
        if (!pathRegular.empty()) {
            fontRegular_ = LoadFontEx(pathRegular.c_str(), smallPx, chars.data(), static_cast<int>(chars.size()));
            customFontRegular_ = fontRegular_.texture.id != 0 && fontRegular_.glyphCount > 0;
            if (customFontRegular_) {
                GenTextureMipmaps(&fontRegular_.texture);
                SetTextureFilter(fontRegular_.texture, TEXTURE_FILTER_TRILINEAR);
            }
        }
    }
    if (!customFont_) font_ = GetFontDefault();

    // Analytical SDF shader + 1x1 white texture for razor-sharp 2D HUD shapes.
    shapeShader_ = LoadShaderFromMemory(nullptr, HUD_SHAPE_FS);
    if (shapeShader_.id != 0) {
        locMode_ = GetShaderLocation(shapeShader_, "uMode");
        locSize_ = GetShaderLocation(shapeShader_, "uSize");
        locP1_ = GetShaderLocation(shapeShader_, "uP1");
        locP2_ = GetShaderLocation(shapeShader_, "uP2");
        locColor2_ = GetShaderLocation(shapeShader_, "uColor2");
    }
    Image wImg = GenImageColor(1, 1, WHITE);
    whiteTex_ = LoadTextureFromImage(wImg);
    UnloadImage(wImg);
}

void Hud::updateSize(int frameHeight, int fontCandidate) {
    if (frameHeight <= 0 || frameHeight == loadedHeight_) return;
    start(frameHeight, fontCandidate);
}

void Hud::shutdown() {
    if (customFontSmall_) UnloadFont(fontSmall_);
    if (customFont_) UnloadFont(font_);
    if (customFontLarge_) UnloadFont(fontLarge_);
    if (customFontRegular_) UnloadFont(fontRegular_);
    if (shapeShader_.id != 0) UnloadShader(shapeShader_);
    if (whiteTex_.id != 0) UnloadTexture(whiteTex_);
    customFontSmall_ = false;
    customFont_ = false;
    customFontLarge_ = false;
    customFontRegular_ = false;
    loadedHeight_ = 0;
    fontSmall_ = Font{};
    font_ = Font{};
    fontLarge_ = Font{};
    fontRegular_ = Font{};
    shapeShader_ = Shader{};
    whiteTex_ = Texture2D{};
    locMode_ = locSize_ = locP1_ = locP2_ = locColor2_ = -1;
}

const Font& Hud::pickFont(float size) const {
    if (customFontLarge_ && size > largeSize_ * 1.05f) return fontLarge_;
    if (customFontSmall_ && size <= mediumSize_ * 1.15f) return fontSmall_;
    return font_;
}

const Font& Hud::pickFontRegular(float size) const {
    if (customFontRegular_ && size <= mediumSize_ * 1.6f) return fontRegular_;
    return pickFont(size);
}

void Hud::drawShapeQuad(Rectangle dest, int mode, const float p1[4], const float p2[4], Color color, Color color2) const {
    if (shapeShader_.id == 0 || whiteTex_.id == 0 || dest.width <= 0.0f || dest.height <= 0.0f) return;
    const float sz[2] = {dest.width, dest.height};
    const float c2[4] = {static_cast<float>(color2.r) / 255.0f, static_cast<float>(color2.g) / 255.0f,
                         static_cast<float>(color2.b) / 255.0f, static_cast<float>(color2.a) / 255.0f};
    BeginShaderMode(shapeShader_);
    SetShaderValue(shapeShader_, locMode_, &mode, SHADER_UNIFORM_INT);
    SetShaderValue(shapeShader_, locSize_, sz, SHADER_UNIFORM_VEC2);
    SetShaderValue(shapeShader_, locP1_, p1, SHADER_UNIFORM_VEC4);
    SetShaderValue(shapeShader_, locP2_, p2, SHADER_UNIFORM_VEC4);
    SetShaderValue(shapeShader_, locColor2_, c2, SHADER_UNIFORM_VEC4);
    DrawTexturePro(whiteTex_, Rectangle{0.0f, 0.0f, 1.0f, 1.0f}, dest, Vector2{0.0f, 0.0f}, 0.0f, color);
    EndShaderMode();
}

void Hud::drawRingAA(Vector2 center, float rInner, float rOuter, float startDeg, float endDeg, Color color, float softness) const {
    if (rOuter <= 0.0f || color.a == 0) return;
    float sweepDeg = endDeg - startDeg;
    if (sweepDeg <= 0.001f) return;
    if (sweepDeg > 360.0f) sweepDeg = 360.0f;
    if (shapeShader_.id == 0 || whiteTex_.id == 0) {
        DrawRing(center, rInner, rOuter, startDeg, startDeg + sweepDeg, 64, color);
        return;
    }
    const float pad = std::max(2.0f, softness + 2.0f);
    const float half = rOuter + pad;
    const float p1[4] = {std::max(0.0f, rInner), rOuter, startDeg * (PI / 180.0f), sweepDeg * (PI / 180.0f)};
    const float p2[4] = {softness, 0.0f, 0.0f, 0.0f};
    drawShapeQuad(Rectangle{center.x - half, center.y - half, 2.0f * half, 2.0f * half}, 0, p1, p2, color);
}

void Hud::drawCircleAA(Vector2 center, float radius, Color color) const {
    drawRingAA(center, 0.0f, radius, 0.0f, 360.0f, color, 0.0f);
}

void Hud::drawMedalAA(Vector2 center, float radius, float borderThickness, float shadowWidth, Color fillColor,
                      Color borderColor, float alpha) const {
    if (radius <= 0.0f || alpha <= 0.001f) return;
    if (shapeShader_.id == 0 || whiteTex_.id == 0) {
        DrawPoly(center, 6, radius + shadowWidth, 30.0f, withAlpha(SHADOW_COL, alpha));
        DrawPoly(center, 6, radius, 30.0f, fillColor);
        DrawPolyLinesEx(center, 6, radius, 30.0f, borderThickness, borderColor);
        return;
    }
    const float half = radius + shadowWidth + borderThickness + 3.0f;
    const float p1[4] = {radius, borderThickness, shadowWidth, alpha};
    const float p2[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    drawShapeQuad(Rectangle{center.x - half, center.y - half, 2.0f * half, 2.0f * half}, 1, p1, p2, fillColor, borderColor);
}

void Hud::drawRoundedRectAA(Rectangle r, float cornerRatio, float borderThickness, Color fillColor, Color borderColor) const {
    if (r.width <= 0.0f || r.height <= 0.0f) return;
    if (shapeShader_.id == 0 || whiteTex_.id == 0) {
        DrawRectangleRounded(r, cornerRatio, 8, fillColor);
        if (borderThickness > 0.0f) DrawRectangleRoundedLinesEx(r, cornerRatio, 8, borderThickness, borderColor);
        return;
    }
    const float pad = 2.0f;
    const float cornerRadius = 0.5f * std::min(r.width, r.height) * std::clamp(cornerRatio, 0.0f, 1.0f);
    const float p1[4] = {0.5f * r.width, 0.5f * r.height, cornerRadius, borderThickness};
    const float p2[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    drawShapeQuad(Rectangle{r.x - pad, r.y - pad, r.width + 2.0f * pad, r.height + 2.0f * pad}, 2, p1, p2, fillColor, borderColor);
}

void Hud::drawLineAA(Vector2 from, Vector2 to, float thickness, Color color, float shadowThickness, Color shadowColor) const {
    if (color.a == 0 && shadowColor.a == 0) return;
    if (shapeShader_.id == 0 || whiteTex_.id == 0) {
        if (shadowThickness > 0.0f && shadowColor.a > 0) DrawLineEx(from, to, shadowThickness, shadowColor);
        DrawLineEx(from, to, thickness, color);
        return;
    }
    const float margin = std::max(thickness, shadowThickness) + 3.0f;
    const float minX = std::min(from.x, to.x) - margin;
    const float minY = std::min(from.y, to.y) - margin;
    const float maxX = std::max(from.x, to.x) + margin;
    const float maxY = std::max(from.y, to.y) + margin;
    const float cx = 0.5f * (minX + maxX);
    const float cy = 0.5f * (minY + maxY);
    const float p1[4] = {from.x - cx, from.y - cy, to.x - cx, to.y - cy};
    const float p2[4] = {thickness, shadowThickness, 0.0f, 0.0f};
    drawShapeQuad(Rectangle{minX, minY, maxX - minX, maxY - minY}, 3, p1, p2, color, shadowColor);
}

void Hud::drawOpticVignetteAA(Vector2 center, float radius, int width, int height, float alpha,
                              Vector2 parallax) const {
    if (alpha <= 0.001f) return;
    if (shapeShader_.id == 0 || whiteTex_.id == 0) {
        const float outer = std::sqrt(center.x * center.x + center.y * center.y) + 4.0f;
        DrawRing(center, radius, outer, 0.0f, 360.0f, 128, withAlpha(Color{0, 0, 0, 255}, alpha));
        return;
    }
    const float p1[4] = {radius, alpha, parallax.x, parallax.y};
    const float p2[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    drawShapeQuad(Rectangle{0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)}, 4, p1, p2, WHITE);
}

void Hud::drawTriangleAA(Vector2 a, Vector2 b, Vector2 c, Color color) const {
    if (color.a == 0) return;
    if (shapeShader_.id == 0 || whiteTex_.id == 0) {
        DrawTriangle(a, c, b, color);
        DrawTriangle(a, b, c, color);
        return;
    }
    const float pad = 2.0f;
    const float minX = std::min({a.x, b.x, c.x}) - pad;
    const float minY = std::min({a.y, b.y, c.y}) - pad;
    const float maxX = std::max({a.x, b.x, c.x}) + pad;
    const float maxY = std::max({a.y, b.y, c.y}) + pad;
    const float cx = 0.5f * (minX + maxX);
    const float cy = 0.5f * (minY + maxY);
    const float p1[4] = {a.x - cx, a.y - cy, b.x - cx, b.y - cy};
    const float p2[4] = {c.x - cx, c.y - cy, 0.0f, 0.0f};
    drawShapeQuad(Rectangle{minX, minY, maxX - minX, maxY - minY}, 5, p1, p2, color);
}

void Hud::drawPerf(int mode, double fps, double frameMs, bool coop, int pingMs, unsigned int accentRgbHex,
                   int frameHeight, float xOffset) {
    if (mode <= PERF_OFF) return;
    const float m = frameHeight > 0 ? static_cast<float>(frameHeight) / 1080.0f : scale_;
    const float scale = scale_ > 0.01f ? (m / scale_) : 1.0f;
    const float g = std::max(14.0f, std::round(smallSize_ * scale * 0.84f));
    const int fpsInt = static_cast<int>(std::lround(std::max(0.0, fps)));
    std::string content = std::to_string(fpsInt) + " FPS";
    if (mode >= PERF_FULL) {
        const int msTenths = static_cast<int>(std::lround(std::max(0.0, frameMs) * 10.0));
        content += "  ·  " + std::to_string(msTenths / 10) + "," + std::to_string(msTenths % 10) + " ms";
        if (coop) content += "  ·  " + std::to_string(pingMs) + " ms Ping";
    }
    const float tw = textWidth(content, g);
    const float x = std::round(xOffset + 14.0f * m);
    const float y = std::round(8.0f * m);
    const float padX = std::round(10.0f * m);
    const float padY = std::round(4.0f * m);
    const float barW = std::max(2.0f, std::round(3.0f * m));
    const Rectangle box{x, y, tw + 2.0f * padX + barW, g + 2.0f * padY};
    const Color accent = hexColor(accentRgbHex);
    DrawRectangleRec(box, Color{10, 14, 19, 210});
    DrawRectangleLinesEx(box, 1.0f, Color{255, 255, 255, 34});
    DrawRectangleRec(Rectangle{x, y, barW, box.height}, accent);
    const Color color = fpsInt >= 120 || fpsInt == 0 ? WHITE_COL : (fpsInt >= 60 ? lighten(accent, 0.28f) : RED_COL);
    text(content, x + padX + barW, y + padY, g, color);
}

float Hud::textWidth(const std::string& content, float size) const {
    return MeasureTextEx(pickFont(size), content.c_str(), size, 0.0f).x;
}

void Hud::text(const std::string& content, float x, float y, float size, Color color) {
    const Font& f = pickFont(size);
    const float offset = std::max(1.0f, size * 0.05f);
    DrawTextEx(f, content.c_str(), Vector2{x + offset, y + offset}, size, 0.0f,
               withAlpha(SHADOW_COL, static_cast<float>(color.a) / 255.0f));
    DrawTextEx(f, content.c_str(), Vector2{x, y}, size, 0.0f, color);
}

void Hud::textNoShadow(const std::string& content, float x, float y, float size, Color color) const {
    DrawTextEx(pickFont(size), content.c_str(), Vector2{x, y}, size, 0.0f, color);
}

float Hud::textWidthRegular(const std::string& content, float size) const {
    return MeasureTextEx(pickFontRegular(size), content.c_str(), size, 0.0f).x;
}

void Hud::textRegular(const std::string& content, float x, float y, float size, Color color) {
    const Font& f = pickFontRegular(size);
    const float offset = std::max(1.0f, size * 0.045f);
    DrawTextEx(f, content.c_str(), Vector2{x + offset, y + offset}, size, 0.0f,
               withAlpha(SHADOW_COL, static_cast<float>(color.a) / 255.0f));
    DrawTextEx(f, content.c_str(), Vector2{x, y}, size, 0.0f, color);
}

float Hud::textWidthExtraBold(const std::string& content, float size) const {
    return textWidth(content, size) + doubleStrikeOffset(size);
}

void Hud::textExtraBold(const std::string& content, float x, float y, float size, Color color) {
    const Font& f = pickFont(size);
    const float offset = std::max(1.0f, size * 0.05f);
    const float thick = doubleStrikeOffset(size);
    const Color shadow = withAlpha(SHADOW_COL, static_cast<float>(color.a) / 255.0f);
    DrawTextEx(f, content.c_str(), Vector2{x + offset, y + offset}, size, 0.0f, shadow);
    DrawTextEx(f, content.c_str(), Vector2{x + thick + offset, y + offset}, size, 0.0f, shadow);
    DrawTextEx(f, content.c_str(), Vector2{x, y}, size, 0.0f, color);
    DrawTextEx(f, content.c_str(), Vector2{x + thick, y}, size, 0.0f, color);
}

void Hud::textOutline(const std::string& content, float x, float y, float size, Color color) {
    const Font& f = pickFont(size);
    const float alpha = static_cast<float>(color.a) / 255.0f;
    // Fine circular outline (16 directions, clamped thickness) + soft drop shadow:
    // stays crisp even at 200+ px wave titles without stair-stepped corners.
    const float d = std::clamp(size * 0.032f, 1.4f, 4.5f * scale_);
    const float shadow = std::clamp(size * 0.05f, 2.0f, 7.0f * scale_);
    DrawTextEx(f, content.c_str(), Vector2{x + shadow, y + shadow}, size, 0.0f,
               withAlpha(Color{0, 0, 0, 150}, alpha));
    const Color dark = withAlpha(Color{0, 0, 0, 195}, alpha);
    constexpr int STEPS = 16;
    for (int i = 0; i < STEPS; ++i) {
        const float w = (2.0f * PI * static_cast<float>(i)) / static_cast<float>(STEPS);
        DrawTextEx(f, content.c_str(), Vector2{x + std::cos(w) * d, y + std::sin(w) * d}, size, 0.0f, dark);
    }
    DrawTextEx(f, content.c_str(), Vector2{x, y}, size, 0.0f, color);
}

void Hud::drawToast(const std::string& content, const char* icon, float age, int width, int height,
                    unsigned int accentRgbHex) {
    if (age < 0.0f || age > 2.6f || content.empty()) return;
    const float m = scale_;
    const float alpha = smoothstep(age / 0.12f) * (1.0f - smoothstep((age - 2.1f) / 0.5f));
    const float g = smallSize_;
    const float sh = std::round(1.15f * g);
    const float padX = std::round(14.0f * m), padY = std::round(9.0f * m);
    const float sw = icon ? icons().width(icon, sh) + 10.0f * m : 0.0f;
    const float w = sw + textWidth(content, g) + 2.0f * padX + 4.0f * m;
    const float h = std::max(sh, g) + 2.0f * padY;
    const float x = static_cast<float>(width) - 36.0f * m - w + (1.0f - smoothstep(age / 0.18f)) * 30.0f * m;
    // Above ammo display and field upgrade so nothing overlaps.
    const float y = static_cast<float>(height) - 36.0f * m - 315.0f * m - h;
    DrawRectangleRec(Rectangle{x, y, w, h}, withAlpha(Color{10, 14, 19, 215}, alpha));
    DrawRectangleRec(Rectangle{x, y, std::max(2.0f, std::round(4.0f * m)), h}, withAlpha(hexColor(accentRgbHex), alpha));
    if (icon) icons().draw(icon, x + padX + 4.0f * m, y + 0.5f * (h - sh), sh, withAlpha(hexColor(accentRgbHex), alpha));
    text(content, x + padX + 4.0f * m + sw, y + 0.5f * (h - g), g, withAlpha(WHITE_COL, alpha));
}

void Hud::drawGame(const GameState& s, const WeaponValues& weapon, const CameraData& camera, int width,
                   int height, double gameTime, bool isRange, const std::string& otherWeapon,
                   const HudExtras& extras) {
    const PlayerState& ps = s.player;
    const bool hc = s.waves.hardcore;
    // Armor points per plate (config/player.toml, halved in hardcore mode).
    const float pointsPerPlate =
        (extras.values ? std::max(extras.values->armor.pointsPerPlate, 1.0f) : 50.0f) *
        (hc && extras.values ? std::max(extras.values->hardcore.playerArmorFactor, 0.05f) : 1.0f);
    const Settings* e = extras.settings;
    const float hudScale = e ? std::clamp(e->hudScale, 0.75f, 1.50f) : 1.0f;
    const float m = scale_ * hudScale;
    const float smallFont = smallSize_ * hudScale;
    const float mediumFont = mediumSize_ * hudScale;
    const float largeFont = largeSize_ * hudScale;
    const float cx = 0.5f * static_cast<float>(width), cy = 0.5f * static_cast<float>(height);
    const float margin = 36.0f * m;
    const float aspectRatio = static_cast<float>(width) / static_cast<float>(std::max(height, 1));

    topOccupiedUntil_ = 0.0f;
    topLeftOccupiedUntil_ = margin;
    bottomLeftFreeFrom_ = static_cast<float>(height) - margin;
    bottomRightFreeFrom_ = static_cast<float>(height) - margin;

    // Menu accent color (replaces former yellow for all highlights).
    const Color accent = hexColor(accentRgb(e ? e->accent : 0));
    const Color yellow = lighten(accent, 0.28f);

    // Resolve co-op spectator target early (needed for both scope/sight and co-op HUD).
    const TeammateState* spectatorTarget = findSpectatorTarget(s, extras);
    const bool spectatorHud = extras.coopActive && ps.bledOut && spectatorTarget != nullptr;
    const bool hasFullSpectator = spectatorHud && s.spectator.active && s.spectator.slot == spectatorTarget->slot;
    PlayerState spectatorFallbackPs;
    WeaponState spectatorFallbackWeapon;
    if (spectatorHud && !hasFullSpectator) {
        fillSpectatorFallback(*spectatorTarget, spectatorFallbackPs, spectatorFallbackWeapon);
    }

    const PlayerState& hs = hasFullSpectator ? s.spectator.player : (spectatorHud ? spectatorFallbackPs : ps);
    const WeaponState& hw = hasFullSpectator ? s.spectator.weapon : (spectatorHud ? spectatorFallbackWeapon : s.weapon);
    const WeaponValues& hwValues = (spectatorHud && extras.hasSpectatorWeapon) ? extras.spectatorWeapon : weapon;
    const ViewState& ha = hasFullSpectator ? s.spectator.view : s.view;
    const auto& hwSlots = hasFullSpectator ? s.spectator.weaponSlots : s.weaponSlots;
    const int hwCount = hasFullSpectator ? s.spectator.weaponCount : (spectatorHud ? 1 : s.weaponCount);
    const int hwActive = hasFullSpectator ? s.spectator.activeWeapon : (spectatorHud ? 0 : s.activeWeapon);
    const bool hudActive = !ps.dead || spectatorHud;

    // --- EMP disruption (Technician): deterministic flicker & jitter for optics & crosshair ---
    const bool empActive = hudActive && !hs.dead && hs.empRemaining > 0.01f;
    const float empStrength = empActive ? std::clamp(hs.empRemaining / 0.65f, 0.0f, 1.0f) : 0.0f;
    const float empTick = std::floor(static_cast<float>(gameTime) * 22.0f);
    const float empJitterX = empActive ? std::sin(empTick * 12.7f) * 4.5f * m * empStrength : 0.0f;
    const float empJitterY = empActive ? std::cos(empTick * 9.3f) * 3.0f * m * empStrength : 0.0f;
    const bool empDropout = empActive && (std::sin(empTick * 7.13f) > 0.66f);

    const bool spectatorView =
        spectatorHud && extras.spectatorFirstPerson && extras.hasSpectatorWeapon && !hs.knifeEquipped && !hs.mortarAiming;
    const bool sightActive = spectatorView || (!ps.dead && !ps.knifeEquipped && !ps.mortarAiming);
    const float opticImage = sightActive ? opticImageRatio(hwValues, hs.adsRatio) : 0.0f;

    const hud_internal::HudFrame frame{
        *this,
        icons(),
        s,
        weapon,
        camera,
        extras,
        otherWeapon,
        e,
        hs,
        hw,
        hwValues,
        ha,
        hwSlots,
        hwCount,
        hwActive,
        spectatorTarget,
        spectatorHud,
        hasFullSpectator,
        hudActive,
        spectatorView,
        width,
        height,
        gameTime,
        isRange,
        hc,
        pointsPerPlate,
        m,
        smallFont,
        mediumFont,
        largeFont,
        cx,
        cy,
        margin,
        camera.yaw,
        camera.fovDeg,
        aspectRatio,
        accent,
        yellow,
        empActive,
        empStrength,
        empTick,
        empJitterX,
        empJitterY,
        empDropout,
        sightActive,
        opticImage,
    };

    // Exact Z-order of HUD layers
    hud_internal::drawHudCombat(frame);
    hud_internal::drawHudStatus(frame);
    hud_internal::drawHudCoop(frame);
    drawHudExtensions(frame);
    hud_internal::drawHudScoreboard(frame);
    hud_internal::drawHudHints(frame);
    drawHudDeathAndFlash(frame);
}

} // namespace milly
