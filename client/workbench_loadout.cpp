// View 1 of the Workbench: Loadout (always the start page of the Workbench).
// Shows the current choice of every slot; options appear only after a click, in one shared picker.
//   Header:  title, level/XP (or Sandbox), loadout presets
//   Left:    weapons (click = MODIFY, small button = SWAP)
//   Right:   equipment and perks (3 slots each), killstreaks below
//   Footer:  BACK on the left, Shooting Range etc. on the right
#include "client/workbench_internal.h"
#include "client/menu_kit.h"
#include "client/scene_frame.h"
#include "client/menu_nav.h"
#include "core/game.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace milly::workbench {

namespace {

int readKillstreakSlot(const Loadout& loadout, int slot) {
    const int p = std::clamp(slot, 0, KILLSTREAK_SLOTS - 1);
    const KillstreakKind k = loadout.killstreaks[static_cast<std::size_t>(p)];
    return isSelectableKillstreak(k) ? static_cast<int>(k)
                                     : static_cast<int>(DEFAULT_KILLSTREAKS[static_cast<std::size_t>(p)]);
}

void writeKillstreakSlot(Loadout& loadout, int slot, int value) {
    const int p = std::clamp(slot, 0, KILLSTREAK_SLOTS - 1);
    const KillstreakKind k = static_cast<KillstreakKind>(std::clamp(value, 0, KILLSTREAK_COUNT - 1));
    if (isSelectableKillstreak(k)) setKillstreakSlot(loadout, p, k);
}

// Short summary of the attached functional parts of a weapon (e.g. "Holo · Suppressor · 45-Round").
std::string shortPartsList(const Values& values, const Build& build, WeaponClass weaponClass) {
    const std::vector<const AttachmentValues*> parts = partsOf(values, build, weaponClass);
    std::string out;
    int shown = 0;
    int rest = 0;
    for (const AttachmentValues* a : parts) {
        if (isCosmeticSlot(a->slot)) continue;
        if (shown < 3) {
            if (!out.empty()) out += " · ";
            out += Tw(a->name);
            ++shown;
        } else {
            ++rest;
        }
    }
    if (rest > 0) out += " +" + std::to_string(rest);
    if (out.empty()) return T("workbench.no_attachments", "No attachments");
    return out;
}

// Returns true for the 5 v4.0 PvE-only perks that are disabled in 1v1 PvP.
bool isPveOnlyPerk(const std::string& id) {
    return id == "vampire" || id == "war_profiteer" || id == "pack_master" ||
           id == "field_engineer" || id == "hardline";
}

// --- Gear slots: equipment, perks and killstreaks share one card and one picker ----------------------------

// One selectable item in the picker.
struct GearOption {
    std::string coord;  // name of the test click region
    std::string icon;
    std::string name;
    std::string info;   // what it does (also shown on the slot card)
    std::string detail; // extra line in the picker only (cooldown, kills)
    bool unlocked = true;
    bool active = false;
    bool pveOnly = false;
    int unlockLevel = 0;
    std::string newKey; // "NEW" badge key (empty = never)
    std::function<void()> select;
};

struct GearSlot {
    int id = 0; // GEAR_EQUIPMENT / GEAR_PERK / GEAR_KILLSTREAK + index
    std::string coord;
    std::string label; // e.g. "LETHAL"
    std::string key;   // e.g. "[G]"
    std::string empty; // text while nothing is chosen
    bool locked = false;
    std::string lockText;
    std::vector<GearOption> options;

    const GearOption* current() const {
        for (const GearOption& o : options) {
            if (o.active) return &o;
        }
        return nullptr;
    }
};

std::string keyLabel(const WorkbenchData& data, KeyAction action) {
    const int code = data.keys ? (*data.keys)[static_cast<std::size_t>(action)] : defaultKey(action);
    const std::string name = keyShortName(code);
    return "[" + (name.empty() ? std::string("?") : name) + "]";
}

GearSlot lethalSlot(WorkbenchContext& ctx) {
    struct Entry {
        LethalKind kind;
        const char *id, *icon, *nameKey, *nameDef, *infoKey, *infoDef;
    };
    static const Entry ENTRIES[LETHAL_COUNT] = {
        {LethalKind::Frag, "splinter", "grenade_frag", "equipment.frag_grenade", "Frag Grenade",
         "equipment.classic_frag_grenade_with_a", "Classic frag grenade with a strong blast radius."},
        {LethalKind::Molotov, "molotov", "grenade_molotov", "equipment.molotov_cocktail", "Molotov Cocktail",
         "equipment.ignites_a_blazing_fire_zone", "Ignites a blazing fire zone on impact for area damage."},
        {LethalKind::C4, "c4", "grenade_c4", "equipment.c4_explosive_charge", "C4 Explosive Charge",
         "equipment.sticks_to_walls_and_floors", "Sticks to walls and floors - detonates manually on button press."},
        {LethalKind::Claymore, "claymore", "grenade_claymore", "equipment.claymore_mine", "Claymore Mine",
         "equipment.directional_mine_with_laser_trigger", "Directional mine with laser trigger for flank protection."},
        {LethalKind::ThrowingKnife, "throwing_knife", "grenade_throwing_knife", "equipment.throwing_knife_long", "Throwing Knife",
         "equipment.throwing_knife_desc", "Fast, silent lethal blade. 1-hit kills regular enemies and can be retrieved after impact."},
    };
    const bool pvp = ctx.data.pvpMode;
    const LethalKind active = pvp && !Game::isPvpAllowedLethal(ctx.loadout.lethal) ? LethalKind::Frag : ctx.loadout.lethal;
    GearSlot slot;
    slot.id = GEAR_EQUIPMENT;
    slot.coord = "slot_lethal";
    slot.label = T("workbench.lethal", "LETHAL");
    slot.key = keyLabel(ctx.data, KeyAction::Grenade);
    for (const Entry& e : ENTRIES) {
        if (pvp && !Game::isPvpAllowedLethal(e.kind)) continue;
        GearOption o;
        o.coord = std::string("toedlich_") + e.id;
        o.icon = e.icon;
        o.name = T(e.nameKey, e.nameDef);
        o.info = T(e.infoKey, e.infoDef);
        o.unlocked = !ctx.progress || isLethalUnlocked(ctx.values, *ctx.progress, e.kind);
        o.unlockLevel = ctx.values.progress.lethalUnlockLevel[static_cast<std::size_t>(e.kind)];
        o.active = active == e.kind;
        o.select = [&ctx, kind = e.kind] { ctx.loadout.lethal = kind; };
        slot.options.push_back(std::move(o));
    }
    return slot;
}

GearSlot tacticalSlot(WorkbenchContext& ctx) {
    struct Entry {
        TacticalKind kind;
        const char *id, *icon, *nameKey, *nameDef, *infoKey, *infoDef;
    };
    static const Entry ENTRIES[TACTICAL_COUNT] = {
        {TacticalKind::Flash, "flash", "grenade_flash", "equipment.flashbang", "Flashbang",
         "equipment.blinds_and_stuns_enemies_in", "Blinds and stuns enemies in the blast radius."},
        {TacticalKind::Smoke, "smoke", "grenade_smoke", "equipment.smoke_grenade", "Smoke Grenade",
         "equipment.creates_a_dense_smoke_wall", "Creates a dense smoke wall for visual cover."},
        {TacticalKind::Stim, "stim", "tactical_stim", "equipment.stim_shot", "Stim Shot",
         "equipment.heals_instantly_and_grants_a", "Heals instantly and grants a brief speed boost."},
        {TacticalKind::Emp, "emp", "grenade_emp", "equipment.emp_grenade", "EMP Grenade", "equipment.emp_grenade_desc",
         "Electromagnetic pulse that stuns enemies, reveals stealth units, opens shields, and disables turrets & drones."},
        {TacticalKind::Cryo, "cryo", "grenade_cryo", "equipment.cryo_grenade", "Cryo Grenade", "equipment.cryo_grenade_desc",
         "Frost blast that heavily slows enemies and reduces their accuracy and fire rate."},
    };
    const bool pvp = ctx.data.pvpMode;
    const TacticalKind active = ctx.loadout.effectiveTactical();
    GearSlot slot;
    slot.id = GEAR_EQUIPMENT + 1;
    slot.coord = "slot_tactical";
    slot.label = T("workbench.tactical_2", "TACTICAL");
    slot.key = keyLabel(ctx.data, KeyAction::Tactical);
    slot.empty = T("workbench.choose_item", "Choose");
    for (const Entry& e : ENTRIES) {
        if (pvp && !Game::isPvpAllowedTactical(e.kind)) continue;
        GearOption o;
        o.coord = e.id;
        o.icon = e.icon;
        o.name = T(e.nameKey, e.nameDef);
        o.info = T(e.infoKey, e.infoDef);
        o.unlocked = !ctx.progress || isTacticalUnlocked(ctx.values, *ctx.progress, e.kind);
        o.unlockLevel = ctx.values.progress.tacticalUnlockLevel[static_cast<std::size_t>(e.kind)];
        o.active = active == e.kind;
        o.select = [&ctx, kind = e.kind] {
            ctx.loadout.tactical = kind;
            ctx.loadout.smoke = kind == TacticalKind::Smoke;
        };
        slot.options.push_back(std::move(o));
    }
    return slot;
}

GearSlot fieldSlot(WorkbenchContext& ctx) {
    GearSlot slot;
    slot.id = GEAR_EQUIPMENT + 2;
    slot.coord = "slot_field";
    slot.label = T("workbench.field_upgrade", "FIELD UPGRADE");
    slot.key = keyLabel(ctx.data, KeyAction::FieldUpgrade);
    char kill[16], revive[16];
    std::snprintf(kill, sizeof kill, "%.1f", static_cast<double>(ctx.values.field.killBonus));
    std::snprintf(revive, sizeof revive, "%.0f", static_cast<double>(ctx.values.field.reviveBonus));
    for (int i = 0; i < FIELD_COUNT; ++i) {
        const FieldUpgradeInfo fi = fieldUpgradeInfo(static_cast<FieldUpgradeKind>(i));
        GearOption o;
        o.coord = std::string("field_") + fi.id;
        o.icon = fi.icon;
        o.name = T(fi.longKey, fi.longDefault);
        o.info = T(fi.infoKey, fi.infoDefault);
        o.detail = Tf("equipment.cooldown_s_kill_s_revive", "Cooldown: {0} s  (Kill -{1} s · Revive -{2} s)",
                      {std::to_string(std::lround(fieldUpgradeCooldownSec(ctx.values.field, fi.kind))), kill, revive});
        o.unlocked = !ctx.progress || isFieldUpgradeUnlocked(ctx.values, *ctx.progress, fi.kind);
        o.unlockLevel = ctx.values.progress.fieldUnlockLevel[static_cast<std::size_t>(i)];
        o.active = ctx.loadout.field == fi.kind;
        o.select = [&ctx, kind = fi.kind] { ctx.loadout.field = kind; };
        slot.options.push_back(std::move(o));
    }
    return slot;
}

GearSlot perkSlot(WorkbenchContext& ctx, int index) {
    static const char* const NAMES[PERK_SLOTS] = {"TEMPO", "EQUIPMENT", "SURVIVAL"};
    const std::size_t idx = static_cast<std::size_t>(index);
    const bool pvp = ctx.data.pvpMode;
    const std::string& chosen = ctx.loadout.perks[idx];
    GearSlot slot;
    slot.id = GEAR_PERK + index;
    slot.coord = "perk_" + std::to_string(index + 1);
    slot.label = Tw(NAMES[index]);
    slot.empty = T("workbench.choose_perk", "Choose perk");
    slot.locked = ctx.progress && !isPerkSlotUnlocked(ctx.values, *ctx.progress, index);
    if (slot.locked) {
        slot.lockText = Tf("workbench.unlocks_at_level", "Unlocks at Player Level {0}",
                           {std::to_string(ctx.values.progress.perkSlotUnlockLevel[idx])});
    }
    for (const PerkValues& p : ctx.values.perks) {
        if (pvp && !Game::isPvpAllowedPerk(p, ctx.values.pvp)) continue;
        if (!perkFitsSlot(ctx.values, p.id, index)) continue;
        if (p.slot == 0) { // fits everywhere: list it only where it is equipped (default: first slot)
            int place = 0;
            for (int j = 0; j < PERK_SLOTS; ++j) {
                if (ctx.loadout.perks[static_cast<std::size_t>(j)] == p.id) place = j;
            }
            if (place != index) continue;
        }
        GearOption o;
        o.coord = "perkwahl_" + p.id;
        o.icon = "perk_" + p.id;
        o.name = Tw(p.name);
        o.info = Tw(p.description);
        o.active = chosen == p.id;
        if (o.active) o.detail = T("workbench.click_again_to_remove", "Click again to remove");
        o.pveOnly = !pvp && isPveOnlyPerk(p.id);
        o.unlocked = !slot.locked && (!ctx.progress || isPerkUnlocked(ctx.values, *ctx.progress, p.id));
        o.unlockLevel = slot.locked ? ctx.values.progress.perkSlotUnlockLevel[idx] : p.unlockLevel;
        o.newKey = unseenKeyPerk(p.id);
        o.select = [&ctx, idx, id = p.id] {
            std::string& perk = ctx.loadout.perks[idx];
            perk = perk == id ? std::string() : id;
            sanitize(ctx.loadout, ctx.values);
        };
        slot.options.push_back(std::move(o));
    }
    return slot;
}

GearSlot killstreakSlot(WorkbenchContext& ctx, int index) {
    static constexpr std::array<KeyAction, KILLSTREAK_SLOTS> ACTIONS = {KeyAction::Killstreak1, KeyAction::Killstreak2,
                                                                       KeyAction::Killstreak3};
    GearSlot slot;
    slot.id = GEAR_KILLSTREAK + index;
    slot.coord = "killstreak_" + std::to_string(index + 1);
    slot.key = keyLabel(ctx.data, ACTIONS[static_cast<std::size_t>(index)]);
    std::vector<KillstreakKind> kinds;
    for (int k = 0; k < KILLSTREAK_COUNT; ++k) {
        if (isSelectableKillstreak(static_cast<KillstreakKind>(k))) kinds.push_back(static_cast<KillstreakKind>(k));
    }
    std::stable_sort(kinds.begin(), kinds.end(), [&](KillstreakKind a, KillstreakKind b) {
        return killstreakKills(ctx.values.killstreaks, a) < killstreakKills(ctx.values.killstreaks, b);
    });
    const int active = readKillstreakSlot(ctx.loadout, index);
    for (const KillstreakKind kind : kinds) {
        const KillstreakInfo ki = killstreakInfo(kind);
        GearOption o;
        o.coord = std::string("killstreak_wahl_") + killstreakId(kind);
        o.icon = ki.icon;
        o.name = T(ki.nameKey, ki.nameDefault);
        o.info = T(ki.descKey, ki.descDefault);
        o.detail = Tf("workbench.kills", "{0} KILLS", {std::to_string(killstreakKills(ctx.values.killstreaks, kind))});
        o.unlocked = !ctx.progress || isKillstreakUnlocked(ctx.values, *ctx.progress, kind);
        o.unlockLevel = ctx.values.progress.killstreakUnlockLevel[static_cast<std::size_t>(kind)];
        o.active = active == static_cast<int>(kind);
        o.select = [&ctx, index, kind] { writeKillstreakSlot(ctx.loadout, index, static_cast<int>(kind)); };
        if (o.active) slot.label = o.detail;
        slot.options.push_back(std::move(o));
    }
    return slot;
}

// Applies an option and marks the loadout as changed only if something really changed.
void applyOption(WorkbenchContext& ctx, const GearOption& option) {
    const Loadout before = ctx.loadout;
    option.select();
    if (!(ctx.loadout == before)) ctx.result.buildChanged = true;
}

// Shortens text word by word until it fits the box, so no line is ever cut in half.
std::string fitText(ImFont* font, float size, std::string text, float width, float maxHeight) {
    if (font->CalcTextSizeA(size, 10000.0f, width, text.c_str()).y <= maxHeight) return text;
    while (!text.empty()) {
        const std::size_t space = text.find_last_of(' ');
        if (space == std::string::npos) break;
        text.resize(space);
        if (font->CalcTextSizeA(size, 10000.0f, width, (text + " …").c_str()).y <= maxHeight) break;
    }
    return text + " …";
}

// Compact card: shows only the current choice of a slot. Left click opens the picker; right click on
// equipment jumps straight to the next unlocked item.
void drawGearCard(WorkbenchContext& ctx, ImDrawList* dl, const GearSlot& slot, ImVec2 pos, ImVec2 size, bool open, int justClosed) {
    const Style& s = ctx.st;
    const float m = ctx.m;
    const GearOption* current = slot.current();
    ImGui::PushID(4000 + slot.id);
    if (menuSelectable("##gear_slot", pos, size, open)) ctx.openGearSlot = open ? -1 : slot.id;
    const bool hovered = ImGui::IsItemHovered();
    if (justClosed == slot.id) menuFocusLastItem(); // picker closed: highlight returns to its slot
    const bool rightClicked = ImGui::IsItemClicked(ImGuiMouseButton_Right);
    ctx.recordCoord(slot.coord);
    ImGui::PopID();

    const bool equipment = slot.id < GEAR_PERK;
    if (equipment && rightClicked && current) {
        const std::size_t n = slot.options.size();
        const std::size_t at = static_cast<std::size_t>(current - slot.options.data());
        for (std::size_t step = 1; step < n; ++step) {
            const GearOption& next = slot.options[(at + step) % n];
            if (!next.unlocked) continue;
            applyOption(ctx, next);
            break;
        }
    }
    if (equipment && hovered && !open && !menuNavVisible()) ImGui::SetTooltip("%s", T("workbench.right_click_next", "Right-click: next item"));

    const float iconX = pos.x + 44.0f * m;
    const float midY = pos.y + 0.5f * size.y;
    if (slot.locked) menuIconCentered(dl, "lock", iconX, midY, 26.0f * m, styleColor(s.muted, 0.7f));
    else if (current) menuIconCentered(dl, current->icon.c_str(), iconX, midY, 40.0f * m, styleColor(s.text));
    else {
        const float r = 11.0f * m, t = std::max(1.5f, 1.2f * m);
        const ImU32 plus = styleColor(hovered ? s.accentLight : s.muted);
        dl->AddRectFilled(ImVec2(iconX - r, midY - t), ImVec2(iconX + r, midY + t), plus);
        dl->AddRectFilled(ImVec2(iconX - t, midY - r), ImVec2(iconX + t, midY + r), plus);
    }

    const float x = pos.x + 86.0f * m;
    const float width = pos.x + size.x - 14.0f * m - x;
    const float labelSize = menuTextSize(TextRole::Caption);
    const float nameSize = menuTextSize(TextRole::Body);
    const float infoSize = menuTextSize(TextRole::Small);
    const std::string name = current && !slot.locked ? current->name : (slot.locked ? std::string() : slot.empty);
    const float labelH = labelSize + 5.0f * m;
    const float nameH = name.empty() ? 0.0f : nameSize + 5.0f * m;
    const float infoMax = std::min(size.y - 20.0f * m - labelH - nameH, 3.3f * infoSize);
    const std::string info = fitText(s.regular, infoSize, slot.locked ? slot.lockText : (current ? current->info : std::string()), width, infoMax);
    const float infoH = info.empty() ? 0.0f : s.regular->CalcTextSizeA(infoSize, 10000.0f, width, info.c_str()).y;
    float y = std::round(midY - 0.5f * (labelH + nameH + infoH));
    dl->PushClipRect(pos, ImVec2(pos.x + size.x, pos.y + size.y), true);
    dl->AddText(s.bold, labelSize, ImVec2(x, y), styleColor(s.muted), slot.label.c_str());
    if (!slot.key.empty()) {
        const float kx = s.regular->CalcTextSizeA(labelSize, 10000.0f, 0.0f, slot.key.c_str()).x;
        dl->AddText(s.regular, labelSize, ImVec2(pos.x + size.x - 14.0f * m - kx, y), styleColor(s.muted), slot.key.c_str());
    }
    y += labelH;
    if (!name.empty()) dl->AddText(s.bold, nameSize, ImVec2(x, y), styleColor(current ? s.text : (hovered ? s.accentLight : s.muted)), name.c_str());
    y += nameH;
    if (!info.empty()) dl->AddText(s.regular, infoSize, ImVec2(x, y), styleColor(s.muted), info.c_str(), nullptr, width);
    dl->PopClipRect();

    for (const GearOption& o : slot.options) {
        if (o.newKey.empty() || !ctx.isNewEntry(o.newKey)) continue;
        drawNewBadge(dl, pos.x + 8.0f * m, pos.y + 7.0f * m, 0.58f * s.fontSize);
        break;
    }
}

// Selection list for one slot: every option with its full description and unlock level.
void drawGearPicker(WorkbenchContext& ctx, ImDrawList* dl, const GearSlot& slot, ImVec2 a, ImVec2 b, bool justOpened) {
    const Style& s = ctx.st;
    const float m = ctx.m;
    stylePanel(dl, a, b, 0.97f);
    const float pad = std::round(16.0f * m);
    std::string title = slot.label;
    if (slot.id >= GEAR_PERK && slot.id < GEAR_KILLSTREAK) {
        title = std::string(T("workbench.perks_heading", "PERKS")) + " · " + slot.label;
    } else if (slot.id >= GEAR_KILLSTREAK) {
        title = Tf("workbench.choose_killstreak_for_slot", "Choose killstreak for slot {0}", {std::to_string(slot.id - GEAR_KILLSTREAK + 1)});
    }
    dl->AddText(s.bold, menuTextSize(TextRole::Heading), ImVec2(a.x + pad, a.y + 13.0f * m), styleColor(s.text), title.c_str());
    const float closeSize = std::round(32.0f * m);
    ImGui::SetCursorScreenPos(ImVec2(b.x - pad - closeSize, a.y + 9.0f * m));
    if (drawIconButton("##picker_close", "cross", closeSize, T("workbench.close_selection", "Close (Esc)"))) ctx.openGearSlot = -1;
    ctx.recordCoord("auswahl_schliessen");

    ImGui::SetCursorScreenPos(ImVec2(a.x + pad, a.y + 50.0f * m));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, std::round(6.0f * m)));
    ImGui::PushID(slot.id);
    if (ImGui::BeginChild("##picker_list", ImVec2(b.x - a.x - 2.0f * pad, b.y - a.y - 62.0f * m), ImGuiChildFlags_NavFlattened)) {
        ImDrawList* list = ImGui::GetWindowDrawList();
        // Always leave room for the scrollbar so rows keep their width.
        const float rowW = b.x - a.x - 2.0f * pad - ImGui::GetStyle().ScrollbarSize - 6.0f * m;
        const float nameSize = menuTextSize(TextRole::Body), infoSize = menuTextSize(TextRole::Small);
        const float detailSize = menuTextSize(TextRole::Caption);
        for (const GearOption& o : slot.options) {
            const float textX = 56.0f * m, textW = rowW - textX - 14.0f * m;
            const float infoH = s.regular->CalcTextSizeA(infoSize, 10000.0f, textW, o.info.c_str()).y;
            const float rowH = std::round(20.0f * m + nameSize + 3.0f * m + infoH + (o.detail.empty() ? 0.0f : detailSize + 4.0f * m));
            const ImVec2 p = ImGui::GetCursorScreenPos();
            ImGui::PushID(o.coord.c_str());
            const bool clicked = menuSelectable("##option", p, ImVec2(rowW, rowH), o.active);
            ImGui::PopID();
            if (justOpened && (o.active || (!slot.current() && &o == &slot.options.front()))) menuFocusLastItem();
            const bool hovered = ImGui::IsItemHovered();
            ctx.recordCoord(o.coord);
            if (hovered && !o.newKey.empty()) ctx.markSeen(o.newKey);
            if (clicked && o.unlocked) {
                applyOption(ctx, o);
                ctx.openGearSlot = -1;
            }

            const float alpha = o.unlocked ? 1.0f : 0.5f;
            menuIconCentered(list, o.icon.c_str(), p.x + 28.0f * m, p.y + 0.5f * rowH, 28.0f * m, styleColor(o.active ? s.accentLight : s.text, alpha));
            float y = p.y + 10.0f * m;
            list->AddText(s.bold, nameSize, ImVec2(p.x + textX, y), styleColor(o.active ? s.accentLight : s.text, alpha), o.name.c_str());

            // Right side of the title line: lock and level, check mark, "NO 1V1", "NEW".
            float rx = p.x + rowW - 12.0f * m;
            const float tagSize = menuTextSize(TextRole::Caption);
            if (!o.unlocked) {
                const std::string level = "LV " + std::to_string(o.unlockLevel);
                rx -= s.bold->CalcTextSizeA(tagSize, 10000.0f, 0.0f, level.c_str()).x;
                list->AddText(s.bold, tagSize, ImVec2(rx, y + 2.0f * m), styleColor(s.accentLight), level.c_str());
                rx -= 20.0f * m;
                menuIconAt(list, "lock", rx, y + 1.0f * m, 15.0f * m, styleColor(s.accentLight));
                rx -= 10.0f * m;
            } else if (o.active) {
                rx -= 18.0f * m;
                menuIconAt(list, "check", rx, y, 18.0f * m, styleColor(s.accentLight));
                rx -= 10.0f * m;
            }
            if (o.pveOnly) {
                const char* tag = T("workbench.pve_only_badge", "NO 1V1");
                rx -= s.bold->CalcTextSizeA(tagSize, 10000.0f, 0.0f, tag).x;
                list->AddText(s.bold, tagSize, ImVec2(rx, y + 2.0f * m), styleColor(s.bad), tag);
                rx -= 10.0f * m;
            }
            if (!o.newKey.empty() && ctx.isNewEntry(o.newKey)) {
                const float badgeH = 0.58f * s.fontSize;
                drawNewBadge(list, rx - newBadgeWidth(badgeH), y + 2.0f * m, badgeH);
            }
            y += nameSize + 3.0f * m;
            list->AddText(s.regular, infoSize, ImVec2(p.x + textX, y), styleColor(s.muted, alpha), o.info.c_str(), nullptr, textW);
            if (!o.detail.empty()) {
                list->AddText(s.regular, detailSize, ImVec2(p.x + textX, y + infoH + 4.0f * m), styleColor(s.accentLight, 0.85f * alpha), o.detail.c_str());
            }
        }
    }
    ImGui::EndChild();
    ImGui::PopID();
    ImGui::PopStyleVar();
}

// --- Weapons ----------------------------------------------------------------------------------------------

void openWeaponPage(WorkbenchContext& ctx, WeaponClass weapon, WorkbenchPage page) {
    ctx.weapon = weapon;
    ctx.view.yaw = 0.0f;
    ctx.view.tilt = 0.0f;
    ctx.view.zoom = 1.0f;
    ctx.page = page;
    ctx.popoverOpen = false;
    ctx.openGearSlot = -1;
}

// The whole card opens MODIFY; SWAP is a small button in the corner. A special weapon without the Gunsmith
// perk only names its condition, and a click leads to that perk.
void drawWeaponCard(WorkbenchContext& ctx, ImDrawList* dl, ImVec2 pos, ImVec2 size, int slot, const char* title,
                    WeaponClass weapon, bool needsGunsmith) {
    const Style& s = ctx.st;
    const float m = ctx.m;
    const float pad = std::round(16.0f * m);
    const ImVec2 end(pos.x + size.x, pos.y + size.y);
    ImGui::PushID(2000 + slot);
    ImGui::SetNextItemAllowOverlap();
    const bool clicked = menuSelectable("##weapon", pos, size, false);
    const bool hovered = ImGui::IsItemHovered();
    ctx.recordCoord(slot == 0 ? "primaer_umbauen" : (slot == 1 ? "pistole_umbauen" : "spezial_umbauen"));
    if (clicked && !needsGunsmith) openWeaponPage(ctx, weapon, WorkbenchPage::Modify);
    if (clicked && needsGunsmith && (!ctx.data.pvpMode || Game::isPvpAllowedPerkSlot(ctx.values, 1))) ctx.openGearSlot = GEAR_PERK + 1;

    const float alpha = needsGunsmith ? 0.45f : 1.0f;
    const float labelSize = menuTextSize(TextRole::Caption);
    std::string label = title;
    if (slot != 2) label += std::string(" · ") + categoryShortText(weaponCategory(weapon)); // "SPECIAL · SPECIAL" says nothing
    dl->PushClipRect(pos, end, true);
    dl->AddText(s.bold, labelSize, ImVec2(pos.x + pad, pos.y + 13.0f * m), styleColor(s.muted), label.c_str());
    if (!needsGunsmith) {
        const char* modify = T("workbench.modify", "MODIFY");
        const float w = s.bold->CalcTextSizeA(labelSize, 10000.0f, 0.0f, modify).x;
        const ImU32 color = styleColor(hovered ? s.accentLight : s.muted);
        menuIconAt(dl, "slot_conversion", end.x - pad - w - 21.0f * m, pos.y + 13.0f * m, 15.0f * m, color);
        dl->AddText(s.bold, labelSize, ImVec2(end.x - pad - w, pos.y + 13.0f * m), color, modify);
    }

    const float nameSize = menuTextSize(slot == 0 ? TextRole::Heading : TextRole::Body);
    const float subSize = menuTextSize(TextRole::Small);
    const float textY = end.y - pad - subSize - 5.0f * m - nameSize;
    const char* icon = weaponIconName(weapon);
    const float top = pos.y + 38.0f * m, room = textY - 12.0f * m - top;
    const float iconH = std::min(room, (size.x - 4.0f * pad) / std::max(icons().aspectRatio(icon), 0.1f));
    const ImVec2 mid(pos.x + 0.5f * size.x, top + 0.5f * room);
    menuIconCentered(dl, icon, mid.x, mid.y, std::min(iconH, 150.0f * m), styleColor(s.text, needsGunsmith ? 0.25f : 0.95f));
    if (needsGunsmith) menuIconCentered(dl, "lock", mid.x, mid.y, 26.0f * m, styleColor(s.accent));

    const float swapW = std::round(92.0f * m), swapH = std::round(34.0f * m);
    const float textW = needsGunsmith ? size.x - 2.0f * pad : size.x - 3.0f * pad - swapW;
    std::string name = Tw(ctx.values.baseWeapon(weapon).name);
    if (!needsGunsmith && ctx.progress && ctx.values.progress.loaded) {
        name += " · LV " + std::to_string(weaponLevel(ctx.values.progress, ctx.progress->weapon(weapon).xp).level);
    }
    const std::string sub = fitText(s.regular, subSize,
                                    needsGunsmith ? std::string(T("workbench.needs_gunsmith", "Needs the Gunsmith perk"))
                                                  : shortPartsList(ctx.values, ctx.loadout.buildOf(weapon), weapon),
                                    textW, 1.3f * subSize);
    dl->AddText(s.bold, nameSize, ImVec2(pos.x + pad, textY), styleColor(s.text, alpha), name.c_str());
    dl->AddText(s.regular, subSize, ImVec2(pos.x + pad, textY + nameSize + 5.0f * m),
                styleColor(needsGunsmith ? s.accentLight : s.muted), sub.c_str());
    if (!needsGunsmith && hasNewPartsForWeapon(ctx, weapon)) {
        const float w = s.bold->CalcTextSizeA(nameSize, 10000.0f, 0.0f, name.c_str()).x;
        drawNewBadge(dl, pos.x + pad + w + 8.0f * m, textY + 3.0f * m, 0.62f * s.fontSize);
    }
    dl->PopClipRect();

    if (!needsGunsmith) {
        ImGui::SetCursorScreenPos(ImVec2(end.x - pad - swapW, end.y - pad - swapH));
        if (styleButton(T("workbench.swap", "SWAP"), ImVec2(swapW, swapH))) {
            ctx.switcherSlot = slot;
            ctx.switcherSelectedWeapon = static_cast<int>(weapon);
            ctx.switcherCategory = static_cast<int>(weaponCategory(weapon));
            openWeaponPage(ctx, weapon, WorkbenchPage::WeaponSwitcher);
        }
        ctx.recordCoord(slot == 0 ? "primaer_wechseln" : (slot == 1 ? "sekundaer_wechseln" : "spezial_wechseln"));
    }
    ImGui::PopID();
}

// Footer: "Back" at the bottom left, other destinations at the bottom right.
void drawLoadoutFooter(WorkbenchContext& ctx, float left, float right, float y) {
    const float m = ctx.m;
    if (menuBackButton(ImVec2(left, y))) ctx.result.close = true;
    ctx.recordCoord("weiter");
    float x = right;
    auto button = [&](const char* text, float width, const char* coord) {
        x -= std::round(width * m);
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        const bool clicked = styleButton(text, ImVec2(std::round(width * m), std::round(MENU_BUTTON_HEIGHT * m)));
        ctx.recordCoord(coord);
        x -= std::round(10.0f * m);
        return clicked;
    };
    if (ctx.data.testButton) {
        if (button(T("workbench.test_at_shooting_range", "Test at Shooting Range"), 240.0f, "schiessstand_testen")) ctx.result.rangeTest = true;
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s", T("workbench.apply_this_build_to_the", "Apply this build to the Shooting Range.\nEsc or B brings you right back here."));
        }
    } else if (!ctx.data.fromMainMenu) {
        if (!ctx.data.inWaveMode && button(T("workbench.wave_mode", "Wave Mode"), 170.0f, "zum_wellen_modus")) ctx.result.waves = true;
        if (!ctx.data.inRange) {
            if (button(T("workbench.shooting_range", "Shooting Range"), 170.0f, "zum_schiessstand")) ctx.result.range = true;
        } else if (button(T("workbench.test_map", "Test Map"), 170.0f, "zur_testmap")) {
            ctx.result.testmap = true;
        }
    }
}

// Loadout tab: tinted when selected, like tabs and segments in the other menus.
bool drawPresetTab(const char* text, ImVec2 size, bool active) {
    const Style& s = style();
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const bool clicked = menuSelectable("##loadout_tab", a, size, active);
    const float g = menuTextSize(TextRole::Small);
    const ImVec2 ts = s.bold->CalcTextSizeA(g, 10000.0f, 0.0f, text);
    ImGui::GetWindowDrawList()->AddText(s.bold, g, ImVec2(std::round(a.x + 0.5f * (size.x - ts.x)), std::round(a.y + 0.5f * (size.y - ts.y))),
                                        styleColor(active ? s.accentLight : s.text), text);
    return clicked;
}

void drawLoadoutHeaderRow2(WorkbenchContext& ctx, ImDrawList* dl, float marginX, float subY, float subH) {
    const Style& s = ctx.st;
    const float m = ctx.m;
    const float x = marginX;
    const float lvBereichB = std::round(280.0f * m);
    if (ctx.data.sandbox) {
        const float badgeH = std::round(30.0f * m);
        const float badgeY = subY + 0.5f * (subH - badgeH);
        const char* skTxt = T("workbench.sandbox", "Sandbox");
        const float iconH = std::round(18.0f * m);
        const ImVec2 ts = fontBold()->CalcTextSizeA(0.92f * s.fontSize, 10000.0f, 0.0f, skTxt);
        const float badgeB = icons().width("menu_sandbox", iconH) + ts.x + 28.0f * m;
        dl->AddRectFilled(ImVec2(x, badgeY), ImVec2(x + badgeB, badgeY + badgeH), IM_COL32(48, 38, 18, 225), 6.0f * m);
        dl->AddRect(ImVec2(x, badgeY), ImVec2(x + badgeB, badgeY + badgeH), styleColor(s.accent, 0.85f), 6.0f * m);
        menuIconAt(dl, "menu_sandbox", x + 10.0f * m, badgeY + 0.5f * (badgeH - iconH), iconH, styleColor(s.accent));
        dl->AddText(fontBold(), 0.92f * s.fontSize,
                    ImVec2(x + 18.0f * m + icons().width("menu_sandbox", iconH), badgeY + 0.5f * (badgeH - ts.y)),
                    styleColor(s.accentLight), skTxt);
        ImGui::SetCursorScreenPos(ImVec2(x, badgeY));
        ImGui::Dummy(ImVec2(badgeB, badgeH));
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s", T("workbench.everything_unlocked_nothing_is_saved", "Everything unlocked, nothing is saved."));
        }
    } else if (ctx.progress && ctx.values.progress.loaded) {
        const LevelInfo sl = playerLevel(ctx.values.progress, ctx.progress->playerXp);
        const std::string lvStr = "LV " + std::to_string(sl.level);
        const float lvG = 0.98f * s.fontSize;
        const ImVec2 lvGr = fontBold()->CalcTextSizeA(lvG, 10000.0f, 0.0f, lvStr.c_str());
        dl->AddText(fontBold(), lvG, ImVec2(x, subY + 0.5f * (subH - lvGr.y)), BRIGHT_COL, lvStr.c_str());

        const float xpG = 0.84f * s.fontSize;
        const ImVec2 xpGr = fontBold()->CalcTextSizeA(xpG, 10000.0f, 0.0f, "XP");
        const float barX = x + lvGr.x + 12.0f * m;
        const float barB = std::max(80.0f * m, lvBereichB - lvGr.x - xpGr.x - 36.0f * m);
        const float barH = std::round(8.0f * m);
        drawXpBar(dl, ImVec2(barX, subY + 0.5f * (subH - barH)), barB, barH, levelRatio(sl));
        dl->AddText(fontBold(), xpG, ImVec2(barX + barB + 10.0f * m, subY + 0.5f * (subH - xpGr.y)),
                    styleColor(s.accentLight), "XP");

        ImGui::SetCursorScreenPos(ImVec2(x, subY));
        ImGui::Dummy(ImVec2(lvBereichB, subH));
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s\n%s",
                              Tf("common.player_level_n", "Player Level {0}", {std::to_string(sl.level)}).c_str(),
                              levelText(sl).c_str());
        }
    } else {
        const char* pausiert = T("workbench.the_game_is_paused", "The game is paused.");
        dl->AddText(fontRegular(), 0.90f * s.fontSize, ImVec2(x, subY + 0.5f * (subH - ctx.lineHeight)), MUTED_COL, pausiert);
    }

    // Dynamic loadout preset tabs (starts with 1 slot, "+" up to LOADOUT_PRESET_SLOTS = 5; auto-saves on every change)
    const int anzahl = std::clamp(loadoutSlotCount(ctx.store), 1, LOADOUT_PRESET_SLOTS);
    ctx.activeLoadoutTab = std::clamp(ctx.activeLoadoutTab, 0, anzahl - 1);
    float tx = marginX + lvBereichB + std::round(16.0f * m);
    const float tabB = std::round(126.0f * m);
    const float tabGap = std::round(8.0f * m);
    for (int i = 0; i < anzahl; ++i) {
        const std::size_t idx = static_cast<std::size_t>(i);
        const bool aktiv = ctx.activeLoadoutTab == i;
        const std::string tabLabel = Tf("workbench.loadout_2", "LOADOUT {0}", {std::to_string(i + 1)});
        ImGui::SetCursorScreenPos(ImVec2(tx, subY));
        ImGui::PushID(3100 + i);
        if (drawPresetTab(tabLabel.c_str(), ImVec2(tabB, subH), aktiv)) {
            if (i != ctx.activeLoadoutTab) {
                const std::size_t altIdx = static_cast<std::size_t>(std::clamp(ctx.activeLoadoutTab, 0, anzahl - 1));
                ctx.store.slots[altIdx] = ctx.loadout;
                ctx.store.occupied[altIdx] = true;
                ctx.activeLoadoutTab = i;
                ctx.store.activeSlot = i;
                ctx.deleteArmed = -1;
                ctx.loadout = effectiveLoadout(ctx.store.slots[idx], ctx.values, ctx.progress);
                ctx.store.slots[idx] = ctx.loadout;
                ctx.store.current = ctx.loadout;
                ctx.weapon = ctx.loadout.primary;
                ctx.result.buildChanged = true;
                ctx.result.storeChanged = true;
            }
        }
        ImGui::PopID();
        ctx.recordCoord("laden_" + std::to_string(i + 1));
        if (ImGui::IsItemHovered()) {
            const Loadout& l = (i == ctx.activeLoadoutTab) ? ctx.loadout : ctx.store.slots[idx];
            std::string tip = Tf("workbench.slot_parts_parts", "Slot {0}: {1} ({2} parts), {3} ({4} parts)",
                                 {std::to_string(i + 1), Tw(ctx.values.baseWeapon(l.primary).name),
                                  std::to_string(static_cast<int>(partsOf(ctx.values, l.buildOf(l.primary), l.primary).size())),
                                  Tw(ctx.values.baseWeapon(l.secondary).name),
                                  std::to_string(static_cast<int>(partsOf(ctx.values, l.buildOf(l.secondary), l.secondary).size()))});
            if (weaponSlotCount(l, ctx.values) >= 3) {
                tip += ", " + Tw(ctx.values.baseWeapon(l.special).name) + " (" +
                       std::to_string(static_cast<int>(partsOf(ctx.values, l.buildOf(l.special), l.special).size())) + " parts)";
            }
            ImGui::SetTooltip("%s", tip.c_str());
        }
        tx += tabB + tabGap;
    }

    // "+" button for a new loadout (up to LOADOUT_PRESET_SLOTS = 5)
    if (anzahl < LOADOUT_PRESET_SLOTS) {
        const ImVec2 pa(tx, subY);
        const ImVec2 pb(tx + subH, subY + subH);
        ImGui::SetCursorScreenPos(pa);
        const bool plusKlick = menuHotspot("##loadout_hinzufuegen", ImVec2(subH, subH));
        const bool plusUeber = ImGui::IsItemHovered();
        const float rundPlus = std::round(6.0f * m);
        dl->AddRectFilled(pa, pb, IM_COL32(24, 30, 39, 210), rundPlus);
        dl->AddRect(pa, pb, plusUeber ? styleColor(s.accent, 0.95f) : CARD_BORDER, rundPlus);
        const float pmx = std::round(pa.x + 0.5f * subH);
        const float pmy = std::round(pa.y + 0.5f * subH);
        const float parm = std::round(0.22f * subH);
        const float pdicke = std::max(2.0f, std::round(2.4f * m));
        const ImU32 pFarbe = styleColor(plusUeber ? s.accentLight : s.text);
        dl->AddRectFilled(ImVec2(pmx - parm, pmy - 0.5f * pdicke), ImVec2(pmx + parm, pmy + 0.5f * pdicke), pFarbe, 1.0f);
        dl->AddRectFilled(ImVec2(pmx - 0.5f * pdicke, pmy - parm), ImVec2(pmx + 0.5f * pdicke, pmy + parm), pFarbe, 1.0f);
        if (plusUeber) {
            ImGui::SetTooltip("%s", Tf("workbench.add_new_loadout", "Add new loadout ({0}/{1})",
                                       {std::to_string(anzahl), std::to_string(LOADOUT_PRESET_SLOTS)})
                                        .c_str());
        }
        ctx.recordCoord("loadout_hinzufuegen");
        if (plusKlick) {
            const std::size_t altIdx = static_cast<std::size_t>(std::clamp(ctx.activeLoadoutTab, 0, anzahl - 1));
            ctx.store.slots[altIdx] = ctx.loadout;
            ctx.store.occupied[altIdx] = true;
            const int neuIdx = addLoadoutSlot(ctx.store, Loadout{});
            if (neuIdx >= 0) {
                const std::size_t nIdx = static_cast<std::size_t>(neuIdx);
                ctx.activeLoadoutTab = neuIdx;
                ctx.deleteArmed = -1;
                ctx.loadout = effectiveLoadout(ctx.store.slots[nIdx], ctx.values, ctx.progress);
                ctx.store.slots[nIdx] = ctx.loadout;
                ctx.store.current = ctx.loadout;
                ctx.weapon = ctx.loadout.primary;
                ctx.result.buildChanged = true;
                ctx.result.storeChanged = true;
                ctx.result.storeAdded = true;
            }
        }
        tx += subH + tabGap;
    }

    // Two-step delete only shown while at least 2 loadouts exist (the last one is always kept).
    if (anzahl > 1) {
        const bool scharf = ctx.deleteArmed == ctx.activeLoadoutTab &&
                            ImGui::GetTime() - ctx.deleteArmedSince < 3.0;
        ImGui::SetCursorScreenPos(ImVec2(tx, subY));
        if (drawIconButton("##loadout_loeschen", "clear", subH,
                           scharf ? T("workbench.click_again_this_loadout_will", "Click again: this loadout will be deleted")
                                  : T("workbench.delete_this_loadout", "Delete this loadout"),
                           true, scharf)) {
            if (scharf) {
                if (deleteLoadoutSlot(ctx.store, ctx.activeLoadoutTab)) {
                    ctx.activeLoadoutTab = ctx.store.activeSlot;
                    const std::size_t neuAkt = static_cast<std::size_t>(ctx.activeLoadoutTab);
                    ctx.loadout = effectiveLoadout(ctx.store.slots[neuAkt], ctx.values, ctx.progress);
                    ctx.store.slots[neuAkt] = ctx.loadout;
                    ctx.store.current = ctx.loadout;
                    ctx.weapon = ctx.loadout.primary;
                    ctx.result.buildChanged = true;
                    ctx.result.storeChanged = true;
                    ctx.result.storeDeleted = true;
                }
                ctx.deleteArmed = -1;
            } else {
                ctx.deleteArmed = ctx.activeLoadoutTab;
                ctx.deleteArmedSince = ImGui::GetTime();
            }
        } else if (scharf && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsItemHovered()) {
            ctx.deleteArmed = -1;
        }
        ctx.recordCoord("loeschen_" + std::to_string(ctx.activeLoadoutTab + 1));
    } else {
        ctx.deleteArmed = -1;
    }
}

// Weapons on the left, gear on the right. The picker covers the gear column NEXT to the clicked slot, so the
// slot itself and all weapons stay visible and nothing moves.
void drawLoadoutGrid(WorkbenchContext& ctx, ImDrawList* dl, float left, float right, float top, float bottom) {
    const Style& s = ctx.st;
    const float m = ctx.m;
    const bool pvp = ctx.data.pvpMode;
    std::vector<GearSlot> equipment, perks, streaks;
    equipment.push_back(lethalSlot(ctx));
    equipment.push_back(tacticalSlot(ctx));
    if (!pvp || ctx.values.pvp.fieldEnabled) equipment.push_back(fieldSlot(ctx));
    for (int i = 0; i < PERK_SLOTS; ++i) {
        if (!pvp || Game::isPvpAllowedPerkSlot(ctx.values, i)) perks.push_back(perkSlot(ctx, i));
    }
    if (!pvp || ctx.values.pvp.killstreaksEnabled) {
        for (int i = 0; i < KILLSTREAK_SLOTS; ++i) streaks.push_back(killstreakSlot(ctx, i));
    }

    const float gap = std::round(10.0f * m), groupGap = std::round(18.0f * m), headH = std::round(28.0f * m);
    const float rows = static_cast<float>(std::max(equipment.size(), perks.size()));
    const float streakRows = streaks.empty() ? 0.0f : 1.0f;
    const float fixed = headH + (rows - 1.0f) * gap + streakRows * (headH + groupGap);
    const float cardH = std::floor(std::min(185.0f * m, (bottom - top - fixed) / (rows + streakRows)));
    const float upperH = headH + rows * cardH + (rows - 1.0f) * gap;
    const float totalH = fixed + (rows + streakRows) * cardH;

    // --- Weapons ---
    const float weaponsW = std::floor((right - left - groupGap) * 0.42f);
    auto heading = [&](float x, float y, const char* text) {
        dl->AddText(s.bold, menuTextSize(TextRole::Small), ImVec2(x, y), styleColor(s.accent), text);
    };
    auto shown = [&](WeaponClass w, WeaponClass fallback) { return pvp && !Game::isPvpAllowedWeapon(w) ? fallback : w; };
    heading(left, top, T("workbench.weapons_heading", "WEAPONS"));
    const float cardsTop = top + headH;
    const float primaryH = std::floor((totalH - headH - gap) * 0.58f);
    const float lowerY = cardsTop + primaryH + gap, lowerH = top + totalH - lowerY;
    const float halfW = std::floor(0.5f * (weaponsW - gap));
    // Slots clicked in this frame open in the next one, so the layout below stays consistent.
    const int open = ctx.openGearSlot;
    const int previous = ctx.data.displayOnly ? open : menuPrevious("loadout_picker", open);
    const int justClosed = open < 0 ? previous : -1;
    drawWeaponCard(ctx, dl, ImVec2(left, cardsTop), ImVec2(weaponsW, primaryH), 0, T("workbench.slot_primary", "PRIMARY"),
                   shown(ctx.loadout.primary, WeaponClass::AssaultRifle), false);
    drawWeaponCard(ctx, dl, ImVec2(left, lowerY), ImVec2(halfW, lowerH), 1, T("workbench.slot_secondary", "SECONDARY"),
                   shown(ctx.loadout.secondary, WeaponClass::Pistol), false);
    drawWeaponCard(ctx, dl, ImVec2(left + halfW + gap, lowerY), ImVec2(weaponsW - halfW - gap, lowerH), 2, T("workbench.slot_special", "SPECIAL"),
                   shown(ctx.loadout.special, WeaponClass::Crossbow), weaponSlotCount(ctx.loadout, ctx.values) < 3);

    // --- Gear ---
    const float gearX = left + weaponsW + groupGap;
    const float colW = std::floor(0.5f * (right - gearX - groupGap));
    const float colX[2] = {gearX, gearX + colW + groupGap};
    const GearSlot* openSlot = nullptr;
    for (const std::vector<GearSlot>* group : {&equipment, &perks, &streaks}) {
        for (const GearSlot& slot : *group) {
            if (slot.id == open) openSlot = &slot;
        }
    }
    if (open >= 0 && !openSlot) ctx.openGearSlot = -1; // slot does not exist here (1v1 PvP)
    const int covered = !openSlot ? -1 : (openSlot->id >= GEAR_PERK && openSlot->id < GEAR_KILLSTREAK ? 0 : 1);

    const std::vector<GearSlot>* columns[2] = {&equipment, &perks};
    const char* titles[2] = {T("workbench.equipment_heading", "EQUIPMENT"), T("workbench.perks_heading", "PERKS")};
    for (int c = 0; c < 2; ++c) {
        if (c == covered || columns[c]->empty()) continue;
        heading(colX[c], top, titles[c]);
        float y = cardsTop;
        for (const GearSlot& slot : *columns[c]) {
            drawGearCard(ctx, dl, slot, ImVec2(colX[c], y), ImVec2(colW, cardH), slot.id == open, justClosed);
            y += cardH + gap;
        }
    }
    if (!streaks.empty()) {
        const float y = top + upperH + groupGap;
        heading(gearX, y, T("workbench.killstreaks_heading", "KILLSTREAKS"));
        const float w = std::floor((right - gearX - 2.0f * gap) / 3.0f);
        for (std::size_t i = 0; i < streaks.size(); ++i) {
            drawGearCard(ctx, dl, streaks[i], ImVec2(gearX + static_cast<float>(i) * (w + gap), y + headH), ImVec2(w, cardH), streaks[i].id == open, justClosed);
        }
    }
    if (openSlot) {
        drawGearPicker(ctx, dl, *openSlot, ImVec2(colX[covered], top), ImVec2(colX[covered] + colW, top + upperH), previous != open);
        // A click on empty space closes the picker.
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        const bool inside = mouse.x >= colX[covered] && mouse.x <= colX[covered] + colW && mouse.y >= top && mouse.y <= top + upperH;
        if (!ctx.data.displayOnly && !inside && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsAnyItemHovered()) {
            ctx.openGearSlot = -1;
        }
    }
}

} // namespace

void drawWorkbenchLoadout(WorkbenchContext& ctx) {
    const Style& s = ctx.st;
    const float m = ctx.m;
    const float W = ctx.windowSize.x;
    const float H = ctx.windowSize.y;

    // Fullscreen dashboard window over the softly darkened 3D workshop.
    // NoBringToFrontOnFocus prevents clicking on dashboard cards from raising it above floating pickers.
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(W, H));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoTitleBar |
                                   ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                                   ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoBringToFrontOnFocus;
    if (!ImGui::Begin("##werkbank_loadout_dashboard", nullptr, flags)) {
        ImGui::End();
        ImGui::PopStyleVar(2);
        return;
    }

    ImDrawList* dl = ImGui::GetWindowDrawList();
    // Soft dark vignette over the tactical table: the full loadout remains visible underneath, the Bento grid crisp and readable.
    dl->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(W, H),
                                IM_COL32(6, 10, 15, 148), IM_COL32(6, 10, 15, 148),
                                IM_COL32(6, 9, 14, 170), IM_COL32(6, 9, 14, 170));

    const float marginX = std::round(32.0f * m);
    const float topMargin = std::round(22.0f * m);
    const float bottomMargin = std::round(22.0f * m);

    // 1. Header: title, level/XP and loadout presets
    const float titleSize = menuTextSize(TextRole::Title);
    const float titleH = std::round(44.0f * m);
    const char* titleTxt = T("workbench.workbench_loadout", "WORKBENCH · LOADOUT");
    menuTitle(dl, ImVec2(marginX, topMargin), titleSize, titleTxt);
    if (ctx.data.pvpMode) {
        const ImVec2 titleGr = fontBold()->CalcTextSizeA(titleSize, 10000.0f, 0.0f, titleTxt);
        const char* pvpTag = T("pvp.workbench_badge", "1V1 PVP LOADOUT");
        const float tagG = 0.78f * s.fontSize;
        const ImVec2 tagGr = fontBold()->CalcTextSizeA(tagG, 10000.0f, 0.0f, pvpTag);
        const float tagH = std::round(28.0f * m);
        const float tagW = tagGr.x + std::round(22.0f * m);
        const ImVec2 ta(marginX + titleGr.x + std::round(16.0f * m), topMargin + std::round(0.5f * (titleGr.y - tagH)));
        const ImVec2 tb(ta.x + tagW, ta.y + tagH);
        dl->AddRectFilled(ta, tb, IM_COL32(20, 44, 68, 232), 6.0f * m);
        dl->AddRect(ta, tb, IM_COL32(56, 152, 232, 230), 6.0f * m, 0, 1.3f);
        dl->AddText(fontBold(), tagG, ImVec2(std::round(ta.x + 11.0f * m), std::round(ta.y + 0.5f * (tagH - tagGr.y))),
                    IM_COL32(165, 222, 255, 255), pvpTag);
        ImGui::SetCursorScreenPos(ta);
        ImGui::Dummy(ImVec2(tagW, tagH));
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s", T("pvp.workbench_badge_tip",
                                      "Only weapons, attachments, equipment, and perks active in 1v1 PvP are shown."));
        }
    }
    const float subY = topMargin + titleH + std::round(12.0f * m);
    const float subH = std::round(38.0f * m);
    drawLoadoutHeaderRow2(ctx, dl, marginX, subY, subH);

    // 2. Slots, 3. footer
    const float footerY = H - bottomMargin - std::round(MENU_BUTTON_HEIGHT * m);
    drawLoadoutGrid(ctx, dl, marginX, W - marginX, subY + subH + std::round(18.0f * m), footerY - std::round(16.0f * m));
    drawLoadoutFooter(ctx, marginX, W - marginX, footerY);

    ImGui::End();
    ImGui::PopStyleVar(2);
}

} // namespace milly::workbench
