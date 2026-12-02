// Field upgrades (new): Medic Station, Special Magazine, and Emergency Adrenaline.
//   - World & lights: Medic case with green pulsing heal ring, rising heal sparks, green point light;
//     bright orange special tracers from SpecialMagShot events.
//   - HUD: heal ring indicator + green screen edge, station world markers, orange ammo counter
//     "ARMOR-PIERCING", "not with this weapon" hint, Adrenaline "READY"/"JAMMED (EMP)", and heartbeat pulse.
//   - Audio: SoundId::MedicDeploy .. SoundId::AdrenalineStandUp.
#include "client/audio_extras.h"
#include "client/color.h"
#include "client/hud_extras.h"
#include "client/icons.h"
#include "client/scene_extras.h"
#include "client/text.h"

#include "core/math.h"

#include <raylib.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace milly {

namespace {

constexpr unsigned int cGreen_RING = 0x3CF07A;
constexpr unsigned int cGreen_BRIGHT = 0xB8FFD0;
constexpr unsigned int SPECIAL_ORANGE = 0xFF8A2E;
constexpr unsigned int SPECIAL_CORE = 0xFFF0C8;

// Bright special tracers (visual only): collected from last tick's events, briefly visible.
struct SpecialTracer {
    Vec3 from, dir;
    float length = 0.0f;
    double start = 0.0;
};
std::vector<SpecialTracer>& specialTracers() {
    static std::vector<SpecialTracer> tracers;
    return tracers;
}
std::uint64_t& specialTracerTick() {
    static std::uint64_t tick = ~0ull;
    return tick;
}
constexpr double SPECIAL_TRACER_DURATION = 0.11;

float rayLength(const World& world, Vec3 start, Vec3 dir, float maxDist) {
    float best = maxDist;
    for (const Block& block : world.blocks()) {
        if (block.kind == BlockKind::Railing || block.kind == BlockKind::Marker) continue;
        const Vec3 diff = block.center - start;
        const float r = 0.5f * length(block.size) + best;
        if (dot(diff, diff) > r * r) continue;
        const float d = rayHitsBox(start, dir, block.modelMatrix());
        if (d >= 0.0f && d < best) best = d;
    }
    return best;
}

void drawMedicCase(SceneFrame& frame, std::vector<Instance>& shadowless, const MedicStation& st, float t,
                   float visible) {
    const Mat4 basis = translation(st.pos) * rotationY(st.yaw);
    // Sturdy dark-olive medical hard case with white lid panel and red cross.
    frame.world.push_back(makeInstance(basis * translation({0.0f, 0.15f, 0.0f}) * scaling({0.56f, 0.28f, 0.38f}),
                                       0x34402F, InstanceKind::WeaponPolymer, Shape::Bevel));
    frame.world.push_back(makeInstance(basis * translation({0.0f, 0.305f, 0.0f}) * scaling({0.58f, 0.05f, 0.40f}),
                                       0x2A3326, InstanceKind::WeaponSteel, Shape::Bevel));
    frame.world.push_back(makeInstance(basis * translation({0.0f, 0.333f, 0.0f}) * scaling({0.30f, 0.008f, 0.26f}),
                                       0xE8ECE6, InstanceKind::Normal, Shape::Box));
    frame.world.push_back(makeInstance(basis * translation({0.0f, 0.339f, 0.0f}) * scaling({0.20f, 0.006f, 0.06f}),
                                       0xC8281E, InstanceKind::Normal, Shape::Box));
    frame.world.push_back(makeInstance(basis * translation({0.0f, 0.339f, 0.0f}) * scaling({0.06f, 0.006f, 0.20f}),
                                       0xC8281E, InstanceKind::Normal, Shape::Box));
    frame.world.push_back(makeInstance(basis * translation({0.0f, 0.37f, -0.12f}) * rotationZ(0.5f * PI) *
                                           scaling({0.028f, 0.20f, 0.028f}),
                                       0x1C1F22, InstanceKind::WeaponPolymer, Shape::Cylinder));
    for (float sx : {-0.11f, 0.11f}) {
        frame.world.push_back(makeInstance(basis * translation({sx, 0.345f, -0.12f}) * scaling({0.02f, 0.05f, 0.02f}),
                                           0x1C1F22, InstanceKind::WeaponPolymer, Shape::Box));
        frame.world.push_back(makeInstance(basis * translation({sx * 1.9f, 0.24f, 0.195f}) * scaling({0.05f, 0.07f, 0.02f}),
                                           0x6C747E, InstanceKind::WeaponBare, Shape::Bevel));
    }
    const float pulse = (0.65f + 0.35f * std::sin(t * 5.2f)) * visible;
    const unsigned int green = scaleRgbRounded(cGreen_RING, 0.55f + 0.45f * pulse);
    shadowless.push_back(makeInstance(basis * translation({0.0f, 0.16f, 0.193f}) * scaling({0.14f, 0.04f, 0.006f}),
                                      green, InstanceKind::Emissive, Shape::Box));
    shadowless.push_back(makeInstance(basis * translation({0.0f, 0.16f, 0.193f}) * scaling({0.04f, 0.14f, 0.006f}),
                                      green, InstanceKind::Emissive, Shape::Box));
    frame.world.push_back(makeInstance(basis * translation({0.20f, 0.36f, 0.12f}) * scaling({0.05f, 0.04f, 0.05f}),
                                       0x23262A, InstanceKind::WeaponSteel, Shape::Cylinder));
    shadowless.push_back(makeInstance(basis * translation({0.20f, 0.395f, 0.12f}) * scaling({0.04f, 0.04f, 0.04f}),
                                      scaleRgbRounded(cGreen_BRIGHT, 0.45f + 0.55f * pulse), InstanceKind::Emissive,
                                      Shape::Frustum));
}

} // namespace

void appendSceneFieldNew(const World& world, const GameState& s, const CameraData& camera, double gameTime,
                            SceneFrame& frame, std::vector<Instance>& shadowless) {
    const float t = static_cast<float>(gameTime);
    const float radius = world.values() ? std::max(world.values()->medicStation.radius, 0.5f) : 4.5f;

    // --- 1. Medic stations: case, green pulsing heal ring on ground, pulse wave, heal sparks ---
    for (std::size_t idx = 0; idx < s.fieldKs.field.stations.size(); ++idx) {
        const MedicStation& st = s.fieldKs.field.stations[idx];
        const float fi = static_cast<float>(idx);
        const float rem = st.duration - st.age;
        const float buildup = std::clamp(st.age / 0.35f, 0.0f, 1.0f);
        const bool warning = rem < 3.0f;
        const float blink = warning ? (std::fmod(t * 4.0f, 1.0f) < 0.55f ? 1.0f : 0.35f) : 1.0f;
        const float visible = std::clamp(rem / 0.4f, 0.0f, 1.0f) * buildup;
        if (visible <= 0.01f) continue;
        drawMedicCase(frame, shadowless, st, t + fi, visible);

        const float pulse = 0.72f + 0.28f * std::sin(t * 3.2f + fi);
        const float r = radius * (0.25f + 0.75f * buildup * buildup * (3.0f - 2.0f * buildup));
        const Vec3 ground = st.pos + Vec3{0.0f, 0.035f, 0.0f};
        addEmissiveRing(shadowless, ground, r, 0.085f, 64,
                        scaleRgbRounded(cGreen_RING, (0.55f + 0.45f * pulse) * blink * visible), t * 0.15f, 0.5f, 0.92f);
        addEmissiveRing(shadowless, ground + Vec3{0.0f, 0.004f, 0.0f}, r - 0.16f, 0.03f, 48,
                        scaleRgbRounded(cGreen_BRIGHT, 0.35f * pulse * blink * visible), -t * 0.2f, 0.5f, 0.80f);
        addEmissiveRing(shadowless, ground, r * 0.55f, 0.04f, 20, scaleRgbRounded(cGreen_RING, 0.45f * blink * visible),
                        t * 0.6f, 0.5f, 0.45f);
        const float waveT = std::fmod(t + fi * 0.37f, 1.2f) / 1.2f;
        const float waveR = 0.45f + (r - 0.45f) * waveT;
        addEmissiveRing(shadowless, ground + Vec3{0.0f, 0.006f, 0.0f}, waveR, 0.05f, 40,
                        scaleRgbRounded(cGreen_BRIGHT, (1.0f - waveT) * 0.85f * visible), 0.0f, 0.5f, 0.75f);
        frame.world.push_back(makeInstance(translation(st.pos + Vec3{0.0f, 0.012f, 0.0f}) *
                                               scaling({2.0f * r, 0.01f, 2.0f * r}),
                                           0x3E4C42, InstanceKind::Normal, Shape::Cylinder));
        float color[3];
        linearFrom(cGreen_BRIGHT, color);
        for (int k = 0; k < 9; ++k) {
            const float fk = static_cast<float>(k);
            const float phase = std::fmod(t * 0.45f + hash01(fk, fi + 1.0f), 1.0f);
            const float ang = fk * 2.399f + fi;
            const float dist = r * (0.15f + 0.8f * hash01(fk + 7.0f, fi));
            const Vec3 pos = st.pos + Vec3{std::cos(ang) * dist, 0.15f + 1.9f * phase, std::sin(ang) * dist};
            const float size = 0.07f + 0.05f * (1.0f - phase);
            frame.soft.push_back(makeSoftParticle(translation(pos) * scaling({size, size, size}), color,
                                                  1.6f * (1.0f - phase) * visible, 1.0f, 0.6f, 0.2f, fk));
        }
    }

    // --- 2. Bright special tracers (SpecialMagShot events from the last tick) ---
    std::vector<SpecialTracer>& tracers = specialTracers();
    const std::uint64_t tick = world.state().tick;
    if (tick != specialTracerTick()) {
        specialTracerTick() = tick;
        for (const Event& e : world.events()) {
            if (e.kind != EventKind::SpecialMagShot) continue;
            const float l = length(e.direction);
            if (l < 0.5f) continue;
            const Vec3 dir = e.direction * (1.0f / l);
            const float range = rayLength(world, e.pos, dir, 160.0f);
            Vec3 from = e.pos;
            if (length(e.pos - camera.eye) < 0.6f) {
                const Mat4 cam = cameraTransform(camera);
                const Vec3 right{cam.m[0], cam.m[1], cam.m[2]};
                const Vec3 up{cam.m[4], cam.m[5], cam.m[6]};
                const float hip = 1.0f - std::clamp(s.player.adsRatio, 0.0f, 1.0f);
                from = e.pos + dir * 0.9f + right * (0.11f * hip) + up * (-0.05f - 0.07f * hip);
            }
            const Vec3 target = e.pos + dir * range;
            const Vec3 d = target - from;
            const float dl = length(d);
            if (dl < 0.5f) continue;
            tracers.push_back({from, d * (1.0f / dl), dl, gameTime});
        }
        if (tracers.size() > 64) {
            tracers.erase(tracers.begin(), tracers.begin() + static_cast<std::ptrdiff_t>(tracers.size() - 64));
        }
    }
    std::erase_if(tracers, [gameTime](const SpecialTracer& tr) {
        return gameTime - tr.start > SPECIAL_TRACER_DURATION || gameTime < tr.start - 1.0;
    });
    for (const SpecialTracer& tr : tracers) {
        const float age = static_cast<float>(std::max(gameTime - tr.start, 0.0));
        const float start = std::clamp(2.2f + age * 480.0f, 0.0f, tr.length);
        const float end = std::clamp(start + 26.0f, 0.0f, tr.length);
        if (end - start < 0.3f) continue;
        const Vec3 a = tr.from + tr.dir * start;
        const Vec3 b = tr.from + tr.dir * end;
        addBeam(shadowless, a, b, 0.032f, SPECIAL_ORANGE);
        addBeam(shadowless, a + tr.dir * 0.5f, b, 0.013f, SPECIAL_CORE);
    }
}

void appendFieldNewLights(const GameState& s, SceneFrame& frame, double frameTime) {
    const float t = static_cast<float>(frameTime);
    int lights = 0;
    for (const MedicStation& st : s.fieldKs.field.stations) {
        if (frame.effects.lightCount >= MAX_LIGHTS || lights >= 2) break;
        const float rem = std::clamp((st.duration - st.age) / 0.5f, 0.0f, 1.0f);
        const float pulse = 0.8f + 0.2f * std::sin(t * 3.2f);
        PointLight l;
        l.pos = st.pos + Vec3{0.0f, 0.9f, 0.0f};
        l.color[0] = 0.25f * rem * pulse;
        l.color[1] = 1.55f * rem * pulse;
        l.color[2] = 0.55f * rem * pulse;
        l.radius = 7.5f;
        frame.effects.lights[frame.effects.lightCount++] = l;
        ++lights;
    }
}

// =====================================================================================================================
// HUD
// =====================================================================================================================
namespace {

void edgeGlow(int width, int height, float margin, Color color) {
    const Color empty{color.r, color.g, color.b, 0};
    const int m = static_cast<int>(margin);
    DrawRectangleGradientV(0, 0, width, m, color, empty);
    DrawRectangleGradientV(0, height - m, width, m, empty, color);
    DrawRectangleGradientH(0, 0, m, height, color, empty);
    DrawRectangleGradientH(width - m, 0, m, height, empty, color);
}

void pillBottomRight(const HudContext& ctx, const char* icon, const std::string& txt, Color accent, Color textColor) {
    Hud& disp = ctx.hud;
    Icons& ic = icons();
    const float m = ctx.m;
    const float ts = std::round(0.78f * ctx.smallFont);
    const float ih = std::round(18.0f * m);
    const float h = std::round(ts + 12.0f * m);
    const float w = 12.0f * m + ic.width(icon, ih) + 7.0f * m + disp.textWidth(txt, ts) + 12.0f * m;
    const float x = static_cast<float>(ctx.width) - 36.0f * m - w;
    const float y = disp.bottomRightUntil() - h - 2.0f * m;
    disp.drawRoundedRectAA(Rectangle{x, y, w, h}, 0.3f, 1.4f * m, Color{10, 14, 20, 200}, withAlpha(accent, 0.9f));
    ic.drawWithShadow(icon, x + 12.0f * m, y + 0.5f * (h - ih), ih, accent);
    disp.text(txt, x + 19.0f * m + ic.width(icon, ih), y + 0.5f * (h - ts), ts, textColor);
    disp.occupyBottomRightUntil(y - 8.0f * m);
}

} // namespace

void drawHudFieldNew(const HudContext& ctx) {
    const GameState& s = ctx.s;
    const PlayerState& p = s.player;
    const FieldExtraPlayer& f = p.fieldExtra;
    Hud& disp = ctx.hud;
    Icons& ic = icons();
    const float m = ctx.m;
    const float smallFont = ctx.smallFont;
    const float time = static_cast<float>(ctx.gameTime);
    const Values* values = ctx.extras.values;
    const float mx = 0.5f * static_cast<float>(ctx.width);
    const float my = 0.5f * static_cast<float>(ctx.height);
    const Color cWhite{244, 246, 250, 255};
    const Color cGreen{72, 230, 120, 255};
    const Color SM_ORANGE{255, 138, 46, 255};
    const Color ADR_PINK{255, 86, 150, 255};
    const Color EMP_CYAN{74, 224, 255, 255};
    const bool alive = !p.dead && !p.bledOut;
    const auto fieldKind = static_cast<FieldUpgradeKind>(std::clamp<int>(p.fieldKind, 0, FIELD_COUNT - 1));

    // --- 1. Emergency Adrenaline triggered: heartbeat pulse on screen edge + banner ---
    if (alive && (f.adrenalineShieldRem > 0.01f || f.reviveFraction > 0.005f)) {
        const float protectDur = values ? std::max(values->adrenaline.invulnerableDuration, 0.1f) : 1.5f;
        const float ratio = std::clamp(std::max(f.adrenalineShieldRem / protectDur, f.reviveFraction), 0.0f, 1.0f);
        const float phase = std::fmod(time, 0.75f) / 0.75f;
        const float beat = std::exp(-phase * 18.0f) + 0.7f * std::exp(-std::max(phase - 0.22f, 0.0f) * 18.0f) *
                                                            (phase > 0.22f ? 1.0f : 0.0f);
        const float strength = std::clamp(0.30f + 0.70f * beat, 0.0f, 1.0f) * (0.45f + 0.55f * ratio);
        edgeGlow(ctx.width, ctx.height, (70.0f + 50.0f * beat) * m, withAlpha(Color{255, 40, 90, 255}, 0.55f * strength));
        const std::string title = T("equipment.emergency_adrenaline_2", "EMERGENCY ADRENALINE");
        const float ts = std::round(1.35f * ctx.mediumFont);
        const float tw = disp.textWidth(title, ts);
        const float ty = my - 150.0f * m;
        disp.text(title, mx - 0.5f * tw + 2.0f * m, ty + 2.0f * m, ts, Color{0, 0, 0, 160});
        disp.text(title, mx - 0.5f * tw, ty, ts, withAlpha(ADR_PINK, 0.75f + 0.25f * beat));
        if (f.adrenalineShieldRem > 0.01f) {
            const std::string sub =
                Tf("equipment.invulnerable_s", "Invulnerable {0} s", {formatSeconds(f.adrenalineShieldRem)});
            const float ug = std::round(1.0f * smallFont);
            const float uw = disp.textWidth(sub, ug);
            disp.text(sub, mx - 0.5f * uw, ty + ts + 6.0f * m, ug, cWhite);
        }
    }

    // --- 2. Inside Heal Ring: green screen edge + bottom-left indicator ---
    if (alive && f.inHealRing) {
        const float pulse = 0.75f + 0.25f * std::sin(time * 3.2f);
        edgeGlow(ctx.width, ctx.height, 34.0f * m, withAlpha(cGreen, 0.20f * pulse));
        const int heal = values ? static_cast<int>(std::lround(values->medicStation.healPerSec)) : 14;
        const std::string txt = p.downed
                                    ? T("equipment.heal_ring_faster_revive", "HEAL RING · Faster revive")
                                    : Tf("equipment.heal_ring_hp_s", "HEAL RING · +{0} HP/s", {std::to_string(heal)});
        const float ih = std::round(22.0f * m);
        const float ts = std::round(0.88f * smallFont);
        const float boxW = ic.width("field_medic", ih) + disp.textWidth(txt, ts) + 28.0f * m;
        const float boxH = 34.0f * m;
        const float bx = 36.0f * m;
        const float by = disp.bottomLeftUntil() - boxH;
        disp.drawRoundedRectAA(Rectangle{bx, by, boxW, boxH}, 0.25f, 1.5f * m, Color{10, 20, 14, 190},
                             withAlpha(cGreen, 0.85f));
        ic.drawWithShadow("field_medic", bx + 9.0f * m, by + 0.5f * (boxH - ih), ih, cGreen);
        disp.text(txt, bx + 16.0f * m + ic.width("field_medic", ih), by + 0.5f * (boxH - ts), ts,
                  Color{214, 255, 226, 255});
        disp.occupyBottomLeftUntil(by - 8.0f * m);
    }

    // --- 3. Stations in the world: green icon + remaining time (up to 45 m) ---
    if (!ctx.hardcore && ctx.width > 0 && ctx.height > 0) {
        const float aspect = static_cast<float>(ctx.width) / static_cast<float>(ctx.height);
        for (const MedicStation& st : s.fieldKs.field.stations) {
            const float dist = length(st.pos - p.pos);
            if (dist > 45.0f || dist < 1.0f) continue;
            float px = 0.0f, py = 0.0f;
            if (!projectPoint(ctx.camera, aspect, st.pos + Vec3{0.0f, 1.05f, 0.0f}, &px, &py)) continue;
            if (px < 0.04f || px > 0.96f || py < 0.06f || py > 0.94f) continue;
            const float alpha = std::clamp(1.0f - (dist - 30.0f) / 15.0f, 0.35f, 0.95f);
            const float ih = std::round(20.0f * m);
            const float sx = px * static_cast<float>(ctx.width), sy = py * static_cast<float>(ctx.height);
            ic.drawCentered("field_medic", sx, sy, ih, withAlpha(cGreen, alpha));
            const std::string rem = std::to_string(std::max(1, static_cast<int>(std::ceil(st.duration - st.age)))) + "s";
            const float rg = std::round(0.66f * smallFont);
            disp.text(rem, sx - 0.5f * disp.textWidth(rem, rg), sy + 0.5f * ih + 2.0f * m, rg,
                      withAlpha(cWhite, alpha));
        }
    }

    // --- 4. Special Magazine: orange ammo counter + "ARMOR-PIERCING" ---
    const WeaponState& w = s.weapon;
    const bool underbarrel = !p.knifeEquipped && w.underbarrelActive && w.underbarrelKind != 0;
    const int specialCount = std::min(f.specialMagRounds, s.weapon.ammo);
    if (alive && specialCount > 0 && !ctx.hardcore && !p.knifeEquipped && !underbarrel && p.empRemaining <= 0.01f) {
        const float margin = 36.0f * m;
        const float right = static_cast<float>(ctx.width) - margin;
        const float bottom = static_cast<float>(ctx.height) - margin;
        const int reserve = w.reserve;
        const std::string num = std::to_string(w.ammo);
        const std::string full = " / " + std::to_string(reserve >= 0 ? reserve : w.magazine);
        const float wFull = disp.textWidth(full, ctx.mediumFont), wNum = disp.textWidth(num, ctx.largeFont);
        const float glow = 0.85f + 0.15f * std::sin(time * 7.0f);
        disp.text(num, right - wFull - wNum, bottom - ctx.largeFont, ctx.largeFont, withAlpha(SM_ORANGE, glow));
        const bool lowReserve = reserve >= 0 && reserve <= w.magazine;
        const float warnSpace = lowReserve ? std::round(0.9f * ctx.mediumFont) + 12.0f * m : 0.0f;
        const std::string ap = Tf("equipment.armor_piercing", "ARMOR-PIERCING {0}", {std::to_string(specialCount)});
        const float ts = std::round(0.70f * smallFont);
        const float ih = std::round(17.0f * m);
        const float pw = 10.0f * m + ic.width("field_special_mag", ih) + 6.0f * m + disp.textWidth(ap, ts) + 10.0f * m;
        const float ph = std::round(ts + 10.0f * m);
        const float px = right - wFull - wNum - warnSpace - 14.0f * m - pw;
        const float py = bottom - 0.5f * ctx.largeFont - 0.5f * ph;
        disp.drawRoundedRectAA(Rectangle{px, py, pw, ph}, 0.3f, 1.3f * m, Color{26, 14, 8, 205},
                             withAlpha(SM_ORANGE, 0.95f));
        ic.drawWithShadow("field_special_mag", px + 10.0f * m, py + 0.5f * (ph - ih), ih, SM_ORANGE);
        disp.text(ap, px + 16.0f * m + ic.width("field_special_mag", ih), py + 0.5f * (ph - ts), ts,
                  Color{255, 226, 196, 255});
    }

    // --- 5. Field circle hints: Adrenaline ready/jammed, Special Magazine not with this weapon ---
    if (alive && !p.downed && p.fieldCharge >= 0.999f) {
        if (fieldKind == FieldUpgradeKind::EmergencyAdrenaline) {
            if (p.empRemaining > 0.01f) {
                pillBottomRight(ctx, "field_adrenaline",
                                T("equipment.emergency_adrenaline_jammed_emp", "EMERGENCY ADRENALINE JAMMED (EMP)"),
                                EMP_CYAN, Color{200, 246, 255, 255});
            } else {
                const float pulse = 0.7f + 0.3f * std::sin(time * 6.5f);
                pillBottomRight(ctx, "field_adrenaline",
                                T("equipment.emergency_adrenaline_ready_passive", "EMERGENCY ADRENALINE READY · passive"),
                                withAlpha(ADR_PINK, pulse), Color{255, 222, 236, 255});
            }
        } else if (fieldKind == FieldUpgradeKind::SpecialMagazine && !ctx.weapon.isProjectile &&
                   ctx.weapon.weaponClass != WeaponClass::Flamethrower && ctx.weapon.weaponClass != WeaponClass::Rpg &&
                   !p.knifeEquipped) {
            // compatible: no hint
        } else if (fieldKind == FieldUpgradeKind::SpecialMagazine) {
            pillBottomRight(ctx, "field_special_mag",
                            T("equipment.special_mag_not_with_this", "SPECIAL MAG.: not with this weapon"),
                            Color{170, 150, 140, 255}, Color{226, 216, 208, 255});
        }
    }
}

// =====================================================================================================================
// Audio
// =====================================================================================================================
namespace {

constexpr double RATE = static_cast<double>(AUDIO_EXTRA_RATE);
constexpr double TWO_PI = 6.28318530717958647692;

} // namespace

bool generateTrackSoundFieldNew(SoundId sound, SoundPcm& out) {
    out.channels = 1;
    out.data.clear();
    switch (sound) {
    case SoundId::MedicDeploy: {
        constexpr double DUR = 0.95;
        const int n = static_cast<int>(DUR * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        LcgNoise r(0x5A417Au);
        double low = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double rr = r.next();
            low += 0.08 * (rr - low);
            const double thud = 0.9 * std::exp(-t * 30.0) * std::sin(TWO_PI * 92.0 * t) + 0.5 * std::exp(-t * 60.0) * low;
            const double latch = t > 0.07 ? 0.45 * std::exp(-(t - 0.07) * 160.0) * rr : 0.0;
            const double g1 = t > 0.16 ? 0.32 * std::exp(-(t - 0.16) * 5.5) * std::sin(TWO_PI * 660.0 * (t - 0.16)) : 0.0;
            const double g2 = t > 0.32 ? 0.30 * std::exp(-(t - 0.32) * 4.5) *
                                             (std::sin(TWO_PI * 990.0 * (t - 0.32)) + 0.3 * std::sin(TWO_PI * 1980.0 * (t - 0.32)))
                                       : 0.0;
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.1 * (thud + latch + g1 + g2)) * fadeInOut(t, DUR, 0.002, 0.12));
        }
        normalizePcm(out.data, 0.85f);
        return true;
    }
    case SoundId::MedicHum: {
        constexpr double DUR = 1.3;
        const int n = static_cast<int>(DUR * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double trem = 0.75 + 0.25 * std::sin(TWO_PI * 3.0 * t);
            const double tone = 0.55 * std::sin(TWO_PI * 196.0 * t) + 0.30 * std::sin(TWO_PI * 294.0 * t) +
                                0.12 * std::sin(TWO_PI * 588.0 * t + 0.4 * std::sin(TWO_PI * 2.0 * t));
            const double env = std::sin(3.14159265358979 * std::clamp(t / DUR, 0.0, 1.0));
            out.data[static_cast<std::size_t>(i)] = static_cast<float>(tone * trem * env * env);
        }
        normalizePcm(out.data, 0.55f);
        return true;
    }
    case SoundId::SpecialMagLoad: {
        constexpr double DUR = 0.55;
        const int n = static_cast<int>(DUR * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        LcgNoise r(0xA9A9u);
        double phase = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double rr = r.next();
            const double slam = 0.8 * std::exp(-t * 55.0) * (0.6 * rr + 0.6 * std::sin(TWO_PI * 180.0 * t));
            const double click = t > 0.09 ? 0.6 * std::exp(-(t - 0.09) * 90.0) *
                                                (std::sin(TWO_PI * 2400.0 * (t - 0.09)) + 0.5 * rr)
                                          : 0.0;
            const double f = 420.0 + 2200.0 * std::clamp((t - 0.14) / 0.35, 0.0, 1.0);
            phase += TWO_PI * f / RATE;
            const double charge = t > 0.14 ? 0.22 * std::sin(phase) * std::sin(3.14159265 * std::clamp((t - 0.14) / 0.40, 0.0, 1.0)) : 0.0;
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.2 * (slam + click + charge)) * fadeInOut(t, DUR, 0.001, 0.06));
        }
        normalizePcm(out.data, 0.85f);
        return true;
    }
    case SoundId::SpecialMagShot: {
        constexpr double DUR = 0.16;
        const int n = static_cast<int>(DUR * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        LcgNoise r(0x7A11u);
        double high = 0.0, prev = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double rr = r.next();
            high = 0.85 * (high + rr - prev);
            prev = rr;
            const double crack = 0.9 * std::exp(-t * 70.0) * high;
            const double ring = 0.35 * std::exp(-t * 28.0) * std::sin(TWO_PI * (3100.0 - 6000.0 * t) * t);
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.3 * (crack + ring)) * fadeInOut(t, DUR, 0.0005, 0.03));
        }
        normalizePcm(out.data, 0.80f);
        return true;
    }
    case SoundId::AdrenalineStandUp: {
        constexpr double DUR = 1.25;
        const int n = static_cast<int>(DUR * RATE);
        out.data.resize(static_cast<std::size_t>(n));
        LcgNoise r(0xADE2u);
        double air = 0.0, phase = 0.0;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / RATE;
            const double rr = r.next();
            auto heart = [&](double from, double strength) {
                if (t < from) return 0.0;
                const double u = t - from;
                return strength * std::exp(-u * 16.0) * std::sin(TWO_PI * (58.0 - 18.0 * u) * u);
            };
            const double hearts = heart(0.0, 1.0) + heart(0.17, 0.75) + heart(0.70, 0.8) + heart(0.87, 0.6);
            air += 0.05 * (rr - air);
            const double breath = 0.5 * air * std::sin(3.14159265 * std::clamp((t - 0.05) / 0.6, 0.0, 1.0));
            const double f = 220.0 + 440.0 * std::clamp(t / 1.1, 0.0, 1.0);
            phase += TWO_PI * f / RATE;
            const double rise = 0.16 * std::sin(phase) * std::clamp(t / 0.3, 0.0, 1.0);
            out.data[static_cast<std::size_t>(i)] =
                static_cast<float>(std::tanh(1.4 * (hearts + breath + rise)) * fadeInOut(t, DUR, 0.002, 0.2));
        }
        normalizePcm(out.data, 0.92f);
        return true;
    }
    default:
        return false;
    }
}

bool playTrackEventFieldNew(const Event& e, const SoundEventContext& ctx) {
    const bool own = ctx.ownSlot < 0 || e.player == ctx.ownSlot;
    switch (e.kind) {
    case EventKind::MedicStationPlaced:
        ctx.audio.play(SoundId::MedicDeploy, &e.pos, 0.95f, ctx.pitch(0.03f), e.delay, ctx.occluded(e.pos));
        return true;
    case EventKind::MedicStationHeal:
        ctx.audio.play(SoundId::MedicHum, &e.pos, 0.70f, 1.0f, e.delay, ctx.occluded(e.pos));
        return true;
    case EventKind::MedicStationEnded:
        ctx.audio.play(SoundId::MedicDeploy, &e.pos, e.value == 1 ? 0.95f : 0.70f, e.value == 1 ? 0.55f : 0.72f,
                       e.delay, ctx.occluded(e.pos));
        return true;
    case EventKind::SpecialMagLoaded:
        ctx.audio.play(SoundId::SpecialMagLoad, own ? nullptr : &e.pos, 0.95f, ctx.pitch(0.03f), e.delay,
                       !own && ctx.occluded(e.pos));
        return true;
    case EventKind::SpecialMagShot:
        ctx.audio.play(SoundId::SpecialMagShot, own ? nullptr : &e.pos, own ? 0.55f : 0.75f,
                       ctx.pitch(0.05f), e.delay, !own && ctx.occluded(e.pos));
        return true;
    case EventKind::SpecialMagEmpty:
        if (!own) return true;
        if (e.value == 1) {
            ctx.audio.play(SoundId::DryFire, nullptr, 0.9f, 0.8f, e.delay); // not with this weapon
        } else {
            ctx.audio.play(SoundId::SpecialMagLoad, nullptr, 0.45f, 0.62f, e.delay); // last special round
        }
        return true;
    case EventKind::AdrenalineStandUp:
        ctx.audio.play(SoundId::AdrenalineStandUp, own ? nullptr : &e.pos, own ? 1.0f : 0.7f, 1.0f, e.delay,
                       !own && ctx.occluded(e.pos));
        return true;
    case EventKind::AdrenalineReady:
        if (own) ctx.audio.play(SoundId::AdrenalineStandUp, nullptr, 0.32f, 1.35f, e.delay);
        return true;
    default:
        return false;
    }
}

} // namespace milly
