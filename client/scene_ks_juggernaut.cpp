// Group "juggernaut": Rendering of the Juggernaut suit with the new Minigun (client/weapons/minigun.cpp).
//   - 1st-person: Minigun at the hip, hands on pistol grip and carry handle, barrels spin with spin-up,
//     muzzle flash, equip gesture (minigun rises from below) (drawFirstPersonKsJuggernaut)
//   - 3rd-person: Co-op teammates in suit carry the same Minigun (drawTeammateWeaponKsJuggernaut)
//   - Enemy Juggernaut: same Minigun, with heat glow, red targeting laser eye, and muzzle flash (drawEnemyMinigun)
//   - Lights: Muzzle flash of own suit and teammates (addKsJuggernautLights)
//   - HUD: Visor frame at screen edges, Minigun ammo, suit armor, and spin-up (drawHudKsJuggernaut)
//   - Audio: synthetic sounds SuitEquip/SuitUnequip/SuitStep/MinigunSpinup/Shot/SpinDown/Empty (audio.h, reserved)
// This file belongs to group "juggernaut".
//
// The Minigun model is built once per variant (with/without hands). Which parts belong to the rotating barrel cluster
// is determined by comparing two builds at different barrel rotations; when drawing, only this cluster is rotated
// around the barrel axis (Z) -- no rebuild per frame.
#include "client/arm_colors.h"
#include "client/hud_extras.h"
#include "client/icons.h"
#include "client/scene_extras.h"
#include "client/keys.h"
#include "client/text.h"
#include "client/audio_extras.h"
#include "client/weapon_model.h"
#include "client/renderer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>

namespace milly {

// Transform of the Minigun model in the weapon frame of the enemy Juggernaut (client/weapons/minigun.cpp, group juggernaut).
Mat4 enemyMinigunTransform();

namespace {

// --- Model: fixed parts and rotating barrel cluster ------------------------------------------------------------------
struct MinigunParts {
    std::vector<WeaponPart> fixed;
    std::vector<WeaponPart> rotating;
    std::vector<bool> isBarrel; // per rotating part: one of the 6 barrels (for heat glow)
    Vec3 muzzle{0.0f, 0.0f, 0.55f};
};

bool sameTransform(const Mat4& a, const Mat4& b) {
    for (int i = 0; i < 16; ++i) {
        if (std::fabs(a.m[i] - b.m[i]) > 1.0e-5f) return false;
    }
    return true;
}

const MinigunParts& minigunParts(bool hands) {
    static MinigunParts parts[2];
    static bool built[2] = {false, false};
    const int i = hands ? 1 : 0;
    if (!built[i]) {
        built[i] = true;
        WeaponPose p;
        p.hands = hands;
        WeaponModel a, b;
        buildMinigun(p, a, 0.0f);
        buildMinigun(p, b, 1.0f);
        MinigunParts& t = parts[i];
        for (std::size_t k = 0; k < a.parts.size() && k < b.parts.size(); ++k) {
            const WeaponPart& q = a.parts[k];
            if (sameTransform(q.transform, b.parts[k].transform)) {
                t.fixed.push_back(q);
            } else {
                t.rotating.push_back(q);
                // A barrel is a long cylinder (length = second column of transform, see Builder::cylinderZ).
                const float l = length(Vec3{q.transform.m[4], q.transform.m[5], q.transform.m[6]});
                t.isBarrel.push_back(q.shape == Shape::Cylinder && l > 0.4f);
            }
        }
        t.muzzle = a.muzzle;
    }
    return parts[i];
}

Instance makeInst(const Mat4& transform, unsigned int color, InstanceKind kind, Shape shape, float fade) {
    return fade > 0.0f ? makeFadedInstance(transform, color, fade, shape) : makeInstance(transform, color, kind, shape);
}

// Draws the model at `base` (weapon space -> world). rotation: angle of barrel cluster; heat 0..1 tints the barrels.
// firstPerson: The hands on the model receive the character skin colors (client/arm_colors.h).
void drawMinigunModel(std::vector<Instance>& dst, const MinigunParts& t, const Mat4& base, const Mat4& fixedBase,
                      bool withFixed, float rotation, float heat, float fade, bool firstPerson = false) {
    if (withFixed) {
        for (const WeaponPart& q : t.fixed) {
            dst.push_back(makeInst(fixedBase * q.transform, firstPerson ? armColor(q.color) : q.color, q.kind, q.shape, fade));
        }
    }
    const Mat4 rot = base * rotationZ(rotation);
    const bool hot = fade <= 0.0f && heat > 0.15f;
    const bool intense = fade <= 0.0f && heat > 0.65f;
    for (std::size_t k = 0; k < t.rotating.size(); ++k) {
        const WeaponPart& q = t.rotating[k];
        unsigned int color = q.color;
        if (hot && t.isBarrel[k]) color = intense ? 0x6E2412u : 0x45221Au;
        dst.push_back(makeInst(rot * q.transform, color, q.kind, q.shape, fade));
        if (hot && t.isBarrel[k]) {
            // Glowing barrel tips in front of the muzzle plate (visible between the front clamps)
            const Vec3 center{q.transform.m[12], q.transform.m[13], 0.0f};
            const float glow = 0.10f + 0.16f * std::clamp(heat, 0.0f, 1.0f);
            const unsigned int gc = intense ? ((k & 1) ? 0xFF8C2Cu : 0xFF5A16u) : 0xCC2E10u;
            dst.push_back(makeInstance(rot * translation({center.x, center.y, 0.512f - 0.5f * glow}) * rotationX(0.5f * PI) *
                                           scaling({0.0228f, glow, 0.0228f}),
                                       gc, InstanceKind::Emissive, Shape::Cylinder));
        }
    }
}

// Rotary muzzle flash: star of glowing spikes plus bright core, flickers over `time`.
void drawMuzzleFlash(std::vector<Instance>& dst, const Mat4& muzzle, float intensity, float time) {
    const float f = std::clamp(intensity, 0.0f, 1.5f) * (0.80f + 0.30f * std::sin(time * 61.0f));
    for (int k = 0; k < 4; ++k) {
        const float w = time * 23.0f + static_cast<float>(k) * (0.25f * PI);
        dst.push_back(makeInstance(muzzle * translation({0.0f, 0.0f, 0.06f}) * rotationZ(w) *
                                       scaling({0.24f * f, 0.032f * f, 0.20f * f}),
                                   k % 2 == 0 ? 0xFFB84Cu : 0xFF6820u, InstanceKind::Emissive));
    }
    dst.push_back(makeInstance(muzzle * translation({0.0f, 0.0f, 0.03f}) * scaling({0.09f * f, 0.09f * f, 0.12f * f}),
                               0xFFF0C8u, InstanceKind::Emissive, Shape::Bevel));
}

// Scene game time (for animations without own time parameter, e.g. teammate barrels).
double gSceneTime = 0.0;

// Co-op teammate in suit: transform in character weapon frame. The grip sits roughly at the right hand of the figure
// (-0.13 behind weapon center), the carry handle near the left; scale 0.9 (looks like 86 cm next to the figure).
Mat4 teammateMinigunTransform() {
    constexpr float S = 0.90f;
    return translation({0.0f, -0.155f, 0.2165f}) * scaling({S, S, S});
}

struct TeammateSpin {
    float angle = 0.0f, speed = 0.0f;
    double time = -1.0;
};
std::array<TeammateSpin, MAX_COOP_PLAYERS> gTeammateSpin{};

} // namespace

void appendSceneKsJuggernaut(const World& world, const GameState& s, const CameraData& camera, double gameTime,
                          SceneFrame& frame, std::vector<Instance>& noShadow) {
    (void)world;
    (void)s;
    (void)camera;
    (void)frame;
    (void)noShadow;
    gSceneTime = gameTime;
}

void appendKsJuggernautLights(const GameState& s, SceneFrame& frame, double frameTime) {
    const float t = static_cast<float>(frameTime);
    auto light = [&](Vec3 pos, float intensity) {
        if (frame.effects.lightCount >= MAX_LIGHTS) return;
        const float f = intensity * (0.75f + 0.25f * std::sin(t * 57.0f));
        PointLight l;
        l.pos = pos;
        l.color[0] = 3.4f * f;
        l.color[1] = 1.75f * f;
        l.color[2] = 0.45f * f;
        l.radius = 9.0f;
        frame.effects.lights[frame.effects.lightCount++] = l;
    };
    const PlayerState& p = s.player;
    if (p.ksJuggernaut.suitActive && p.ksJuggernaut.firing && !p.dead) {
        const Vec3 view = lookDirection(p.yaw, p.pitch);
        const Vec3 right{-std::cos(p.yaw), 0.0f, std::sin(p.yaw)};
        light(frame.camera.eye + view * 1.0f + right * 0.14f + Vec3{0.0f, -0.30f, 0.0f}, 1.0f);
    }
    for (const TeammateState& m : s.teammates) {
        if (!m.active || m.dead || (m.ksJuggernautBits & 3u) != 3u) continue;
        light(m.pos + Vec3{0.0f, 1.20f, 0.0f} + lookDirection(m.yaw, m.pitch) * 1.1f, 0.85f);
    }
}

bool drawFirstPersonKsJuggernaut(const World& world, const GameState& sView, const CameraData& camera,
                                 double targetTime, SceneFrame& frame) {
    const PlayerState& p = sView.player;
    const KsJuggernautPlayer& j = p.ksJuggernaut;
    static bool wasActive = false;
    static double equipStart = 0.0, lastTime = -1.0;
    static float angle = 0.0f, heat = 0.0f;
    if (!j.suitActive) {
        wasActive = false;
        heat = 0.0f;
        return false;
    }
    // The mortar targeting device (own killstreak) has priority; the Minigun hangs out of view then.
    if (p.mortarAiming) return false;
    const double dt = lastTime < 0.0 ? 0.0 : std::clamp(targetTime - lastTime, 0.0, 0.1);
    lastTime = targetTime;
    if (!wasActive) {
        wasActive = true;
        equipStart = targetTime;
    }
    const float equipDuration = world.values() ? std::max(world.values()->killstreaks.juggernaut.equipTime, 0.05f) : 0.8f;
    const float equip = smoothstep(std::clamp(static_cast<float>((targetTime - equipStart) / equipDuration), 0.0f, 1.0f));
    angle = std::fmod(angle + 24.0f * std::clamp(j.spinUp, 0.0f, 1.0f) * static_cast<float>(dt), 2.0f * PI);
    // Barrels heat up only after sustained fire (full after ~10 s, whole Minigun lasts ~14 s).
    heat = j.firing ? std::min(heat + static_cast<float>(dt) / 10.0f, 1.0f) : std::max(heat - static_cast<float>(dt) / 4.0f, 0.0f);

    // Hip stance bottom right; walk bob, look sway, sprint, recoil jitter, equip gesture.
    const ViewState& v = sView.view;
    const float spr = smoothstep(std::clamp(p.sprintRatio, 0.0f, 1.0f));
    const float time = static_cast<float>(targetTime);
    Vec3 pos{0.22f, -0.285f, 0.42f};
    pos.x += 0.012f * std::sin(v.bobPhase) * v.bobStrength + 0.20f * v.swayYaw + 0.05f * spr;
    pos.y += 0.010f * std::cos(2.0f * v.bobPhase) * v.bobStrength - 0.03f * v.landing - 0.07f * spr - 0.42f * (1.0f - equip);
    pos.z -= 0.014f * v.weaponKick + 0.03f * spr;
    if (j.firing) {
        pos.x += 0.0030f * std::sin(time * 97.0f);
        pos.y += 0.0030f * std::sin(time * 83.0f + 1.3f);
    }
    const float yaw = -0.10f - 0.40f * spr + 1.0f * v.swayYaw;
    const float pitch = -0.11f + 0.55f * (1.0f - equip) + 0.12f * spr + 0.9f * v.swayPitch;
    const float roll = 0.08f + 0.10f * spr;
    const Mat4 transform = cameraTransform(camera) * translation(pos) * rotationY(yaw) * rotationX(pitch) * rotationZ(roll);

    const MinigunParts& t = minigunParts(true);
    drawMinigunModel(frame.nearView, t, transform, transform, true, angle, std::max(heat - 0.25f, 0.0f) * 1.33f, 0.0f, true);
    if (j.firing) drawMuzzleFlash(frame.nearView, transform * translation(t.muzzle), 0.55f, time);
    return true;
}

bool drawTeammateWeaponKsJuggernaut(std::vector<Instance>& instances, const TeammateState& m, const Mat4& frame) {
    if ((m.ksJuggernautBits & 1u) == 0u) return false;
    const bool firing = (m.ksJuggernautBits & 2u) != 0u;
    TeammateSpin& d = gTeammateSpin[static_cast<std::size_t>(std::clamp(m.slot, 0, MAX_COOP_PLAYERS - 1))];
    const float dt = d.time < 0.0 ? 0.0f : static_cast<float>(std::clamp(gSceneTime - d.time, 0.0, 0.1));
    d.time = gSceneTime;
    d.speed = approach(d.speed, firing ? 24.0f : 0.0f, dt * (firing ? 55.0f : 26.0f));
    d.angle = std::fmod(d.angle + d.speed * dt, 2.0f * PI);
    const Mat4 transform = frame * teammateMinigunTransform();
    const MinigunParts& t = minigunParts(false);
    drawMinigunModel(instances, t, transform, transform, true, d.angle, firing ? 0.4f : 0.0f, 0.0f);
    if (firing) drawMuzzleFlash(instances, transform * translation(t.muzzle), 1.0f, static_cast<float>(gSceneTime) + 0.7f * static_cast<float>(m.slot));
    return true;
}

void drawEnemyMinigun(std::vector<Instance>& instances, const Values* values, const Mat4& frame, float fade,
                      float spinAngle, float heat) {
    (void)values;
    // Same model as the player in suit (Ammar, Board #5), fitted to the enemy's fixed hand points.
    static std::vector<WeaponPart> fixed;
    if (fixed.empty()) buildEnemyMinigunBody(fixed); // fixed parts already in figure frame, with targeting laser module
    for (const WeaponPart& q : fixed) instances.push_back(makeInst(frame * q.transform, q.color, q.kind, q.shape, fade));
    const Mat4 model = frame * enemyMinigunTransform();
    drawMinigunModel(instances, minigunParts(false), model, model, false, spinAngle, heat, fade);
    if (fade > 0.0f) return;
    // Red laser lens eye at the front of the targeting laser module (where the red beam from scene_frame.cpp starts)
    instances.push_back(makeInstance(frame * translation({0.0f, -0.095f, 0.1405f}) * scaling({0.016f, 0.016f, 0.004f}),
                                     0xFF2014, InstanceKind::Emissive, Shape::Cylinder));
    // Blazing rotary muzzle flash star during active sustained fire
    if (heat > 0.85f) drawMuzzleFlash(instances, model * translation(minigunParts(false).muzzle), 1.25f, spinAngle * 0.37f);
}

void drawHudKsJuggernaut(const HudContext& ctx) {
    const PlayerState& p = ctx.s.player;
    const KsJuggernautPlayer& j = p.ksJuggernaut;
    static bool wasActive = false;
    static double equipStart = 0.0;
    if (!j.suitActive || p.dead || p.bledOut) {
        wasActive = false;
        return;
    }
    if (!wasActive) {
        wasActive = true;
        equipStart = ctx.gameTime;
    }
    const float m = ctx.m;
    const float W = static_cast<float>(ctx.width), H = static_cast<float>(ctx.height);
    const float t = static_cast<float>(ctx.gameTime);
    const Values* values = ctx.extras.world ? ctx.extras.world->values() : nullptr;
    const float equipDuration = values ? std::max(values->killstreaks.juggernaut.equipTime, 0.05f) : 0.8f;
    const float equip = smoothstep(std::clamp(static_cast<float>(ctx.gameTime - equipStart) / equipDuration, 0.0f, 1.0f));
    const float armorRatio = j.armorMax > 0.0f ? std::clamp(j.armor / j.armorMax, 0.0f, 1.0f) : 0.0f;
    const bool critical = armorRatio < 0.30f;
    const float pulse = 0.55f + 0.45f * std::sin(t * 7.5f);
    const Color AMBER{255, 176, 58, 255};
    const Color REDWARN{255, 64, 48, 255};
    const Color line = critical ? withAlpha(REDWARN, 0.55f + 0.45f * pulse) : withAlpha(AMBER, 0.75f);
    const Color plate{10, 12, 15, 78}; // translucent: corner indicators (XP, kills, team) remain readable

    // --- Visor frame: angled armor plates in the corners, slide into view when equipping ---
    {
        const float in = 1.0f - equip; // 1 = still outside
        const float uw = 0.15f * W, uh = 0.13f * H;
        const float lw = 0.09f * W, lh = 0.09f * H;
        const float dx = in * 0.6f * uw, dy = in * 0.6f * uh;
        // top left / top right
        ctx.hud.drawTriangleAA({-dx, -dy}, {-dx, uh - dy}, {uw - dx, -dy}, plate);
        ctx.hud.drawTriangleAA({W + dx, -dy}, {W - uw + dx, -dy}, {W + dx, uh - dy}, plate);
        ctx.hud.drawLineAA({-dx, uh - dy}, {uw - dx, -dy}, std::max(1.5f, 2.2f * m), line);
        ctx.hud.drawLineAA({W + dx, uh - dy}, {W - uw + dx, -dy}, std::max(1.5f, 2.2f * m), line);
        // bottom left / bottom right (smaller so the normal HUD stays clear)
        ctx.hud.drawTriangleAA({-dx, H + dy}, {lw - dx, H + dy}, {-dx, H - lh + dy}, withAlpha(plate, 0.8f));
        ctx.hud.drawTriangleAA({W + dx, H + dy}, {W + dx, H - lh + dy}, {W - lw + dx, H + dy}, withAlpha(plate, 0.8f));
        ctx.hud.drawLineAA({-dx, H - lh + dy}, {lw - dx, H + dy}, std::max(1.2f, 1.8f * m), line);
        ctx.hud.drawLineAA({W + dx, H - lh + dy}, {W - lw + dx, H + dy}, std::max(1.2f, 1.8f * m), line);
        // dark vignette left and right (helmet visor)
        const int rw = static_cast<int>(0.06f * W);
        DrawRectangleGradientH(0, 0, rw, ctx.height, Color{0, 0, 0, 150}, Color{0, 0, 0, 0});
        DrawRectangleGradientH(ctx.width - rw, 0, rw, ctx.height, Color{0, 0, 0, 0}, Color{0, 0, 0, 150});
        if (critical) {
            const unsigned char ra = static_cast<unsigned char>(60.0f + 70.0f * pulse);
            DrawRectangleGradientV(0, 0, ctx.width, static_cast<int>(0.08f * H), Color{160, 20, 12, ra}, Color{160, 20, 12, 0});
            DrawRectangleGradientV(0, ctx.height - static_cast<int>(0.08f * H), ctx.width, static_cast<int>(0.08f * H),
                                   Color{160, 20, 12, 0}, Color{160, 20, 12, ra});
        }
    }

    // --- Left-Edge Active Status Rail: Juggernaut Suit duration & armor bar ---
    if (j.remaining > 0.0f) {
        const float maxDur = values ? std::max(values->killstreaks.juggernaut.duration, 1.0f) : 60.0f;
        const std::string rem = std::to_string(std::max(1, static_cast<int>(std::ceil(j.remaining)))) + " s";
        ctx.hud.drawLeftStatusBar("streak_juggernaut", T("events.juggernaut_suit", "Juggernaut Suit"), rem,
                                  j.remaining / maxDur, critical ? REDWARN : AMBER, m, ctx.smallFont);
    }

    // --- Bottom-right panel: replaces loadout weapon ammo while the suit is active ---
    Icons& ico = icons();
    const float margin = 24.0f * m;
    const float pw = 330.0f * m, ph = ctx.largeFont + 92.0f * m;
    const float px = W - margin - pw + 6.0f * m, py = H - margin - ph + 6.0f * m;
    ctx.hud.occupyBottomRightUntil(py - 12.0f * m);
    ctx.hud.drawRoundedRectAA(Rectangle{px, py, pw, ph}, 0.10f, 1.6f * m, Color{9, 11, 14, 255}, line);
    const float inner = px + 14.0f * m;
    const float right = px + pw - 14.0f * m;
    float y = py + 10.0f * m;
    // Title + icon
    const float icoH = std::round(22.0f * m);
    float tx = inner;
    if (ico.has("streak_juggernaut")) tx += ico.drawWithShadow("streak_juggernaut", tx, y, icoH, AMBER) + 8.0f * m;
    const std::string title = T("events.juggernaut_2", "JUGGERNAUT");
    ctx.hud.text(title, tx, y + 0.5f * (icoH - 0.86f * ctx.smallFont), 0.86f * ctx.smallFont, AMBER);
    if (j.remaining > 0.0f) {
        const std::string rem = Tf("events.s_2", "{0} s", {std::to_string(static_cast<int>(std::ceil(j.remaining)))});
        const float g = 0.80f * ctx.smallFont;
        ctx.hud.text(rem, right - ctx.hud.textWidth(rem, g), y + 0.5f * (icoH - g), g, Color{230, 230, 230, 255});
    }
    y += icoH + 8.0f * m;
    // Suit armor
    const float bh = 10.0f * m;
    const float lg = 0.70f * ctx.smallFont;
    const std::string armorText = T("events.suit", "SUIT");
    ctx.hud.text(armorText, inner, y, lg, Color{200, 214, 228, 255});
    const float bx = inner + 70.0f * m, bw = right - bx;
    DrawRectangleRec(Rectangle{bx, y + 0.5f * (lg - bh), bw, bh}, Color{40, 44, 52, 255});
    DrawRectangleRec(Rectangle{bx, y + 0.5f * (lg - bh), bw * armorRatio, bh},
                     critical ? withAlpha(REDWARN, 0.7f + 0.3f * pulse) : Color{120, 186, 255, 255});
    y += lg + 8.0f * m;
    // Spin-up
    const std::string spinText = T("events.spin_up", "SPIN-UP");
    ctx.hud.text(spinText, inner, y, lg, Color{200, 214, 228, 255});
    DrawRectangleRec(Rectangle{bx, y + 0.5f * (lg - bh), bw, bh}, Color{40, 44, 52, 255});
    const float spinUp = std::clamp(j.spinUp, 0.0f, 1.0f);
    DrawRectangleRec(Rectangle{bx, y + 0.5f * (lg - bh), bw * spinUp, bh},
                     j.firing ? Color{255, 120, 40, 255} : withAlpha(AMBER, 0.9f));
    y += lg + 6.0f * m;
    // Ammo large
    const std::string num = std::to_string(std::max(j.ammo, 0));
    const int full = values ? values->killstreaks.juggernaut.ammo : 300;
    const std::string fullText = " / " + std::to_string(full);
    const float wNum = ctx.hud.textWidth(num, ctx.largeFont), wFull = ctx.hud.textWidth(fullText, ctx.mediumFont);
    const bool low = j.ammo <= full / 5;
    ctx.hud.text(fullText, right - wFull, py + ph - ctx.mediumFont - 10.0f * m, ctx.mediumFont, withAlpha(WHITE, 0.8f));
    ctx.hud.text(num, right - wFull - wNum, py + ph - ctx.largeFont - 6.0f * m, ctx.largeFont,
                     low ? withAlpha(REDWARN, 0.6f + 0.4f * pulse) : WHITE);
    const float wsH = std::round(30.0f * m);
    if (ico.has("weapon_minigun")) {
        ico.drawWithShadow("weapon_minigun", inner, py + ph - wsH - 14.0f * m, wsH, WHITE);
    } else {
        ctx.hud.text(T("events.minigun", "MINIGUN"), inner, py + ph - lg - 16.0f * m, lg, WHITE);
    }

    // --- Bottom-center hints: equipping / firing / empty ---
    std::string hint;
    Color hc = Color{235, 235, 235, 255};
    if (equip < 0.999f) {
        hint = T("events.suit_being_equipped", "Suit being equipped …");
        hc = AMBER;
    } else if (j.ammo <= 0) {
        hint = T("events.minigun_empty_suit_being_removed", "MINIGUN EMPTY – Suit being removed");
        hc = REDWARN;
    } else if (j.spinUp <= 0.01f && j.ammo == full) {
        hint = Tf("events.hold_barrels_spin_up_then", "[{0}] hold: barrels spin up, then sustained fire  ·  No sprinting in suit",
                  {keyFor(ctx.extras, KeyAction::Fire)});
    }
    if (!hint.empty()) {
        const float g = 0.86f * ctx.smallFont;
        const float tw = ctx.hud.textWidth(hint, g);
        const float boxH = g + 10.0f * m;
        const float hx = 0.5f * (W - tw);
        const float boxY = std::min(H - margin - 155.0f * m, ctx.hud.bottomCenterUntil() - boxH);
        DrawRectangleRec(Rectangle{hx - 12.0f * m, boxY, tw + 24.0f * m, boxH}, Color{8, 10, 12, 190});
        ctx.hud.text(hint, hx, boxY + 5.0f * m, g, hc);
        ctx.hud.occupyBottomCenterUntil(boxY - 8.0f * m);
    }
}

bool ksJuggernautHudActive(KillstreakKind kind, const HudContext& ctx) {
    (void)kind;
    return ctx.s.player.ksJuggernaut.suitActive;
}

// ---------------------------------------------------------------------------------------------------------------------
// Audio: synthetic sounds (44.1 kHz, mono), deterministic (own noise generator)
// ---------------------------------------------------------------------------------------------------------------------
namespace {

constexpr double PI_D = 3.14159265358979323846;

// Motor whine with barrel rattle: frequency follows f(t); rattle = amount of mechanical rattle.
template <typename Freq>
void motor(SoundPcm& out, double duration, Freq f, double volIn, double volOut, double rattle, std::uint32_t seed) {
    constexpr double RATE = static_cast<double>(AUDIO_EXTRA_RATE);
    const int n = static_cast<int>(duration * RATE);
    out.data.resize(static_cast<std::size_t>(n));
    LcgNoise r(0x4A7C15EDu);
    r.state = seed;
    double p1 = 0.0, p2 = 0.0, pr = 0.0, lp = 0.0;
    for (int i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / RATE;
        const double u = t / duration;
        const double fr = f(u);
        p1 += 2.0 * PI_D * fr / RATE;
        p2 += 2.0 * PI_D * fr * 2.01 / RATE;
        pr += 2.0 * PI_D * (fr / 6.0) / RATE; // Barrels: 6 per revolution
        lp += 0.18 * (r.next() - lp);
        const double whine = 0.50 * std::sin(p1) + 0.22 * std::sin(p2) + 0.10 * std::sin(3.0 * p1);
        const double rat = rattle * lp * (0.5 + 0.5 * std::sin(pr * 6.0));
        const double vol = volIn + (volOut - volIn) * u;
        out.data[static_cast<std::size_t>(i)] =
            static_cast<float>(std::tanh(1.3 * vol * (whine + rat)) * fadeInOut(t, duration, 0.01, 0.06));
    }
}

} // namespace

bool generateTrackSoundKsJuggernaut(SoundId sound, SoundPcm& out) {
    constexpr double RATE = static_cast<double>(AUDIO_EXTRA_RATE);
    out.channels = 1;
    LcgNoise r(0x4A7C15EDu);
    switch (sound) {
    case SoundId::MinigunShot: {
        // Short, punchy rotary shot: crack noise + deep thump + metallic bolt clack.
        constexpr double DURATION = 0.17;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        double lp = 0.0, lp2 = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double x = r.next();
            lp += 0.35 * (x - lp);
            lp2 += 0.06 * (x - lp2);
            const double crack = (0.9 * lp + 0.4 * x * std::exp(-t * 180.0)) * std::exp(-t * 38.0);
            const double thump = 1.1 * std::sin(2.0 * PI_D * (95.0 - 40.0 * t / DURATION) * t) * std::exp(-t * 26.0);
            const double clack = 0.35 * std::sin(2.0 * PI_D * 2300.0 * t) * std::exp(-t * 120.0);
            const double rumble = 0.5 * lp2 * std::exp(-t * 14.0);
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.6 * (crack + thump + clack + rumble)) * fadeInOut(t, DURATION, 0.0005, 0.03));
        }
        normalizePcm(out.data, 0.92f);
        return true;
    }
    case SoundId::MinigunSpinup:
        // Electric motor spins up (0.45 s), barrel cluster begins to rattle.
        motor(out, 0.50, [](double u) { return 140.0 + 760.0 * u * u * (3.0 - 2.0 * u); }, 0.45, 0.95, 0.55, 0x1111u);
        normalizePcm(out.data, 0.82f);
        return true;
    case SoundId::MinigunSpindown:
        // Barrels spin down after release (0.9 s), whine drops off.
        motor(out, 0.95, [](double u) { return 120.0 + 780.0 * (1.0 - u) * (1.0 - u); }, 0.95, 0.10, 0.45, 0x2222u);
        normalizePcm(out.data, 0.78f);
        return true;
    case SoundId::MinigunEmpty: {
        // Dry click-clack of empty feed + free-spinning motor winding down.
        motor(out, 0.70, [](double u) { return 260.0 + 520.0 * (1.0 - u); }, 0.55, 0.05, 0.85, 0x3333u);
        for (int k = 0; k < 3; ++k) {
            const int start = static_cast<int>((0.02 + 0.07 * k) * RATE);
            for (int i = 0; i < static_cast<int>(0.05 * RATE) && start + i < static_cast<int>(out.data.size()); ++i) {
                const double t = static_cast<double>(i) / RATE;
                out.data[static_cast<std::size_t>(start + i)] +=
                    static_cast<float>(0.9 * std::sin(2.0 * PI_D * 1800.0 * t) * std::exp(-t * 160.0));
            }
        }
        normalizePcm(out.data, 0.75f);
        return true;
    }
    case SoundId::SuitEquip:
    case SoundId::SuitUnequip: {
        // Servos actuate (On: up, Off: down), compressed air hisses, two heavy latches lock in.
        const bool on = sound == SoundId::SuitEquip;
        const double DURATION = on ? 1.15 : 0.85;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        double ps = 0.0, hp = 0.0, prev = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double u = t / DURATION;
            const double fs = on ? 220.0 + 380.0 * u : 520.0 - 330.0 * u;
            ps += 2.0 * PI_D * fs / RATE;
            const double servo = (0.30 * std::sin(ps) + 0.12 * std::sin(2.0 * ps)) * std::sin(PI_D * u);
            const double x = r.next();
            hp = 0.92 * (hp + x - prev); // High-pass: hiss
            prev = x;
            const double hiss = 0.22 * hp * (on ? std::exp(-std::pow((t - 0.85) / 0.12, 2.0)) : std::exp(-t * 3.0));
            double clunk = 0.0;
            const double clunks[2] = {on ? 0.42 : 0.30, on ? 0.78 : -1.0};
            for (double ts : clunks) {
                if (ts >= 0.0 && t >= ts) {
                    const double d = t - ts;
                    clunk += (0.95 * std::sin(2.0 * PI_D * 62.0 * d) + 0.45 * std::sin(2.0 * PI_D * 410.0 * d)) *
                             std::exp(-d * 22.0);
                }
            }
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.2 * (servo + hiss + clunk)) * fadeInOut(t, DURATION, 0.01, 0.10));
        }
        normalizePcm(out.data, 0.88f);
        return true;
    }
    case SoundId::SuitStep: {
        // Heavy muffled step with metallic armor plate resonance.
        constexpr double DURATION = 0.30;
        const int n = static_cast<int>(DURATION * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        double lp = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            lp += 0.05 * (r.next() - lp);
            const double thud = 1.0 * std::sin(2.0 * PI_D * (58.0 - 18.0 * t / DURATION) * t) * std::exp(-t * 16.0);
            const double clang = 0.22 * std::sin(2.0 * PI_D * 940.0 * t) * std::sin(2.0 * PI_D * 1330.0 * t) * std::exp(-t * 28.0);
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.4 * (thud + clang + 0.6 * lp * std::exp(-t * 20.0))) * fadeInOut(t, DURATION, 0.002, 0.05));
        }
        normalizePcm(out.data, 0.85f);
        return true;
    }
    default:
        return false;
    }
}

bool playTrackEventKsJuggernaut(const Event& e, const SoundEventContext& ctx) {
    const bool own = ctx.ownSlot < 0 || e.player < 0 || e.player == ctx.ownSlot;
    auto play = [&](SoundId k, float vol, float pitch, float delay = 0.0f) {
        if (own) ctx.audio.play(k, nullptr, vol, pitch, delay);
        else ctx.audio.play(k, &e.pos, vol, pitch, delay, ctx.occluded(e.pos));
    };
    switch (e.kind) {
    case EventKind::SuitOn:
        play(SoundId::SuitEquip, 1.0f, 1.0f);
        return true;
    case EventKind::SuitOff:
        play(SoundId::SuitUnequip, 0.9f, 1.0f);
        return true;
    case EventKind::SuitHit:
        if (e.value == 1) {
            play(SoundId::SuitStep, 0.40f + 0.45f * std::clamp(e.strength, 0.0f, 1.0f), ctx.pitch(0.08f));
        } else {
            // Bonus armor absorbs hit: dull metallic clang, deeper the less armor remains.
            play(SoundId::HelmetHit, 0.42f, 0.62f + 0.18f * std::clamp(e.strength, 0.0f, 1.0f));
        }
        return true;
    case EventKind::MinigunSpinup:
        play(SoundId::MinigunSpinup, 0.95f, 1.0f);
        return true;
    case EventKind::MinigunShot:
        play(SoundId::MinigunShot, 1.0f, ctx.pitch(0.05f), e.delay);
        return true;
    case EventKind::MinigunSpindown:
        play(SoundId::MinigunSpindown, 0.55f + 0.40f * std::clamp(e.strength, 0.0f, 1.0f), 1.0f);
        return true;
    case EventKind::MinigunEmpty:
        play(SoundId::MinigunEmpty, 0.95f, 1.0f);
        return true;
    default:
        return false;
    }
}

} // namespace milly
