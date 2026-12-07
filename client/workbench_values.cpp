// Workbench – shared weapon stat widgets for the Weapon Switcher (View 2) and Weapon Modify (View 3):
//   - the six overview bars; with a comparison build they show green for improvements and red for
//     regressions (in Switcher: selected vs. equipped weapon, in Modify: hovered part),
//   - the "Other" rows: everything a part changes that is not in any bar (volume, magazine, laser ...),
//   - the list of all exact values for the Details column in Modify.
// Calculation happens in core (core/build.h: coreBars, extraStatChanges, weaponStats); this file only draws.
#include "client/workbench_internal.h"

#include "client/menu_helpers.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

namespace milly::workbench {

namespace {

const char* barName(const CoreBar& b) {
    switch (b.kind) {
    case CoreBarKind::Damage: return T("workbench.damage", "Damage");
    case CoreBarKind::FireRate: return T("workbench.fire_rate", "Fire rate");
    case CoreBarKind::Range:
        return b.projectileSpeed ? T("workbench.projectile_speed", "Projectile speed") : T("workbench.range", "Range");
    case CoreBarKind::Control: return T("workbench.control", "Control");
    case CoreBarKind::Mobility: return T("workbench.mobility", "Mobility");
    case CoreBarKind::Handling: return T("workbench.handling", "Handling");
    }
    return "";
}

const char* barDescription(const CoreBar& b) {
    switch (b.kind) {
    case CoreBarKind::Damage: return T("workbench.damage_per_shot_at_close", "Damage per shot at close range.");
    case CoreBarKind::FireRate: return T("workbench.shots_per_minute", "Shots per minute.");
    case CoreBarKind::Range:
        return b.projectileSpeed ? T("workbench.how_fast_the_projectile_travels", "How fast the projectile travels.")
                           : T("workbench.the_weapon_deals_full_damage", "The weapon deals full damage up to this distance.");
    case CoreBarKind::Control:
        return T("workbench.how_steady_the_weapon_stays",
                 "How steady the weapon stays: recoil, spread, sway and scope camera kick.");
    case CoreBarKind::Mobility:
        return T("workbench.how_fast_you_move_with", "How fast you move with the weapon: running, moving while aiming, sliding.");
    case CoreBarKind::Handling:
        return T("workbench.how_quickly_the_weapon_is", "How quickly the weapon is ready to fire: aiming, sprint to shot, drawing, reloading.");
    }
    return "";
}

std::string barValueText(const CoreBar& b) {
    switch (b.kind) {
    case CoreBarKind::Damage:
        if (b.pellets > 1) return formatNumber(b.value / static_cast<float>(b.pellets), 0) + "\xC3\x97" + std::to_string(b.pellets);
        return formatNumber(b.value, 0);
    case CoreBarKind::FireRate: return formatNumber(b.value, 0) + "/min";
    case CoreBarKind::Range: return formatNumber(b.value, 0) + (b.projectileSpeed ? " m/s" : " m");
    default: return formatNumber(b.value, 0);
    }
}

// "+3", "-12"; small changes with one decimal place ("-0.4") so even a light part remains visible.
std::string deltaText(float d) {
    const std::string mag = formatNumber(std::fabs(d), std::fabs(d) < 0.95f ? 1 : 0);
    return (d > 0.0f ? "+" : "-") + mag;
}

// Draws right-aligned "old -> new": old muted, arrow, new bold in `color`. If wider than maxWidth, shrinks
// the font slightly. Returns the left edge (where space for the label ends).
float drawOldNew(ImDrawList* dl, const Style& s, float m, float rightX, float centerY, float size, const std::string& oldStr,
                 const std::string& newStr, ImU32 color, float maxWidth) {
    float g = size;
    const float pad = 4.0f * m;
    auto measure = [&](float gg, float* arrowH, float* arrowW, ImVec2* sOld, ImVec2* sNew) {
        *arrowH = std::round(0.74f * gg);
        *arrowW = icons().width("arrow_right", *arrowH);
        *sOld = fontRegular()->CalcTextSizeA(gg, 10000.0f, 0.0f, oldStr.c_str());
        *sNew = fontBold()->CalcTextSizeA(gg, 10000.0f, 0.0f, newStr.c_str());
        return sOld->x + *arrowW + 2.0f * pad + sNew->x;
    };
    float arrowH = 0.0f, arrowW = 0.0f;
    ImVec2 sOld{}, sNew{};
    float total = measure(g, &arrowH, &arrowW, &sOld, &sNew);
    if (total > maxWidth && total > 1.0f) {
        g *= std::max(0.72f, maxWidth / total);
        total = measure(g, &arrowH, &arrowW, &sOld, &sNew);
    }
    const float xNew = rightX - sNew.x;
    const float xArrow = xNew - pad - arrowW;
    const float xOld = xArrow - pad - sOld.x;
    dl->AddText(fontRegular(), g, ImVec2(std::round(xOld), std::round(centerY - 0.5f * sOld.y)), MUTED_COL, oldStr.c_str());
    menuIconAt(dl, "arrow_right", std::round(xArrow), std::round(centerY - 0.5f * arrowH), arrowH, styleColor(s.accentLight));
    dl->AddText(fontBold(), g, ImVec2(std::round(xNew), std::round(centerY - 0.5f * sNew.y)), color, newStr.c_str());
    return xOld;
}

// Display names of the "Other" rows (id from core/build.cpp: extraStatChanges).
struct ChangeName {
    const char* id;
    const char* key;
    const char* fallback;
};
const ChangeName CHANGE_NAMES[] = {
    {"magazine", "workbench_delta.magazine", "Magazine"},
    {"lautstaerke", "workbench_delta.volume", "Volume"},
    {"muendungsfeuer", "workbench_delta.muzzle_flash", "Muzzle flash"},
    {"gegen_panzerung", "workbench_delta.damage_vs_armor", "Damage vs. armor"},
    {"gegen_ungepanzerte", "workbench_delta.damage_vs_unarmored", "Damage vs. unarmored"},
    {"headshot_mult", "workbench_delta.headshot_mult", "Headshot multiplier"},
    {"durchschlag", "workbench_delta.penetration", "Penetration"},
    {"explosionsradius", "workbench_delta.blast_radius", "Blast radius"},
    {"zoom", "workbench_delta.zoom", "Zoom"},
    {"kugeln", "workbench_delta.bullets_per_shot", "Bullets per shot"},
    {"brandschaden", "workbench_delta.burn_damage", "Burn damage"},
    {"bipod", "workbench_delta.recoil_when_bipod_deployed", "Recoil when bipod deployed"},
    {"scope_camera_kick", "workbench_delta.scope_camera_kick", "Scope camera kick"},
    {"zweites_nachladen", "workbench_delta.every_second_reload", "Every second reload"},
    {"feuerstoss", "workbench_delta.fire_rate_in_burst", "Fire rate in burst"},
    {"schnelle_patronen", "workbench_delta.fast_loaded_rounds", "Fast-loaded rounds"},
    {"optik_rotpunkt", "workbench_delta.red_dot_sight", "Red dot sight"},
    {"optik_holo", "workbench_delta.holo_sight", "Holo sight"},
    {"optik_waermebild", "workbench_delta.thermal_imaging", "Thermal imaging"},
    {"underbarrel_grenade_launcher", "workbench_delta.secondary_weapon_grenade_launcher", "Secondary weapon: Grenade Launcher"},
    {"underbarrel_buckshot", "workbench_delta.secondary_weapon_shotgun", "Secondary weapon: Shotgun"},
    {"explosive_bolt", "workbench_delta.explosive_tip", "Explosive tip"},
    {"flash_bolt", "workbench_delta.flash_tip", "Flash tip"},
    {"smoke_bolt", "workbench_delta.smoke_tip", "Smoke tip"},
    {"laser", "workbench_delta.laser_beam", "Laser beam"},
    {"flashlight", "workbench_delta.flashlight", "Flashlight"},
    {"feuermodi", "workbench_delta.selectable_fire_modes", "Selectable fire modes"},
    {"keine_leuchtspur", "workbench_delta.no_tracer", "No tracer"},
    {"helm_durchschlag", "workbench_delta.penetrates_helmets", "Penetrates helmets"},
    {"ohne_pumpe", "workbench_delta.fires_without_pumping", "Fires without pumping"},
    {"trommel_nachladen", "workbench_delta.loads_everything_at_once", "Loads everything at once"},
    {"akimbo", "workbench_delta.akimbo", "Dual-Wield / No ADS"},
};

const char* changeName(const char* id) {
    for (const ChangeName& n : CHANGE_NAMES) {
        if (std::strcmp(n.id, id) == 0) return T(n.key, n.fallback);
    }
    return id;
}

std::string withUnit(float value, int decimals, const char* unit) {
    std::string t = formatNumber(value, decimals);
    if (unit && unit[0] != '\0') {
        // "%" and "x" have a space as elsewhere in the workbench; "/s" is directly attached to the number.
        if (unit[0] != '/') t += ' ';
        t += unit;
    }
    return t;
}

} // namespace

float coreBarsBlockHeight(const WorkbenchContext& ctx) {
    return static_cast<float>(CORE_BAR_COUNT) * std::round(32.0f * ctx.m);
}

void drawCoreBarsBlock(WorkbenchContext& ctx, ImDrawList* dl, ImVec2 pos, float width, const WeaponValues& shown,
                            const WeaponValues* compare, bool withDelta) {
    const Style& s = ctx.st;
    const float m = ctx.m;
    const auto bars = coreBars(shown);
    const auto base = compare ? coreBars(*compare) : bars;

    const float rowH = std::round(32.0f * m);
    const float textSize = 0.90f * s.fontSize;
    const float deltaSize = 0.80f * s.fontSize;
    const float labelW = std::round(112.0f * m);
    const float deltaW = withDelta ? std::round(50.0f * m) : 0.0f;
    const float valueW = std::round(80.0f * m) + deltaW;
    const float barX = pos.x + labelW;
    const float barW = std::max(40.0f * m, width - labelW - valueW - 12.0f * m);
    const float barH = std::round(7.0f * m);
    const float minSlice = std::max(4.0f, std::round(7.0f * m)); // minimum width of the colored slice

    for (int i = 0; i < CORE_BAR_COUNT; ++i) {
        const CoreBar& b = bars[static_cast<std::size_t>(i)];
        const CoreBar& v = base[static_cast<std::size_t>(i)];
        const float y = pos.y + static_cast<float>(i) * rowH;
        const float diff = b.value - v.value;
        // Meters vs. meters per second (projectile weapon vs. hitscan weapon in Switcher) cannot be compared.
        const bool different = compare && b.projectileSpeed == v.projectileSpeed && std::fabs(diff) >= CORE_BAR_THRESHOLD;
        const bool better = diff > 0.0f;
        const ImU32 color = better ? GREEN_COL : RED_TONE;

        const ImVec2 nameSize = fontRegular()->CalcTextSizeA(textSize, 10000.0f, 0.0f, barName(b));
        const float textY = std::round(y + 0.5f * (rowH - nameSize.y));
        dl->AddText(fontRegular(), textSize, ImVec2(pos.x, textY), BRIGHT_COL, barName(b));

        const float by = std::round(y + 0.5f * (rowH - barH));
        dl->AddRectFilled(ImVec2(barX, by), ImVec2(barX + barW, by + barH), IM_COL32(46, 52, 62, 235), 3.0f);
        const float wPx = barW * std::clamp(b.ratio, 0.0f, 1.0f);
        if (!different) {
            dl->AddRectFilled(ImVec2(barX, by), ImVec2(barX + wPx, by + barH), styleColor(s.accent), 3.0f);
        } else {
            // Up to the smaller value, the bar stays as-is; the segment in between is the gain (green) or
            // loss (red). Even a tiny change gets a visible segment.
            const float vPx = barW * std::clamp(v.ratio, 0.0f, 1.0f);
            float from = std::min(wPx, vPx), to = std::max(wPx, vPx);
            if (to - from < minSlice) {
                to = std::min(barW, from + minSlice);
                from = std::max(0.0f, to - minSlice);
            }
            dl->AddRectFilled(ImVec2(barX, by), ImVec2(barX + from, by + barH), styleColor(s.accent), 3.0f);
            dl->AddRectFilled(ImVec2(barX + from, by), ImVec2(barX + to, by + barH), color, 3.0f);
        }

        const std::string valStr = barValueText(b);
        const ImVec2 vSize = fontRegular()->CalcTextSizeA(textSize, 10000.0f, 0.0f, valStr.c_str());
        const float right = pos.x + width;
        dl->AddText(fontRegular(), textSize, ImVec2(std::round(right - deltaW - vSize.x), textY), different ? color : BRIGHT_COL, valStr.c_str());
        if (different && withDelta) {
            const std::string delta = deltaText(diff);
            const ImVec2 dSize = fontBold()->CalcTextSizeA(deltaSize, 10000.0f, 0.0f, delta.c_str());
            dl->AddText(fontBold(), deltaSize, ImVec2(std::round(right - dSize.x), std::round(y + 0.5f * (rowH - dSize.y))), color,
                        delta.c_str());
        }

        // Hover tooltip: what the bar means and (when previewing) the previous value.
        ImGui::SetCursorScreenPos(ImVec2(pos.x, y));
        ImGui::PushID(9200 + i);
        ImGui::Dummy(ImVec2(width, rowH));
        ImGui::PopID();
        if (ImGui::IsItemHovered()) {
            std::string tip = std::string(barName(b)) + ": " + valStr + "\n" + barDescription(b);
            if (different) tip += Tf("workbench.before", "\nBefore: {0}", {barValueText(v)});
            ImGui::SetTooltip("%s", tip.c_str());
        }
    }
}

int drawOtherChanges(WorkbenchContext& ctx, ImDrawList* dl, ImVec2 pos, float width, const WeaponValues& current,
                              const WeaponValues& next, int maxRows) {
    const Style& s = ctx.st;
    const float m = ctx.m;
    const std::vector<ExtraStatChange> list = extraStatChanges(current, next);
    const float rowH = std::round(22.0f * m);
    const float nameSize = 0.82f * s.fontSize;
    const float valSize = 0.84f * s.fontSize;
    if (list.empty() || maxRows <= 0) return 0;

    const int count = static_cast<int>(list.size());
    // If not everything fits, the last row states how many are missing (all are shown in Details).
    const int full = count <= maxRows ? count : maxRows - 1;
    for (int i = 0; i < full; ++i) {
        const ExtraStatChange& sc = list[static_cast<std::size_t>(i)];
        const float centerY = pos.y + (static_cast<float>(i) + 0.5f) * rowH;
        const ImU32 color = sc.rating > 0 ? GREEN_COL : (sc.rating < 0 ? RED_TONE : BRIGHT_COL);
        const float right = pos.x + width;
        float valLeft = right;
        if (sc.isToggle) {
            const char* state = sc.after > 0.5f ? T("workbench.added", "added") : T("workbench.removed", "removed");
            const ImVec2 zSize = fontBold()->CalcTextSizeA(valSize, 10000.0f, 0.0f, state);
            valLeft = right - zSize.x;
            dl->AddText(fontBold(), valSize, ImVec2(std::round(valLeft), std::round(centerY - 0.5f * zSize.y)), color, state);
        } else {
            valLeft = drawOldNew(dl, s, m, right, centerY, valSize, formatNumber(sc.before, sc.decimals),
                                 withUnit(sc.after, sc.decimals, sc.unit), color, 0.50f * width);
        }
        const char* name = changeName(sc.id);
        const ImVec2 nSize = fontRegular()->CalcTextSizeA(nameSize, 10000.0f, 0.0f, name);
        dl->PushClipRect(ImVec2(pos.x, centerY - 0.5f * rowH), ImVec2(std::max(pos.x + 20.0f, valLeft - 8.0f * m), centerY + 0.5f * rowH), true);
        dl->AddText(fontRegular(), nameSize, ImVec2(pos.x, std::round(centerY - 0.5f * nSize.y)), BRIGHT_COL, name);
        dl->PopClipRect();
    }
    if (full < count) {
        const std::string rest = Tf("workbench.more_see_details", "+ {0} more (see Details)", {std::to_string(count - full)});
        const ImVec2 rSize = fontRegular()->CalcTextSizeA(nameSize, 10000.0f, 0.0f, rest.c_str());
        const float centerY = pos.y + (static_cast<float>(full) + 0.5f) * rowH;
        dl->AddText(fontRegular(), nameSize, ImVec2(pos.x, std::round(centerY - 0.5f * rSize.y)), MUTED_COL, rest.c_str());
        return full + 1;
    }
    return full;
}

void drawAllStatsList(WorkbenchContext& ctx, const WeaponValues& wCurrent, const WeaponValues& wNext, bool hasPreview) {
    const Style& s = ctx.st;
    const float m = ctx.m;
    const std::vector<WeaponStat> current = weaponStats(wCurrent);
    const std::vector<WeaponStat> next = weaponStats(wNext);
    const bool comparable = hasPreview && next.size() == current.size();

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    // Two columns as long as name and "old -> new" fit side by side; one column in narrow aspect ratios (4:3).
    const int cols = width >= 420.0f * m ? 2 : 1;
    const float gap = std::round(16.0f * m);
    const float colW = std::floor((width - gap * static_cast<float>(cols - 1)) / static_cast<float>(cols));
    const float rowH = std::round(25.0f * m);
    const float nameSize = 0.80f * s.fontSize;
    const float valSize = 0.84f * s.fontSize;
    const std::size_t perCol = (current.size() + static_cast<std::size_t>(cols) - 1) / static_cast<std::size_t>(cols);

    for (std::size_t i = 0; i < current.size(); ++i) {
        const WeaponStat& k = current[i];
        const std::size_t col = i / perCol, row = i % perCol;
        const ImVec2 a(start.x + static_cast<float>(col) * (colW + gap), start.y + static_cast<float>(row) * rowH);
        const ImVec2 b(a.x + colW, a.y + rowH);
        if ((row & 1u) == 0u) dl->AddRectFilled(a, b, styleColor(s.surface, 0.36f), 3.0f);

        const float centerY = a.y + 0.5f * rowH;
        const float right = b.x - 6.0f * m;
        const float threshold = 0.5f * std::pow(10.0f, -static_cast<float>(k.decimals));
        const bool different = comparable && std::fabs(next[i].value - k.value) >= threshold;
        float valLeft = right;
        if (different) {
            const bool better = k.higherIsBetter ? next[i].value > k.value : next[i].value < k.value;
            valLeft = drawOldNew(dl, s, m, right, centerY, valSize, formatNumber(k.value, k.decimals),
                                 withUnit(next[i].value, k.decimals, k.unit), better ? GREEN_COL : RED_TONE, 0.58f * colW);
        } else {
            const std::string valStr = withUnit(k.value, k.decimals, k.unit);
            const ImVec2 vSize = fontBold()->CalcTextSizeA(valSize, 10000.0f, 0.0f, valStr.c_str());
            valLeft = right - vSize.x;
            dl->AddText(fontBold(), valSize, ImVec2(std::round(valLeft), std::round(centerY - 0.5f * vSize.y)), BRIGHT_COL, valStr.c_str());
        }
        const ImVec2 nSize = fontRegular()->CalcTextSizeA(nameSize, 10000.0f, 0.0f, Tw(k.name));
        dl->PushClipRect(ImVec2(a.x, a.y), ImVec2(std::max(a.x + 20.0f, valLeft - 6.0f * m), b.y), true);
        dl->AddText(fontRegular(), nameSize, ImVec2(std::round(a.x + 6.0f * m), std::round(centerY - 0.5f * nSize.y)), MUTED_COL, Tw(k.name));
        dl->PopClipRect();
    }
    ImGui::SetCursorScreenPos(start);
    ImGui::Dummy(ImVec2(width, static_cast<float>(perCol) * rowH));
}

} // namespace milly::workbench
