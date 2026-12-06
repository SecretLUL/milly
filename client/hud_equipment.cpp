// Track A (Equipment): HUD for field upgrades ([C] charge ring & ready glow),
// [E] crate interaction prompt, C4 remote detonator prompt, active C4/Claymore counters,
// Stim adrenaline vignette & timer, and 3D team crate markers.
#include "client/hud_extras.h"

#include "client/icons.h"
#include "client/scene_frame.h"
#include "client/text.h"

#include <raylib.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace milly {

namespace {

// Like keyFor (hud_extras.h), but returns empty string instead of "?" when unbound.
std::string keyWithoutFallback(const HudExtras& extras, KeyAction action) {
    const int code = extras.settings ? extras.settings->keys[static_cast<std::size_t>(action)]
                                     : defaultKey(action);
    return keyShortName(code);
}

// Icon & accent color for all 5 field upgrades (icon from fieldUpgradeInfo in core/values.cpp).
const char* fieldIcon(std::uint8_t kind) {
    return fieldUpgradeInfo(static_cast<FieldUpgradeKind>(std::clamp<int>(kind, 0, FIELD_COUNT - 1))).icon;
}

Color fieldAccent(std::uint8_t kind, Color ammo, Color plates) {
    switch (static_cast<FieldUpgradeKind>(std::clamp<int>(kind, 0, FIELD_COUNT - 1))) {
    case FieldUpgradeKind::AmmoBox: return ammo;
    case FieldUpgradeKind::PlateBox: return plates;
    case FieldUpgradeKind::MedicStation: return Color{72, 230, 120, 255};
    case FieldUpgradeKind::SpecialMagazine: return Color{255, 118, 58, 255};
    case FieldUpgradeKind::EmergencyAdrenaline: return Color{255, 86, 150, 255};
    }
    return ammo;
}

} // namespace

void drawHudEquipment(const HudContext& ctx) {
    const GameState& gs = ctx.s;
    const PlayerState& ps = gs.player;
    Hud& hud = ctx.hud;
    Icons& ico = icons();
    const float m = ctx.m;
    const float smallFont = ctx.smallFont;
    const float cx = 0.5f * static_cast<float>(ctx.width);
    const float cy = 0.5f * static_cast<float>(ctx.height);
    const float margin = 26.0f * m;
    const float pulse = 0.72f + 0.28f * std::sin(static_cast<float>(ctx.gameTime) * 6.5f);

    const Color WHITE_COL_COL{244, 246, 250, 255};
    const Color BG{10, 14, 20, 175};
    const Color STIM_COLOR{62, 238, 192, 255};
    const Color GOLD_TONE{245, 194, 66, 255};
    const Color BLUE_COL{82, 196, 255, 255};
    const Color WARN_RED{246, 98, 72, 255};
    const Color WHITE_COL{245, 245, 245, 255};

    // --- 1. Stim adrenaline vignette at screen edges + active timer ---
    if (ps.stimRemaining > 0.0f || ps.stimRatio > 0.0f) {
        const float strength = std::clamp(std::max(ps.stimRemaining / 5.0f, ps.stimRatio), 0.0f, 1.0f);
        const float border = 28.0f * m;
        const Color edgeColor = withAlpha(STIM_COLOR, 0.24f * strength * (0.85f + 0.15f * pulse));
        DrawRectangleGradientV(0, 0, ctx.width, static_cast<int>(border), edgeColor, Color{62, 238, 192, 0});
        DrawRectangleGradientV(0, ctx.height - static_cast<int>(border), ctx.width, static_cast<int>(border),
                               Color{62, 238, 192, 0}, edgeColor);
        DrawRectangleGradientH(0, 0, static_cast<int>(border), ctx.height, edgeColor, Color{62, 238, 192, 0});
        DrawRectangleGradientH(ctx.width - static_cast<int>(border), 0, static_cast<int>(border), ctx.height,
                               Color{62, 238, 192, 0}, edgeColor);

        if (ps.stimRemaining > 0.01f) {
            const float stimMax = ctx.extras.values ? std::max(ctx.extras.values->stim.speedDuration, 1.0f) : 5.0f;
            const std::string rightTxt = formatSeconds(ps.stimRemaining) + " s";
            hud.drawLeftStatusBar("tactical_stim", T("equipment.stim_shot", "Stim Shot"), rightTxt,
                                  ps.stimRemaining / stimMax, STIM_COLOR, m, smallFont);
        }
    }

    // --- 2. [E] interaction prompt for Ammo Box / Plate Box ---
    if (ps.canInteract && (ps.interactKind == 1 || ps.interactKind == 2)) {
        const bool plates = ps.interactKind == 2;
        const std::string key = keyWithoutFallback(ctx.extras, KeyAction::Plate);
        const std::string hint = plates
                                     ? Tf("equipment.use_plate_box", "[{0}] Use Plate Box", {key})
                                     : Tf("equipment.use_ammo_box", "[{0}] Use Ammo Box", {key});
        const char* icon = plates ? "field_plates" : "field_ammo";
        const Color accent = plates ? BLUE_COL : GOLD_TONE;
        const float ih = std::round(24.0f * m);
        const float tw = hud.textWidth(hint, smallFont);
        const float boxW = ico.width(icon, ih) + tw + 34.0f * m;
        const float boxH = 38.0f * m;
        const float bx = cx - 0.5f * boxW;
        const float by = std::max(cy + 92.0f * m, hud.belowCrosshairUntil());
        hud.drawRoundedRectAA(Rectangle{bx, by, boxW, boxH}, 0.25f, 1.8f * m, Color{10, 14, 20, 205},
                              withAlpha(accent, 0.90f));
        ico.drawWithShadow(icon, bx + 12.0f * m, by + 0.5f * (boxH - ih), ih, accent);
        hud.text(hint, bx + 20.0f * m + ico.width(icon, ih), by + 0.5f * (boxH - smallFont), smallFont, WHITE_COL);
        hud.occupyBelowCrosshairUntil(by + boxH + 6.0f * m);
    }

    // --- 3. C4 remote detonator prompt (when own C4 is placed in world; hidden in Juggernaut Suit) ---
    if (ps.hasC4Active && !ps.ksJuggernaut.suitActive) {
        const std::string key = keyWithoutFallback(ctx.extras, KeyAction::DetonateC4);
        const std::string label = Tf("equipment.detonate_c4", "[{0}] Detonate C4", {key});
        const float ih = std::round(22.0f * m);
        const float tg = std::round(0.90f * smallFont);
        const float tw = hud.textWidth(label, tg);
        const float boxW = ico.width("grenade_c4", ih) + tw + 30.0f * m;
        const float boxH = 34.0f * m;
        const float bx = cx - 0.5f * boxW;
        const float by = std::min(static_cast<float>(ctx.height) - margin - 120.0f * m,
                                  hud.bottomCenterUntil() - boxH);
        hud.drawRoundedRectAA(Rectangle{bx, by, boxW, boxH}, 0.25f, 1.8f * m, Color{24, 12, 12, 200},
                              withAlpha(WARN_RED, pulse));
        ico.drawWithShadow("grenade_c4", bx + 10.0f * m, by + 0.5f * (boxH - ih), ih, WARN_RED);
        hud.text(label, bx + 18.0f * m + ico.width("grenade_c4", ih), by + 0.5f * (boxH - tg), tg, WHITE_COL);
        hud.occupyBottomCenterUntil(by - 8.0f * m);
    }

    // --- 4. Field upgrade: compact circular progress ring at bottom-right above weapon block ---
    const float fieldChargeVal = std::clamp(ps.fieldCharge, 0.0f, 1.0f);
    const bool fieldReady = fieldChargeVal >= 0.999f;
    if (!(ps.ksJuggernaut.suitActive && !ps.dead && !ps.bledOut) && (!ctx.hardcore || fieldReady) &&
        (ps.armorMax > 0.0f || ps.fieldCharge > 0.0f)) {
        const bool empLocked = ps.empRemaining > 0.01f;
        const float charge = fieldChargeVal;
        const bool ready = fieldReady && !empLocked;
        const bool plates = static_cast<FieldUpgradeKind>(ps.fieldKind) == FieldUpgradeKind::PlateBox;
        const Color accent = empLocked ? Color{74, 224, 255, 255} : fieldAccent(ps.fieldKind, GOLD_TONE, BLUE_COL);
        const char* fIcon = fieldIcon(ps.fieldKind);
        const std::string keyC = keyWithoutFallback(ctx.extras, KeyAction::FieldUpgrade);

        // Right-aligned directly above the weapon/grenade block (hud.cpp uses margin = 36 * m).
        const float rightHud = static_cast<float>(ctx.width) - 36.0f * m;
        const float rOuter = 27.0f * m;
        const float ringThickness = 4.2f * m;
        const float rInner = rOuter - ringThickness;
        const float ktg = std::max(12.0f, std::round(0.64f * smallFont));
        const float kh = std::round(ktg + 4.5f * m);
        const float kb = std::max(hud.textWidth(keyC, ktg) + 11.0f * m, 22.0f * m);
        const float capOverhang = 0.55f * kh;

        const float ringCx = rightHud - rOuter - 2.0f * m;
        const float ringCy = hud.bottomRightUntil() - rOuter - capOverhang;
        const Vector2 center{ringCx, ringCy};

        // 4a. Soft outer ready glow at 100%
        if (ready) {
            hud.drawRingAA(center, rOuter - 1.5f * m, rOuter + 6.5f * m, 0.0f, 360.0f,
                           withAlpha(accent, 0.24f + 0.18f * pulse), 5.5f * m);
        }

        // 4b. Dark semi-transparent backing + subtle inner rim
        hud.drawCircleAA(center, rOuter + 2.0f * m, Color{5, 8, 13, 150});
        hud.drawCircleAA(center, rOuter, ready ? Color{14, 21, 30, 224} : Color{10, 14, 21, 198});
        if (ready) {
            hud.drawCircleAA(center, rInner - 0.8f * m, withAlpha(accent, 0.12f + 0.08f * pulse));
        }
        hud.drawRingAA(center, rInner - 1.2f * m, rInner - 0.2f * m, 0.0f, 360.0f,
                       Color{255, 255, 255, static_cast<unsigned char>(ready ? 52 : 24)});

        // 4c. Circular track & charge arc (clockwise from 12 o'clock = -90 deg)
        hud.drawRingAA(center, rInner, rOuter, 0.0f, 360.0f, Color{255, 255, 255, 34});
        if (charge > 0.005f) {
            const Color arcColor = ready ? withAlpha(accent, 0.88f + 0.12f * pulse) : withAlpha(accent, 0.94f);
            hud.drawRingAA(center, rInner, rOuter, -90.0f, -90.0f + 360.0f * charge, arcColor);
            if (!ready) {
                const float rad = (-90.0f + 360.0f * charge) * (3.14159265f / 180.0f);
                const float rMid = 0.5f * (rInner + rOuter);
                hud.drawCircleAA(Vector2{ringCx + std::cos(rad) * rMid, ringCy + std::sin(rad) * rMid}, 2.2f * m,
                                 Color{255, 255, 255, 225});
            } else {
                hud.drawRingAA(center, rOuter - 0.7f * m, rOuter + 0.6f * m, 0.0f, 360.0f,
                               withAlpha(WHITE_COL, 0.36f + 0.24f * pulse));
            }
        }

        // 4d. Central equipment icon inside the ring (dimmed with seconds countdown on cooldown)
        const float ih = std::round(23.0f * m);
        const float iconY = ringCy - 1.5f * m;
        if (empLocked) {
            ico.drawCentered(fIcon, ringCx, iconY, ih, withAlpha(accent, 0.30f));
            const std::string empTxt = T("bosses.emp", "EMP");
            const float stg = std::max(11.0f, std::round(0.72f * smallFont));
            const float stw = hud.textWidth(empTxt, stg);
            hud.text(empTxt, ringCx - 0.5f * stw, iconY - 0.5f * stg - 0.5f * m, stg, Color{110, 238, 255, 235});
        } else if (ready) {
            ico.drawCentered(fIcon, ringCx + 1.2f * m, iconY + 1.2f * m, ih, Color{0, 0, 0, 150});
            ico.drawCentered(fIcon, ringCx, iconY, ih, accent);
        } else {
            ico.drawCentered(fIcon, ringCx, iconY, ih, withAlpha(WHITE_COL, 0.28f));
            const auto fieldKindEnum = static_cast<FieldUpgradeKind>(std::clamp<int>(ps.fieldKind, 0, FIELD_COUNT - 1));
            const float cooldownSec = ctx.extras.values
                                          ? fieldUpgradeCooldownSec(ctx.extras.values->field, fieldKindEnum)
                                          : (plates ? 75.0f : 60.0f);
            const int remSec = std::max(1, static_cast<int>(std::ceil((1.0f - charge) * cooldownSec)));
            const std::string secText = std::to_string(remSec) + "s";
            const float stg = std::max(13.0f, std::round(0.84f * smallFont));
            const float stw = hud.textWidth(secText, stg);
            hud.text(secText, ringCx - 0.5f * stw, iconY - 0.5f * stg - 0.5f * m, stg, Color{244, 248, 255, 245});
        }

        // 4e. Subtle [C] keycap at the bottom edge of the ring
        const Rectangle kRect{std::round(ringCx - 0.5f * kb), std::round(ringCy + rOuter - 0.45f * kh), std::round(kb), kh};
        hud.drawRoundedRectAA(kRect, 0.34f, std::max(1.0f, 1.3f * m),
                              ready ? Color{18, 25, 34, 242} : Color{11, 15, 22, 225},
                              ready ? withAlpha(accent, 0.96f) : Color{220, 228, 236, 118});
        const float twC = hud.textWidth(keyC, ktg);
        hud.text(keyC, kRect.x + 0.5f * (kRect.width - twC), kRect.y + 0.5f * (kRect.height - ktg), ktg,
                 ready ? accent : withAlpha(WHITE_COL, 0.78f));

        hud.occupyBottomRightUntil(ringCy - rOuter - 10.0f * m);

        // Active C4/Claymore counters neatly to the left of the ring (no overlap with weapons or killstreaks)
        if (!ctx.hardcore) {
            int c4Active = 0, claymoreActive = 0;
            for (const WorldObject& obj : gs.worldObjects) {
                if (obj.owner != ctx.extras.ownSlot) continue;
                if (obj.kind == WorldObjectKind::C4) ++c4Active;
                else if (obj.kind == WorldObjectKind::Claymore) ++claymoreActive;
            }
            if (c4Active > 0 || claymoreActive > 0) {
                const float tg = std::round(0.74f * smallFont);
                float rx = ringCx - rOuter - 14.0f * m;
                const float pillH = std::round(tg + 10.0f * m);
                const float pillY = ringCy - 0.5f * pillH;
                auto drawCounter = [&](const char* icon, const std::string& txt, Color color) {
                    const float sh = std::round(16.0f * m);
                    const float pw = 16.0f * m + ico.width(icon, sh) + 6.0f * m + hud.textWidth(txt, tg);
                    rx -= pw;
                    hud.drawRoundedRectAA(Rectangle{rx, pillY, pw, pillH}, 0.25f, 1.0f, Color{10, 14, 20, 185},
                                          withAlpha(color, 0.55f));
                    const float ix = rx + 8.0f * m;
                    ico.drawWithShadow(icon, ix, pillY + 0.5f * (pillH - sh), sh, color);
                    hud.text(txt, ix + ico.width(icon, sh) + 6.0f * m, pillY + 0.5f * (pillH - tg), tg, color);
                    rx -= 8.0f * m;
                };
                if (claymoreActive > 0) {
                    drawCounter("grenade_claymore",
                                Tf("equipment.claymore_armed", "{0} Claymore armed", {std::to_string(claymoreActive)}),
                                GOLD_TONE);
                }
                if (c4Active > 0) {
                    drawCounter("grenade_c4",
                                Tf("equipment.c4_placed", "{0} C4 placed", {std::to_string(c4Active)}),
                                WARN_RED);
                }
            }
        }
    }

    // --- 5. Subtle 3D world markers above usable team crates (up to 18 m) ---
    if (!ctx.hardcore && ctx.width > 0 && ctx.height > 0) {
        const float aspect = static_cast<float>(ctx.width) / static_cast<float>(ctx.height);
        const int slot = std::clamp(static_cast<int>(ctx.extras.ownSlot), 0, MAX_COOP_PLAYERS - 1);
        const std::uint16_t ownBit = static_cast<std::uint16_t>(1u << slot);
        for (const WorldObject& obj : gs.worldObjects) {
            if (obj.kind == WorldObjectKind::ThrowingKnife &&
                static_cast<LethalKind>(ps.lethalKind) == LethalKind::ThrowingKnife &&
                obj.owner == ctx.extras.ownSlot) {
                const float dist = length(obj.pos - ps.pos);
                if (dist > 14.0f || dist < 0.8f) continue;
                float px = 0.0f, py = 0.0f;
                if (!projectPoint(ctx.camera, aspect, obj.pos + Vec3{0.0f, 0.35f, 0.0f}, &px, &py)) continue;
                if (px < 0.05f || px > 0.95f || py < 0.08f || py > 0.92f) continue;
                const float alpha = std::clamp(1.0f - (dist - 9.0f) / 5.0f, 0.30f, 0.90f);
                const float ih = std::round(18.0f * m);
                ico.drawCentered("grenade_throwing_knife", px * static_cast<float>(ctx.width),
                                 py * static_cast<float>(ctx.height), ih, withAlpha(WHITE_COL, alpha));
                continue;
            }
            if (obj.kind != WorldObjectKind::AmmoCrate && obj.kind != WorldObjectKind::PlateCrate) continue;
            if (obj.charges <= 0) continue;
            if ((obj.usedMask & ownBit) != 0u) continue;
            const float dist = length(obj.pos - ps.pos);
            if (dist > 18.0f || dist < 1.2f) continue;
            float px = 0.0f, py = 0.0f;
            if (!projectPoint(ctx.camera, aspect, obj.pos + Vec3{0.0f, 0.78f, 0.0f}, &px, &py)) continue;
            if (px < 0.05f || px > 0.95f || py < 0.08f || py > 0.92f) continue;
            const bool plates = obj.kind == WorldObjectKind::PlateCrate;
            const float alpha = std::clamp(1.0f - (dist - 12.0f) / 6.0f, 0.25f, 0.90f);
            const float ih = std::round(20.0f * m);
            ico.drawCentered(plates ? "field_plates" : "field_ammo", px * static_cast<float>(ctx.width),
                             py * static_cast<float>(ctx.height), ih, withAlpha(plates ? BLUE_COL : GOLD_TONE, alpha));
        }
    }
}

} // namespace milly
