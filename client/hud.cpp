#include "client/hud.h"

#include "client/font.h"
#include "client/hud_extras.h"
#include "client/hud_internal.h"
#include "client/icons.h"
#include "client/profile_graphics.h"
#include "client/scene_frame.h"
#include "client/style.h"
#include "client/text.h"
#include "core/math.h"
#include "core/progress.h"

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

// --- Death backdrop (drawn behind all HUD layers so it never darkens HUD/UI elements) ---
void drawHudDeathBackdrop(const hud_internal::HudFrame& f) {
    const PlayerState& ps = f.s.player;
    const WaveState& ws = f.s.waves;
    if (!ps.dead) return;
    if (f.s.pvp.active) {
        DrawRectangle(0, 0, f.width, f.height, Color{20, 0, 0, 115});
    } else if (ws.phase == WavePhase::Off) {
        DrawRectangle(0, 0, f.width, f.height, Color{20, 0, 0, 120});
    } else if (!f.extras.coopActive || ws.phase == WavePhase::End) {
        DrawRectangle(0, 0, f.width, f.height, Color{20, 0, 0, 140});
    }
}

// --- Death text (non-PvP) & Flashbang (topmost layer) ---
void drawHudDeathAndFlash(const hud_internal::HudFrame& f) {
    const PlayerState& ps = f.s.player;
    const WaveState& ws = f.s.waves;
    if (!f.s.pvp.active) {
        if (ps.dead && ws.phase == WavePhase::Off) {
            const std::string top = Tw("You went down");
            const std::string bottom =
                Tw("Respawn in ") + std::to_string(static_cast<int>(std::ceil(std::max(ps.restartRemaining, 0.0f)))) + " …";
            f.hud.text(top, f.cx - 0.5f * f.hud.textWidth(top, f.largeFont), f.cy - f.largeFont, f.largeFont, RED_COL);
            f.hud.text(bottom, f.cx - 0.5f * f.hud.textWidth(bottom, f.mediumFont), f.cy + 12.0f * f.m, f.mediumFont, WHITE_COL);
        } else if (ps.dead && (!f.extras.coopActive || ws.phase == WavePhase::End)) {
            // Wave mode: match is over; results screen appears as an overlay.
            const std::string top = Tw("Match over");
            f.hud.text(top, f.cx - 0.5f * f.hud.textWidth(top, f.largeFont), 0.16f * static_cast<float>(f.height), f.largeFont, RED_COL);
        }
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
    // Anchor cleanly above whatever occupies bottom-right (ammo, field upgrade ring, status pills).
    const float fallbackY = static_cast<float>(height) - 36.0f * m - 315.0f * m - h;
    const float anchorY = (bottomRightFreeFrom_ > 0.0f && bottomRightFreeFrom_ < static_cast<float>(height))
                              ? (bottomRightFreeFrom_ - h - 8.0f * m)
                              : fallbackY;
    const float y = std::clamp(anchorY, 36.0f * m, static_cast<float>(height) - 36.0f * m - h);
    DrawRectangleRec(Rectangle{x, y, w, h}, withAlpha(Color{10, 14, 19, 215}, alpha));
    DrawRectangleRec(Rectangle{x, y, std::max(2.0f, std::round(4.0f * m)), h}, withAlpha(hexColor(accentRgbHex), alpha));
    if (icon) icons().draw(icon, x + padX + 4.0f * m, y + 0.5f * (h - sh), sh, withAlpha(hexColor(accentRgbHex), alpha));
    text(content, x + padX + 4.0f * m + sw, y + 0.5f * (h - g), g, withAlpha(WHITE_COL, alpha));
}

namespace {

std::string truncateHudText(const Hud& hud, const std::string& content, float fontSize, float maxWidth) {
    if (maxWidth <= 6.0f || content.empty()) return {};
    if (hud.textWidth(content, fontSize) <= maxWidth) return content;
    static constexpr const char* ELLIPSIS = "\xE2\x80\xA6";
    const float ellW = hud.textWidth(ELLIPSIS, fontSize);
    if (ellW >= maxWidth) return ELLIPSIS;
    std::size_t end = content.size();
    while (end > 0) {
        --end;
        while (end > 0 && (static_cast<unsigned char>(content[end]) & 0xC0u) == 0x80u) --end;
        const std::string candidate = content.substr(0, end) + ELLIPSIS;
        if (hud.textWidth(candidate, fontSize) <= maxWidth) return candidate;
    }
    return ELLIPSIS;
}

Color scaleRgbColor(unsigned int hex, float factor, float alpha) {
    auto ch = [factor](unsigned int v) {
        return static_cast<unsigned char>(std::clamp(static_cast<float>(v) * factor, 0.0f, 255.0f));
    };
    return Color{ch((hex >> 16) & 0xFFu), ch((hex >> 8) & 0xFFu), ch(hex & 0xFFu),
                 static_cast<unsigned char>(std::clamp(alpha, 0.0f, 1.0f) * 255.0f)};
}

// Draws a crisp 5-pointed star using SDF triangles for the Star charm preview.
void drawStarShape(const Hud& hud, Vector2 center, float outerR, float innerR, Color fill) {
    constexpr int POINTS = 5;
    for (int i = 0; i < POINTS; ++i) {
        const float a0 = -0.5f * PI + (2.0f * PI * static_cast<float>(i)) / static_cast<float>(POINTS);
        const float aPrev = a0 - PI / static_cast<float>(POINTS);
        const float aNext = a0 + PI / static_cast<float>(POINTS);
        const Vector2 tip{center.x + std::cos(a0) * outerR, center.y + std::sin(a0) * outerR};
        const Vector2 left{center.x + std::cos(aPrev) * innerR, center.y + std::sin(aPrev) * innerR};
        const Vector2 right{center.x + std::cos(aNext) * innerR, center.y + std::sin(aNext) * innerR};
        hud.drawTriangleAA(center, left, tip, fill);
        hud.drawTriangleAA(center, tip, right, fill);
    }
}

// Draws a crisp showcase tile for a weapon charm or trophy charm ("Anhaenger").
void drawCharmUnlockPreview(const Hud& hud, Rectangle box, const AttachmentValues& att, float alpha, float m,
                            double gameTime) {
    Icons& ico = icons();
    const unsigned int hex = att.hasColor ? att.color : 0xD4AF37u;
    const bool isTrophy = att.id.rfind("trophy_", 0) == 0;
    const Color accentCol = isTrophy ? Color{255, 208, 86, 255} : scaleRgbColor(hex, 1.05f, 1.0f);

    // Dark studio backdrop + metallic frame
    DrawRectangleGradientV(static_cast<int>(box.x), static_cast<int>(box.y), static_cast<int>(box.width),
                           static_cast<int>(box.height), withAlpha(Color{26, 33, 44, 245}, alpha),
                           withAlpha(Color{11, 15, 22, 245}, alpha));

    const float mx = box.x + 0.5f * box.width;
    const float my = box.y + 0.54f * box.height;
    const float dim = std::min(box.width, box.height);

    // Subtle hanging chain eyelet at top so it reads unmistakably as a weapon charm
    const float loopR = std::max(2.6f, 0.085f * dim);
    const float loopY = box.y + loopR + 3.2f * m;
    hud.drawRingAA(Vector2{mx, loopY}, loopR - std::max(1.1f, 1.3f * m), loopR, 0.0f, 360.0f,
                   withAlpha(Color{195, 206, 220, 225}, alpha));
    hud.drawLineAA(Vector2{mx, loopY + loopR - 0.5f * m}, Vector2{mx, my - 0.24f * dim},
                   std::max(1.1f, 1.3f * m), withAlpha(Color{180, 192, 208, 190}, alpha));

    // Soft colored aura halo + inner rim
    hud.drawCircleAA(Vector2{mx, my}, 0.36f * dim, scaleRgbColor(hex, 1.0f, 0.24f * alpha));
    hud.drawRingAA(Vector2{mx, my}, 0.31f * dim - std::max(1.0f, 1.2f * m), 0.31f * dim, 0.0f, 360.0f,
                   withAlpha(accentCol, (isTrophy ? 0.65f : 0.45f) * alpha));

    // Faithful charm-specific miniature art
    if (att.id == "charm_cube") {
        // Crimson lucky die with 5 crisp white pips
        const float d = std::round(0.46f * dim);
        const Rectangle die{mx - 0.5f * d, my - 0.5f * d, d, d};
        hud.drawRoundedRectAA(die, 0.24f, std::max(1.0f, 1.2f * m), scaleRgbColor(hex, 1.08f, alpha),
                              withAlpha(Color{255, 210, 204, 210}, alpha));
        const float pipR = std::max(1.5f, 0.075f * d);
        const float off = 0.26f * d;
        const Color pipCol = withAlpha(Color{248, 248, 250, 255}, alpha);
        hud.drawCircleAA(Vector2{mx, my}, pipR, pipCol);
        hud.drawCircleAA(Vector2{mx - off, my - off}, pipR, pipCol);
        hud.drawCircleAA(Vector2{mx + off, my - off}, pipR, pipCol);
        hud.drawCircleAA(Vector2{mx - off, my + off}, pipR, pipCol);
        hud.drawCircleAA(Vector2{mx + off, my + off}, pipR, pipCol);
    } else if (att.id == "charm_dogtag") {
        // Pair of overlapping brushed-silver dog tags
        const float tw = std::round(0.28f * dim);
        const float th = std::round(0.44f * dim);
        const Rectangle backTag{mx - 0.12f * dim, my - 0.18f * dim, tw, th};
        const Rectangle frontTag{mx - 0.22f * dim, my - 0.24f * dim, tw, th};
        hud.drawRoundedRectAA(backTag, 0.34f, std::max(1.0f, m), scaleRgbColor(hex, 0.72f, alpha),
                              withAlpha(Color{230, 236, 244, 180}, alpha));
        hud.drawRoundedRectAA(frontTag, 0.34f, std::max(1.0f, 1.2f * m), scaleRgbColor(hex, 1.05f, alpha),
                              withAlpha(Color{248, 250, 255, 230}, alpha));
        hud.drawCircleAA(Vector2{frontTag.x + 0.5f * tw, frontTag.y + 0.22f * th}, std::max(1.3f, 0.05f * dim),
                         withAlpha(Color{18, 24, 34, 235}, alpha));
        hud.drawLineAA(Vector2{frontTag.x + 0.22f * tw, frontTag.y + 0.54f * th},
                       Vector2{frontTag.x + 0.78f * tw, frontTag.y + 0.54f * th}, std::max(1.0f, 1.1f * m),
                       withAlpha(Color{45, 54, 66, 200}, alpha));
        hud.drawLineAA(Vector2{frontTag.x + 0.22f * tw, frontTag.y + 0.70f * th},
                       Vector2{frontTag.x + 0.68f * tw, frontTag.y + 0.70f * th}, std::max(1.0f, 1.1f * m),
                       withAlpha(Color{45, 54, 66, 180}, alpha));
    } else if (att.id == "charm_star") {
        drawStarShape(hud, Vector2{mx, my + 1.0f * m}, 0.29f * dim, 0.125f * dim, scaleRgbColor(hex, 1.05f, alpha));
        drawStarShape(hud, Vector2{mx, my + 1.0f * m}, 0.16f * dim, 0.07f * dim,
                      withAlpha(Color{255, 248, 205, 195}, alpha));
    } else if (att.id == "charm_crosshair") {
        const float cr = 0.22f * dim;
        const float tk = std::max(1.3f, 1.5f * m);
        const Color gold = scaleRgbColor(hex, 1.08f, alpha);
        hud.drawRingAA(Vector2{mx, my}, cr - tk, cr, 0.0f, 360.0f, gold);
        hud.drawLineAA(Vector2{mx - cr - 4.0f * m, my}, Vector2{mx - cr * 0.45f, my}, tk, gold);
        hud.drawLineAA(Vector2{mx + cr * 0.45f, my}, Vector2{mx + cr + 4.0f * m, my}, tk, gold);
        hud.drawLineAA(Vector2{mx, my - cr - 4.0f * m}, Vector2{mx, my - cr * 0.45f}, tk, gold);
        hud.drawLineAA(Vector2{mx, my + cr * 0.45f}, Vector2{mx, my + cr + 4.0f * m}, tk, gold);
        hud.drawCircleAA(Vector2{mx, my}, std::max(1.8f, 2.1f * m), withAlpha(Color{255, 244, 195, 255}, alpha));
    } else {
        const char* sym = "slot_charm";
        if (att.id == "trophy_juggernaut_helmet") sym = "enemy_juggernaut";
        else if (att.id == "trophy_red_barrel") sym = "barrel";
        else if (att.id == "trophy_sniper_round") sym = "enemy_sniper";
        else if (att.id == "trophy_bomber_detonator") sym = "enemy_bomber";
        else if (att.id == "trophy_hardcore_skull") sym = "hardcore";
        else if (att.id == "trophy_overdrive_hazard") sym = "warning";
        else if (att.id == "trophy_mini_cannon") sym = "trophy_mini_cannon";
        else if (isTrophy) sym = "trophy";
        ico.drawCentered(sym, mx, my, std::round(0.46f * dim), scaleRgbColor(hex, 1.15f, alpha));
        if (att.id == "trophy_bomber_detonator") {
            // Subtle blinking red armed LED on the bomber fuse charm
            const float blink = 0.55f + 0.45f * std::sin(static_cast<float>(gameTime) * 10.0f);
            hud.drawCircleAA(Vector2{mx + 0.16f * dim, my - 0.15f * dim}, std::max(2.0f, 2.5f * m),
                             withAlpha(Color{255, 62, 48, 255}, blink * alpha));
        }
    }

    if (isTrophy) {
        const float badgeH = std::max(10.0f, std::round(12.0f * m));
        ico.drawWithShadow("trophy", box.x + box.width - ico.width("trophy", badgeH) - 3.5f * m, box.y + 3.5f * m,
                           badgeH, withAlpha(Color{255, 214, 78, 255}, alpha));
    }

    DrawRectangleLinesEx(box, std::max(1.0f, 1.3f * m), withAlpha(accentCol, 0.85f * alpha));
}

// Draws a real GPU PBR weapon skin swatch (256x144 sRGB texture) or rich metallic fallback.
void drawSkinUnlockPreview(const Hud& hud, Rectangle box, const AttachmentValues& att,
                           const std::unordered_map<std::string, unsigned int>* skinTextures, float alpha, float m) {
    unsigned int texId = 0;
    if (skinTextures) {
        const auto it = skinTextures->find(att.id);
        if (it != skinTextures->end()) texId = it->second;
    }
    if (texId != 0) {
        Texture2D tex{};
        tex.id = texId;
        tex.width = 256;
        tex.height = 144;
        tex.mipmaps = 1;
        tex.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
        // OpenGL FBO texture is upside-down: flip vertically via negative source height.
        const Rectangle src{0.0f, 0.0f, 256.0f, -144.0f};
        DrawTexturePro(tex, src, box, Vector2{0.0f, 0.0f}, 0.0f, withAlpha(WHITE, alpha));
    } else {
        const unsigned int hex = att.hasColor ? att.color : 0x5E6670u;
        DrawRectangleGradientV(static_cast<int>(box.x), static_cast<int>(box.y), static_cast<int>(box.width),
                               static_cast<int>(box.height), scaleRgbColor(hex, 1.18f, alpha),
                               scaleRgbColor(hex, 0.62f, alpha));
    }
    // Crisp specular edge highlight at top & colored border
    DrawRectangleRec(Rectangle{box.x + 1.0f, box.y + 1.0f, std::max(0.0f, box.width - 2.0f), std::max(1.0f, 1.5f * m)},
                     withAlpha(Color{255, 255, 255, 85}, alpha));
    const bool special =
        att.skinCategory == SkinCategory::Animated || att.skinCategory == SkinCategory::Reactive;
    const Color rim = special ? Color{255, 212, 118, 255} : Color{230, 185, 255, 255};
    DrawRectangleLinesEx(box, std::max(1.1f, 1.4f * m), withAlpha(rim, 0.88f * alpha));
    (void)hud;
}

// Draws a single diagonal translucent stripe analytically clipped to clipRect (no FBO/DPI scissor issues).
void drawClippedDiagonalBand(Rectangle clip, float xc, float bandWidth, float slant, Color color) {
    if (clip.width < 2.0f || clip.height < 2.0f || bandWidth <= 0.5f || color.a == 0) return;
    const float halfW = 0.5f * bandWidth;
    const float halfSlant = 0.5f * slant;
    const float xMin = clip.x;
    const float xMax = clip.x + clip.width;
    const float y0 = clip.y;
    const float y1 = clip.y + clip.height;

    // Convex quad in screen-space CCW order: TL -> BL -> BR -> TR.
    Vector2 polyA[8] = {
        Vector2{xc - halfW + halfSlant, y0},
        Vector2{xc - halfW - halfSlant, y1},
        Vector2{xc + halfW - halfSlant, y1},
        Vector2{xc + halfW + halfSlant, y0},
    };
    int countA = 4;

    auto clipPlaneX = [](const Vector2* in, int inCount, Vector2* out, float planeX, bool keepGreater) -> int {
        int outCount = 0;
        if (inCount < 3) return 0;
        auto inside = [&](const Vector2& p) { return keepGreater ? (p.x >= planeX) : (p.x <= planeX); };
        Vector2 prev = in[inCount - 1];
        bool prevIn = inside(prev);
        for (int i = 0; i < inCount; ++i) {
            const Vector2 cur = in[i];
            const bool curIn = inside(cur);
            if (curIn != prevIn) {
                const float dx = cur.x - prev.x;
                const float t = (std::abs(dx) > 1e-5f) ? ((planeX - prev.x) / dx) : 0.0f;
                if (outCount < 8) out[outCount++] = Vector2{planeX, prev.y + t * (cur.y - prev.y)};
            }
            if (curIn && outCount < 8) out[outCount++] = cur;
            prev = cur;
            prevIn = curIn;
        }
        return outCount;
    };

    Vector2 polyB[8];
    const int countB = clipPlaneX(polyA, countA, polyB, xMin, true);
    const int countC = clipPlaneX(polyB, countB, polyA, xMax, false);
    if (countC < 3) return;

    for (int i = 1; i + 1 < countC; ++i) {
        const Vector2 a = polyA[0];
        const Vector2 b = polyA[i];
        const Vector2 c = polyA[i + 1];
        const float cross = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        if (cross < 0.0f) DrawTriangle(a, b, c, color);
        else if (cross > 0.0f) DrawTriangle(a, c, b, color);
    }
}

// Layered soft diagonal sheen + crisp core glint sweeping across a clipped rect.
void drawLayeredSheen(Rectangle clip, float progress, float bandWidth, float slant, Color coreCol, Color tintCol) {
    if (progress <= 0.0f || progress >= 1.0f || clip.width < 4.0f || clip.height < 4.0f) return;
    const float halfSpan = 0.5f * (bandWidth + slant);
    const float xc = (clip.x - halfSpan) + progress * (clip.width + 2.0f * halfSpan);
    // Soft wide outer halo, mid gloss, crisp specular core, and subtle trailing accent line.
    drawClippedDiagonalBand(clip, xc, bandWidth, slant, withAlpha(tintCol, 0.36f));
    drawClippedDiagonalBand(clip, xc, bandWidth * 0.58f, slant, withAlpha(coreCol, 0.45f));
    drawClippedDiagonalBand(clip, xc + bandWidth * 0.06f, bandWidth * 0.22f, slant, withAlpha(coreCol, 0.88f));
    drawClippedDiagonalBand(clip, xc - bandWidth * 0.56f, bandWidth * 0.14f, slant, withAlpha(tintCol, 0.55f));
}

} // namespace

bool Hud::drawLeftStatusBar(const char* icon, const std::string& label, const std::string& rightText, float ratio,
                            Color accent, float m, float fontSize) {
    LeftStatusItem item;
    item.icon = icon ? icon : "";
    item.label = label;
    item.rightText = rightText;
    item.ratio = ratio;
    item.accent = accent;
    item.m = m;
    item.fontSize = fontSize;
    leftRailQueue_.push_back(std::move(item));
    return true;
}

void Hud::flushLeftStatusRail() {
    if (leftRailQueue_.empty()) return;
    Icons& ico = icons();
    float y = std::max(topLeftOccupiedUntil_, leftRailCursor_);
    for (const LeftStatusItem& item : leftRailQueue_) {
        const float m = item.m;
        const float barH = std::round(32.0f * m);
        const float gap = std::round(5.0f * m);
        if (bottomLeftFreeFrom_ > 0.0f && y + barH > bottomLeftFreeFrom_ - 8.0f * m) {
            break;
        }
        const float x = std::round(36.0f * m);
        const float gLbl = std::max(12.0f, std::round(0.76f * item.fontSize));
        const float gRight = std::max(12.0f, std::round(0.74f * item.fontSize));
        const float icoH = std::round(17.0f * m);
        const float icoW = !item.icon.empty() ? (ico.width(item.icon.c_str(), icoH) + 7.0f * m) : 0.0f;
        const float rightW = item.rightText.empty() ? 0.0f : (textWidth(item.rightText, gRight) + 10.0f * m);
        const float desiredW = 14.0f * m + icoW + textWidth(item.label, gLbl) + rightW + 10.0f * m;
        const float minW = 256.0f * m; // aligned cleanly with co-op team cards
        const float maxW = 304.0f * m;
        const float w = std::round(std::clamp(desiredW, minW, maxW));

        DrawRectangleRec(Rectangle{x, y, w, barH}, Color{10, 14, 20, 206});
        DrawRectangleRec(Rectangle{x, y, std::max(3.0f, 3.5f * m), barH}, item.accent);
        DrawRectangleLinesEx(Rectangle{x, y, w, barH}, 1.0f, withAlpha(item.accent, 0.56f));

        const float contentMidY = y + (item.ratio >= 0.0f ? 0.45f : 0.50f) * barH;
        float cx = x + 10.0f * m;
        if (!item.icon.empty()) {
            cx += ico.drawWithShadow(item.icon.c_str(), cx, contentMidY - 0.5f * icoH, icoH, item.accent) + 7.0f * m;
        }
        const float maxLblW = std::max(30.0f * m, (x + w - 9.0f * m - rightW) - cx);
        const std::string fitLabel = truncateHudText(*this, item.label, gLbl, maxLblW);
        text(fitLabel, cx, contentMidY - 0.5f * gLbl, gLbl, WHITE_COL);
        if (!item.rightText.empty()) {
            const float rw = textWidth(item.rightText, gRight);
            text(item.rightText, x + w - 9.0f * m - rw, contentMidY - 0.5f * gRight, gRight, item.accent);
        }
        if (item.ratio >= 0.0f) {
            const float pH = std::max(2.5f, 3.0f * m);
            const float pX = x + 4.0f * m;
            const float pW = w - 8.0f * m;
            const float pY = y + barH - pH - 1.5f * m;
            DrawRectangleRec(Rectangle{pX, pY, pW, pH}, Color{0, 0, 0, 150});
            DrawRectangleRec(Rectangle{pX, pY, pW * std::clamp(item.ratio, 0.0f, 1.0f), pH}, item.accent);
        }

        y += barH + gap;
    }
    leftRailCursor_ = y;
    leftRailQueue_.clear();
}

void Hud::drawUnlockToasts(const std::vector<HudUnlockToast>& toasts, const Values* values,
                           const std::unordered_map<std::string, unsigned int>* skinTextures, int width, int height,
                           float hudScale, double gameTime) {
    if (toasts.empty() || width <= 0 || height <= 0) return;

    const float scale = std::clamp(hudScale, 0.75f, 1.50f);
    const float m = scale_ * scale;
    const float smallF = smallSize_ * scale;
    const float cx = 0.5f * static_cast<float>(width);
    const float cy = 0.5f * static_cast<float>(height);

    // Filter up to 4 visible toasts.
    std::vector<const HudUnlockToast*> visible;
    visible.reserve(4);
    for (const HudUnlockToast& t : toasts) {
        if (t.age < 0.0f || t.age > t.duration || t.text.empty()) continue;
        visible.push_back(&t);
        if (visible.size() >= 4u) break;
    }
    if (visible.empty()) return;

    const float cardH = std::round(66.0f * m);
    const float gapX = std::round(14.0f * m);
    const float gapY = std::round(10.0f * m);
    // Start cleanly below whatever occupies top-center (compass, wave, risk, special wave, boss bar, banners).
    const float startY = std::max(topOccupiedUntil_ + 8.0f * m, 36.0f * m);
    // Hard ceiling above crosshair so toasts NEVER cover aim or center combat warnings.
    const float maxBottomY = cy - 72.0f * m;
    const float availH = maxBottomY - startY;
    if (availH < cardH * 0.75f) return;

    // Use 2 columns when >= 2 toasts are active so even 4 simultaneous unlocks stay compact vertically.
    const int cols = (visible.size() >= 2u && static_cast<float>(width) >= 920.0f * m) ? 2 : 1;
    const int maxRows = std::max(1, static_cast<int>(std::floor((availH + gapY) / (cardH + gapY))));
    const std::size_t maxShown = std::min(visible.size(), static_cast<std::size_t>(cols * maxRows));

    // Keep clear of Left Rail (~340*m) and Right Killfeed/Killstreaks (~340*m).
    const float safeSpanW = std::max(320.0f * m, static_cast<float>(width) - 660.0f * m);
    const float maxCardW = (cols == 2) ? std::min(408.0f * m, std::floor(0.5f * (safeSpanW - gapX)))
                                       : std::min(460.0f * m, safeSpanW);
    const float minCardW = std::min(maxCardW, 310.0f * m);

    const float gHeader = std::max(11.0f, std::round(0.64f * smallF));
    const float gTitle = std::max(13.5f, std::round(0.94f * smallF));
    const float gSub = std::max(11.5f, std::round(0.72f * smallF));
    Icons& ico = icons();

    struct CardInfo {
        const HudUnlockToast* toast = nullptr;
        const AttachmentValues* att = nullptr;
        const ProfileItemValues* prof = nullptr;
        std::string header;
        std::string title;
        std::string subtitle;
        float previewW = 0.0f;
        float previewH = 0.0f;
        float cardW = 0.0f;
    };

    std::vector<CardInfo> cards;
    cards.reserve(maxShown);
    for (std::size_t i = 0; i < maxShown; ++i) {
        const HudUnlockToast& t = *visible[i];
        CardInfo ci;
        ci.toast = &t;

        if (values && !t.itemId.empty()) {
            const WeaponClass wc = (t.weapon >= 0 && t.weapon < WEAPON_COUNT)
                                       ? static_cast<WeaponClass>(t.weapon)
                                       : WeaponClass::AssaultRifle;
            ci.att = findAttachment(*values, t.itemId, wc);
            if (!ci.att) ci.att = findAttachment(*values, t.itemId, WeaponClass::AssaultRifle);
            if (!ci.att) ci.prof = findProfileItem(*values, t.itemId);
        }

        // Category header + clean title / subtitle + preview dimensions
        if (ci.att && ci.att->slot == Slot::Cosmetic) {
            ci.header = T("unlock.skin_unlocked", "WEAPON SKIN UNLOCKED");
            ci.title = Tw(ci.att->name);
            const std::string cat = Tw(skinCategoryName(ci.att->skinCategory));
            if (values && t.weapon >= 0 && t.weapon < WEAPON_COUNT) {
                ci.subtitle = Tw(values->baseWeapon(static_cast<WeaponClass>(t.weapon)).name) + "  ·  " + cat;
            } else {
                ci.subtitle = cat;
            }
            ci.previewW = std::round(84.0f * m);
            ci.previewH = std::round(48.0f * m);
        } else if (ci.att && ci.att->slot == Slot::Charm) {
            const bool isTrophy = ci.att->id.rfind("trophy_", 0) == 0;
            ci.header = isTrophy ? T("unlock.trophy_unlocked", "TROPHY CHARM UNLOCKED")
                                 : T("unlock.charm_unlocked", "CHARM UNLOCKED");
            ci.title = Tw(ci.att->name);
            ci.subtitle = isTrophy ? T("workbench.trophy_charm", "Trophy Charm")
                                   : T("workbench.player_level_charm", "Player Level Charm");
            ci.previewW = std::round(54.0f * m);
            ci.previewH = std::round(48.0f * m);
        } else if (ci.prof) {
            ci.header = T("unlock.profile_unlocked", "PROFILE UNLOCKED");
            ci.title = Tw(ci.prof->name);
            if (ci.prof->kind == ProfileKind::Banner) {
                ci.previewW = std::round(84.0f * m);
                ci.previewH = std::round(44.0f * m);
                ci.subtitle = T("profile.banner", "Banner");
            } else if (ci.prof->kind == ProfileKind::Picture) {
                ci.previewW = std::round(48.0f * m);
                ci.previewH = std::round(48.0f * m);
                ci.subtitle = T("profile.profile_picture", "Profile Picture");
            } else if (ci.prof->kind == ProfileKind::Skin) {
                ci.previewW = std::round(54.0f * m);
                ci.previewH = std::round(48.0f * m);
                ci.subtitle = T("profile.skin", "Skin");
            } else {
                ci.previewW = std::round(64.0f * m);
                ci.previewH = std::round(48.0f * m);
                ci.subtitle = T("profile.accessory", "Accessory");
            }
        } else {
            switch (t.kind) {
            case UnlockToastKind::Camo: ci.header = T("unlock.skin_unlocked", "WEAPON SKIN UNLOCKED"); break;
            case UnlockToastKind::Trophy: ci.header = T("unlock.trophy_unlocked", "TROPHY CHARM UNLOCKED"); break;
            case UnlockToastKind::Profile: ci.header = T("unlock.profile_unlocked", "PROFILE UNLOCKED"); break;
            case UnlockToastKind::WeaponLevel: ci.header = T("unlock.weapon_level", "WEAPON LEVEL UP"); break;
            case UnlockToastKind::Challenge: ci.header = T("unlock.challenge_done", "CHALLENGE COMPLETED"); break;
            case UnlockToastKind::PlayerLevel:
            default: ci.header = T("unlock.player_level", "PLAYER LEVEL UP"); break;
            }
            ci.title = t.text;
            ci.previewW = std::round(46.0f * m);
            ci.previewH = std::round(46.0f * m);
        }

        const float textW = std::max({textWidth(ci.header, gHeader), textWidth(ci.title, gTitle),
                                      ci.subtitle.empty() ? 0.0f : textWidth(ci.subtitle, gSub)});
        const float idealW = 14.0f * m + ci.previewW + 12.0f * m + textW + 16.0f * m;
        ci.cardW = std::round(std::clamp(idealW, minCardW, maxCardW));
        cards.push_back(std::move(ci));
    }

    float bottomMost = startY;
    const std::size_t rows = (cards.size() + static_cast<std::size_t>(cols) - 1u) / static_cast<std::size_t>(cols);
    for (std::size_t r = 0; r < rows; ++r) {
        const std::size_t first = r * static_cast<std::size_t>(cols);
        const std::size_t count = std::min(static_cast<std::size_t>(cols), cards.size() - first);
        float rowW = 0.0f;
        for (std::size_t c = 0; c < count; ++c) {
            rowW += cards[first + c].cardW;
            if (c + 1 < count) rowW += gapX;
        }
        float rx = std::round(cx - 0.5f * rowW);
        const float baseY = std::round(startY + static_cast<float>(r) * (cardH + gapY));

        for (std::size_t c = 0; c < count; ++c) {
            const std::size_t cardIdx = first + c;
            const CardInfo& ci = cards[cardIdx];
            const HudUnlockToast& t = *ci.toast;

            // Slight cascade stagger when multiple unlock cards arrive together in one burst.
            int burstRank = 0;
            for (std::size_t prev = 0; prev < cardIdx; ++prev) {
                if (std::abs(cards[prev].toast->age - t.age) < 0.25f) ++burstRank;
            }
            const float stagger = static_cast<float>(burstRank) * 0.06f;
            const float localAge = t.age - stagger;
            if (localAge < 0.0f) {
                rx += ci.cardW + gapX;
                continue;
            }

            // Crisp elastic/overshoot pop-in + cubic slide-in over the first ~0.36 s.
            const float enterP = std::clamp(localAge / 0.36f, 0.0f, 1.0f);
            const float invEnter = 1.0f - enterP;
            const float enterCubic = 1.0f - invEnter * invEnter * invEnter;
            const float backU = enterP - 1.0f;
            // Smooth easeOutBack: rises from 0.82 -> ~1.036 peak at ~0.19 s -> settles cleanly to 1.00 at 0.36 s.
            const float backCurve = 1.0f + 3.6f * backU * backU * backU + 2.6f * backU * backU;
            const float scaleIn = 0.82f + 0.18f * backCurve;
            const float fadeIn = smoothstep(localAge / 0.13f);
            const float enterSlideY = (1.0f - enterCubic) * (-18.0f * m);

            // Smooth ease-out fade + gentle upward float + slight shrink on exit (last ~0.55 s).
            const float exitDur = 0.55f;
            const float exitStart = std::max(0.45f, t.duration - exitDur);
            const float exitP = std::clamp((t.age - exitStart) / exitDur, 0.0f, 1.0f);
            const float exitEase = exitP * exitP * (3.0f - 2.0f * exitP);
            const float fadeOut = 1.0f - exitEase;
            const float scaleOut = 1.0f - 0.045f * exitEase;
            const float exitSlideY = -12.0f * m * (exitP * exitP);

            const float alpha = std::clamp(fadeIn * fadeOut, 0.0f, 1.0f);
            if (alpha <= 0.01f) {
                rx += ci.cardW + gapX;
                continue;
            }

            const float animScale = scaleIn * scaleOut;
            const float slideY = enterSlideY + exitSlideY;
            const bool settled = std::abs(animScale - 1.0f) < 0.001f && std::abs(slideY) < 0.05f;
            const float cardCx = rx + 0.5f * ci.cardW;
            const float cardCy = baseY + slideY + 0.5f * cardH;
            const float sW = settled ? ci.cardW : (ci.cardW * animScale);
            const float sH = settled ? cardH : (cardH * animScale);
            const float bx = settled ? rx : (cardCx - 0.5f * sW);
            const float by = settled ? baseY : (cardCy - 0.5f * sH);
            const Color accent = t.color;

            // Warm gold-tinted arrival glow for trophies & animated/reactive skins, bright accent for others.
            const bool goldenHighlight =
                (t.kind == UnlockToastKind::Trophy) ||
                (ci.att && ci.att->slot == Slot::Cosmetic &&
                 (ci.att->skinCategory == SkinCategory::Animated || ci.att->skinCategory == SkinCategory::Reactive));
            const Color glowCol = goldenHighlight ? Color{255, 214, 96, 255} : lighten(accent, 0.25f);
            const float arrivalEnv = 1.0f - smoothstep((localAge - 0.14f) / 1.25f);
            const float pulseWave =
                0.5f + 0.5f * std::sin(static_cast<float>(gameTime) * 6.5f - static_cast<float>(cardIdx) * 0.85f);
            const float glowStrength = (arrivalEnv * (0.62f + 0.38f * pulseWave) + 0.16f * pulseWave) * alpha;

            // Soft luminous outer arrival glow (fill-feathered, tightly bounded so adjacent cards keep clean gaps).
            if (glowStrength > 0.015f) {
                const float padOuter = 4.0f * m * animScale;
                const float padInner = 2.0f * m * animScale;
                drawRoundedRectAA(Rectangle{bx - padOuter, by - padOuter, sW + 2.0f * padOuter, sH + 2.0f * padOuter},
                                  0.20f, 0.0f, withAlpha(glowCol, 0.14f * glowStrength), Color{0, 0, 0, 0});
                drawRoundedRectAA(Rectangle{bx - padInner, by - padInner, sW + 2.0f * padInner, sH + 2.0f * padInner},
                                  0.17f, std::max(1.0f, 1.2f * m), withAlpha(glowCol, 0.20f * glowStrength),
                                  withAlpha(glowCol, 0.22f * glowStrength));
            }

            // Card container with crisp border, left accent strip & luminous top rim.
            const Color borderCol = arrivalEnv > 0.02f ? lighten(accent, 0.28f * arrivalEnv) : accent;
            const float borderAlpha = std::clamp((0.80f + 0.20f * arrivalEnv) * alpha, 0.0f, 1.0f);
            drawRoundedRectAA(Rectangle{bx, by, sW, sH}, 0.14f,
                              std::max(1.2f, (1.4f + 0.45f * arrivalEnv) * m * animScale),
                              withAlpha(Color{10, 14, 21, 234}, alpha), withAlpha(borderCol, borderAlpha));
            DrawRectangleRec(Rectangle{bx + 1.0f, by + 4.0f * m * animScale, std::max(3.5f, 4.0f * m * animScale),
                                       std::max(0.0f, sH - 8.0f * m * animScale)},
                             withAlpha(borderCol, alpha));
            DrawRectangleRec(Rectangle{bx + 6.0f * m * animScale, by + 1.5f * m * animScale,
                                       std::max(0.0f, sW - 12.0f * m * animScale), std::max(1.0f, 1.6f * m * animScale)},
                             withAlpha(Color{255, 255, 255, static_cast<unsigned char>(38 + 44 * arrivalEnv)}, alpha));

            // Subtle diagonal sheen sweep across the card interior on arrival (kept behind text for crispness).
            if (localAge >= 0.14f && localAge <= 0.96f) {
                const float rawP = (localAge - 0.14f) / 0.82f;
                const float easedP = rawP * rawP * (3.0f - 2.0f * rawP);
                const float env = std::sin(rawP * PI);
                const Rectangle innerCard{bx + 2.0f * m, by + 2.0f * m, std::max(0.0f, sW - 4.0f * m),
                                          std::max(0.0f, sH - 4.0f * m)};
                drawLayeredSheen(innerCard, easedP, 50.0f * m * animScale, 30.0f * m * animScale,
                                 withAlpha(Color{255, 255, 255, 255}, 0.22f * env * alpha),
                                 withAlpha(glowCol, 0.18f * env * alpha));
            }

            // Left preview box (scales cleanly with the pop-in curve).
            const float pvW = settled ? ci.previewW : (ci.previewW * animScale);
            const float pvH = settled ? ci.previewH : (ci.previewH * animScale);
            const Rectangle pv{settled ? std::round(bx + 12.0f * m) : (bx + 12.0f * m * animScale),
                               settled ? std::round(by + 0.5f * (sH - pvH)) : (cardCy - 0.5f * pvH),
                               pvW, pvH};
            const float mCard = m * animScale;
            if (ci.att && ci.att->slot == Slot::Cosmetic) {
                drawSkinUnlockPreview(*this, pv, *ci.att, skinTextures, alpha, mCard);
            } else if (ci.att && ci.att->slot == Slot::Charm) {
                drawCharmUnlockPreview(*this, pv, *ci.att, alpha, mCard, gameTime);
            } else if (ci.prof && values) {
                if (ci.prof->kind == ProfileKind::Picture) {
                    drawProfilePicture(*values, ci.prof->id, pv.x, pv.y, pv.width, alpha);
                } else if (ci.prof->kind == ProfileKind::Banner) {
                    drawProfileBanner(*values, ci.prof->id, skinTextures, pv, alpha);
                    DrawRectangleLinesEx(pv, std::max(1.0f, 1.2f * mCard), withAlpha(accent, 0.85f * alpha));
                } else if (ci.prof->kind == ProfileKind::Skin) {
                    // 3-tone operator uniform palette swatch + crisp operator silhouette
                    const unsigned int cTop =
                        (ci.prof->palette.size() > 1 && ci.prof->palette[1] != 0u) ? ci.prof->palette[1] : ci.prof->color;
                    const unsigned int cMid =
                        (ci.prof->palette.size() > 7 && ci.prof->palette[7] != 0u) ? ci.prof->palette[7] : ci.prof->color;
                    const unsigned int cBand = ci.prof->stripe != 0u ? ci.prof->stripe : ci.prof->color;
                    const float hTop = std::round(pv.height * 0.44f);
                    const float hMid = std::round(pv.height * 0.36f);
                    const float hBot = pv.height - hTop - hMid;
                    DrawRectangleRec(Rectangle{pv.x, pv.y, pv.width, hTop}, scaleRgbColor(cTop, 1.0f, alpha));
                    DrawRectangleRec(Rectangle{pv.x, pv.y + hTop, pv.width, hMid}, scaleRgbColor(cMid, 1.0f, alpha));
                    DrawRectangleRec(Rectangle{pv.x, pv.y + hTop + hMid, pv.width, hBot},
                                     scaleRgbColor(cBand, 1.0f, alpha));
                    ico.drawCentered("person", pv.x + 0.5f * pv.width, pv.y + 0.5f * pv.height,
                                     std::round(0.62f * pv.height), withAlpha(Color{248, 250, 252, 235}, alpha));
                    DrawRectangleLinesEx(pv, std::max(1.0f, 1.3f * mCard), withAlpha(accent, 0.85f * alpha));
                } else {
                    if (!drawProfileAccessory(*values, ci.prof->id, skinTextures, pv, alpha)) {
                        DrawRectangleGradientV(static_cast<int>(pv.x), static_cast<int>(pv.y), static_cast<int>(pv.width),
                                               static_cast<int>(pv.height), withAlpha(Color{24, 30, 42, 240}, alpha),
                                               withAlpha(Color{11, 15, 22, 240}, alpha));
                        const unsigned int hex = ci.prof->color ? ci.prof->color : 0x78E1EB;
                        drawCircleAA(Vector2{pv.x + 0.5f * pv.width, pv.y + 0.5f * pv.height}, 0.34f * pv.height,
                                     scaleRgbColor(hex, 1.0f, 0.25f * alpha));
                        const char* sym = ci.prof->icon.empty() ? "person" : ci.prof->icon.c_str();
                        ico.drawCentered(sym, pv.x + 0.5f * pv.width, pv.y + 0.5f * pv.height,
                                         std::round(0.54f * pv.height), scaleRgbColor(hex, 1.15f, alpha));
                    }
                    DrawRectangleLinesEx(pv, std::max(1.0f, 1.3f * mCard), withAlpha(accent, 0.85f * alpha));
                }
            } else {
                // Styled accent medallion for weapon/player level-up or challenge
                drawRoundedRectAA(pv, 0.22f, std::max(1.0f, 1.3f * mCard), withAlpha(accent, 0.14f * alpha),
                                  withAlpha(accent, 0.72f * alpha));
                const char* badgeIcon = "xp";
                if (t.kind == UnlockToastKind::Challenge) badgeIcon = "challenge";
                else if (t.kind == UnlockToastKind::WeaponLevel && t.weapon >= 0 && t.weapon < WEAPON_COUNT)
                    badgeIcon = hud_internal::weaponIcon(t.weapon);
                else if (t.kind == UnlockToastKind::Trophy) badgeIcon = "trophy";
                else if (t.kind == UnlockToastKind::Camo) badgeIcon = "slot_cosmetic";
                const float aspect = std::max(ico.aspectRatio(badgeIcon), 0.1f);
                const float ih = aspect > 1.2f ? std::round((0.76f * pv.width) / aspect) : std::round(0.56f * pv.height);
                ico.drawCentered(badgeIcon, pv.x + 0.5f * pv.width, pv.y + 0.5f * pv.height, ih,
                                 withAlpha(accent, alpha));
            }

            // Focused diagonal specular glint sweeping across the unlocked preview swatch (initial + gentle repeat).
            auto drawPreviewGlint = [&](float startT, float dur, float intensity) {
                if (localAge < startT || localAge > startT + dur) return;
                const float rawP = (localAge - startT) / dur;
                const float easedP = rawP * rawP * (3.0f - 2.0f * rawP);
                const float env = std::sin(rawP * PI);
                const Rectangle innerPv{pv.x + 1.0f, pv.y + 1.0f, std::max(0.0f, pv.width - 2.0f),
                                        std::max(0.0f, pv.height - 2.0f)};
                drawLayeredSheen(innerPv, easedP, 22.0f * mCard, 18.0f * mCard,
                                 withAlpha(Color{255, 255, 255, 255}, intensity * env * alpha),
                                 withAlpha(glowCol, 0.55f * intensity * env * alpha));
            };
            drawPreviewGlint(0.20f, 0.68f, 0.46f);
            drawPreviewGlint(2.25f, 0.65f, 0.26f);

            // Right text column
            const float sHeader = settled ? gHeader : std::max(9.0f, gHeader * animScale);
            const float sTitle = settled ? gTitle : std::max(10.5f, gTitle * animScale);
            const float sSub = settled ? gSub : std::max(9.0f, gSub * animScale);
            const float tx = pv.x + pv.width + 12.0f * mCard;
            const float maxTxtW = std::max(40.0f * mCard, (bx + sW - 12.0f * mCard) - tx);
            const std::string fitHeader = truncateHudText(*this, ci.header, sHeader, maxTxtW);
            const std::string fitTitle = truncateHudText(*this, ci.title, sTitle, maxTxtW);
            if (!ci.subtitle.empty()) {
                const float totalTextH = sHeader + 3.0f * mCard + sTitle + 3.0f * mCard + sSub;
                const float ty0 = by + 0.5f * (sH - totalTextH);
                text(fitHeader, tx, ty0, sHeader, withAlpha(borderCol, alpha));
                text(fitTitle, tx, ty0 + sHeader + 3.0f * mCard, sTitle, withAlpha(WHITE_COL, alpha));
                const std::string fitSub = truncateHudText(*this, ci.subtitle, sSub, maxTxtW);
                text(fitSub, tx, ty0 + sHeader + 3.0f * mCard + sTitle + 3.0f * mCard, sSub,
                     withAlpha(Color{202, 212, 224, 255}, 0.90f * alpha));
            } else {
                const float totalTextH = sHeader + 5.0f * mCard + sTitle;
                const float ty0 = by + 0.5f * (sH - totalTextH);
                text(fitHeader, tx, ty0, sHeader, withAlpha(borderCol, alpha));
                text(fitTitle, tx, ty0 + sHeader + 5.0f * mCard, sTitle, withAlpha(WHITE_COL, alpha));
            }

            bottomMost = std::max(bottomMost, baseY + cardH);
            rx += ci.cardW + gapX;
        }
    }

    occupyTopUntil(bottomMost + 6.0f * m);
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
    const float perfReserve = (e && e->perfOverlay > PERF_OFF) ? std::round(44.0f * scale_) : 0.0f;
    topLeftOccupiedUntil_ = std::max(margin, perfReserve);
    leftRailCursor_ = topLeftOccupiedUntil_;
    leftRailQueue_.clear();
    bottomLeftFreeFrom_ = static_cast<float>(height) - margin;
    topRightOccupiedUntil_ = margin;
    bottomRightFreeFrom_ = static_cast<float>(height) - margin;
    bottomCenterFreeFrom_ = static_cast<float>(height) - margin;
    belowCrosshairOccupiedUntil_ = cy + 36.0f * m;
    aboveCrosshairFreeFrom_ = cy - 78.0f * m;
    compassCenterY_ = margin + 12.0f * m;
    compassWidth_ = 440.0f * m;
    lastWidth_ = width;
    lastHeight_ = height;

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

    const bool hsNoOptic = hs.knifeEquipped || hs.mortarAiming || hs.ksAirstrike.napalmAiming ||
                           hs.ksJuggernaut.suitActive ||
                           hs.overdrive.tempWeapon == OverdriveTempWeapon::ForbiddenMinigun;
    const bool psNoOptic = ps.knifeEquipped || ps.mortarAiming || ps.ksAirstrike.napalmAiming ||
                           ps.ksJuggernaut.suitActive ||
                           ps.overdrive.tempWeapon == OverdriveTempWeapon::ForbiddenMinigun;
    const bool spectatorView =
        spectatorHud && extras.spectatorFirstPerson && extras.hasSpectatorWeapon && !hsNoOptic;
    const bool sightActive = spectatorView || (!ps.dead && !psNoOptic);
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

    // Exact Z-order of HUD layers:
    // 0. Death backdrop (strictly behind all HUD/UI elements so it never darkens banners or cards)
    // 1. Core combat & status (sets top-center, bottom-left, top-right, bottom-right bounds)
    // 2. Co-op squad & hints (sets top-left squad/sandbox & bottom-center control-hint bounds)
    // 3. Extensions (left-edge active rail, boss bar, prompts, killstreaks, field upgrades, subtitles)
    // 4. Transient center banners (wave start, countdown, checkpoint, multi-kill streaks below top bars)
    // 5. Scoreboard & non-PvP death text / flash overlay
    drawHudDeathBackdrop(frame);
    hud_internal::drawHudCombat(frame);
    hud_internal::drawHudStatus(frame);
    hud_internal::drawHudCoop(frame);
    hud_internal::drawHudHints(frame);
    drawHudExtensions(frame);
    flushLeftStatusRail();
    hud_internal::drawHudCenterBanners(frame);
    hud_internal::drawHudScoreboard(frame);
    drawHudDeathAndFlash(frame);
}

} // namespace milly
