// Progression menu: a dedicated menu with three tabs (Ammar, 24.11.2026: "Progression should get a completely
// separate menu and no longer be reachable via the Workbench. The menu should be clear and tidy.").
// Previously, "Progression" and "Stats" were two tabs of the Workbench.
//   0: Overview  Player level, next unlocks, today's and weekly challenges, "Almost there!"
//   1: Weapons   Left: all weapons by category; right: everything for the selected weapon (level, camos, numbers)
//   2: Stats     Best records and the medal showcase
// Every piece of information appears in exactly one place. The menu is read-only: it does not modify save state.
// Belongs to class Menu (menu.h); the frame (panel, tabs, footer) matches Settings.
#include "client/menu.h"

#include "client/menu_helpers.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace milly {

namespace {

constexpr ImGuiWindowFlags FULLSCREEN_FLAGS = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                              ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
                                              ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse;

constexpr int TAB_COUNT = 3;
const char* progressTabName(int r) {
    switch (r) {
    case 0: return T("progress.overview", "OVERVIEW");
    case 1: return T("progress.weapons", "WEAPONS");
    default: return T("progress.stats", "STATS");
    }
}

ImFont* boldFont() {
    return style().bold ? style().bold : ImGui::GetFont();
}

ImFont* regularFont() {
    return style().regular ? style().regular : ImGui::GetFont();
}

float textWidth(ImFont* f, float g, const std::string& t) {
    return f->CalcTextSizeA(g, 10000.0f, 0.0f, t.c_str()).x;
}

void drawText(ImDrawList* d, ImFont* f, float g, float x, float y, ImU32 color, const std::string& t) {
    d->AddText(f, g, ImVec2(std::round(x), std::round(y)), color, t.c_str());
}

void drawTextRight(ImDrawList* d, ImFont* f, float g, float xRight, float y, ImU32 color, const std::string& t) {
    drawText(d, f, g, xRight - textWidth(f, g, t), y, color, t);
}

void drawTextCenter(ImDrawList* d, ImFont* f, float g, float xCenter, float y, ImU32 color, const std::string& t) {
    drawText(d, f, g, xCenter - 0.5f * textWidth(f, g, t), y, color, t);
}

// Truncates text to fit width (with "..." at the end). Always removes whole UTF-8 characters.
std::string truncateText(ImFont* f, float g, std::string t, float width) {
    if (textWidth(f, g, t) <= width) return t;
    while (!t.empty()) {
        while (!t.empty() && (static_cast<unsigned char>(t.back()) & 0xC0) == 0x80) t.pop_back();
        if (!t.empty()) t.pop_back();
        if (textWidth(f, g, t + "…") <= width) break;
    }
    return t + "…";
}

// An invisible area that only shows a tooltip on hover (not a button: no sound, no click).
bool hoverArea(ImVec2 a, ImVec2 b) {
    ImGui::SetCursorScreenPos(a);
    ImGui::Dummy(ImVec2(b.x - a.x, b.y - a.y));
    return ImGui::IsItemHovered();
}

float cardMargin() {
    return std::round(18.0f * style().scale);
}

// Card: calm surface with thin border and small title at top-left (optional muted text at top-right).
// Returns the Y coordinate where the content begins.
float card(ImDrawList* d, ImVec2 a, ImVec2 b, const char* title, const std::string& right = {}) {
    const Style& s = style();
    const float m = s.scale;
    d->AddRectFilled(a, b, styleColor(s.surface, 0.55f));
    d->AddRect(a, b, styleColor(s.line, 0.55f));
    const float g = s.fontSize * 0.82f;
    drawText(d, boldFont(), g, a.x + cardMargin(), a.y + 12.0f * m, styleColor(s.muted), title);
    if (!right.empty()) drawTextRight(d, regularFont(), g, b.x - cardMargin(), a.y + 12.0f * m, styleColor(s.muted), right);
    return std::round(a.y + 12.0f * m + g + 12.0f * m);
}

// --- What unlocks when? ---------------------------------------------------------------------------

struct UnlockItem {
    std::string icon, name;
};

// What unlocks at this player level (weapons, smoke grenade, perk slots, perks, charms, skins).
std::vector<UnlockItem> unlocksAtLevel(const Values& values, int level) {
    const ProgressValues& fw = values.progress;
    std::vector<UnlockItem> unlocked;
    for (int k = 0; k < WEAPON_COUNT; ++k) {
        const WeaponClass cls = static_cast<WeaponClass>(k);
        if (fw.weaponUnlockLevel[static_cast<std::size_t>(k)] == level) unlocked.push_back({weaponIconName(cls), Tw(values.baseWeapon(cls).name)});
    }
    if (fw.smokeUnlockLevel == level) unlocked.push_back({"grenade_smoke", T("workbench.smoke_grenade", "Smoke Grenade")});
    if (fw.lethalUnlockLevel[static_cast<std::size_t>(LethalKind::ThrowingKnife)] == level) {
        unlocked.push_back({"grenade_throwing_knife", T("equipment.throwing_knife_long", "Throwing Knife")});
    }
    if (fw.tacticalUnlockLevel[static_cast<std::size_t>(TacticalKind::Emp)] == level) {
        unlocked.push_back({"grenade_emp", T("equipment.emp_grenade", "EMP Grenade")});
    }
    if (fw.tacticalUnlockLevel[static_cast<std::size_t>(TacticalKind::Cryo)] == level) {
        unlocked.push_back({"grenade_cryo", T("equipment.cryo_grenade", "Cryo Grenade")});
    }
    for (int i = 1; i < PERK_SLOTS; ++i) {
        if (fw.perkSlotUnlockLevel[static_cast<std::size_t>(i)] == level) {
            unlocked.push_back({"menu_loadout", Tf("progress.perk_slot", "Perk slot “{0}”", {Tw(perkSlotName(i))})});
        }
    }
    for (const PerkValues& p : values.perks) {
        if (p.unlockLevel == level) unlocked.push_back({"perk_" + p.id, Tf("progress.perk", "Perk {0}", {Tw(p.name)})});
    }
    for (const auto& [part, lvl] : fw.charmUnlockLevel) {
        if (lvl != level) continue;
        const AttachmentValues* a = findAttachment(values, part, WeaponClass::AssaultRifle);
        unlocked.push_back({"slot_charm", Tf("progress.charm", "Charm {0}", {Tw(a ? a->name : part)})});
    }
    for (const auto& [part, lvl] : fw.skinUnlockLevel) {
        if (lvl != level) continue;
        const AttachmentValues* a = findAttachment(values, part, WeaponClass::AssaultRifle);
        unlocked.push_back({"slot_cosmetic", Tf("progress.skin", "Skin {0}", {Tw(a ? a->name : part)})});
    }
    return unlocked;
}

// Parts that unlock on this weapon at this weapon level.
std::string partsAtLevel(const Values& values, WeaponClass k, int level) {
    std::string text;
    for (const auto& [part, lvl] : values.progress.partUnlockLevel[static_cast<std::size_t>(k)]) {
        if (lvl != level) continue;
        const AttachmentValues* a = findAttachment(values, part, k);
        text += (text.empty() ? "" : ", ") + Tw(a ? a->name : part);
    }
    return text;
}

const char* challengeIcon(ChallengeKind kind) {
    switch (kind) {
    case ChallengeKind::Kills:
    case ChallengeKind::WeaponKills: return "kill";
    case ChallengeKind::Headshots: return "headshot";
    case ChallengeKind::Knife: return "knife";
    case ChallengeKind::Grenades: return "grenade_frag";
    case ChallengeKind::Barrels: return "barrel";
    case ChallengeKind::Armored: return "enemy_heavy";
    case ChallengeKind::Rusher: return "enemy_rusher";
    case ChallengeKind::Wave: return "wave";
    case ChallengeKind::Specialists: return "enemy_heavy";
    case ChallengeKind::Infiltrator: return "enemy_infiltrator";
    case ChallengeKind::Grenadier: return "enemy_grenadier";
    case ChallengeKind::Sniper: return "enemy_sniper";
    case ChallengeKind::Juggernaut: return "enemy_juggernaut";
    case ChallengeKind::Streak: return "streak";
    case ChallengeKind::Moving: return "medal_on_the_move";
    case ChallengeKind::Bomber: return "enemy_bomber";
    case ChallengeKind::Shieldbearer: return "enemy_shieldbearer";
    case ChallengeKind::HardcoreWave: return "hardcore";
    case ChallengeKind::Evacuation: return "medal_extracted";
    case ChallengeKind::OverdriveWave: return "medal_overdrive_veteran";
    case ChallengeKind::K9: return "enemy_k9";
    }
    return "challenge";
}

int currentTrophyProgress(const Progress& f, const TrophyChallenge& ta) {
    int count = 0;
    for (const auto& [tid, n] : f.trophyProgress) {
        if (tid == ta.partId) {
            count = n;
            break;
        }
    }
    return std::clamp(count, 0, std::max(ta.target, 1));
}

std::string trophyDisplayNameUi(const Values& values, const std::string& id) {
    const char* key = nullptr;
    if (id == "trophy_juggernaut_helmet") key = "trophies.juggernaut_helmet";
    else if (id == "trophy_red_barrel") key = "trophies.red_barrel";
    else if (id == "trophy_sniper_round") key = "trophies.sniper_round";
    else if (id == "trophy_bomber_detonator") key = "trophies.bomber_fuse";
    else if (id == "trophy_hardcore_skull") key = "trophies.hardcore_skull";
    else if (id == "trophy_overdrive_hazard") key = "trophies.overdrive_hazard";
    const AttachmentValues* a = findAttachment(values, id, WeaponClass::AssaultRifle);
    const char* fallback = a ? a->name.c_str() : id.c_str();
    return key ? std::string(T(key, fallback)) : Tw(std::string(fallback));
}

std::string trophyDisplayInfoUi(const TrophyChallenge& ta) {
    const std::string target = std::to_string(std::max(ta.target, 1));
    if (ta.partId == "trophy_juggernaut_helmet") return Tf("trophies.eliminate_juggernauts", "Eliminate {0} Juggernauts.", {target});
    if (ta.partId == "trophy_red_barrel")
        return Tf("trophies.get_explosion_kills_with_red", "Get {0} explosion kills with red barrels.", {target});
    if (ta.partId == "trophy_sniper_round") return Tf("trophies.eliminate_snipers", "Eliminate {0} snipers.", {target});
    if (ta.partId == "trophy_bomber_detonator") return Tf("trophies.eliminate_bombers", "Eliminate {0} Bombers.", {target});
    if (ta.partId == "trophy_hardcore_skull")
        return Tf("trophies.reach_wave_in_hardcore_mode", "Reach Wave {0} in Hardcore Mode.", {target});
    if (ta.partId == "trophy_overdrive_hazard")
        return Tf("trophies.reach_overdrive_wave", "Reach Wave {0} in Overdrive.", {target});
    return Tf("trophies.progress", "{0} / {1}", {"0", target});
}

// Short name for the skin category filter in the Progression menu (-1 = All, 0..4 = SkinCategory).
const char* skinCategoryFilterShort(int filter) {
    switch (filter) {
    case 0: return T("workbench.tactical", "Tactical");
    case 1: return T("workbench.design", "Design");
    case 2: return T("workbench.metal", "Metal");
    case 3: return T("workbench.animated", "Animated");
    case 4: return T("workbench.reactive", "Reactive");
    default: return T("workbench.all", "All");
    }
}

// --- Camos ------------------------------------------------------------------------------------

struct CamoState {
    bool unlocked = false; // already unlocked on this weapon
    bool ready = false;    // already counting (prerequisite camos are unlocked)
    int progress = 0, target = 1;
};

CamoState camoState(const Values& values, const Progress& f, WeaponClass cls, const CamoChallenge& t) {
    CamoState ts;
    const WeaponProgress& wf = f.weapon(cls);
    ts.unlocked = isPartUnlocked(values, f, cls, t.partId);
    if (t.allGold) {
        // Diamond / Dark Matter: unlocked once all weapons have ALL camos from t.prerequisite. Counts weapons.
        ts.ready = true;
        ts.target = WEAPON_COUNT;
        if (!t.prerequisite.empty()) {
            for (const WeaponProgress& w : f.weapons) {
                bool all = true;
                for (const std::string& req : t.prerequisite) {
                    if (std::find(w.unlockedCamos.begin(), w.unlockedCamos.end(), req) == w.unlockedCamos.end()) {
                        all = false;
                        break;
                    }
                }
                ts.progress += all ? 1 : 0;
            }
        }
        return ts;
    }
    ts.ready = true;
    for (const std::string& prev : t.prerequisite) {
        ts.ready = ts.ready && std::find(wf.unlockedCamos.begin(), wf.unlockedCamos.end(), prev) != wf.unlockedCamos.end();
    }
    ts.target = std::max(t.target, 1);
    for (const auto& [id, n] : wf.camoProgress) ts.progress = id == t.partId ? n : ts.progress;
    return ts;
}

const AttachmentValues* findCamoAttachment(const Values& values, WeaponClass cls, const std::string& part) {
    const AttachmentValues* a = findAttachment(values, part, cls);
    if (!a) a = findAttachment(values, part, WeaponClass::AssaultRifle);
    return a;
}

std::string camoName(const Values& values, WeaponClass cls, const std::string& part) {
    const AttachmentValues* a = findCamoAttachment(values, cls, part);
    return a ? Tw(a->name) : part;
}

// Unlock condition for the camo, e.g. "15 Heavies" or "Gold & Galaxy on all weapons".
std::string camoCondition(const Values& values, WeaponClass cls, const CamoChallenge& t) {
    if (t.allGold) {
        std::string base;
        if (t.prerequisite.empty()) {
            base = T("progress.all_camos", "All camos");
        } else {
            for (std::size_t i = 0; i < t.prerequisite.size(); ++i) {
                if (i > 0) base += (i + 1 == t.prerequisite.size()) ? " & " : ", ";
                base += camoName(values, cls, t.prerequisite[i]);
            }
        }
        return Tf("progress.on_all_weapons", "{0} on all weapons", {base});
    }
    const std::string n = formatThousands(t.target);
    switch (t.kind) {
    case ChallengeKind::Headshots:
        if (values.baseWeapon(cls).isProjectile) return Tf("progress.direct_hits", "{0} direct hits", {n});
        return Tf("progress.headshots", "{0} headshots", {n});
    case ChallengeKind::Armored: return Tf("progress.heavies", "{0} Heavies", {n});
    case ChallengeKind::Rusher: return Tf("progress.rushers", "{0} Rushers", {n});
    case ChallengeKind::Specialists: return Tf("progress.specialists", "{0} Specialists", {n});
    case ChallengeKind::Infiltrator: return Tf("progress.infiltrators", "{0} Infiltrators", {n});
    case ChallengeKind::Grenadier: return Tf("progress.grenadiers", "{0} Grenadiers", {n});
    case ChallengeKind::Sniper: return Tf("progress.snipers", "{0} Snipers", {n});
    case ChallengeKind::Juggernaut: return Tf("progress.juggernauts", "{0} Juggernauts", {n});
    case ChallengeKind::Streak: return Tf("progress.streaks", "{0} Streaks", {n});
    case ChallengeKind::Moving: return Tf("progress.kills_while_moving", "{0} kills while moving", {n});
    case ChallengeKind::K9: return Tf("progress.k9_dogs", "{0} K9 Dogs", {n});
    default: return Tf("progress.kills", "{0} Kills", {n});
    }
}

int unlockedCamoCount(const Values& values, const Progress& f, WeaponClass cls) {
    int count = 0;
    for (const CamoChallenge& t : values.progress.camoChallenges) count += isPartUnlocked(values, f, cls, t.partId) ? 1 : 0;
    return count;
}

// Most-played weapon: the one with the most kills (tie-breaker: most shots). -1 = none yet.
int mostPlayedWeapon(const Progress& f) {
    int bestIdx = -1;
    for (int k = 0; k < WEAPON_COUNT; ++k) {
        const WeaponProgress& wf = f.weapons[static_cast<std::size_t>(k)];
        if (wf.kills <= 0 && wf.shots <= 0) continue;
        if (bestIdx < 0) {
            bestIdx = k;
            continue;
        }
        const WeaponProgress& b = f.weapons[static_cast<std::size_t>(bestIdx)];
        if (wf.kills > b.kills || (wf.kills == b.kills && wf.shots > b.shots)) bestIdx = k;
    }
    return bestIdx;
}

// ===================================================================================================
// Tab 0: Overview
// ===================================================================================================

void challengesCard(ImDrawList* d, ImVec2 a, ImVec2 b, const char* title, const std::string& right, const std::vector<ChallengeState>& list,
                    const Values& values, bool weekly) {
    const Style& s = style();
    const float m = s.scale;
    const float margin = cardMargin();
    const float y0 = card(d, a, b, title, right);
    if (list.empty()) {
        drawText(d, regularFont(), s.fontSize, a.x + margin, y0, styleColor(s.muted), T("progress.no_challenges", "No challenges."));
        return;
    }
    const float rowH = std::min(56.0f * m, (b.y - 8.0f * m - y0) / static_cast<float>(list.size()));
    const bool compact = rowH < 42.0f * m;
    const float textSize = compact ? s.fontSize * 0.88f : s.fontSize;
    const float topPad = compact ? 1.0f * m : 4.0f * m;
    for (std::size_t i = 0; i < list.size(); ++i) {
        const ChallengeState& ch = list[i];
        const float y = y0 + static_cast<float>(i) * rowH;
        const bool done = ch.completed;
        const float iconH = std::round((compact ? 16.0f : 20.0f) * m);
        menuIconCentered(d, done ? "check" : challengeIcon(ch.templateData.kind), a.x + margin + 0.5f * iconH, y + topPad + 0.5f * textSize, iconH,
                         styleColor(done ? s.good : s.muted));
        const float tx = a.x + margin + iconH + 10.0f * m, rx = b.x - margin;
        const std::string status = done ? std::string(T("common.done", "done")) : formatThousands(ch.progress) + " / " + formatThousands(ch.templateData.target);
        drawTextRight(d, boldFont(), textSize, rx, y + topPad, styleColor(done ? s.good : s.text), status);
        const std::string xp = "+" + formatThousands(challengeXp(ch, values, weekly)) + " XP";
        const float xpRight = rx - (compact ? 96.0f : 112.0f) * m;
        const float xpSize = textSize * 0.86f;
        drawTextRight(d, regularFont(), xpSize, xpRight, y + topPad + 2.0f * m, styleColor(s.muted), xp);
        const float nameW = xpRight - textWidth(regularFont(), xpSize, xp) - 12.0f * m - tx;
        drawText(d, regularFont(), textSize, tx, y + topPad, styleColor(done ? s.muted : s.text), truncateText(regularFont(), textSize, Tw(challengeText(ch, values)), nameW));
        const float ratio = done ? 1.0f : static_cast<float>(ch.progress) / static_cast<float>(std::max(ch.templateData.target, 1));
        menuBar(d, ImVec2(tx, std::round(y + topPad + textSize + (compact ? 4.0f : 7.0f) * m)), rx - tx, std::round((compact ? 4.5f : 6.0f) * m), ratio,
                styleColor(done ? s.good : s.accent));
    }
}

void trophiesCard(ImDrawList* d, ImVec2 a, ImVec2 b, const Values& values, const Progress& f) {
    const Style& s = style();
    const float m = s.scale;
    const float margin = cardMargin();
    const auto& list = values.progress.trophyChallenges;
    int unlockedN = 0;
    for (const TrophyChallenge& ta : list) {
        if (isTrophyUnlocked(values, f, ta.partId)) ++unlockedN;
    }
    const std::string right = Tf("trophies.of_trophies_unlocked", "{0} of {1} trophies unlocked",
                                 {std::to_string(unlockedN), std::to_string(list.size())});
    const float y0 = card(d, a, b, T("trophies.trophy_charm", "TROPHY CHARM"), right);
    if (list.empty()) return;

    const int cols = 3;
    const int rows = std::max(1, static_cast<int>((list.size() + cols - 1) / cols));
    const float gapX = std::round(8.0f * m);
    const float gapY = std::round(7.0f * m);
    const float innerW = b.x - a.x - 2.0f * margin;
    const float innerH = std::max(40.0f * m, b.y - 10.0f * m - y0);
    const float tileW = std::floor((innerW - gapX * static_cast<float>(cols - 1)) / static_cast<float>(cols));
    const float tileH = std::floor((innerH - gapY * static_cast<float>(rows - 1)) / static_cast<float>(rows));
    const ImU32 gold = IM_COL32(246, 198, 72, 255);

    for (std::size_t i = 0; i < list.size(); ++i) {
        const TrophyChallenge& ta = list[i];
        const bool unlocked = isTrophyUnlocked(values, f, ta.partId);
        const int target = std::max(ta.target, 1);
        const int progress = unlocked ? target : currentTrophyProgress(f, ta);
        const float ratio = static_cast<float>(progress) / static_cast<float>(target);
        const int col = static_cast<int>(i % cols);
        const int row = static_cast<int>(i / cols);
        const ImVec2 ka(a.x + margin + static_cast<float>(col) * (tileW + gapX), y0 + static_cast<float>(row) * (tileH + gapY));
        const ImVec2 kc(ka.x + tileW, ka.y + tileH);
        d->AddRectFilled(ka, kc, styleColor(s.surface, unlocked ? 0.92f : 0.62f));
        d->AddRect(ka, kc, unlocked ? IM_COL32(246, 198, 72, 165) : styleColor(s.line, 0.45f));
        if (unlocked) d->AddRectFilled(ka, ImVec2(ka.x + std::max(2.0f, std::round(3.0f * m)), kc.y), gold);

        const float iconH = std::round(std::min(22.0f * m, tileH * 0.48f));
        menuIconAt(d, "trophy", ka.x + 10.0f * m, ka.y + 8.0f * m, iconH, unlocked ? gold : styleColor(s.muted, 0.72f));
        const float tx = ka.x + 10.0f * m + iconH + 8.0f * m;
        const float rx = kc.x - 8.0f * m;
        const float ng = s.fontSize * 0.80f;
        if (unlocked) {
            const float hh = std::round(15.0f * m);
            const float hb = icons().width("check", hh);
            drawText(d, boldFont(), ng, tx, ka.y + 7.0f * m, styleColor(s.text),
                     truncateText(boldFont(), ng, trophyDisplayNameUi(values, ta.partId), std::max(28.0f * m, rx - tx - hb - 6.0f * m)));
            menuIconAt(d, "check", rx - hb, ka.y + 7.0f * m + 0.5f * (ng - hh), hh, styleColor(s.good));
        } else {
            const std::string statusTxt = Tf("trophies.progress", "{0} / {1}", {std::to_string(progress), std::to_string(target)});
            const float stW = textWidth(boldFont(), ng * 0.90f, statusTxt);
            drawText(d, boldFont(), ng, tx, ka.y + 7.0f * m, styleColor(s.muted),
                     truncateText(boldFont(), ng, trophyDisplayNameUi(values, ta.partId), std::max(28.0f * m, rx - tx - stW - 6.0f * m)));
            drawTextRight(d, boldFont(), ng * 0.90f, rx, ka.y + 8.0f * m, styleColor(s.accentLight), statusTxt);
        }
        menuBar(d, ImVec2(tx, kc.y - 10.0f * m), std::max(10.0f, rx - tx), std::round(4.5f * m), ratio,
                unlocked ? gold : styleColor(s.accent));

        if (hoverArea(ka, kc)) {
            const std::string tip = trophyDisplayNameUi(values, ta.partId) + "\n" + trophyDisplayInfoUi(ta) + "\n" +
                                    (unlocked ? std::string(T("trophies.unlocked", "Unlocked"))
                                              : Tf("trophies.progress", "{0} / {1}", {std::to_string(progress), std::to_string(target)}));
            ImGui::SetTooltip("%s", tip.c_str());
        }
    }
}

void drawOverview(ImDrawList* d, ImVec2 a, ImVec2 b, const Values& values, const Progress& f,
                  const ProgressMenuData& data) {
    const Style& s = style();
    const float m = s.scale;
    const ProgressValues& fw = values.progress;
    const float margin = cardMargin();
    const float gap = std::round(12.0f * m);
    const float width = b.x - a.x;
    const float almostH = std::round(112.0f * m);
    const float colsBottom = b.y - almostH - gap; // Bottom edge of both columns
    const float leftW = std::round(0.41f * width);
    const float rightX = a.x + leftW + gap;

    // --- top left: Player level ---
    const LevelInfo level = playerLevel(fw, f.playerXp);
    const float levelH = std::round(134.0f * m);
    {
        const ImVec2 ka(a.x, a.y), kb(a.x + leftW, a.y + levelH);
        const float y0 = card(d, ka, kb, T("progress.player_level", "PLAYER LEVEL"));
        const float lx = ka.x + margin - 2.0f * m;
        drawText(d, boldFont(), std::round(48.0f * m), lx, y0 - 6.0f * m, styleColor(s.accent), std::to_string(level.level));
        drawTextRight(d, regularFont(), s.fontSize * 0.94f, kb.x - margin, y0 + 20.0f * m, styleColor(s.text), levelText(level));
        const float by = std::round(y0 + 50.0f * m);
        menuBar(d, ImVec2(ka.x + margin, by), leftW - 2.0f * margin, std::round(7.0f * m), levelRatio(level), styleColor(s.accent));
        const std::string remaining = level.maxed
                                          ? std::string(T("progress.max_level_reached", "Max level reached."))
                                          : Tf("progress.xp_left_until_level", "{0} XP left until level {1}",
                                               {formatThousands(level.xpForLevel - level.xpInLevel), std::to_string(level.level + 1)});
        drawText(d, regularFont(), s.fontSize * 0.84f, ka.x + margin, by + 13.0f * m, styleColor(s.muted), remaining);
    }

    // --- bottom left: next levels that unlock something ---
    {
        const ImVec2 ka(a.x, a.y + levelH + gap), kb(a.x + leftW, colsBottom);
        const float y0 = card(d, ka, kb, T("progress.next_unlocks", "NEXT UNLOCKS"));
        const float rowH = std::round(40.0f * m);
        const int maxRows = std::clamp(static_cast<int>((kb.y - 6.0f * m - y0) / rowH), 1, 7);
        int row = 0;
        for (int l = level.level + 1; l <= maxPlayerLevel(fw) && row < maxRows; ++l) {
            const std::vector<UnlockItem> unlocked = unlocksAtLevel(values, l);
            if (unlocked.empty()) continue;
            const float y = y0 + static_cast<float>(row) * rowH;
            if (row > 0) d->AddLine(ImVec2(ka.x + margin, y), ImVec2(kb.x - margin, y), styleColor(s.line, 0.45f));
            const float ty = y + 0.5f * (rowH - s.fontSize * 0.92f);
            drawText(d, boldFont(), s.fontSize * 0.86f, ka.x + margin, ty + 1.0f * m, styleColor(s.accent),
                     Tf("common.level_upper", "LEVEL {0}", {std::to_string(l)}));
            float x = ka.x + margin + 96.0f * m;
            const float rx = kb.x - margin;
            d->PushClipRect(ImVec2(x, y), ImVec2(rx, y + rowH), true);
            for (const UnlockItem& n : unlocked) {
                const float iconH = std::round(18.0f * m);
                // Flatten wide icons (weapons) so they don't take up half the row.
                const float v = icons().aspectRatio(n.icon);
                const float h = std::min(iconH, 54.0f * m / std::max(v, 0.1f));
                menuIconAt(d, n.icon.c_str(), x, y + 0.5f * (rowH - h), h, styleColor(s.text, 0.9f));
                x += h * v + 8.0f * m;
                drawText(d, regularFont(), s.fontSize * 0.92f, x, ty, styleColor(s.text), n.name);
                x += textWidth(regularFont(), s.fontSize * 0.92f, n.name) + 18.0f * m;
            }
            d->PopClipRect();
            ++row;
        }
        if (row == 0) drawText(d, regularFont(), s.fontSize * 0.92f, ka.x + margin, y0, styleColor(s.muted), T("progress.everything_is_unlocked", "Everything is unlocked."));
    }

    // --- right: today's challenges, weekly challenges, trophy charm ---
    {
        const float totalH = colsBottom - a.y;
        const float trophiesH = std::round(156.0f * m);
        const float challengesH = std::floor(0.5f * (totalH - trophiesH - 2.0f * gap));
        challengesCard(d, ImVec2(rightX, a.y), ImVec2(b.x, a.y + challengesH), T("progress.challenges_today", "CHALLENGES TODAY"),
                       T("progress.new_ones_from_tomorrow_12", "new ones from tomorrow, 12:00 AM"), f.daily, values, false);
        challengesCard(d, ImVec2(rightX, a.y + challengesH + gap), ImVec2(b.x, a.y + 2.0f * challengesH + gap),
                       T("progress.challenges_this_week", "CHALLENGES THIS WEEK"),
                       Tf("progress.new_ones_on_monday", "new ones on Monday, {0}", {dateText(mondayOfWeek(data.today) + 7)}),
                       f.weekly, values, true);
        trophiesCard(d, ImVec2(rightX, a.y + 2.0f * challengesH + 2.0f * gap), ImVec2(b.x, colsBottom), values, f);
    }

    // --- bottom: "Almost done" with the three closest goals ---
    {
        const float y = b.y - almostH;
        drawText(d, boldFont(), s.fontSize * 0.82f, a.x, y + 2.0f * m, styleColor(s.muted), T("progress.almost_done", "ALMOST DONE"));
        const float ky = std::round(y + 28.0f * m);
        const std::vector<NextGoal> goals = nextGoals(f, values, 3);
        if (goals.empty()) {
            drawText(d, regularFont(), s.fontSize, a.x, ky + 6.0f * m, styleColor(s.muted),
                     T("progress.no_target_in_range_right", "No target in range right now."));
        }
        const float kl = std::round(12.0f * m);
        const float cardW = std::floor((width - 2.0f * kl) / 3.0f);
        for (std::size_t i = 0; i < goals.size(); ++i) {
            const NextGoal& z = goals[i];
            const ImVec2 ka(a.x + static_cast<float>(i) * (cardW + kl), ky), kb(ka.x + cardW, b.y);
            d->AddRectFilled(ka, kb, styleColor(s.surface, 0.85f));
            d->AddRectFilled(ka, ImVec2(ka.x + std::max(2.0f, std::round(3.0f * m)), kb.y), styleColor(s.accent));
            const char* icon = z.kind == NextGoal::Kind::PlayerLevel ? "menu_progress"
                               : z.kind == NextGoal::Kind::WeaponLevel ? "xp"
                               : z.kind == NextGoal::Kind::Camo ? "slot_cosmetic"
                                                                : "challenge";
            const float iconH = std::round(26.0f * m);
            menuIconAt(d, icon, ka.x + 18.0f * m, ka.y + 16.0f * m, iconH, styleColor(s.accent));
            const float tx = ka.x + 18.0f * m + iconH + 14.0f * m, rx = kb.x - 16.0f * m;
            const float g = s.fontSize * 0.95f;
            const float by = std::round(kb.y - 20.0f * m);
            // The sentence may wrap onto two lines.
            d->PushClipRect(ImVec2(tx, ka.y), ImVec2(rx, by - 6.0f * m), true);
            d->AddText(regularFont(), g, ImVec2(std::round(tx), std::round(ka.y + 12.0f * m)), styleColor(s.text), Tw(z.text).c_str(), nullptr, rx - tx);
            d->PopClipRect();
            menuBar(d, ImVec2(tx, by), rx - tx, std::round(6.0f * m), z.ratio, styleColor(s.accent));
        }
    }
}

// ===================================================================================================
// Tab 1: Weapons
// ===================================================================================================

void drawWeapons(ImDrawList* d, ImVec2 a, ImVec2 b, const Values& values, const Progress& f, int& selected, int& camoFilter) {
    const Style& s = style();
    const float m = s.scale;
    const ProgressValues& fw = values.progress;
    const float margin = cardMargin();
    const float gap = std::round(16.0f * m);
    const int bestIdx = mostPlayedWeapon(f);
    if (selected < 0 || selected >= WEAPON_COUNT) selected = bestIdx >= 0 ? bestIdx : 0;

    // --- left: all weapons, grouped by category (scrolls when there are many) ---
    const float listW = std::round(318.0f * m);
    const ImVec2 la(a.x, a.y), lb(a.x + listW, b.y);
    d->AddRectFilled(la, lb, styleColor(s.surface, 0.55f));
    d->AddRect(la, lb, styleColor(s.line, 0.55f));
    ImGui::SetCursorScreenPos(ImVec2(la.x + 1.0f, la.y + 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 0.0f));
    if (ImGui::BeginChild("##progress_weapon_list", ImVec2(listW - 2.0f, lb.y - la.y - 2.0f), false)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float width = ImGui::GetContentRegionAvail().x;
        const float rowH = std::round(52.0f * m);
        for (int cat = 0; cat < CATEGORY_COUNT; ++cat) {
            const WeaponCategory category = static_cast<WeaponCategory>(cat);
            bool header = false;
            for (int k = 0; k < WEAPON_COUNT; ++k) {
                const WeaponClass cls = static_cast<WeaponClass>(k);
                if (weaponCategory(cls) != category) continue;
                if (!header) {
                    header = true;
                    const ImVec2 p = ImGui::GetCursorScreenPos();
                    ImGui::Dummy(ImVec2(width, std::round(30.0f * m)));
                    drawText(dl, boldFont(), s.fontSize * 0.78f, p.x + 14.0f * m, p.y + 10.0f * m, styleColor(s.muted), Tw(categoryName(category)));
                }
                const bool unlocked = isWeaponUnlocked(values, f, cls);
                const bool active = selected == k;
                const ImVec2 p = ImGui::GetCursorScreenPos();
                if (ImGui::InvisibleButton((std::string("##fw_") + weaponId(cls)).c_str(), ImVec2(width, rowH))) selected = k;
                const bool hovered = ImGui::IsItemHovered();
                const float t = styleSmooth(ImGui::GetItemID(), active ? 1.0f : (hovered ? 0.5f : 0.0f));
                const ImVec2 q(p.x + width, p.y + rowH);
                if (t > 0.01f) {
                    const ImVec4 mix(s.surface.x + (s.accent.x - s.surface.x) * 0.22f, s.surface.y + (s.accent.y - s.surface.y) * 0.22f,
                                     s.surface.z + (s.accent.z - s.surface.z) * 0.22f, 1.0f);
                    dl->AddRectFilled(p, q, styleColor(mix, 0.95f * t));
                }
                if (active) dl->AddRectFilled(p, ImVec2(p.x + std::max(2.0f, std::round(3.0f * m)), q.y), styleColor(s.accent));
                const ImU32 color = !unlocked ? styleColor(s.muted, 0.6f) : (active ? styleColor(s.accentLight) : styleColor(s.text));
                // Fit the icon into its box (long weapons flatter, short ones taller).
                const float boxW = std::round(92.0f * m), boxH = std::round(24.0f * m);
                const float v = icons().aspectRatio(weaponIconName(cls));
                const float iconH = std::min(boxH, boxW / std::max(v, 0.1f));
                menuIconAt(dl, weaponIconName(cls), p.x + 14.0f * m + 0.5f * (boxW - iconH * v), p.y + 0.5f * (rowH - iconH), iconH, color);
                const float tx = p.x + 14.0f * m + boxW + 14.0f * m;
                const float smallSize = s.fontSize * 0.8f;
                const int totalN = static_cast<int>(fw.camoChallenges.size());
                const int unlockedN = unlocked ? unlockedCamoCount(values, f, cls) : 0;
                const std::string counter = std::to_string(unlockedN) + "/" + std::to_string(totalN);
                const float camoIconH = std::round(15.0f * m);
                const float camoIconW = icons().width("slot_cosmetic", camoIconH);
                const float counterW = totalN > 0 ? (textWidth(boldFont(), smallSize, counter) + camoIconW + 5.0f * m) : 0.0f;
                const float rightEdge = unlocked
                                            ? (q.x - 14.0f * m - counterW - 8.0f * m)
                                            : (q.x - 14.0f * m - std::round(17.0f * m) - 8.0f * m);
                drawText(dl, active ? boldFont() : regularFont(), s.fontSize, tx, p.y + 6.0f * m, color,
                         truncateText(active ? boldFont() : regularFont(), s.fontSize, Tw(values.baseWeapon(cls).name), std::max(40.0f, rightEdge - tx)));
                if (unlocked) {
                    drawText(dl, regularFont(), smallSize, tx, p.y + 6.0f * m + s.fontSize + 1.0f * m, styleColor(s.muted),
                             Tf("common.level_long", "Level {0}", {std::to_string(weaponLevel(fw, f.weapon(cls).xp).level)}));
                    // Compact camo indicator: icon + "12/28".
                    if (totalN > 0) {
                        const ImU32 camoColor = unlockedN >= totalN ? styleColor(s.good) : (unlockedN > 0 ? styleColor(s.accentLight) : styleColor(s.muted));
                        const ImU32 iconColor = unlockedN >= totalN ? styleColor(s.good) : (unlockedN > 0 ? styleColor(s.accent) : styleColor(s.muted, 0.75f));
                        const float rx = q.x - 14.0f * m;
                        drawTextRight(dl, boldFont(), smallSize, rx, p.y + 0.5f * (rowH - smallSize), camoColor, counter);
                        const float sx = rx - textWidth(boldFont(), smallSize, counter) - camoIconW - 5.0f * m;
                        menuIconAt(dl, "slot_cosmetic", sx, p.y + 0.5f * (rowH - camoIconH), camoIconH, iconColor);
                    }
                    if (hovered && totalN > 0) {
                        ImGui::SetTooltip("%s", Tf("progress.of_camos_unlocked", "{0}\n{1} of {2} camos unlocked",
                                                   {Tw(values.baseWeapon(cls).name), std::to_string(unlockedN), std::to_string(totalN)})
                                                   .c_str());
                    }
                } else {
                    drawText(dl, regularFont(), smallSize, tx, p.y + 6.0f * m + s.fontSize + 1.0f * m, styleColor(s.muted, 0.8f),
                             Tf("common.from_player_level", "from Player Level {0}",
                                {std::to_string(fw.weaponUnlockLevel[static_cast<std::size_t>(k)])}));
                    const float lh = std::round(17.0f * m);
                    menuIconAt(dl, "lock", q.x - 14.0f * m - lh, p.y + 0.5f * (rowH - lh), lh, styleColor(s.muted, 0.8f));
                }
            }
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(2);

    // --- right: everything for the selected weapon ---
    const WeaponClass cls = static_cast<WeaponClass>(selected);
    const WeaponProgress& wf = f.weapon(cls);
    const bool unlocked = isWeaponUnlocked(values, f, cls);
    const LevelInfo wl = weaponLevel(fw, wf.xp);
    const float x0 = lb.x + gap;
    const float headH = std::round(140.0f * m), numbersH = std::round(150.0f * m);

    // Header: icon, name, level, XP bar, what the next level unlocks.
    {
        const ImVec2 ka(x0, a.y), kb(b.x, a.y + headH);
        d->AddRectFilled(ka, kb, styleColor(s.surface, 0.55f));
        d->AddRect(ka, kb, styleColor(s.line, 0.55f));
        const float boxW = std::round(250.0f * m), boxH = std::round(64.0f * m);
        const float v = icons().aspectRatio(weaponIconName(cls));
        const float iconH = std::min(boxH, boxW / std::max(v, 0.1f));
        menuIconAt(d, weaponIconName(cls), ka.x + margin + 0.5f * (boxW - iconH * v), ka.y + 0.5f * (headH - iconH), iconH,
                   styleColor(unlocked ? s.text : s.muted, unlocked ? 1.0f : 0.6f));
        const float tx = ka.x + margin + boxW + 26.0f * m, rx = kb.x - margin;
        const float nameSize = std::round(s.fontSize * 1.5f);
        const std::string name = Tw(values.baseWeapon(cls).name);
        drawText(d, boldFont(), nameSize, tx, ka.y + 16.0f * m, styleColor(s.text), name);
        float nx = tx + textWidth(boldFont(), nameSize, name) + 16.0f * m;
        const float ny = ka.y + 16.0f * m + nameSize - s.fontSize - 3.0f * m; // smaller font on the same baseline
        if (unlocked) {
            const std::string lv = Tf("common.level_upper", "LEVEL {0}", {std::to_string(wl.level)});
            drawText(d, boldFont(), s.fontSize, nx, ny, styleColor(s.accent), lv);
            nx += textWidth(boldFont(), s.fontSize, lv) + 16.0f * m;
            if (selected == bestIdx) drawText(d, regularFont(), s.fontSize * 0.86f, nx, ny + 2.0f * m, styleColor(s.muted), T("progress.most_played", "·  most played"));
            drawTextRight(d, regularFont(), s.fontSize, rx, ny, styleColor(s.text), levelText(wl));
        } else {
            const float lh = std::round(18.0f * m);
            menuIconAt(d, "lock", nx, ny + 2.0f * m, lh, styleColor(s.accent));
            drawText(d, boldFont(), s.fontSize, nx + lh + 8.0f * m, ny, styleColor(s.accentLight),
                     Tf("common.from_player_level", "from Player Level {0}",
                        {std::to_string(fw.weaponUnlockLevel[static_cast<std::size_t>(selected)])}));
        }
        const float by = std::round(ka.y + 16.0f * m + nameSize + 14.0f * m);
        menuBar(d, ImVec2(tx, by), rx - tx, std::round(8.0f * m), unlocked ? levelRatio(wl) : 0.0f, styleColor(s.accent));
        const float zy = by + 20.0f * m;
        if (!unlocked) {
            drawText(d, regularFont(), s.fontSize * 0.95f, tx, zy, styleColor(s.muted), T("progress.the_weapon_is_still_locked", "The weapon is still locked."));
        } else if (wl.maxed) {
            drawText(d, regularFont(), s.fontSize * 0.95f, tx, zy, styleColor(s.muted), T("progress.all_parts_are_unlocked", "All parts are unlocked."));
        } else {
            const std::string prefix = Tf("progress.level_gives", "Level {0} gives", {std::to_string(wl.level + 1)});
            drawText(d, regularFont(), s.fontSize * 0.95f, tx, zy, styleColor(s.muted), prefix);
            const float vx = tx + textWidth(regularFont(), s.fontSize * 0.95f, prefix) + 12.0f * m;
            const std::string parts = partsAtLevel(values, cls, wl.level + 1);
            drawText(d, regularFont(), s.fontSize * 0.95f, vx, zy, styleColor(s.text),
                     truncateText(regularFont(), s.fontSize * 0.95f, parts.empty() ? std::string(T("progress.xp_only", "XP only")) : parts, rx - vx));
        }
    }

    // Camos: scrollable 4-column tile grid with optional category filter in the header.
    const float camoY = a.y + headH + gap;
    const float camoBottom = b.y - numbersH - gap;
    {
        const ImVec2 ka(x0, camoY), kb(b.x, camoBottom);
        const std::size_t n = fw.camoChallenges.size();
        const char* title = T("progress.camos", "CAMOS");
        const std::string statusText = n > 0 ? Tf("progress.of_unlocked", "{0} of {1} unlocked",
                                                  {std::to_string(unlockedCamoCount(values, f, cls)), std::to_string(n)})
                                             : std::string();
        const float y0 = card(d, ka, kb, title, statusText);

        camoFilter = std::clamp(camoFilter, -1, SKIN_CATEGORY_COUNT - 1);
        if (n > 0) {
            // Compact category filter row in the card header between title and "X of Y unlocked".
            const float headSize = s.fontSize * 0.82f;
            const float titleRight = ka.x + margin + textWidth(boldFont(), headSize, title) + 16.0f * m;
            const float statusLeft = kb.x - margin - (statusText.empty() ? 0.0f : textWidth(regularFont(), headSize, statusText) + 16.0f * m);
            const float filterSpace = statusLeft - titleRight;
            if (filterSpace > 160.0f * m) {
                constexpr int PILL_COUNT = SKIN_CATEGORY_COUNT + 1;
                const float pillGap = std::round(4.0f * m);
                const float padX = std::round(10.0f * m);
                float pillSize = s.fontSize * 0.76f;
                const char* labels[PILL_COUNT];
                float pb[PILL_COUNT];
                float totalW = 0.0f;
                for (int i = 0; i < PILL_COUNT; ++i) {
                    labels[i] = skinCategoryFilterShort(i - 1);
                    pb[i] = std::round(textWidth(boldFont(), pillSize, labels[i]) + padX);
                    totalW += pb[i] + (i > 0 ? pillGap : 0.0f);
                }
                if (totalW > filterSpace && totalW > 1.0f) {
                    const float sc = std::max(0.72f, filterSpace / totalW);
                    pillSize *= sc;
                    totalW = 0.0f;
                    for (int i = 0; i < PILL_COUNT; ++i) {
                        pb[i] = std::round(textWidth(boldFont(), pillSize, labels[i]) + padX * sc);
                        totalW += pb[i] + (i > 0 ? pillGap : 0.0f);
                    }
                }
                const float pillH = std::round(22.0f * m);
                const float pillY = std::round(ka.y + 12.0f * m + 0.5f * (headSize - pillH));
                float px = std::max(titleRight, statusLeft - totalW);
                for (int i = 0; i < PILL_COUNT; ++i) {
                    const int filt = i - 1;
                    const ImVec2 pa(px, pillY), pc(px + pb[i], pillY + pillH);
                    ImGui::SetCursorScreenPos(pa);
                    ImGui::PushID(6100 + i);
                    const bool clicked = ImGui::InvisibleButton("##ft_cat", ImVec2(pb[i], pillH));
                    ImGui::PopID();
                    if (clicked) camoFilter = filt;
                    const bool active = camoFilter == filt;
                    const bool hovered = ImGui::IsItemHovered();
                    const float t = styleSmooth(ImGui::GetItemID(), active ? 1.0f : (hovered ? 0.5f : 0.0f));
                    const ImVec4 bg = active ? ImVec4(s.surface.x + (s.accent.x - s.surface.x) * 0.24f, s.surface.y + (s.accent.y - s.surface.y) * 0.24f,
                                                      s.surface.z + (s.accent.z - s.surface.z) * 0.24f, 0.96f)
                                             : ImVec4(s.surface.x, s.surface.y, s.surface.z, 0.55f + 0.30f * t);
                    d->AddRectFilled(pa, pc, styleColor(bg), 3.0f * m);
                    d->AddRect(pa, pc, styleColor(active ? s.accent : s.line, active ? 0.9f : 0.4f + 0.35f * t), 3.0f * m);
                    drawTextCenter(d, boldFont(), pillSize, 0.5f * (pa.x + pc.x), pa.y + 0.5f * (pillH - pillSize),
                                   styleColor(active ? s.accentLight : (hovered ? s.text : s.muted)), labels[i]);
                    if (hovered && filt >= 0) {
                        ImGui::SetTooltip("%s", Tw(skinCategoryName(static_cast<SkinCategory>(filt))));
                    }
                    px += pb[i] + pillGap;
                }
            }
        }

        if (n == 0) {
            drawText(d, regularFont(), s.fontSize, ka.x + margin, y0, styleColor(s.muted), T("progress.no_camos", "No camos."));
        } else {
            std::vector<const CamoChallenge*> visible;
            visible.reserve(n);
            for (const CamoChallenge& t : fw.camoChallenges) {
                if (camoFilter >= 0) {
                    const AttachmentValues* att = findCamoAttachment(values, cls, t.partId);
                    if (!att || static_cast<int>(att->skinCategory) != camoFilter) continue;
                }
                visible.push_back(&t);
            }

            const float gridX = ka.x + margin;
            const float gridY = y0 + 2.0f * m;
            const float gridW = kb.x - ka.x - 2.0f * margin;
            const float gridH = std::max(40.0f * m, kb.y - 10.0f * m - gridY);
            ImGui::SetCursorScreenPos(ImVec2(gridX, gridY));
            if (ImGui::BeginChild("##camo_grid", ImVec2(gridW, gridH), false)) {
                ImDrawList* cdl = ImGui::GetWindowDrawList();
                const float availW = ImGui::GetContentRegionAvail().x;
                if (visible.empty()) {
                    const ImVec2 p = ImGui::GetCursorScreenPos();
                    drawText(cdl, regularFont(), s.fontSize, p.x, p.y + 6.0f * m, styleColor(s.muted),
                             T("progress.no_camos_in_this_category", "No camos in this category."));
                } else {
                    constexpr int PER_ROW = 4;
                    const float kl = std::round(10.0f * m);
                    const float tb = std::floor((availW - kl * static_cast<float>(PER_ROW - 1)) / static_cast<float>(PER_ROW));
                    const float th = std::round(118.0f * m);
                    const ImVec2 start = ImGui::GetCursorScreenPos();
                    for (std::size_t i = 0; i < visible.size(); ++i) {
                        const CamoChallenge& t = *visible[i];
                        const CamoState ts = camoState(values, f, cls, t);
                        const AttachmentValues* att = findCamoAttachment(values, cls, t.partId);
                        const int col = static_cast<int>(i % PER_ROW);
                        const int row = static_cast<int>(i / PER_ROW);
                        const ImVec2 ta(start.x + static_cast<float>(col) * (tb + kl), start.y + static_cast<float>(row) * (th + kl));
                        const ImVec2 tc(ta.x + tb, ta.y + th);
                        const float mx = 0.5f * (ta.x + tc.x);
                        // On a locked weapon nothing counts yet (allGold counts across all weapons and still runs).
                        const bool active = !ts.unlocked && ts.ready && (unlocked || t.allGold);
                        cdl->AddRectFilled(ta, tc, styleColor(s.surface, ts.unlocked || active ? 0.90f : 0.50f));
                        cdl->AddRect(ta, tc, styleColor(ts.unlocked ? s.good : (active ? s.accent : s.line), ts.unlocked ? 0.55f : (active ? 0.40f : 0.35f)));
                        // Colored bar at the top in the skin's color.
                        const float barH = std::max(3.0f, std::round(4.0f * m));
                        const ImU32 skinColor = (att && att->hasColor)
                                                    ? rgbToImU32(att->color, ts.unlocked || active ? 1.0f : 0.45f)
                                                    : styleColor(ts.unlocked ? s.good : (active ? s.accent : s.line), ts.unlocked || active ? 1.0f : 0.85f);
                        cdl->AddRectFilled(ta, ImVec2(tc.x, ta.y + barH), skinColor);

                        const std::string name = camoName(values, cls, t.partId);
                        const float nameSize = s.fontSize * 0.94f;
                        drawTextCenter(cdl, boldFont(), nameSize, mx, ta.y + 11.0f * m, styleColor(ts.unlocked || active ? s.text : s.muted),
                                       truncateText(boldFont(), nameSize, name, tb - 12.0f * m));

                        const float my = ta.y + 0.48f * th;
                        if (ts.unlocked) {
                            const float iconH = std::round(24.0f * m);
                            const float checkW = icons().width("check", iconH);
                            const std::string unlockedTxt = T("progress.unlocked", "unlocked");
                            const float fg = s.fontSize * 0.92f;
                            const float totalW = checkW + 7.0f * m + textWidth(boldFont(), fg, unlockedTxt);
                            const float fx = mx - 0.5f * totalW;
                            menuIconAt(cdl, "check", fx, my - 0.5f * iconH, iconH, styleColor(s.good));
                            drawText(cdl, boldFont(), fg, fx + checkW + 7.0f * m, my - 0.5f * fg, styleColor(s.good), unlockedTxt);
                        } else if (active) {
                            const float zg = std::round(s.fontSize * 1.18f);
                            drawTextCenter(cdl, boldFont(), zg, mx, my - 0.5f * zg - 6.0f * m, styleColor(s.accentLight),
                                           formatThousands(ts.progress) + " / " + formatThousands(ts.target));
                            menuBar(cdl, ImVec2(ta.x + 12.0f * m, std::round(my + 0.5f * zg)), tb - 24.0f * m, std::round(5.0f * m),
                                    static_cast<float>(ts.progress) / static_cast<float>(ts.target), styleColor(s.accent));
                        } else {
                            menuIconCentered(cdl, "lock", mx, my, std::round(24.0f * m), styleColor(s.muted, 0.75f));
                        }

                        // Bottom: condition (and if locked: prerequisite).
                        const float kg = s.fontSize * 0.78f;
                        const std::string condition = camoCondition(values, cls, t);
                        const bool locked = !ts.unlocked && !active;
                        const float line2H = locked ? kg + 2.0f * m : 0.0f;
                        drawTextCenter(cdl, regularFont(), kg, mx, tc.y - 9.0f * m - kg - line2H, styleColor(ts.unlocked || locked ? s.muted : s.text),
                                       truncateText(regularFont(), kg, condition, tb - 10.0f * m));
                        if (locked) {
                            drawTextCenter(cdl, regularFont(), kg * 0.92f, mx, tc.y - 9.0f * m - kg, styleColor(s.muted, 0.75f),
                                           truncateText(regularFont(), kg * 0.92f,
                                                        !unlocked && !t.allGold ? T("workbench.weapon_locked", "Weapon locked")
                                                                                : T("progress.unlock_the_camos_before_it", "unlock the camos before it first"),
                                                        tb - 10.0f * m));
                        }
                        if (hoverArea(ta, tc)) {
                            std::string tip = t.allGold ? Tf("progress.tarn_tip_alle", "{0}: {1}.", {name, condition})
                                                        : Tf("progress.with_this_weapon", "{0}: {1} with this weapon.", {name, condition});
                            if (att) tip += std::string("\n") + Tw(skinCategoryName(att->skinCategory));
                            if (ts.unlocked) tip += T("progress.unlocked_on_this_weapon", "\nUnlocked on this weapon.");
                            if (!t.allGold && !t.prerequisite.empty()) {
                                std::string prev;
                                for (const std::string& v : t.prerequisite) prev += (prev.empty() ? "" : ", ") + camoName(values, cls, v);
                                tip += Tf("progress.counts_only_once_these_are", "\nCounts only once these are unlocked on this weapon: {0}.", {prev});
                            }
                            if (t.allGold) tip += T("progress.then_applies_to_all_weapons", "\nThen applies to all weapons.");
                            ImGui::SetTooltip("%s", tip.c_str());
                        }
                    }
                    const std::size_t rows = (visible.size() + PER_ROW - 1) / PER_ROW;
                    const float totalH = static_cast<float>(rows) * (th + kl) - kl + 4.0f * m;
                    ImGui::SetCursorScreenPos(ImVec2(start.x, start.y + totalH));
                    ImGui::Dummy(ImVec2(1.0f, 1.0f));
                }
            }
            ImGui::EndChild();
        }
    }

    // Numbers for this weapon.
    {
        const float y = b.y - numbersH;
        drawText(d, boldFont(), s.fontSize * 0.82f, x0, y + 2.0f * m, styleColor(s.muted), T("progress.numbers", "NUMBERS"));
        const float ky = std::round(y + 28.0f * m);
        const float kl = std::round(10.0f * m);
        const float kb = std::floor((b.x - x0 - 2.0f * kl) / 3.0f);
        const float kh = b.y - ky;
        const ImU32 light = styleColor(s.text);
        const char* sinceRecently = T("progress.only_counted_since_this_game", "Only counted since this game version (before, this wasn't tracked per weapon).\nThere are no numbers for this weapon since then.");
        ImGui::SetCursorScreenPos(ImVec2(x0, ky));
        menuTile("kill", formatThousands(wf.kills), T("progress.kills_2", "Kills"), kb, kh, light);
        ImGui::SetCursorScreenPos(ImVec2(x0 + kb + kl, ky));
        const int counted = wf.kills - wf.killsBeforeHeadTracking; // Kills since headshots were tracked per weapon
        menuTile("headshot", counted > 0 ? std::to_string(static_cast<int>(std::lround(100.0 * wf.headKills / counted))) + " %" : std::string("–"),
                 T("progress.headshot_rate", "Headshot Rate"), kb, kh, light);
        if (ImGui::IsItemHovered()) {
            if (counted > 0) {
                ImGui::SetTooltip("%s", Tf("progress.headshot_kills_out_of_kills", "{0} headshot kills out of {1} kills",
                                           {formatThousands(wf.headKills), formatThousands(counted)})
                                            .c_str());
            } else {
                ImGui::SetTooltip("%s", sinceRecently);
            }
        }
        ImGui::SetCursorScreenPos(ImVec2(x0 + 2.0f * (kb + kl), ky));
        menuTile("target", wf.shots > 0 ? std::to_string(static_cast<int>(std::lround(100.0 * wf.hits / wf.shots))) + " %" : std::string("–"),
                 T("progress.accuracy", "Accuracy"), kb, kh, light);
        if (ImGui::IsItemHovered()) {
            if (wf.shots > 0) {
                ImGui::SetTooltip("%s", Tf("progress.hits_from_shots", "{0} hits from {1} shots",
                                           {formatThousands(wf.hits), formatThousands(wf.shots)})
                                            .c_str());
            } else {
                ImGui::SetTooltip("%s", sinceRecently);
            }
        }
    }
}

// ===================================================================================================
// Tab 2: Stats
// ===================================================================================================

void drawStats(ImDrawList* d, ImVec2 a, ImVec2 b, const Progress& f) {
    const Style& s = style();
    const float m = s.scale;
    const PlayerStats& st = f.stats;
    const float width = b.x - a.x;
    const float titleSize = s.fontSize * 0.82f;

    // --- Best stats: eight tiles in two rows ---
    drawText(d, boldFont(), titleSize, a.x, a.y + 1.0f * m, styleColor(s.muted), T("progress.best_stats", "BEST STATS"));
    const float ky = std::round(a.y + 21.0f * m);
    const float kl = std::round(6.0f * m);
    const float kb = std::floor((width - 3.0f * kl) / 4.0f);
    const float kh = std::round(78.0f * m);
    {
        const int minutes = static_cast<int>(st.playtime / 60.0);
        const std::string playtimeStr = std::to_string(minutes / 60) + " h " + (minutes % 60 < 10 ? "0" : "") + std::to_string(minutes % 60) + " min";
        const int hsRate = st.kills > 0 ? static_cast<int>(std::lround(100.0 * st.headshots / st.kills)) : 0;
        const ImU32 light = styleColor(s.text), accentCol = styleColor(s.accent);
        // These two best stats were added in M5d: until something is counted, show a dash instead of 0.
        const char* sinceRecently = T("progress.only_counted_since_this_game_2", "Only counted since this game version (before, this wasn't tracked).");
        const bool killsPending = st.bestKills == 0 && st.rounds > 0;
        const bool hitPending = st.longestHit <= 0.0f && st.rounds > 0;
        auto pos = [&](int col, int row) {
            ImGui::SetCursorScreenPos(ImVec2(a.x + static_cast<float>(col) * (kb + kl), ky + static_cast<float>(row) * (kh + kl)));
        };
        pos(0, 0);
        menuTile("trophy_cup", std::to_string(st.bestWave), T("progress.best_wave", "Best Wave"), kb, kh, accentCol, true);
        pos(1, 0);
        menuTile("kill", killsPending ? std::string("–") : std::to_string(st.bestKills),
                 T("progress.most_kills_in_a_match", "Most kills in a match"), kb, kh, light);
        if (killsPending && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", sinceRecently);
        pos(2, 0);
        menuTile("streak", std::to_string(st.bestStreak), T("progress.longest_streak", "Longest Streak"), kb, kh, light);
        pos(3, 0);
        menuTile("medal_long_shot", hitPending ? std::string("–") : std::to_string(static_cast<int>(std::lround(st.longestHit))) + " m",
                 T("progress.longest_hit", "Longest Hit"), kb, kh, light);
        if (hitPending && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", sinceRecently);
        pos(0, 1);
        menuTile("clock", playtimeStr, T("progress.playtime", "Playtime"), kb, kh, light);
        pos(1, 1);
        menuTile("menu_again", formatThousands(st.rounds), T("progress.matches", "Matches"), kb, kh, light);
        pos(2, 1);
        menuTile("kill", formatThousands(st.kills), T("progress.total_kills", "Total Kills"), kb, kh, light);
        pos(3, 1);
        menuTile("headshot", std::to_string(hsRate) + " %", T("progress.headshot_rate", "Headshot Rate"), kb, kh, accentCol);
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s", Tf("progress.headshots_out_of_kills", "{0} headshots out of {1} kills",
                                       {formatThousands(st.headshots), formatThousands(st.kills)})
                                        .c_str());
        }
    }

    // --- Overdrive stats row (4 compact tiles) ---
    const float odTitleY = std::round(ky + 2.0f * kh + kl + 9.0f * m);
    const float odY = std::round(odTitleY + 21.0f * m);
    const float odH = std::round(78.0f * m);
    drawText(d, boldFont(), titleSize, a.x, odTitleY + 1.0f * m, styleColor(s.muted),
             T("overdrive.stats_heading", "OVERDRIVE STATS"));
    {
        const ImU32 light = styleColor(s.text), accentCol = styleColor(s.accent);
        const ImU32 hazGold = IM_COL32(242, 194, 32, 255);
        auto odPos = [&](int col) {
            ImGui::SetCursorScreenPos(ImVec2(a.x + static_cast<float>(col) * (kb + kl), odY));
        };
        odPos(0);
        menuTile("medal_extracted", formatThousands(st.evacuations),
                 T("overdrive.stats_evacuations", "Successful Evacuations"), kb, odH, IM_COL32(76, 232, 134, 255),
                 st.evacuations > 0);
        odPos(1);
        menuTile("medal_overdrive_veteran", st.bestOverdriveWave > 0 ? std::to_string(st.bestOverdriveWave) : std::string("–"),
                 T("overdrive.stats_best_wave", "Highest Overdrive Wave"), kb, odH, hazGold, st.bestOverdriveWave >= 20);
        odPos(2);
        menuTile("medal_duel_champion", formatThousands(st.duelWins),
                 T("overdrive.stats_duel_wins", "Duel Wins"), kb, odH, accentCol);
        odPos(3);
        menuTile("loot_crate", formatThousands(st.mysteryCrates),
                 T("overdrive.stats_mystery_crates", "Mystery Crates Opened"), kb, odH, light);
    }

    // --- Separate PvP 1v1 stats row (4 compact tiles) ---
    const float pvpTitleY = std::round(odY + odH + 9.0f * m);
    const float pvpY = std::round(pvpTitleY + 21.0f * m);
    const float pvpH = std::round(78.0f * m);
    drawText(d, boldFont(), titleSize, a.x, pvpTitleY + 1.0f * m, styleColor(s.muted), T("pvp.stats_heading", "PVP 1V1 STATS"));
    {
        const ImU32 light = styleColor(s.text), accentCol = styleColor(s.accent);
        const std::string wlVal = std::to_string(st.pvpWins) + " – " + std::to_string(st.pvpLosses);
        const std::string winRateVal = st.pvpMatches > 0
                                           ? std::to_string(static_cast<int>(std::lround(100.0 * st.pvpWins / st.pvpMatches))) + " %"
                                           : std::string("–");
        const std::string kdStr = st.pvpDeaths > 0
                                      ? formatNumber(static_cast<float>(st.pvpKills) / static_cast<float>(st.pvpDeaths), 2)
                                      : (st.pvpKills > 0 ? formatNumber(static_cast<float>(st.pvpKills), 2) : std::string("–"));
        const std::string pvpKdVal = formatThousands(st.pvpKills) + " / " + formatThousands(st.pvpDeaths);
        auto pvpPos = [&](int col) {
            ImGui::SetCursorScreenPos(ImVec2(a.x + static_cast<float>(col) * (kb + kl), pvpY));
        };
        pvpPos(0);
        menuTile("trophy_cup", wlVal, T("pvp.stats_wl", "1v1 Wins – Losses"), kb, pvpH, accentCol, st.pvpWins > 0);
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s", Tf("pvp.stats_matches_tip", "{0} completed 1v1 matches",
                                       {formatThousands(st.pvpMatches)})
                                        .c_str());
        }
        pvpPos(1);
        menuTile("target", winRateVal, T("pvp.stats_winrate", "1v1 Win Rate"), kb, pvpH, light);
        pvpPos(2);
        menuTile("kill", pvpKdVal, T("pvp.stats_kills_deaths", "PvP Kills / Deaths"), kb, pvpH, light);
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s", Tf("pvp.stats_kd_tip", "K/D Ratio: {0}", {kdStr}).c_str());
        }
        pvpPos(3);
        menuTile("headshot", kdStr, T("pvp.stats_kd_ratio", "PvP K/D Ratio"), kb, pvpH, accentCol);
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s", Tf("pvp.stats_hs_tip", "{0} PvP headshots",
                                       {formatThousands(st.pvpHeadshots)})
                                        .c_str());
        }
    }

    // --- Medal cabinet: all medals; earned ones colored with counter, unearned ones grayed out ---
    const float my = std::round(pvpY + pvpH + 10.0f * m);
    int earned = 0;
    for (int i = 0; i < MEDAL_COUNT; ++i) earned += st.medals[static_cast<std::size_t>(i)] > 0 ? 1 : 0;
    drawText(d, boldFont(), titleSize, a.x, my + 1.0f * m, styleColor(s.muted), T("progress.medal_cabinet", "MEDAL CABINET"));
    drawTextRight(d, regularFont(), titleSize, b.x, my + 1.0f * m, styleColor(s.muted),
                  Tf("progress.of_earned_hover_over_a", "{0} of {1} earned  ·  Hover over a medal to see how to earn it",
                     {std::to_string(earned), std::to_string(MEDAL_COUNT)}));
    const float vy = std::round(my + 22.0f * m);
    const float cabinetH = std::max(120.0f * m, b.y - vy);
    ImGui::SetCursorScreenPos(ImVec2(a.x, vy));
    ImGui::BeginChild("medal_cabinet", ImVec2(width, cabinetH), ImGuiChildFlags_None, ImGuiWindowFlags_AlwaysVerticalScrollbar);
    ImDrawList* vzl = ImGui::GetWindowDrawList();
    const float usableW = std::max(200.0f, ImGui::GetContentRegionAvail().x);
    const int perRow = 6;
    const int rows = (MEDAL_COUNT + perRow - 1) / perRow;
    const float zb = std::floor((usableW - kl * static_cast<float>(perRow - 1)) / static_cast<float>(perRow));
    const float zh = std::round(104.0f * m);
    const float r = std::round(std::min(28.0f * m, 0.25f * zh));
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    for (int i = 0; i < MEDAL_COUNT; ++i) {
        const Medal md = static_cast<Medal>(i);
        const int count = st.medals[static_cast<std::size_t>(i)];
        const ImVec2 za(p0.x + static_cast<float>(i % perRow) * (zb + kl), p0.y + static_cast<float>(i / perRow) * (zh + kl));
        const ImVec2 zc(za.x + zb, za.y + zh);
        const float mx = 0.5f * (za.x + zc.x);
        vzl->AddRectFilled(za, zc, styleColor(s.surface, count > 0 ? 0.85f : 0.45f));
        const float ay = za.y + 0.40f * zh;
        menuBadge(vzl, md, mx, ay, r, count <= 0);
        const char* name = Tw(medalName(md));
        const float g = s.fontSize * 0.82f;
        drawTextCenter(vzl, regularFont(), g, mx, zc.y - g - 10.0f * m, styleColor(count > 0 ? s.text : s.muted, count > 0 ? 1.0f : 0.7f), name);
        if (count > 0) drawText(vzl, boldFont(), s.fontSize, mx + r + 6.0f * m, ay - 0.5f * s.fontSize, styleColor(s.accentLight), "×" + formatThousands(count));
        if (hoverArea(za, zc)) {
            const std::string title = std::string(name) + " · " + medalTierName(md);
            if (count > 0) {
                ImGui::SetTooltip("%s", Tf("progress.earned_times", "{0}\n{1}\nEarned {2} times",
                                           {title, medalDescription(md), formatThousands(count)})
                                            .c_str());
            } else {
                ImGui::SetTooltip("%s", Tf("progress.not_earned_yet", "{0} (not earned yet)\n{1}",
                                           {title, medalDescription(md)})
                                            .c_str());
            }
        }
    }
    ImGui::Dummy(ImVec2(usableW, static_cast<float>(rows) * (zh + kl)));
    ImGui::EndChild();
}

} // namespace

ProgressMenuResult Menu::drawProgress(const ProgressMenuData& data) {
    ProgressMenuResult result;
    if (!ready_) return result;
    const Style& s = style();
    const float m = s.scale;

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const ImVec2 screen = vp->Size;
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(screen);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("##progress_full", nullptr, FULLSCREEN_FLAGS);
    ImGui::PopStyleVar(2);

    ImDrawList* d = ImGui::GetWindowDrawList();
    if (ImGui::IsWindowAppearing()) {
        ImGui::GetStateStorage()->SetFloat(ImGui::GetID("fadeIn"), 0.0f);
    }
    const float fadeIn = styleSmooth(ImGui::GetID("fadeIn"), 1.0f, 8.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, fadeIn);

    // Dim the background so the panel remains easy to read.
    d->AddRectFilled(vp->Pos, ImVec2(vp->Pos.x + screen.x, vp->Pos.y + screen.y), IM_COL32(4, 6, 9, static_cast<int>(190.0f * fadeIn)));

    // Main panel in the center; all dimensions scale with window height, so the same layout fits any resolution.
    const float panelW = std::round(std::min(1240.0f * m, screen.x * 0.94f));
    const float panelH = std::round(std::min(820.0f * m, screen.y * 0.90f));
    const ImVec2 ta(std::round(vp->Pos.x + 0.5f * (screen.x - panelW)), std::round(vp->Pos.y + 0.5f * (screen.y - panelH)));
    const ImVec2 tb(ta.x + panelW, ta.y + panelH);
    stylePanel(d, ta, tb, 0.95f);

    const float margin = std::round(28.0f * m);
    const float innerW = panelW - 2.0f * margin;

    // --- Header: title and hint on the right ---
    const float titleSize = std::round(40.0f * m);
    d->AddText(s.bold, titleSize, ImVec2(ta.x + margin, ta.y + std::round(20.0f * m)), styleColor(s.text), T("progress.progression", "PROGRESSION"));
    const float lineY = ta.y + std::round(20.0f * m) + titleSize * 1.04f;
    d->AddRectFilled(ImVec2(ta.x + margin, lineY), ImVec2(ta.x + margin + 86.0f * m, lineY + std::round(4.0f * m)), styleColor(s.accent));
    const char* hint = data.inCoop ? T("common.coop_warning_short", "CO-OP: THE MATCH KEEPS GOING")
                                     : T("common.esc_closes", "Esc to close");
    const ImVec2 hm = s.regular->CalcTextSizeA(s.fontSize * 0.88f, 10000.0f, 0.0f, hint);
    d->AddText(data.inCoop ? s.bold : s.regular, s.fontSize * 0.88f, ImVec2(tb.x - margin - hm.x, ta.y + std::round(32.0f * m)),
               styleColor(data.inCoop ? s.bad : s.muted), hint);

    const bool hasProgress = data.values && data.progress && data.values->progress.loaded && !data.sandbox;
    const float tabY = lineY + std::round(18.0f * m);
    const float tabH = std::round(42.0f * m);
    const float footerH = std::round(64.0f * m);
    progressTab_ = std::clamp(progressTab_, 0, TAB_COUNT - 1);

    if (hasProgress) {
        // --- Three tab buttons ---
        const float tabGap = std::round(8.0f * m);
        const float tabW = std::floor((innerW - static_cast<float>(TAB_COUNT - 1) * tabGap) / static_cast<float>(TAB_COUNT));
        for (int r = 0; r < TAB_COUNT; ++r) {
            const ImVec2 ra(ta.x + margin + static_cast<float>(r) * (tabW + tabGap), tabY);
            const ImVec2 rb(ra.x + tabW, ra.y + tabH);
            ImGui::SetCursorScreenPos(ra);
            ImGui::PushID(r);
            const bool clicked = ImGui::InvisibleButton("##tab", ImVec2(tabW, tabH));
            const bool active = progressTab_ == r;
            const bool hovered = ImGui::IsItemHovered();
            const float t = styleSmooth(ImGui::GetItemID(), active ? 1.0f : (hovered ? 0.45f : 0.0f));
            const ImVec4 bg = active ? ImVec4(s.surface.x + (s.accent.x - s.surface.x) * 0.18f, s.surface.y + (s.accent.y - s.surface.y) * 0.18f,
                                              s.surface.z + (s.accent.z - s.surface.z) * 0.18f, 0.96f)
                                     : ImVec4(s.surface.x, s.surface.y, s.surface.z, 0.65f + 0.25f * t);
            d->AddRectFilled(ra, rb, styleColor(bg));
            if (t > 0.01f) d->AddRectFilled(ImVec2(ra.x, rb.y - std::round(3.0f * m)), rb, styleColor(s.accent, active ? 1.0f : 0.55f * t));
            const char* tabText = progressTabName(r);
            const ImVec2 tm = s.bold->CalcTextSizeA(s.fontSize * 0.96f, 10000.0f, 0.0f, tabText);
            d->AddText(s.bold, s.fontSize * 0.96f, ImVec2(std::round(ra.x + 0.5f * (tabW - tm.x)), std::round(ra.y + 0.5f * (tabH - tm.y))),
                       styleColor(active ? s.accentLight : (hovered ? s.text : s.muted)), tabText);
            if (clicked) progressTab_ = r;
            ImGui::PopID();
        }

        // --- Tab content: fixed area, nothing scrolls (only the weapon list when there are many weapons) ---
        const ImVec2 ia(ta.x + margin, std::round(tabY + tabH + 14.0f * m));
        const ImVec2 ib(tb.x - margin, std::round(tb.y - footerH - 12.0f * m));
        const Values& values = *data.values;
        const Progress& f = *data.progress;
        if (progressTab_ == 0) drawOverview(d, ia, ib, values, f, data);
        else if (progressTab_ == 1) {
            drawWeapons(d, ia, ib, values, f, progressWeapon_, progressCamoFilter_);
        } else {
            drawStats(d, ia, ib, f);
        }
    } else {
        // Without save data (Sandbox, Co-op with "all unlocked", test run) there is nothing to show.
        const char* sentence = data.sandbox ? T("progress.everything_is_unlocked_in_the", "Everything is unlocked in the Sandbox. Nothing is counted or saved here.")
                                            : T("progress.there_is_no_save_data", "There is no save data in this run.");
        const float g = s.fontSize * 1.1f;
        const ImVec2 sm = s.regular->CalcTextSizeA(g, 10000.0f, 0.0f, sentence);
        d->AddText(s.regular, g, ImVec2(std::round(0.5f * (ta.x + tb.x) - 0.5f * sm.x), std::round(0.5f * (ta.y + tb.y) - 0.5f * sm.y)),
                   styleColor(s.muted), sentence);
    }

    // --- Footer: divider line, short hint, "Back" ---
    const float footerY = tb.y - footerH;
    d->AddLine(ImVec2(ta.x + margin, footerY), ImVec2(tb.x - margin, footerY), styleColor(s.line, 0.8f), std::max(1.0f, m));
    const float buttonY = footerY + std::round(12.0f * m);
    const float buttonH = std::round(40.0f * m);
    if (hasProgress) {
        d->AddText(s.regular, s.fontSize * 0.88f, ImVec2(ta.x + margin, std::round(buttonY + 0.5f * (buttonH - s.fontSize * 0.88f))), styleColor(s.muted),
                   T("progress.xp_and_counters_are_only", "XP and counters are earned in Wave Mode and 1v1 PvP."));
    }
    const float backW = std::round(180.0f * m);
    ImGui::SetCursorScreenPos(ImVec2(tb.x - margin - backW, buttonY));
    if (styleButton(T("common.back", "BACK"), ImVec2(backW, buttonH), true)) result.close = true;

    ImGui::PopStyleVar();
    ImGui::End();
    return result;
}

} // namespace milly
