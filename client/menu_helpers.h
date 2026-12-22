// Small helpers shared across menu files (workbench, results, progress menu): number formatting,
// level bars, medal colors and descriptions, and icon-based widgets.
#pragma once

#include "client/icons.h"
#include "client/style.h"
#include "client/text.h"
#include "core/game_state.h"
#include "core/progress.h"
#include "core/values.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace milly {

// Number with thousands separator, e.g. 12,345
inline std::string formatThousands(long long num) {
    const std::string digits = std::to_string(num < 0 ? -num : num);
    std::string text;
    for (std::size_t i = 0; i < digits.size(); ++i) {
        if (i > 0 && (digits.size() - i) % 3 == 0) text += '.';
        text += digits[i];
    }
    return num < 0 ? "-" + text : text;
}

// Decimal number formatted with comma separator, e.g. "2,5".
inline std::string formatNumber(float value, int decimals) {
    char text[48];
    std::snprintf(text, sizeof text, "%.*f", decimals, static_cast<double>(value));
    std::string s = text;
    const std::size_t dot = s.find('.');
    if (dot != std::string::npos) s[dot] = ',';
    return s;
}

inline std::string levelText(const LevelInfo& l) {
    if (l.maxed) return T("common.max_level", "max level");
    return formatThousands(l.xpInLevel) + " / " + formatThousands(l.xpForLevel) + " XP";
}

inline float levelRatio(const LevelInfo& l) {
    return l.maxed || l.xpForLevel <= 0 ? 1.0f : static_cast<float>(l.xpInLevel) / static_cast<float>(l.xpForLevel);
}

// --- Medals -----------------------------------------------------------------------------------
// Badge color (0xRRGGBB); the icon is named medal_<id>.svg.
inline unsigned int medalColorRgb(Medal m) {
    switch (m) {
    case Medal::Collateral: return 0xEB8C32;
    case Medal::Longshot: return 0x5096EB;
    case Medal::Wallbang: return 0x80848E;
    case Medal::Headhunter: return 0xD6AC30;
    case Medal::Silent: return 0x8C5AC8;
    case Medal::Fireworks: return 0xDC3C32;
    case Medal::DirectHit: return 0x46A555;
    case Medal::CloseCall: return 0xA0222E;
    case Medal::OnTheMove: return 0x30AAB6;
    case Medal::CanOpener: return 0x788696;
    case Medal::LastRound: return 0xB87333;
    case Medal::OneShot: return 0xC86446;
    case Medal::Quickscope: return 0x56B4E9;
    case Medal::Quickdraw: return 0x9E7854;
    case Medal::SmokeGhost: return 0x6488AA;
    case Medal::UnderbarrelAce: return 0x789852;
    case Medal::Defused: return 0x4EA88A;
    case Medal::ChainReaction: return 0xE67828;
    case Medal::ThroughTheVisor: return 0x5A7CC2;
    case Medal::CounterSniper: return 0x4890B8;
    case Medal::TankBuster: return 0xE85828;
    case Medal::ShortCircuit: return 0x3CB8B0;
    case Medal::Dismantled: return 0xD89A28;
    case Medal::DeathFromAbove: return 0x8A6446;
    case Medal::Parkour: return 0x469896;
    case Medal::Blinded: return 0xC8A838;
    case Medal::Trap: return 0x986844;
    case Medal::Pyromaniac: return 0xD84C28;
    case Medal::Untouchable: return 0x3888D8;
    case Medal::NightHunter: return 0x6250B8;
    case Medal::RiskTaker: return 0xC84678;
    case Medal::GuardianAngel: return 0x48B068;
    case Medal::LastBreath: return 0xB83248;
    case Medal::Extracted: return 0x36CC80;
    case Medal::OverdriveVeteran: return 0xF2C220;
    case Medal::Crowned: return 0xECB22A;
    case Medal::DuelChampion: return 0xE26C2C;
    case Medal::ClownSurvivor: return 0xD64892;
    case Medal::DoubleChaos: return 0xC438E8;
    case Medal::FortressArchitect: return 0x4CB8E8;
    case Medal::SectorBreacher: return 0x48D88A;
    case Medal::HeavyOrdnance: return 0xF08834;
    case Medal::IronBastion: return 0xE8A638;
    case Medal::BrrrtOperator: return 0xE84C38;
    case Medal::PackAlpha: return 0xC89652;
    }
    return 0xF5F5F5;
}

inline unsigned int tierBorderRgb(MedalTier tier) {
    switch (tier) {
    case MedalTier::Bronze: return 0xD69454;
    case MedalTier::Silver: return 0xDCE6F2;
    case MedalTier::Gold: return 0xFFD44D;
    }
    return 0xFFFFFF;
}

inline const char* medalTierName(Medal m) {
    switch (medalTier(m)) {
    case MedalTier::Bronze: return T("progress.bronze", "Bronze");
    case MedalTier::Silver: return T("progress.silver", "Silver");
    case MedalTier::Gold: return T("progress.gold", "Gold");
    }
    return "";
}

// Description of how to earn the medal (one sentence, for the medal showcase).
inline const char* medalDescription(Medal m) {
    switch (m) {
    case Medal::Collateral: return T("progress.one_shot_two_or_more", "One shot, two or more kills.");
    case Medal::Longshot: return T("progress.kill_from_long_range_50", "Kill from long range (50 m+).");
    case Medal::Wallbang: return T("progress.kill_through_a_wall", "Kill through a wall.");
    case Medal::Headhunter: return T("progress.three_headshot_kills_in_a", "Three headshot kills in a row.");
    case Medal::Silent: return T("progress.knife_kill_from_behind_before", "Knife kill from behind before the enemy spots you.");
    case Medal::Fireworks: return T("progress.two_or_more_kills_with", "Two or more kills with one explosive barrel.");
    case Medal::DirectHit: return T("progress.two_or_more_kills_with_2", "Two or more kills with one grenade.");
    case Medal::CloseCall: return T("progress.kill_with_less_than_20", "Kill with less than 20 health.");
    case Medal::OnTheMove: return T("progress.kill_while_sliding_or_jumping", "Kill while sliding or jumping.");
    case Medal::CanOpener: return T("progress.killed_a_heavy_with_a", "Killed a Heavy with a headshot.");
    case Medal::LastRound: return T("progress.kill_with_the_very_last", "Kill with the very last round in the magazine.");
    case Medal::OneShot: return T("progress.killed_a_full_health_enemy", "Killed a full-health enemy with a single hit.");
    case Medal::Quickscope: return T("progress.sniper_kill_shortly_after_aiming", "Sniper kill shortly after aiming.");
    case Medal::Quickdraw: return T("progress.kill_shortly_after_switching_weapons", "Kill shortly after switching weapons.");
    case Medal::SmokeGhost: return T("progress.kill_through_thick_smoke", "Kill through thick smoke.");
    case Medal::UnderbarrelAce: return T("progress.kill_with_the_underbarrel_shotgun", "Kill with the Underbarrel Shotgun or Underbarrel Grenade Launcher.");
    case Medal::Defused: return T("progress.shot_a_bomber_point_blank", "Shot a Bomber point-blank before it detonated.");
    case Medal::ChainReaction: return T("progress.a_bomber_s_death_or", "A Bomber's death or an explosive-barrel chain takes out more enemies.");
    case Medal::ThroughTheVisor: return T("progress.killed_a_shieldbearer_with_a", "Killed a Shieldbearer with a headshot through the shattered visor.");
    case Medal::CounterSniper: return T("progress.took_out_an_enemy_sniper", "Took out an enemy Sniper while it was aiming.");
    case Medal::TankBuster: return T("progress.set_off_the_pyro_s", "Set off the Pyro's backpack tank in an explosion.");
    case Medal::ShortCircuit: return T("progress.shot_down_the_technician_s", "Shot down the Technician's protection drone.");
    case Medal::Dismantled: return T("progress.blew_off_a_destructible_module", "Blew off a destructible module on Commander VEX.");
    case Medal::DeathFromAbove: return T("progress.kill_from_an_elevated_position", "Kill from an elevated position (over 3 m above the enemy).");
    case Medal::Parkour: return T("progress.kill_shortly_after_climbing_up", "Kill shortly after mantling up.");
    case Medal::Blinded: return T("progress.killed_a_blinded_enemy", "Killed a blinded enemy.");
    case Medal::Trap: return T("progress.kill_with_a_claymore_or", "Kill with a Claymore or remotely detonated C4.");
    case Medal::Pyromaniac: return T("progress.two_or_more_fire_kills", "Two or more fire kills in quick succession.");
    case Medal::Untouchable: return T("progress.survived_an_entire_wave_without", "Survived an entire wave without taking damage.");
    case Medal::NightHunter: return T("progress.k_5_kills_during_a_blackout", "5 kills during a blackout.");
    case Medal::RiskTaker: return T("progress.survived_an_accepted_wave_risk", "Survived an accepted Wave Risk wave.");
    case Medal::GuardianAngel: return T("progress.revived_a_downed_teammate_in", "Revived a downed teammate in Co-op.");
    case Medal::LastBreath: return T("progress.killed_an_enemy_while_downed", "Killed an enemy while downed with the Last Stand pistol.");
    case Medal::Extracted: return T("progress.completed_an_evacuation_defense", "Completed a 45 s Central Yard Evacuation defense.");
    case Medal::OverdriveVeteran: return T("progress.survived_overdrive_milestone", "Survived an Overdrive milestone wave (Wave 12, 17, 22...).");
    case Medal::Crowned: return T("progress.claimed_the_crown", "Claimed The Crown in a 30s Duel or Solo Challenge.");
    case Medal::DuelChampion: return T("progress.won_a_30s_duel", "Won a 30-second Team Duel or Solo Target Challenge.");
    case Medal::ClownSurvivor: return T("progress.survived_clown_trap", "Survived a Mystery Crate Clown Trap ambush without going down.");
    case Medal::DoubleChaos: return T("progress.survived_double_chaos", "Survived a Wave 13+ wave with two simultaneous Chaos Mutators.");
    case Medal::FortressArchitect: return T("progress.fortress_architect", "Completed a wave with a Tier 3 fortification or 3+ active structures.");
    case Medal::SectorBreacher: return T("progress.sector_breacher", "Unlocked an outer Fortress sector gate and cleared the wave.");
    case Medal::HeavyOrdnance: return T("progress.heavy_ordnance", "Eliminated 5 enemies with a Heavy Giant Cannon.");
    case Medal::IronBastion: return T("progress.iron_bastion", "Survived a Wave 3+ assault with 3 or more fortifications standing.");
    case Medal::BrrrtOperator: return T("progress.brrrt_operator", "Eliminated 3 enemies with the A-10 \"BRRRT\" Strafing Run.");
    case Medal::PackAlpha: return T("progress.pack_alpha", "Eliminated 3 enemies with your permanent K9 Pack.");
    }
    return "";
}

inline std::string medalIconName(Medal m) {
    return std::string("medal_") + medalId(m);
}

inline ImU32 rgbToImU32(unsigned int hex, float alpha = 1.0f) {
    return IM_COL32((hex >> 16) & 0xFF, (hex >> 8) & 0xFF, hex & 0xFF,
                    static_cast<int>(std::clamp(alpha, 0.0f, 1.0f) * 255.0f));
}

// Hexagonal badge with icon around center (like in the in-round HUD). gray: never earned.
inline void menuBadge(ImDrawList* d, Medal m, float cx, float cy, float radius, bool gray = false, float alpha = 1.0f) {
    ImVec2 corners[6], shadow[6];
    const float sr = radius + std::max(2.0f, radius * 0.11f);
    for (int i = 0; i < 6; ++i) {
        const float a = (30.0f + 60.0f * static_cast<float>(i)) * 3.14159265f / 180.0f;
        const float ca = std::cos(a), sa = std::sin(a);
        corners[i] = ImVec2(cx + ca * radius, cy + sa * radius);
        shadow[i] = ImVec2(cx + ca * sr, cy + sa * sr + std::max(1.0f, radius * 0.05f));
    }
    if (!gray) d->AddConvexPolyFilled(shadow, 6, IM_COL32(0, 0, 0, static_cast<int>(115.0f * alpha)));
    const ImU32 fill = gray ? IM_COL32(44, 50, 58, static_cast<int>(255.0f * alpha))
                            : rgbToImU32(medalColorRgb(m), 0.96f * alpha);
    d->AddConvexPolyFilled(corners, 6, fill);
    const float borderFactor = medalTier(m) == MedalTier::Gold ? 0.115f : 0.085f;
    d->AddPolyline(corners, 6,
                   gray ? IM_COL32(120, 128, 138, static_cast<int>(150.0f * alpha))
                        : rgbToImU32(tierBorderRgb(medalTier(m)), 0.96f * alpha),
                   ImDrawFlags_Closed, std::max(1.5f, radius * borderFactor));
    menuIconCentered(d, medalIconName(m).c_str(), cx, cy, 1.12f * radius,
                     gray ? IM_COL32(128, 136, 146, static_cast<int>(200.0f * alpha))
                          : IM_COL32(255, 255, 255, static_cast<int>(255.0f * alpha)));
}

// Icon of a weapon: `weapon_<id>.svg`, traced from the weapon model (tools/icons_from_model.py).
inline const char* weaponIconName(WeaponClass k) {
    static std::string names[WEAPON_COUNT];
    std::string& name = names[static_cast<std::size_t>(k)];
    if (name.empty()) name = std::string("weapon_") + weaponId(k);
    return name.c_str();
}

// Thin progress bar with accent fill (no text inside).
inline void menuBar(ImDrawList* d, ImVec2 a, float width, float height, float ratio, ImU32 color) {
    d->AddRectFilled(a, ImVec2(a.x + width, a.y + height), IM_COL32(38, 44, 52, 255), 2.0f);
    const float w = width * std::clamp(ratio, 0.0f, 1.0f);
    if (w > 0.5f) d->AddRectFilled(a, ImVec2(a.x + w, a.y + height), color, 2.0f);
}

// Tile with icon, large value, and small title underneath (results and progress menu).
inline void menuTile(const char* icon, const std::string& value, const char* title, float width, float height,
                     ImU32 iconColor, bool emphasized = false) {
    const Style& s = style();
    ImFont* bold = s.bold ? s.bold : ImGui::GetFont();
    ImFont* regular = s.regular ? s.regular : ImGui::GetFont();
    ImDrawList* d = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    d->AddRectFilled(p, ImVec2(p.x + width, p.y + height), styleColor(s.surface, 0.85f));
    d->AddRectFilled(p, ImVec2(p.x + width, p.y + std::max(2.0f, std::round(3.0f * s.scale))),
                     styleColor(emphasized ? s.accent : s.line, emphasized ? 1.0f : 0.9f));
    const float ih = std::round(0.25f * height);
    menuIconCentered(d, icon, p.x + 0.5f * width, p.y + 0.21f * height, ih, iconColor);
    const float sz = std::min(s.fontSize * 1.6f, height * 0.36f);
    const ImVec2 ts = bold->CalcTextSizeA(sz, 10000.0f, 0.0f, value.c_str());
    d->AddText(bold, sz, ImVec2(std::round(p.x + 0.5f * (width - ts.x)), std::round(p.y + 0.36f * height)),
               styleColor(emphasized ? s.accentLight : s.text), value.c_str());
    const float sz2 = std::min(s.fontSize * 0.8f, height * 0.19f);
    const ImVec2 ts2 = regular->CalcTextSizeA(sz2, 10000.0f, 0.0f, title);
    d->AddText(regular, sz2, ImVec2(std::round(p.x + 0.5f * (width - ts2.x)), std::round(p.y + height - ts2.y - 0.06f * height)),
               styleColor(s.muted), title);
    ImGui::Dummy(ImVec2(width, height));
}

} // namespace milly
