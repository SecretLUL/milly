// Workbench (Key B): routing of the 4 views, shared header, drawing widgets and stat helpers.
//   View 1: Loadout Main Menu     (client/workbench_loadout.cpp)
//   View 2: Weapon Switcher       (client/workbench_switcher.cpp)
//   View 3: Weapon Modify         (client/workbench_modify.cpp)
//   View 4: Skins & Charms        (client/workbench_skins.cpp)
#include "client/workbench_internal.h"
#include "client/scene_frame.h"
#include "core/game.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace milly {

namespace workbench {

// --- Context Helpers -------------------------------------------------------------------------

bool WorkbenchContext::isPartUnlocked(WeaponClass k, const std::string& id) const {
    return !progress || milly::isPartUnlocked(values, *progress, k, id);
}

std::string WorkbenchContext::partLockReason(WeaponClass k, const std::string& id) const {
    return progress ? milly::lockReason(values, *progress, k, id) : std::string();
}

bool WorkbenchContext::isWeaponUnlocked(WeaponClass k) const {
    return !progress || milly::isWeaponUnlocked(values, *progress, k);
}

bool WorkbenchContext::isNewEntry(const std::string& key) const {
    return progress && isUnseen(*progress, key);
}

void WorkbenchContext::markSeen(const std::string& key) const {
    if (isNewEntry(key) &&
        std::find(result.seen.begin(), result.seen.end(), key) == result.seen.end()) {
        result.seen.push_back(key);
    }
}

void WorkbenchContext::recordCoord(const std::string& name) const {
    if (!data.recordCoords) return;
    const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    data.coords.push_back({name, 0.5f * (a.x + b.x), 0.5f * (a.y + b.y)});
}

void WorkbenchContext::recordCoordPoint(const std::string& name, float x, float y) const {
    if (!data.recordCoords) return;
    data.coords.push_back({name, x, y});
}

// --- Fonts & Domain Helpers ------------------------------------------------------------------

ImFont* fontBold() {
    return style().bold ? style().bold : ImGui::GetFont();
}

ImFont* fontRegular() {
    return style().regular ? style().regular : ImGui::GetFont();
}

std::string slotIcon(Slot s) {
    if (s == Slot::ConversionKit) return "slot_conversion";
    return std::string("slot_") + slotId(s);
}

const char* categoryShortText(WeaponCategory kat) {
    switch (kat) {
    case WeaponCategory::AssaultRifles: return T("workbench.ar", categoryShortName(kat));
    case WeaponCategory::Smgs: return T("workbench.smg", categoryShortName(kat));
    case WeaponCategory::Shotguns: return T("workbench.shotgun", categoryShortName(kat));
    case WeaponCategory::Dmr: return T("workbench.dmr", categoryShortName(kat));
    case WeaponCategory::SniperRifles: return T("workbench.sniper", categoryShortName(kat));
    case WeaponCategory::Lmgs: return T("workbench.lmg", categoryShortName(kat));
    case WeaponCategory::Pistols: return T("workbench.pistol", categoryShortName(kat));
    case WeaponCategory::SpecialWeapons: return T("workbench.special", categoryShortName(kat));
    }
    return categoryShortName(kat);
}

namespace {
std::string numberText(float v, int decimals) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.*f", decimals, static_cast<double>(v));
    return buf;
}
} // namespace

std::vector<EffectItem> effectsOf(const AttachmentValues& a) {
    std::vector<EffectItem> list;
    auto percent = [&](const char* symbol, const char* name, float value, bool moreIsBetter) {
        if (value == 0.0f) return;
        char shortStr[32], text[96];
        std::snprintf(shortStr, sizeof shortStr, "%+.0f %%", static_cast<double>(value * 100.0f));
        std::snprintf(text, sizeof text, "%s %+.0f %%", name, static_cast<double>(value * 100.0f));
        list.push_back({symbol, shortStr, text, (value > 0.0f) == moreIsBetter ? 1 : -1});
    };
    auto perk = [&](const std::string& text) { list.push_back({nullptr, {}, text, 1}); };

    if (a.optic == OpticKind::RedDot) perk(T("workbench.red_dot_unobstructed_view", "Red dot, unobstructed view"));
    if (a.optic == OpticKind::Holo) perk(T("workbench.circle_with_dot", "Circle with dot"));
    if (a.optic == OpticKind::Thermal) perk(T("workbench.thermal_enemies_glow_bright", "Thermal: enemies glow bright"));
    if (a.zoom > 0.0f) {
        list.push_back({"stat_zoom", numberText(a.zoom, 1) + "x", Tf("workbench.zoom_x", "Zoom {0}x", {numberText(a.zoom, 1)}), 1});
    }
    if (a.underbarrel == UnderbarrelKind::GrenadeLauncher) perk(T("workbench.secondary_weapon_grenade_launcher", "Secondary weapon: Grenade Launcher"));
    if (a.underbarrel == UnderbarrelKind::Shotgun) perk(T("workbench.secondary_weapon_shotgun", "Secondary weapon: Shotgun"));
    if (a.suppressor) perk(T("workbench.suppressed_shot", "Suppressed shot"));
    if (a.removeSuppressor) list.push_back({nullptr, {}, T("workbench.removes_integral_suppressor", "Removes integral suppressor"), -1});
    if (a.fireModes) perk(T("workbench.selectable_fire_modes", "Selectable fire modes"));
    if (a.forceBurst && a.burstCount > 0) {
        perk(Tf("workbench.hyper_burst_rounds", "{0}-round hyper-burst", {std::to_string(a.burstCount)}));
    }
    if (a.noPump) perk(T("workbench.no_pump_fires_as_fast", "No pump: fires as fast as you click"));
    if (a.semiAuto) perk(T("workbench.semi_auto_precision", "Semi-auto precision fire"));
    if (a.doubleSalvo) perk(T("workbench.double_salvo", "Fires both barrels at once (2x pellets · 1 blast per reload)"));
    if (a.noSingleReload) perk(T("workbench.reloads_the_entire_drum_at", "Reloads the entire drum at once"));
    if (a.pellets == 1) perk(T("workbench.one_slug_instead_of_shot", "One slug instead of shot: long, accurate reach"));
    if (a.helmetPenetration) perk(T("workbench.penetrates_armored_helmets", "Penetrates armored helmets"));
    if (a.fireZone) perk(T("workbench.leaves_burning_fire_zone", "Leaves burning fire zone on impact"));
    if (a.fastShells > 0 && a.fastReload < 0.0f) {
        perk(Tf("workbench.first_rounds_faster", "First {0} rounds {1} % faster",
                {std::to_string(a.fastShells), numberText(-a.fastReload * 100.0f, 0)}));
    }
    if (a.laser) perk(T("workbench.laser_beam", "Laser beam"));
    if (a.flashlight) perk(T("workbench.light_cone_forward", "Light cone forward"));
    if (a.noTracer) perk(T("workbench.no_tracers", "No tracers"));
    if (a.hasProjectileEffect) {
        if (a.projectileEffect == ProjectileEffect::ExplosiveBolt) {
            perk(Tf("workbench.explosive_tip_sticks_and_detonates", "Explosive tip: sticks and detonates after {0} s",
                    {numberText(a.projectileFuse > 0.0f ? a.projectileFuse : 0.45f, 2)}));
        } else if (a.projectileEffect == ProjectileEffect::FlashBolt) {
            perk(T("workbench.flash_tip_blinds_enemies_nearby", "Flash tip: blinds enemies nearby"));
        } else if (a.projectileEffect == ProjectileEffect::SmokeBolt) {
            perk(T("workbench.smoke_tip_releases_a_smoke", "Smoke tip: releases a smoke cloud"));
        } else if (a.projectileEffect == ProjectileEffect::Rocket) {
            perk(T("equipment.armor_piercing_rocket_with_a", "Armor-piercing rocket with a large shockwave"));
        }
    }
    if (a.fixedExplosionRadius > 0.0f) {
        const std::string rm = numberText(a.fixedExplosionRadius, 1);
        list.push_back({"explosion", rm + " m", Tf("workbench.blast_radius_m", "Blast radius {0} m", {rm}), 1});
    }

    percent("stat_damage", T("workbench.damage", "Damage"), a.damage, true);
    percent("stat_damage", T("workbench.headshot_damage", "Headshot damage"), a.headFactor, true);
    percent("enemy_soldier", T("workbench.damage_vs_unarmored", "Damage vs. unarmored"), a.damageUnarmored, true);
    percent("plate", T("workbench.damage_vs_armor", "Damage vs. armor"), a.damageArmored, true);
    percent("stat_fire_rate", T("workbench.fire_rate", "Fire rate"), a.fireRate, true);
    percent("stat_fire_rate", T("workbench.fire_rate_in_burst", "Fire rate in burst"), a.burstFireRate, true);
    percent("stat_range", T("workbench.range", "Range"), a.range, true);
    percent("stat_recoil", T("workbench.vertical_recoil", "Vertical recoil"), a.recoilUp, false);
    percent("stat_recoil_side", T("workbench.horizontal_recoil", "Horizontal recoil"), a.recoilSide, false);
    percent("stat_recoil", T("workbench.scope_camera_kick", "Scope camera kick"), a.cameraKick, false);
    percent("bipod", T("workbench.recoil_when_bipodded", "Recoil when bipodded"), a.bipodRecoil, false);
    percent("stat_spread", T("workbench.hip_spread", "Hip spread"), a.hipSpread, false);
    percent("stat_ads_time", T("workbench.spread_when_aiming", "Spread when aiming"), a.adsSpread, false);
    percent("stat_ads_time", T("workbench.aim_time", "Aim time"), a.adsTime, false);
    percent("stat_sprint", T("workbench.sprint_to_shot", "Sprint to shot"), a.sprintToFire, false);
    percent("stat_tempo", T("workbench.move_speed", "Move speed"), a.moveSpeed, true);
    percent("stat_tempo", T("workbench.speed_when_aiming", "Speed when aiming"), a.adsMoveSpeed, true);
    percent("stat_sprint", T("workbench.slide_speed", "Slide speed"), a.slideSpeed, true);
    percent("stat_ads_time", T("workbench.sway_when_aiming", "Sway when aiming"), a.sway, false);
    percent("stat_reload", T("workbench.reload_time", "Reload time"), a.reloadTime, false);
    if (a.fastShells == 0) percent("stat_reload", T("workbench.every_second_reload", "Every second reload"), a.fastReload, false);
    percent("stat_spread", T("workbench.pellet_spread", "Pellet spread"), a.pelletSpread, false);
    percent("stat_draw", T("workbench.draw_weapon", "Draw weapon"), a.drawTime, false);
    percent("magazine", T("workbench.magazine", "Magazine"), a.magazine, true);
    percent("stat_loudness", T("workbench.volume", "Volume"), a.loudness, false);
    percent("explosion", T("workbench.muzzle_flash", "Muzzle flash"), a.muzzleFlash, false);
    percent("explosion", T("workbench.blast_radius", "Blast radius"), a.explosionRadius, true);
    percent("stat_range", T("workbench.projectile_speed", "Projectile speed"), a.projectileSpeed, true);
    percent("stat_range", T("workbench.projectile_drop", "Projectile drop"), a.projectileGravity, false);
    if (a.penetration > 0.0f) {
        const std::string cm = numberText(a.penetration * 100.0f, 0);
        list.push_back({"stat_penetration", cm + " cm", Tf("workbench.penetrates_cm_of_wall", "Penetrates {0} cm of wall", {cm}), 1});
    }
    if (a.penetration < 0.0f) list.push_back({"stat_penetration", "0", T("workbench.no_penetration", "No penetration"), -1});
    if (a.burnDuration > 0.0f) {
        perk(Tf("workbench.ignites_after_s_damage_per", "Ignites after {0} s ({1} damage per second)",
                {numberText(a.burnDuration, 0), numberText(a.burnDamagePerSec, 0)}));
    }
    if (a.weightKg != 0.0f) {
        const std::string shortStr = std::string(a.weightKg > 0.0f ? "+" : "") + numberText(a.weightKg, 2) + " kg";
        list.push_back({"stat_weight", shortStr, Tf("workbench.weight", "Weight {0}", {shortStr}), a.weightKg < 0.0f ? 1 : -1});
    }
    if (list.empty()) list.push_back({nullptr, {}, T("workbench.cosmetic_only", "Cosmetic only"), 0});
    return list;
}

std::string shortLockState(const Values& values, const Progress* f, WeaponClass klasse, const std::string& id) {
    const int abWaffe = partUnlockWeaponLevel(values, klasse, id);
    if (abWaffe > 1) return Tf("common.level_short", "Lv {0}", {std::to_string(abWaffe)});
    const int abSpieler = partUnlockPlayerLevel(values, id);
    if (abSpieler > 0) return Tf("common.player_level_short", "PLv {0}", {std::to_string(abSpieler)});
    if (!f) return {};
    for (const CamoChallenge& t : values.progress.camoChallenges) {
        if (t.partId != id) continue;
        if (t.allGold) {
            int stand = 0;
            if (!t.prerequisite.empty()) {
                for (const WeaponProgress& wf : f->weapons) {
                    bool alle = true;
                    for (const std::string& req : t.prerequisite) {
                        if (std::find(wf.unlockedCamos.begin(), wf.unlockedCamos.end(), req) == wf.unlockedCamos.end()) {
                            alle = false;
                            break;
                        }
                    }
                    stand += alle ? 1 : 0;
                }
            }
            return std::to_string(stand) + "/" + std::to_string(WEAPON_COUNT);
        }
        const WeaponProgress& wf = f->weapon(klasse);
        for (const std::string& vorher : t.prerequisite) {
            if (std::find(wf.unlockedCamos.begin(), wf.unlockedCamos.end(), vorher) == wf.unlockedCamos.end()) return {};
        }
        int stand = 0;
        for (const auto& [tid, n] : wf.camoProgress) {
            if (tid == t.partId) stand = n;
        }
        return formatThousands(stand) + "/" + formatThousands(std::max(t.target, 1));
    }
    return {};
}

bool hasNewPartsForWeapon(const WorkbenchContext& ctx, WeaponClass klasse) {
    if (!ctx.progress) return false;
    if (ctx.isNewEntry(unseenKeyWeapon(klasse))) return true;
    for (const AttachmentValues* a : partsFor(ctx.values, klasse)) {
        if (ctx.data.pvpMode && !Game::isPvpAllowedAttachment(*a)) continue;
        if (ctx.isNewEntry(unseenKeyPart(klasse, a->id))) return true;
    }
    return false;
}

bool hasNewPartsForSlot(const WorkbenchContext& ctx, WeaponClass klasse, Slot slot) {
    if (!ctx.progress) return false;
    for (const AttachmentValues* a : partsFor(ctx.values, klasse)) {
        if (ctx.data.pvpMode && !Game::isPvpAllowedAttachment(*a)) continue;
        if (a->slot == slot && ctx.isNewEntry(unseenKeyPart(klasse, a->id))) return true;
    }
    return false;
}

// --- Shared UI Widgets -----------------------------------------------------------------------

void drawPanelBorder(ImDrawList* dl, ImVec2 a, ImVec2 b, float rounding, float opacity, bool accent, float borderWidth) {
    const Style& s = style();
    const int bgA = static_cast<int>(std::clamp(opacity, 0.0f, 1.0f) * 255.0f);
    const ImU32 bg = accent ? IM_COL32(34, 30, 24, bgA) : IM_COL32(16, 21, 28, bgA);
    dl->AddRectFilled(a, b, bg, rounding);
    // Subtle top highlight shimmer for depth as in the mockups.
    dl->AddLine(ImVec2(a.x + rounding, a.y + 0.5f), ImVec2(b.x - rounding, a.y + 0.5f),
                accent ? styleColor(s.accentLight, 0.45f) : IM_COL32(255, 255, 255, 22), 1.0f);
    dl->AddRect(a, b, accent ? styleColor(s.accent, 0.95f) : CARD_BORDER, rounding, 0, borderWidth);
}

void drawNewBadge(ImDrawList* dl, float x, float y, float hoehe) {
    const Style& s = style();
    const float b = icons().width("new", 0.62f * hoehe) + 0.5f * hoehe;
    dl->AddRectFilled(ImVec2(x, y), ImVec2(x + b, y + hoehe), styleColor(s.accent), 0.22f * hoehe);
    menuIconAt(dl, "new", x + 0.25f * hoehe, y + 0.19f * hoehe, 0.62f * hoehe, TEXT_DARK);
}

float newBadgeWidth(float hoehe) {
    return icons().width("new", 0.62f * hoehe) + 0.5f * hoehe;
}

void drawXpBar(ImDrawList* dl, ImVec2 a, float breite, float hoehe, float anteil) {
    const Style& s = style();
    const float rund = 0.5f * hoehe;
    dl->AddRectFilled(a, ImVec2(a.x + breite, a.y + hoehe), IM_COL32(36, 42, 52, 235), rund);
    const float fb = breite * std::clamp(anteil, 0.0f, 1.0f);
    if (fb > 1.0f) {
        dl->AddRectFilled(a, ImVec2(a.x + fb, a.y + hoehe), styleColor(s.accent), rund);
    }
}

bool drawPillButton(const char* id, const char* text, ImVec2 groesse, bool aktiv, bool betont,
                    bool deaktiviert, const char* symbolLinks, const char* symbolRechts, float schriftFaktor) {
    const Style& s = style();
    const float m = s.scale;
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const ImVec2 b(a.x + groesse.x, a.y + groesse.y);
    const bool klick = ImGui::InvisibleButton(id, groesse);
    const bool ueber = !deaktiviert && ImGui::IsItemHovered();
    const float t = styleSmooth(ImGui::GetItemID(), (aktiv || ueber) ? 1.0f : 0.0f);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float rund = std::round(6.0f * m);

    if (betont && !deaktiviert) {
        const ImVec4 c(s.accent.x + (s.accentLight.x - s.accent.x) * (0.30f * t),
                       s.accent.y + (s.accentLight.y - s.accent.y) * (0.30f * t),
                       s.accent.z + (s.accentLight.z - s.accent.z) * (0.30f * t), 1.0f);
        dl->AddRectFilled(a, b, styleColor(c), rund);
        dl->AddRect(a, b, styleColor(s.accentLight, 0.55f + 0.45f * t), rund, 0, 1.0f);
    } else if (aktiv && !deaktiviert) {
        dl->AddRectFilled(a, b, styleColor(s.accent, 0.96f), rund);
        dl->AddRect(a, b, styleColor(s.accentLight, 0.85f), rund, 0, 1.0f);
    } else {
        const float bgA = deaktiviert ? 0.38f : (0.76f + 0.18f * t);
        dl->AddRectFilled(a, b, IM_COL32(24, 30, 39, static_cast<int>(bgA * 255.0f)), rund);
        dl->AddRect(a, b, deaktiviert ? IM_COL32(70, 78, 90, 95) : (ueber ? styleColor(s.accent, 0.90f) : CARD_BORDER),
                    rund, 0, ueber ? std::max(1.2f, 1.4f * m) : 1.0f);
    }

    const ImU32 fg = deaktiviert
                         ? IM_COL32(130, 136, 146, 150)
                         : ((betont || aktiv) ? TEXT_DARK : (ueber ? styleColor(s.accentLight) : BRIGHT_COL));

    const float g = schriftFaktor * s.fontSize;
    const float iconH = std::round(0.86f * g);
    const float iconPad = std::round(7.0f * m);
    const float bLinks = symbolLinks ? (icons().width(symbolLinks, iconH) + iconPad) : 0.0f;
    const float bRechts = symbolRechts ? (icons().width(symbolRechts, iconH) + iconPad) : 0.0f;
    ImVec2 ts = fontBold()->CalcTextSizeA(g, 10000.0f, 0.0f, text);
    float gesB = bLinks + ts.x + bRechts;
    float effektG = g;
    const float maxB = groesse.x - 14.0f * m;
    if (gesB > maxB && ts.x > 1.0f) {
        const float zielTs = std::max(16.0f, maxB - bLinks - bRechts);
        effektG = g * std::clamp(zielTs / ts.x, 0.68f, 1.0f);
        ts = fontBold()->CalcTextSizeA(effektG, 10000.0f, 0.0f, text);
        gesB = bLinks + ts.x + bRechts;
    }

    float x = std::round(a.x + 0.5f * (groesse.x - gesB));
    const float my = a.y + 0.5f * groesse.y;
    dl->PushClipRect(ImVec2(a.x + 3.0f, a.y), ImVec2(b.x - 3.0f, b.y), true);
    if (symbolLinks) {
        menuIconAt(dl, symbolLinks, x, std::round(my - 0.5f * iconH), iconH, fg);
        x += bLinks;
    }
    dl->AddText(fontBold(), effektG, ImVec2(std::round(x), std::round(my - 0.5f * ts.y)), fg, text);
    x += ts.x;
    if (symbolRechts) {
        x += iconPad;
        menuIconAt(dl, symbolRechts, x, std::round(my - 0.5f * iconH), iconH, fg);
    }
    dl->PopClipRect();
    return klick && !deaktiviert;
}

bool drawIconTile(const char* kennung, const char* symbol, ImVec2 groesse, int zustand,
                  float symbolHoehe, const char* unterzeile) {
    const Style& s = style();
    const float m = s.scale;
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const ImVec2 b(a.x + groesse.x, a.y + groesse.y);
    const bool klick = ImGui::InvisibleButton(kennung, groesse);
    const bool ueber = ImGui::IsItemHovered();
    const float t = styleSmooth(ImGui::GetItemID(), ueber && zustand != 2 ? 1.0f : 0.0f);
    ImDrawList* d = ImGui::GetWindowDrawList();
    const bool gewaehlt = zustand == 1;
    const float rund = std::round(8.0f * m);

    if (gewaehlt) {
        const ImU32 fill = IM_COL32(58, 44, 22, 232);
        d->AddRectFilled(a, b, fill, rund);
        d->AddRect(a, b, styleColor(s.accent, 1.0f), rund, 0, std::max(1.8f, 2.0f * m));
    } else {
        const int alpha = zustand == 2 ? 115 : static_cast<int>((0.76f + 0.18f * t) * 255.0f);
        d->AddRectFilled(a, b, IM_COL32(22, 28, 36, alpha), rund);
        d->AddRect(a, b, zustand == 2 ? IM_COL32(62, 70, 82, 110) : (ueber ? styleColor(s.accent, 0.72f) : CARD_BORDER),
                   rund, 0, 1.0f);
    }

    const float unterH = unterzeile ? 0.92f * s.fontSize : 0.0f;
    const float my = a.y + 0.5f * (groesse.y - unterH) - (unterzeile ? 1.0f * m : 0.0f);
    const ImVec4 farbe = zustand == 2 ? s.muted : (gewaehlt ? s.text : (ueber ? s.accentLight : s.text));
    const float deck = zustand == 2 ? 0.42f : (zustand == 3 ? 0.55f : 0.95f);
    const float v = icons().aspectRatio(symbol);
    const float sh = std::min(symbolHoehe, (groesse.x - 14.0f * m) / std::max(v, 0.1f));
    menuIconCentered(d, symbol, 0.5f * (a.x + b.x), my, sh, styleColor(farbe, deck));

    if (unterzeile) {
        float g = 0.76f * s.fontSize;
        ImVec2 ts = fontRegular()->CalcTextSizeA(g, 10000.0f, 0.0f, unterzeile);
        if (ts.x > groesse.x - 8.0f * m && ts.x > 1.0f) {
            g *= std::clamp((groesse.x - 8.0f * m) / ts.x, 0.72f, 1.0f);
            ts = fontRegular()->CalcTextSizeA(g, 10000.0f, 0.0f, unterzeile);
        }
        d->PushClipRect(ImVec2(a.x + 3.0f, a.y), ImVec2(b.x - 3.0f, b.y), true);
        d->AddText(fontRegular(), g,
                   ImVec2(std::round(std::max(a.x + 3.0f, 0.5f * (a.x + b.x) - 0.5f * ts.x)), b.y - ts.y - 6.0f * m),
                   styleColor(zustand == 2 ? s.muted : (gewaehlt ? s.text : s.muted), zustand == 2 ? 0.5f : 0.95f), unterzeile);
        d->PopClipRect();
    }
    if (zustand == 2) {
        const float lh = 0.78f * s.fontSize;
        menuIconAt(d, "lock", b.x - lh - 5.0f * m, a.y + 5.0f * m, lh, styleColor(s.muted, 0.8f));
    }
    return klick && zustand != 2;
}

bool drawIconButton(const char* id, const char* icon, float edge, const char* tooltip, bool red, bool armed) {
    const Style& s = style();
    const float m = s.scale;
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const bool clicked = ImGui::InvisibleButton(id, ImVec2(edge, edge));
    const bool hovered = ImGui::IsItemHovered();
    const float t = styleSmooth(ImGui::GetItemID(), hovered ? 1.0f : 0.0f);
    ImDrawList* d = ImGui::GetWindowDrawList();
    const ImVec2 b(a.x + edge, a.y + edge);
    const float rounding = std::round(6.0f * m);
    if (red) {
        d->AddRectFilled(a, b, armed ? styleColor(s.bad, 0.95f) : IM_COL32(24, 30, 39, 210), rounding);
        d->AddRect(a, b, styleColor(s.bad, armed ? 1.0f : 0.55f + 0.45f * t), rounding);
        menuIconCentered(d, icon, a.x + 0.5f * edge, a.y + 0.5f * edge, 0.54f * edge,
                         armed ? IM_COL32(255, 255, 255, 255) : styleColor(s.bad, 0.85f + 0.15f * t));
    } else {
        d->AddRectFilled(a, b, IM_COL32(24, 30, 39, 210), rounding);
        d->AddRect(a, b, hovered ? styleColor(s.accent, 0.95f) : CARD_BORDER, rounding);
        menuIconCentered(d, icon, a.x + 0.5f * edge, a.y + 0.5f * edge, 0.52f * edge, styleColor(hovered ? s.accentLight : s.text));
    }
    if (hovered && tooltip) ImGui::SetTooltip("%s", tooltip);
    return clicked;
}

// --- Shared header for View 3 (Modify) and View 4 (Skins & Charms) -------------------

float drawWeaponHeader(WorkbenchContext& ctx) {
    const Style& s = ctx.st;
    const float m = ctx.m;
    const float W = ctx.windowSize.x;
    const float headerH = std::round(68.0f * m);
    const float marginX = std::round(28.0f * m);
    const float btnH = std::round(40.0f * m);
    const float btnY = std::round(0.5f * (headerH - btnH));

    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(W, headerH));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoTitleBar |
                                   ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                                   ImGuiWindowFlags_NoBackground;
    if (ImGui::Begin("##workbench_weapon_header", nullptr, flags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(W, headerH),
                                    IM_COL32(10, 14, 20, 232), IM_COL32(10, 14, 20, 232),
                                    IM_COL32(10, 14, 20, 165), IM_COL32(10, 14, 20, 165));
        dl->AddLine(ImVec2(0.0f, headerH - 1.0f), ImVec2(W, headerH - 1.0f), IM_COL32(255, 255, 255, 22), 1.0f);

        // Left: <- LOADOUT + Weapon name · Category · LV N
        const float backW = std::round(136.0f * m);
        ImGui::SetCursorScreenPos(ImVec2(marginX, btnY));
        if (drawPillButton("##hdr_loadout", T("workbench.loadout", "LOADOUT"), ImVec2(backW, btnH),
                           false, false, false, "arrow_left", nullptr, 0.88f)) {
            ctx.page = WorkbenchPage::Loadout;
            ctx.popoverOpen = false;
        }
        ctx.recordCoord("zurueck_loadout");

        const WeaponClass k = ctx.weapon;
        const std::string weaponName = Tw(ctx.values.baseWeapon(k).name);
        const char* catShort = categoryShortText(weaponCategory(k));
        std::string info = weaponName + "  ·  " + catShort;
        const bool locked = !ctx.isWeaponUnlocked(k);
        std::string lvText;
        if (!locked && ctx.progress && ctx.values.progress.loaded) {
            const LevelInfo wl = weaponLevel(ctx.values.progress, ctx.progress->weapon(k).xp);
            lvText = "  ·  LV " + std::to_string(wl.level);
        }
        const float titleSize = 1.24f * s.fontSize;
        const float tx = marginX + backW + 18.0f * m;
        const ImVec2 nameSize = fontBold()->CalcTextSizeA(titleSize, 10000.0f, 0.0f, info.c_str());
        const float ty = std::round(0.5f * (headerH - nameSize.y));
        dl->AddText(fontBold(), titleSize, ImVec2(tx, ty), BRIGHT_COL, info.c_str());
        if (!lvText.empty()) {
            dl->AddText(fontBold(), titleSize, ImVec2(tx + nameSize.x, ty), MUTED_COL, lvText.c_str());
        } else if (locked) {
            const float sh = 0.86f * titleSize;
            menuIconAt(dl, "lock", tx + nameSize.x + 10.0f * m, std::round(0.5f * (headerH - sh)), sh, styleColor(s.accent));
        }

        // Center: exactly 2 sub-tabs: MODIFY | SKINS & CHARMS
        const char* tabText[2] = {
            T("workbench.modify_2", "MODIFY"),
            T("workbench.skins_charms", "SKINS & CHARMS"),
        };
        const char* tabCoords[2] = {"reiter_umbau", "reiter_skins"};
        const float tabSize = 0.94f * s.fontSize;
        const float tabPad = std::round(24.0f * m);
        const float tabGap = std::round(28.0f * m);
        const float b0 = fontBold()->CalcTextSizeA(tabSize, 10000.0f, 0.0f, tabText[0]).x + 2.0f * tabPad;
        const float b1 = fontBold()->CalcTextSizeA(tabSize, 10000.0f, 0.0f, tabText[1]).x + 2.0f * tabPad;
        const float totalTabW = b0 + tabGap + b1;
        float tabX = std::round(0.5f * (W - totalTabW));
        for (int i = 0; i < 2; ++i) {
            const float tb = (i == 0) ? b0 : b1;
            const bool active = (i == 0 && ctx.page == WorkbenchPage::Modify) ||
                                (i == 1 && ctx.page == WorkbenchPage::Skins);
            const ImVec2 pa(tabX, 0.0f);
            const ImVec2 pb(tabX + tb, headerH);
            ImGui::SetCursorScreenPos(pa);
            ImGui::PushID(8100 + i);
            const bool clicked = ImGui::InvisibleButton("##weapon_subtab", ImVec2(tb, headerH));
            ImGui::PopID();
            ctx.recordCoord(tabCoords[i]);
            const bool hovered = ImGui::IsItemHovered();
            const float t = styleSmooth(ImGui::GetItemID(), active ? 1.0f : (hovered ? 0.5f : 0.0f));
            if (clicked) {
                ctx.page = (i == 0) ? WorkbenchPage::Modify : WorkbenchPage::Skins;
                ctx.popoverOpen = false;
                if (i == 1) ctx.activeSlot = static_cast<int>(ctx.charmMode ? Slot::Charm : Slot::Cosmetic);
            }
            const ImVec2 ts = fontBold()->CalcTextSizeA(tabSize, 10000.0f, 0.0f, tabText[i]);
            dl->AddText(fontBold(), tabSize,
                        ImVec2(std::round(tabX + 0.5f * (tb - ts.x)), std::round(0.5f * (headerH - ts.y))),
                        styleColor(active ? s.accentLight : (hovered ? s.text : s.muted)), tabText[i]);
            if (t > 0.01f) {
                const float barH = std::max(2.0f, std::round(3.0f * m));
                dl->AddRectFilled(ImVec2(tabX + 6.0f * m, headerH - barH),
                                  ImVec2(tabX + tb - 6.0f * m, headerH),
                                  styleColor(s.accent, active ? 1.0f : 0.5f * t));
            }
            tabX += tb + tabGap;
        }

        // Right: [H] Hide UI | Shooting Range | BACK [ESC]
        const float gapR = std::round(10.0f * m);
        const char* backLabel = T("workbench.back_esc", "BACK [ESC]");
        const float backBtnW = std::round(162.0f * m);
        const char* rangeLabel = T("workbench.shooting_range", "Shooting Range");
        const bool showRange = ctx.data.testButton || (!ctx.data.fromMainMenu && !ctx.data.inRange);
        const float rangeBtnW = showRange ? std::round(138.0f * m) : 0.0f;
        const char* uiHideLabel = T("workbench.h_hide_ui", "[H] Hide UI");
        const float uiHideW = std::round(176.0f * m);

        float rx = W - marginX - backBtnW;
        ImGui::SetCursorScreenPos(ImVec2(rx, btnY));
        if (drawPillButton("##hdr_back", backLabel, ImVec2(backBtnW, btnH), false, true, false, nullptr, nullptr, 0.88f)) {
            ctx.result.close = true;
        }
        ctx.recordCoord("weiter");

        if (showRange) {
            rx -= gapR + rangeBtnW;
            ImGui::SetCursorScreenPos(ImVec2(rx, btnY));
            if (drawPillButton("##hdr_range", rangeLabel, ImVec2(rangeBtnW, btnH), false, false, false, nullptr, nullptr, 0.86f)) {
                if (ctx.data.testButton) ctx.result.rangeTest = true;
                else ctx.result.range = true;
            }
            ctx.recordCoord(ctx.data.testButton ? "schiessstand_testen" : "zum_schiessstand");
            if (ctx.data.testButton && ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s", T("workbench.apply_this_build_to_the", "Apply this build to the Shooting Range.\nEsc or B brings you right back here."));
            }
        }

        rx -= gapR + uiHideW;
        ImGui::SetCursorScreenPos(ImVec2(rx, btnY));
        if (drawPillButton("##hdr_ui_hide", uiHideLabel, ImVec2(uiHideW, btnH), false, false, false, nullptr, nullptr, 0.82f)) {
            ctx.uiHidden = true;
        }
        ctx.recordCoord("ui_ausblenden");
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s", T("workbench.hide_all_ui_elements_to", "Hide all UI elements to view the weapon freely (H key).\nDrag: rotate · Mouse wheel: zoom · H or Esc: show UI again"));
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
    return headerH;
}

// --- Shared 3D camera controls -----------------------------------------------------------

void handleWeaponCamera(WorkbenchContext& ctx, ImVec2 stageMin, ImVec2 stageMax) {
    if (ctx.data.displayOnly) return;
    ImGuiIO& io = ImGui::GetIO();
    if (io.WantCaptureMouse) return;
    const ImVec2 mp = io.MousePos;
    const bool inArea = mp.x >= stageMin.x && mp.x <= stageMax.x && mp.y >= stageMin.y && mp.y <= stageMax.y;
    if (!inArea && !ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2.0f)) return;
    if (ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2.0f)) {
        ctx.view.yaw += io.MouseDelta.x * 0.008f;
        ctx.view.tilt = std::clamp(ctx.view.tilt + io.MouseDelta.y * 0.006f, -0.8f, 0.8f);
    }
    if (inArea && io.MouseWheel != 0.0f) {
        ctx.view.zoom = std::clamp(ctx.view.zoom * (1.0f + 0.12f * io.MouseWheel), 0.7f, 2.6f);
    }
}

// --- Practical stats table in the details column (View 3) -----------------------------------------------

void drawPracticeTable(WorkbenchContext& ctx, const WeaponValues& wBare, const WeaponValues& wCurrent,
                       const WeaponValues& wNext, bool hasPreview) {
    const Style& s = ctx.st;
    const float m = ctx.m;
    const float line = ctx.lineHeight;
    const PracticalStats pBare = computePracticalStats(ctx.values, wBare);
    const PracticalStats pCurrent = computePracticalStats(ctx.values, wCurrent);
    const PracticalStats pNext = computePracticalStats(ctx.values, wNext);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float totalW = ImGui::GetContentRegionAvail().x;
    const float subSize = 0.82f * s.fontSize;
    const std::string subText = Tf("workbench_stats.subtitle", "Against Soldier ({0} HP) · {1} m reference",
                                   {numberText(pCurrent.soldierHealth, 0), numberText(pCurrent.referenceDistance, 0)});
    dl->AddText(fontRegular(), subSize, ImGui::GetCursorScreenPos(), MUTED_COL, subText.c_str());
    ImGui::Dummy(ImVec2(totalW, std::round(1.05f * line)));

    const float rowH = std::round(1.32f * line);
    const float iconH = std::round(0.88f * line);
    const float labelSize = 0.90f * s.fontSize;
    const float valSize = 0.92f * s.fontSize;
    int rowIndex = 0;

    auto hitPair = [](int close, int distant) {
        return close == distant ? std::to_string(close) : (std::to_string(close) + " / " + std::to_string(distant));
    };
    auto hitBetter = [](int closeA, int distantA, int closeB, int distantB) {
        return closeA != closeB ? (closeA < closeB) : (distantA < distantB);
    };
    auto ttkText = [](float sec) -> std::string {
        if (sec <= 0.004f) return T("workbench_stats.instant", "Instant");
        return numberText(sec, 2) + " s";
    };
    auto reloadText = [](float tact, float empty) -> std::string {
        if (std::fabs(tact - empty) < 0.005f) return numberText(tact, 2) + " s";
        return numberText(tact, 2) + " / " + numberText(empty, 2) + " s";
    };
    auto hearText = [](float meters) -> std::string {
        if (meters < 0.5f) return T("workbench_stats.silent", "Silent");
        return std::to_string(static_cast<int>(std::lround(meters))) + " m";
    };
    auto magWeightText = [](int mag, float kg) -> std::string {
        return std::to_string(mag) + " · " + numberText(kg, 2) + " kg";
    };

    auto practiceRow = [&](const char* icon, const std::string& title, const std::string& curTxt,
                           const std::string& nextTxt, const std::string& bareTxt, bool diffFromBare,
                           bool betterThanBare, bool previewDiff, bool previewBetter, const std::string& tipBase) {
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        const ImVec2 end(pos.x + totalW, pos.y + rowH);
        ImGui::Dummy(ImVec2(totalW, rowH));
        const bool hovered = ImGui::IsItemHovered();
        if (hovered) {
            dl->AddRectFilled(pos, end, styleColor(s.surface, 0.78f), 3.0f);
            dl->AddRect(pos, end, styleColor(s.line, 0.65f), 3.0f);
        } else if ((rowIndex & 1) == 0) {
            dl->AddRectFilled(pos, end, styleColor(s.surface, 0.36f), 3.0f);
        }
        ++rowIndex;

        const ImU32 accentCol = previewDiff ? (previewBetter ? GREEN_COL : RED_TONE)
                                            : (diffFromBare ? (betterThanBare ? GREEN_COL : RED_TONE) : BRIGHT_COL);
        const ImU32 iconCol = previewDiff ? (previewBetter ? GREEN_COL : RED_TONE)
                                          : (diffFromBare ? (betterThanBare ? GREEN_COL : RED_TONE) : MUTED_COL);
        menuIconAt(dl, icon, pos.x + 6.0f * m, pos.y + 0.5f * (rowH - iconH), iconH, iconCol);

        const float textX = pos.x + iconH + 14.0f * m;
        const float rightEdge = end.x - 8.0f * m;
        float valLeftX = rightEdge;

        if (previewDiff) {
            float g = valSize;
            const float arrowPad = 4.0f * m;
            float arrowH = std::round(0.74f * g);
            float arrowW = icons().width("arrow_right", arrowH);
            ImVec2 sOld = fontRegular()->CalcTextSizeA(g, 10000.0f, 0.0f, curTxt.c_str());
            ImVec2 sNew = fontBold()->CalcTextSizeA(g, 10000.0f, 0.0f, nextTxt.c_str());
            const float maxValW = 0.56f * totalW;
            const float totalValW = sOld.x + arrowW + 2.0f * arrowPad + sNew.x;
            if (totalValW > maxValW && totalValW > 1.0f) {
                g *= std::max(0.72f, maxValW / totalValW);
                arrowH = std::round(0.74f * g);
                arrowW = icons().width("arrow_right", arrowH);
                sOld = fontRegular()->CalcTextSizeA(g, 10000.0f, 0.0f, curTxt.c_str());
                sNew = fontBold()->CalcTextSizeA(g, 10000.0f, 0.0f, nextTxt.c_str());
            }
            const float xNew = rightEdge - sNew.x;
            const float xArrow = xNew - arrowPad - arrowW;
            const float xOld = xArrow - arrowPad - sOld.x;
            valLeftX = xOld;
            dl->AddText(fontRegular(), g, ImVec2(std::round(xOld), std::round(pos.y + 0.5f * (rowH - sOld.y))), MUTED_COL, curTxt.c_str());
            menuIconAt(dl, "arrow_right", std::round(xArrow), std::round(pos.y + 0.5f * (rowH - arrowH)), arrowH, styleColor(s.accentLight));
            dl->AddText(fontBold(), g, ImVec2(std::round(xNew), std::round(pos.y + 0.5f * (rowH - sNew.y))), accentCol, nextTxt.c_str());
        } else {
            const ImVec2 sVal = fontBold()->CalcTextSizeA(valSize, 10000.0f, 0.0f, curTxt.c_str());
            valLeftX = rightEdge - sVal.x;
            dl->AddText(fontBold(), valSize, ImVec2(std::round(valLeftX), std::round(pos.y + 0.5f * (rowH - sVal.y))),
                        accentCol, curTxt.c_str());
        }

        const ImVec2 sTitle = fontRegular()->CalcTextSizeA(labelSize, 10000.0f, 0.0f, title.c_str());
        dl->PushClipRect(ImVec2(textX, pos.y), ImVec2(std::max(textX + 20.0f, valLeftX - 8.0f * m), end.y), true);
        dl->AddText(fontRegular(), labelSize, ImVec2(std::round(textX), std::round(pos.y + 0.5f * (rowH - sTitle.y))), BRIGHT_COL, title.c_str());
        dl->PopClipRect();

        if (hovered) {
            std::string tip = tipBase;
            if (diffFromBare) tip += Tf("workbench_stats.bare_weapon", "\nBare weapon: {0}", {bareTxt});
            if (previewDiff) tip += Tf("workbench_stats.with_the_part_under_the", "\nWith the part under the cursor: {0}", {nextTxt});
            ImGui::SetTooltip("%s", tip.c_str());
        }
    };

    practiceRow("enemy_soldier", T("workbench_stats.body_hits_near_far", "Body Hits (near / far)"),
                hitPair(pCurrent.bodyHitsClose, pCurrent.bodyHitsDistant),
                hitPair(pNext.bodyHitsClose, pNext.bodyHitsDistant),
                hitPair(pBare.bodyHitsClose, pBare.bodyHitsDistant),
                pCurrent.bodyHitsClose != pBare.bodyHitsClose || pCurrent.bodyHitsDistant != pBare.bodyHitsDistant,
                hitBetter(pCurrent.bodyHitsClose, pCurrent.bodyHitsDistant, pBare.bodyHitsClose, pBare.bodyHitsDistant),
                hasPreview && (pNext.bodyHitsClose != pCurrent.bodyHitsClose || pNext.bodyHitsDistant != pCurrent.bodyHitsDistant),
                hitBetter(pNext.bodyHitsClose, pNext.bodyHitsDistant, pCurrent.bodyHitsClose, pCurrent.bodyHitsDistant),
                Tf("workbench_stats.body_hits_needed_until_a", "Body hits needed until a Soldier ({0} HP) falls.\nNear (up to {1} m): {2} damage/shot ({3} hits)\nFar (from {4} m): {5} damage/shot ({6} hits)",
                   {numberText(pCurrent.soldierHealth, 0), numberText(wCurrent.rangeFull, 0), numberText(pCurrent.damageClose, 1),
                    std::to_string(pCurrent.bodyHitsClose), numberText(wCurrent.rangeMin, 0), numberText(pCurrent.damageDistant, 1),
                    std::to_string(pCurrent.bodyHitsDistant)}));

    practiceRow("headshot", T("workbench_stats.headshots_near_far", "Headshots (near / far)"),
                hitPair(pCurrent.headHitsClose, pCurrent.headHitsDistant),
                hitPair(pNext.headHitsClose, pNext.headHitsDistant),
                hitPair(pBare.headHitsClose, pBare.headHitsDistant),
                pCurrent.headHitsClose != pBare.headHitsClose || pCurrent.headHitsDistant != pBare.headHitsDistant,
                hitBetter(pCurrent.headHitsClose, pCurrent.headHitsDistant, pBare.headHitsClose, pBare.headHitsDistant),
                hasPreview && (pNext.headHitsClose != pCurrent.headHitsClose || pNext.headHitsDistant != pCurrent.headHitsDistant),
                hitBetter(pNext.headHitsClose, pNext.headHitsDistant, pCurrent.headHitsClose, pCurrent.headHitsDistant),
                Tf("workbench_stats.headshots_needed_until_a_soldier", "Headshots needed until a Soldier ({0} HP) falls.\nNear (up to {1} m): {2} damage/shot ({3} hits)\nFar (from {4} m): {5} damage/shot ({6} hits)",
                   {numberText(pCurrent.soldierHealth, 0), numberText(wCurrent.rangeFull, 0), numberText(pCurrent.headDamageClose, 1),
                    std::to_string(pCurrent.headHitsClose), numberText(wCurrent.rangeMin, 0), numberText(pCurrent.headDamageDistant, 1),
                    std::to_string(pCurrent.headHitsDistant)}));

    const long long cDps = static_cast<long long>(std::lround(pCurrent.dps));
    const long long nDps = static_cast<long long>(std::lround(pNext.dps));
    const long long bDps = static_cast<long long>(std::lround(pBare.dps));
    practiceRow("stat_damage", T("workbench_stats.damage_second_dps", "Damage / Second (DPS)"),
                formatThousands(cDps), formatThousands(nDps), formatThousands(bDps),
                cDps != bDps, cDps > bDps, hasPreview && nDps != cDps, nDps > cDps,
                T("workbench_stats.theoretical_body_damage_per_second", "Theoretical body damage per second at short range (damage × bullets × fire rate/60)."));

    const std::string distTxt = numberText(pCurrent.referenceDistance, 0);
    practiceRow("clock", Tf("workbench_stats.ttk_m_body", "TTK {0} m (Body)", {distTxt}),
                ttkText(pCurrent.ttkBody25m), ttkText(pNext.ttkBody25m), ttkText(pBare.ttkBody25m),
                std::fabs(pCurrent.ttkBody25m - pBare.ttkBody25m) >= 0.005f, pCurrent.ttkBody25m < pBare.ttkBody25m,
                hasPreview && std::fabs(pNext.ttkBody25m - pCurrent.ttkBody25m) >= 0.005f, pNext.ttkBody25m < pCurrent.ttkBody25m,
                Tf("workbench_stats.time_to_kill_at_m", "Time to kill at {0} m with body hits ({1} hits).",
                   {distTxt, std::to_string(pCurrent.bodyHits25m)}));

    practiceRow("target", Tf("workbench_stats.ttk_m_head", "TTK {0} m (Head)", {distTxt}),
                ttkText(pCurrent.ttkHead25m), ttkText(pNext.ttkHead25m), ttkText(pBare.ttkHead25m),
                std::fabs(pCurrent.ttkHead25m - pBare.ttkHead25m) >= 0.005f, pCurrent.ttkHead25m < pBare.ttkHead25m,
                hasPreview && std::fabs(pNext.ttkHead25m - pCurrent.ttkHead25m) >= 0.005f, pNext.ttkHead25m < pCurrent.ttkHead25m,
                Tf("workbench_stats.time_to_kill_at_m_2", "Time to kill at {0} m with headshots ({1} hits).",
                   {distTxt, std::to_string(pCurrent.headHits25m)}));

    practiceRow("stat_reload",
                pCurrent.singleReload ? T("workbench_stats.reload_1_full", "Reload (1 / full)")
                                      : T("workbench_stats.reload_tact_empty", "Reload (tact. / empty)"),
                reloadText(pCurrent.reloadTactical, pCurrent.reloadEmpty),
                reloadText(pNext.reloadTactical, pNext.reloadEmpty),
                reloadText(pBare.reloadTactical, pBare.reloadEmpty),
                std::fabs(pCurrent.reloadTactical - pBare.reloadTactical) >= 0.005f ||
                    std::fabs(pCurrent.reloadEmpty - pBare.reloadEmpty) >= 0.005f,
                (pCurrent.reloadTactical + pCurrent.reloadEmpty) < (pBare.reloadTactical + pBare.reloadEmpty),
                hasPreview && (std::fabs(pNext.reloadTactical - pCurrent.reloadTactical) >= 0.005f ||
                               std::fabs(pNext.reloadEmpty - pCurrent.reloadEmpty) >= 0.005f),
                (pNext.reloadTactical + pNext.reloadEmpty) < (pCurrent.reloadTactical + pCurrent.reloadEmpty),
                pCurrent.singleReload
                    ? Tf("workbench_stats.single_reload_s_per_round", "Single reload: {0} s per round\nFull reload from empty ({1} shots): {2} s",
                         {numberText(pCurrent.reloadTactical, 2), std::to_string(pCurrent.magazine), numberText(pCurrent.reloadEmpty, 2)})
                    : Tf("workbench_stats.tactical_reload_rest_in_magazine", "Tactical reload (rest in magazine): {0} s\nFrom empty (incl. chambering): {1} s",
                         {numberText(pCurrent.reloadTactical, 2), numberText(pCurrent.reloadEmpty, 2)}));

    const bool magDiffB = pCurrent.magazine != pBare.magazine;
    const bool weightDiffB = std::fabs(pCurrent.weightKg - pBare.weightKg) >= 0.005f;
    const bool magDiffP = pNext.magazine != pCurrent.magazine;
    const bool weightDiffP = std::fabs(pNext.weightKg - pCurrent.weightKg) >= 0.005f;
    practiceRow("magazine", T("workbench_stats.magazine_weight", "Magazine / Weight"),
                magWeightText(pCurrent.magazine, pCurrent.weightKg),
                magDiffP ? magWeightText(pNext.magazine, pNext.weightKg) : (numberText(pNext.weightKg, 2) + " kg"),
                magWeightText(pBare.magazine, pBare.weightKg),
                magDiffB || weightDiffB, magDiffB ? (pCurrent.magazine > pBare.magazine) : (pCurrent.weightKg < pBare.weightKg),
                hasPreview && (magDiffP || weightDiffP), magDiffP ? (pNext.magazine > pCurrent.magazine) : (pNext.weightKg < pCurrent.weightKg),
                Tf("workbench_stats.magazine_capacity_rounds_total_weight", "Magazine capacity: {0} rounds\nTotal weight: {1} kg",
                   {std::to_string(pCurrent.magazine), numberText(pCurrent.weightKg, 2)}));

    const long long cM = static_cast<long long>(std::lround(pCurrent.hearRangeMeters));
    const long long nM = static_cast<long long>(std::lround(pNext.hearRangeMeters));
    const long long bM = static_cast<long long>(std::lround(pBare.hearRangeMeters));
    practiceRow("stat_loudness", T("workbench_stats.shot_hearing_range", "Shot Hearing Range"),
                hearText(pCurrent.hearRangeMeters), hearText(pNext.hearRangeMeters), hearText(pBare.hearRangeMeters),
                cM != bM, cM < bM, hasPreview && nM != cM, nM < cM,
                Tf("workbench_stats.distance_at_which_enemies_hear", "Distance at which enemies hear your shots ({0} m).",
                   {std::to_string(cM)}));
}

void applyRandomBuild(WorkbenchContext& ctx) {
    if (!ctx.isWeaponUnlocked(ctx.weapon)) return;
    Build& build = ctx.loadout.buildOf(ctx.weapon);
    const std::uint64_t timeMix = static_cast<std::uint64_t>(ImGui::GetTime() * 1000000.0);
    const std::uint64_t weaponMix = static_cast<std::uint64_t>(ctx.weapon) * 0x9E3779B97F4A7C15ull;
    Build newBuild = build;
    for (int attempt = 0; attempt < 5; ++attempt) {
        Random gen((++ctx.randomBuildCounter) * 0xBF58476D1CE4E5B9ull ^ timeMix ^ weaponMix);
        newBuild = generateRandomBuild(ctx.values, ctx.weapon, ctx.progress, gen, true, 0.22f);
        if (ctx.data.pvpMode) {
            for (int si = 0; si < SLOT_COUNT; ++si) {
                const Slot sl = static_cast<Slot>(si);
                if (newBuild.in(sl).empty()) continue;
                if (const AttachmentValues* a = findAttachment(ctx.values, newBuild.in(sl), ctx.weapon)) {
                    if (!Game::isPvpAllowedAttachment(*a)) newBuild.in(sl).clear();
                }
            }
        }
        if (newBuild != build) break;
    }
    if (newBuild != build) {
        build = newBuild;
        ctx.result.buildChanged = true;
        ctx.result.installed = true;
        ctx.result.installedSlot = ctx.activeSlot;
    }
}

} // namespace workbench

// --- Menu methods for workbench navigation & routing -----------------------------------------

void Menu::armDelete(int slot) {
    deleteArmed_ = slot;
    deleteArmedSince_ = ImGui::GetTime();
}

void Menu::setWorkbenchPage(WorkbenchPage page) {
    workbenchPage_ = page;
    openPerkSlot_ = -1;
    openKillstreakSlot_ = -1;
    // The details column (Key 1) stays as the player left it, even across a detour to skins.
    if (page != WorkbenchPage::Modify) workbenchPopoverOpen_ = false;
    if (page == WorkbenchPage::Loadout || page == WorkbenchPage::WeaponSwitcher) {
        workbenchUiHidden_ = false;
    }
}

void Menu::openWorkbenchFresh() {
    workbenchPage_ = WorkbenchPage::Loadout;
    openPerkSlot_ = -1;
    openKillstreakSlot_ = -1;
    workbenchPopoverOpen_ = false;
    workbenchAllStatsOpen_ = false;
    workbenchUiHidden_ = false;
    switcherCategory_ = -1;
    switcherSelectedWeapon_ = -1;
    deleteArmed_ = -1;
}

void Menu::setWorkbenchSwitcherSlot(int slot) {
    switcherSlot_ = std::clamp(slot, 0, 2);
    switcherCategory_ = -1;
    switcherSelectedWeapon_ = -1;
}

bool Menu::workbenchHandleEsc() {
    if (workbenchUiHidden_) {
        workbenchUiHidden_ = false;
        return true;
    }
    if (workbenchPage_ == WorkbenchPage::Modify) {
        if (workbenchPopoverOpen_) {
            workbenchPopoverOpen_ = false;
            return true;
        }
        // Esc does not close the details column: it stays until the player collapses it with [1], the button, or X.
        workbenchPage_ = WorkbenchPage::Loadout;
        return true;
    }
    if (workbenchPage_ == WorkbenchPage::Skins) {
        workbenchPage_ = WorkbenchPage::Loadout;
        return true;
    }
    if (workbenchPage_ == WorkbenchPage::WeaponSwitcher) {
        workbenchPage_ = WorkbenchPage::Loadout;
        return true;
    }
    if (openPerkSlot_ >= 0) {
        openPerkSlot_ = -1;
        return true;
    }
    if (openKillstreakSlot_ >= 0) {
        openKillstreakSlot_ = -1;
        return true;
    }
    return false;
}

WorkbenchResult Menu::drawWorkbench(WorkbenchData& d) {
    WorkbenchResult result;
    if (!ready_ || !d.values || !d.loadout || !d.weapon || !d.store || !d.view) return result;

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const ImVec2 size = viewport->Size;
    const Style& s = style();

    slot_ = std::clamp(slot_, 0, SLOT_COUNT - 1);
    if (!hasSlot(*d.values, *d.weapon, static_cast<Slot>(slot_))) {
        for (int i = 0; i < SLOT_COUNT; ++i) {
            if (hasSlot(*d.values, *d.weapon, static_cast<Slot>(i))) {
                slot_ = i;
                break;
            }
        }
    }

    d.coords.clear();

    // Apply test flags for View 3 & View 4.
    if (d.testPopoverOpen) workbenchPopoverOpen_ = true;
    if (d.testAllStats) workbenchAllStatsOpen_ = true;
    if (d.testCharms) workbenchCharmMode_ = true;

    // [H] Hide UI (in Modify & Skins; H key toggles).
    ImGuiIO& io = ImGui::GetIO();
    const bool uiHidePossible = workbenchPage_ == WorkbenchPage::Modify || workbenchPage_ == WorkbenchPage::Skins;
    const bool testUiOff = d.testPreviewPart == "ui_aus";
    if (!d.displayOnly && uiHidePossible && !io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_H, false)) {
        workbenchUiHidden_ = !workbenchUiHidden_;
    }
    // [1] Details in Modify: expands/collapses the weapon stats card to the full stats column.
    if (!d.displayOnly && workbenchPage_ == WorkbenchPage::Modify && !workbenchUiHidden_ && !io.WantTextInput &&
        (ImGui::IsKeyPressed(ImGuiKey_1, false) || ImGui::IsKeyPressed(ImGuiKey_Keypad1, false))) {
        workbenchAllStatsOpen_ = !workbenchAllStatsOpen_;
    }

    if (d.displayOnly) {
        // During the smooth 0.15 s fade-out, draw on copies so clicks do not alter state
        // and no DisabledAlpha flicker occurs.
        Loadout tmpLoadout = *d.loadout;
        WeaponClass tmpWeapon = *d.weapon;
        BuildStore tmpStore = *d.store;
        normalizeLoadoutSlots(tmpStore, tmpLoadout);
        WorkbenchView tmpView = *d.view;
        WorkbenchPage tmpPage = workbenchPage_;
        int tmpSwitcherSlot = switcherSlot_;
        int tmpSwitcherCat = switcherCategory_;
        int tmpSwitcherWeapon = switcherSelectedWeapon_;
        int tmpLoadoutTab = tmpStore.activeSlot;
        int tmpPerk = openPerkSlot_;
        int tmpKillstreak = openKillstreakSlot_;
        int tmpDelete = deleteArmed_;
        double tmpDeleteSince = deleteArmedSince_;
        int tmpSlot = slot_;
        bool tmpPopover = workbenchPopoverOpen_;
        bool tmpAllStats = workbenchAllStatsOpen_;
        bool tmpUiOff = workbenchUiHidden_;
        std::uint64_t tmpRandom = randomBuildCounter_;
        int tmpSkinFilter = skinCategoryFilter_;
        bool tmpCharm = workbenchCharmMode_;
        std::string tmpSkinId = workbenchSkinSelectedId_;
        WorkbenchResult tmpResult;
        workbench::WorkbenchContext tmpCtx{
            d, *d.values, s, tmpLoadout, tmpWeapon, tmpStore, tmpView, d.progress, tmpResult,
            size, s.scale, std::max(1.0f, size.y / 1080.0f), ImGui::GetTextLineHeight(),
            tmpPage, tmpSwitcherSlot, tmpSwitcherCat, tmpSwitcherWeapon, tmpLoadoutTab,
            tmpPerk, tmpKillstreak, tmpDelete, tmpDeleteSince,
            tmpSlot, tmpPopover, tmpAllStats, tmpUiOff, tmpRandom,
            tmpSkinFilter, tmpCharm, tmpSkinId,
        };
        if (!(uiHidePossible && tmpUiOff)) {
            switch (tmpPage) {
            case WorkbenchPage::Loadout: workbench::drawWorkbenchLoadout(tmpCtx); break;
            case WorkbenchPage::WeaponSwitcher: workbench::drawWorkbenchSwitcher(tmpCtx); break;
            case WorkbenchPage::Modify: workbench::drawWorkbenchModify(tmpCtx); break;
            case WorkbenchPage::Skins: workbench::drawWorkbenchSkins(tmpCtx); break;
            }
        }
        return WorkbenchResult{};
    }

    normalizeLoadoutSlots(*d.store, *d.loadout);
    activeLoadoutTab_ = d.store->activeSlot;

    workbench::WorkbenchContext ctx{
        d,
        *d.values,
        s,
        *d.loadout,
        *d.weapon,
        *d.store,
        *d.view,
        d.progress,
        result,
        size,
        s.scale,
        std::max(1.0f, size.y / 1080.0f),
        ImGui::GetTextLineHeight(),
        workbenchPage_,
        switcherSlot_,
        switcherCategory_,
        switcherSelectedWeapon_,
        activeLoadoutTab_,
        openPerkSlot_,
        openKillstreakSlot_,
        deleteArmed_,
        deleteArmedSince_,
        slot_,
        workbenchPopoverOpen_,
        workbenchAllStatsOpen_,
        workbenchUiHidden_,
        randomBuildCounter_,
        skinCategoryFilter_,
        workbenchCharmMode_,
        workbenchSkinSelectedId_,
    };

    // Only Modify with an open details column shifts the weapon aside (it sets it itself right away).
    d.view->detailsOpen = false;

    if ((uiHidePossible && workbenchUiHidden_) || testUiOff) {
        workbench::handleWeaponCamera(ctx, ImVec2(0.0f, 0.0f), size);
        return result;
    }

    switch (workbenchPage_) {
    case WorkbenchPage::Loadout:
        workbench::drawWorkbenchLoadout(ctx);
        break;
    case WorkbenchPage::WeaponSwitcher:
        workbench::drawWorkbenchSwitcher(ctx);
        break;
    case WorkbenchPage::Modify:
        workbench::drawWorkbenchModify(ctx);
        break;
    case WorkbenchPage::Skins:
        workbench::drawWorkbenchSkins(ctx);
        break;
    }

    const int nSlots = std::max(1, loadoutSlotCount(*d.store));
    activeLoadoutTab_ = std::clamp(activeLoadoutTab_, 0, nSlots - 1);
    d.store->activeSlot = activeLoadoutTab_;
    if (result.buildChanged) {
        const std::size_t actIdx = static_cast<std::size_t>(d.store->activeSlot);
        d.store->slots[actIdx] = *d.loadout;
        d.store->occupied[actIdx] = true;
        d.store->current = *d.loadout;
        result.storeChanged = true;
    }

    if (result.close || result.range || result.testmap || result.waves ||
        result.rangeTest || result.quit) {
        workbenchUiHidden_ = false;
    }
    return result;
}

} // namespace milly
