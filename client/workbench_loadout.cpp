// View 1 of the Workbench: Loadout Main Menu (always the start page of the Workbench).
// Bento dashboard over the darkened 3D workshop:
//   Header:   WORKBENCH · LOADOUT, Level/XP (or Sandbox), 5 Loadout Presets, Shooting Range, BACK [ESC]
//   Column 1: Weapons (Primary, Secondary, Special with Gunsmith badge/hint)
//   Column 2: Equipment (Lethal [G], Tactical [Q], Field Equipment [C])
//   Column 3: Perks (3 slots: Tempo, Equipment, Survival with direct 1-line effect & click-switch)
//   Bottom:   Killstreaks (3 real loadout slots with their actual key, default [5]/[6]/[7], expandable via pool picker)
#include "client/workbench_internal.h"
#include "client/scene_frame.h"
#include "core/game.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace milly::workbench {

namespace {

// Baseline 2026-11-29: Display data for all 8 killstreaks comes from killstreakInfo (core/values.cpp).
struct KsDisplay {
    const char* symbol = "";
    const char* title = "";
    const char* info = "";
};

KsDisplay ksDisplay(int ksId) {
    const KillstreakInfo ki = killstreakInfo(static_cast<KillstreakKind>(std::clamp(ksId, 0, KILLSTREAK_COUNT - 1)));
    return {ki.icon, T(ki.nameKey, ki.nameDefault), T(ki.descKey, ki.descDefault)};
}

int readKillstreakSlot(const Loadout& loadout, int slot) {
    const int p = std::clamp(slot, 0, KILLSTREAK_SLOTS - 1);
    return std::clamp(static_cast<int>(loadout.killstreaks[static_cast<std::size_t>(p)]), 0, KILLSTREAK_COUNT - 1);
}

// The key that actually triggers this killstreak slot in-game, e.g. "[5]" (bugfix 2026-11-29: previously
// hardcoded [4]/[5]/[6], even though [4] has equipped the knife since v10 and slots default to 5/6/7).
std::string killstreakKey(const WorkbenchData& data, int slot) {
    static constexpr std::array<KeyAction, KILLSTREAK_SLOTS> ACTIONS = {KeyAction::Killstreak1, KeyAction::Killstreak2,
                                                                       KeyAction::Killstreak3};
    const KeyAction a = ACTIONS[static_cast<std::size_t>(std::clamp(slot, 0, KILLSTREAK_SLOTS - 1))];
    const int code = data.keys ? (*data.keys)[static_cast<std::size_t>(a)] : defaultKey(a);
    const std::string shortStr = keyShortName(code);
    return "[" + (shortStr.empty() ? std::string("?") : shortStr) + "]";
}

void writeKillstreakSlot(Loadout& loadout, int slot, int value) {
    const int p = std::clamp(slot, 0, KILLSTREAK_SLOTS - 1);
    const int w = std::clamp(value, 0, KILLSTREAK_COUNT - 1);
    setKillstreakSlot(loadout, p, static_cast<KillstreakKind>(w));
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

// Draws a clean switch icon (two opposing arrows) for the perk cards as in the mockup.
void drawSwitchArrows(ImDrawList* dl, ImVec2 center, float size, ImU32 color) {
    const float hw = 0.45f * size;
    const float dy = 0.24f * size;
    const float sp = 0.22f * size;
    const float thickness = std::max(1.3f, size * 0.10f);
    // Top arrow pointing right
    const float y1 = center.y - dy;
    dl->AddLine(ImVec2(center.x - hw, y1), ImVec2(center.x + hw, y1), color, thickness);
    dl->AddLine(ImVec2(center.x + hw - sp, y1 - sp), ImVec2(center.x + hw, y1), color, thickness);
    dl->AddLine(ImVec2(center.x + hw - sp, y1 + sp), ImVec2(center.x + hw, y1), color, thickness);
    // Bottom arrow pointing left
    const float y2 = center.y + dy;
    dl->AddLine(ImVec2(center.x - hw, y2), ImVec2(center.x + hw, y2), color, thickness);
    dl->AddLine(ImVec2(center.x - hw + sp, y2 - sp), ImVec2(center.x - hw, y2), color, thickness);
    dl->AddLine(ImVec2(center.x - hw + sp, y2 + sp), ImVec2(center.x - hw, y2), color, thickness);
}

// Draws a single weapon card in Column 1 (Primary / Secondary / Special).
void drawWeaponCard(WorkbenchContext& ctx, ImVec2 pos, ImVec2 sz, int slot, const char* slotTitle,
                    WeaponClass weapon, bool gunsmithBadge, bool lockedByPerk) {
    const Style& s = ctx.st;
    const float m = ctx.m;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 ende(pos.x + sz.x, pos.y + sz.y);
    const float rund = std::round(10.0f * m);
    const float pad = std::round(16.0f * m);

    // Karte (gedimmt, wenn Spezialwaffe ohne Waffenmeister-Perk)
    drawPanelBorder(dl, pos, ende, rund, lockedByPerk ? 0.62f : 0.88f, false, 1.0f);

    // Kopfzeile der Karte: z. B. "PRIMÄRWAFFE · AR"
    const char* katKurz = categoryShortText(weaponCategory(weapon));
    const std::string kopfText = std::string(slotTitle) + " · " + katKurz;
    const float kopfG = 0.86f * s.fontSize;
    dl->AddText(fontBold(), kopfG, ImVec2(pos.x + pad, pos.y + std::round(11.0f * m)),
                lockedByPerk ? IM_COL32(142, 148, 158, 170) : BRIGHT_COL, kopfText.c_str());

    // Optionales Waffenmeister-Badge oben rechts auf der 3. Karte
    if (gunsmithBadge) {
        const char* badgeTxt = T("workbench.gunsmith", "Gunsmith");
        const float bgG = 0.72f * s.fontSize;
        const ImVec2 bts = fontRegular()->CalcTextSizeA(bgG, 10000.0f, 0.0f, badgeTxt);
        const float bpX = std::round(10.0f * m);
        const float bh = std::round(24.0f * m);
        const float bb = bts.x + 2.0f * bpX;
        const ImVec2 ba(ende.x - pad - bb, pos.y + std::round(9.0f * m));
        const ImVec2 bc(ba.x + bb, ba.y + bh);
        dl->AddRectFilled(ba, bc, lockedByPerk ? IM_COL32(34, 32, 26, 170) : IM_COL32(62, 46, 18, 220), 0.5f * bh);
        dl->AddRect(ba, bc, styleColor(s.accent, lockedByPerk ? 0.45f : 0.90f), 0.5f * bh);
        dl->AddText(fontRegular(), bgG, ImVec2(std::round(ba.x + bpX), std::round(ba.y + 0.5f * (bh - bts.y))),
                    styleColor(s.accentLight, lockedByPerk ? 0.65f : 1.0f), badgeTxt);
    }

    // Inhalt darunter: links Silhouette, rechts Name + Level + Teile + Knöpfe
    const float inhaltOben = pos.y + std::round(38.0f * m);
    const float inhaltH = ende.y - inhaltOben - std::round(10.0f * m);
    const float silB = std::round(sz.x * 0.44f);
    const float silH = std::min(inhaltH - 8.0f * m, std::round(78.0f * m));
    const char* sym = weaponIconName(weapon);
    const float ver = icons().aspectRatio(sym);
    const float drawH = std::min(silH, (silB - 12.0f * m) / std::max(ver, 0.1f));
    const float silMitteX = pos.x + pad + 0.5f * silB;
    const float silMitteY = inhaltOben + 0.5f * inhaltH;
    menuIconCentered(dl, sym, silMitteX, silMitteY, drawH,
                     lockedByPerk ? IM_COL32(165, 172, 182, 95) : IM_COL32(226, 232, 240, 245));

    if (lockedByPerk) {
        const float lh = std::round(24.0f * m);
        menuIconCentered(dl, "lock", silMitteX, silMitteY, lh, styleColor(s.accent, 0.85f));
    }

    // Rechte Hälfte: Waffenname + Level (+ NEU-Marke)
    const float rechtsX = pos.x + pad + silB + std::round(14.0f * m);
    const float rechtsB = std::max(80.0f * m, ende.x - pad - rechtsX);

    const std::string name = Tw(ctx.values.baseWeapon(weapon).name);
    std::string titel = name;
    if (!lockedByPerk && ctx.progress && ctx.values.progress.loaded) {
        const LevelInfo wl = weaponLevel(ctx.values.progress, ctx.progress->weapon(weapon).xp);
        titel += " · LV " + std::to_string(wl.level);
    }
    float nameG = 1.16f * s.fontSize;
    ImVec2 nameGr = fontBold()->CalcTextSizeA(nameG, 10000.0f, 0.0f, titel.c_str());
    const bool hatNeu = !lockedByPerk && hasNewPartsForWeapon(ctx, weapon);
    const float neuH = 0.68f * s.fontSize;
    const float neuPlatz = hatNeu ? (newBadgeWidth(neuH) + 8.0f * m) : 0.0f;
    if (nameGr.x + neuPlatz > rechtsB && nameGr.x > 1.0f) {
        nameG *= std::clamp((rechtsB - neuPlatz) / nameGr.x, 0.72f, 1.0f);
        nameGr = fontBold()->CalcTextSizeA(nameG, 10000.0f, 0.0f, titel.c_str());
    }
    const float nameY = inhaltOben + std::round(2.0f * m);
    dl->PushClipRect(ImVec2(rechtsX, inhaltOben), ImVec2(ende.x - pad, ende.y), true);
    dl->AddText(fontBold(), nameG, ImVec2(rechtsX, nameY),
                lockedByPerk ? IM_COL32(150, 156, 166, 155) : BRIGHT_COL, titel.c_str());
    if (hatNeu) {
        drawNewBadge(dl, rechtsX + nameGr.x + 8.0f * m, nameY + 0.5f * (nameGr.y - neuH), neuH);
    }

    // Unterzeile: ausgerüstete Teile ODER Freischalt-Hinweis bei fehlendem Waffenmeister
    const float subY = nameY + nameGr.y + std::round(4.0f * m);
    const float subG = 0.76f * s.fontSize;
    if (lockedByPerk) {
        const char* hinweis = T("workbench.unlocked_with_the_gunsmith_perk", "Unlocked with the Gunsmith perk (slot 2)");
        dl->AddText(fontRegular(), subG, ImVec2(rechtsX, subY), styleColor(s.accentLight, 0.85f), hinweis, nullptr, rechtsB);
    } else {
        const std::string teileTxt = shortPartsList(ctx.values, ctx.loadout.buildOf(weapon), weapon);
        dl->AddText(fontRegular(), subG, ImVec2(rechtsX, subY), MUTED_COL, teileTxt.c_str());
    }
    dl->PopClipRect();

    // Knöpfe unten rechts: UMBAUEN (Gold) + WECHSELN (dunkel gerahmt)
    const float knopfH = std::round(34.0f * m);
    const float knopfY = ende.y - std::round(12.0f * m) - knopfH;
    const float knopfGap = std::round(8.0f * m);
    const float knopfB = std::floor(0.5f * (rechtsB - knopfGap));

    ImGui::PushID(2000 + slot);
    ImGui::SetCursorScreenPos(ImVec2(rechtsX, knopfY));
    if (drawPillButton("##umbauen", T("workbench.modify", "MODIFY"), ImVec2(knopfB, knopfH),
                         false, !lockedByPerk, lockedByPerk, nullptr, "slot_conversion", 0.80f)) {
        ctx.weapon = weapon;
        ctx.view.yaw = 0.0f;
        ctx.view.tilt = 0.0f;
        ctx.view.zoom = 1.0f;
        ctx.page = WorkbenchPage::Modify;
        ctx.popoverOpen = false;
    }
    ctx.recordCoord(slot == 0 ? "primaer_umbauen" : (slot == 1 ? "pistole_umbauen" : "spezial_umbauen"));

    ImGui::SetCursorScreenPos(ImVec2(rechtsX + knopfB + knopfGap, knopfY));
    if (drawPillButton("##wechseln", T("workbench.swap", "SWAP"), ImVec2(rechtsB - knopfB - knopfGap, knopfH),
                         false, false, lockedByPerk, nullptr, nullptr, 0.80f)) {
        ctx.switcherSlot = slot;
        ctx.switcherSelectedWeapon = static_cast<int>(weapon);
        ctx.switcherCategory = static_cast<int>(weaponCategory(weapon));
        ctx.weapon = weapon;
        ctx.view.yaw = 0.0f;
        ctx.view.tilt = 0.0f;
        ctx.view.zoom = 1.0f;
        ctx.page = WorkbenchPage::WeaponSwitcher;
    }
    ctx.recordCoord(slot == 0 ? "primaer_wechseln" : (slot == 1 ? "sekundaer_wechseln" : "spezial_wechseln"));
    ImGui::PopID();
}

void drawLoadoutKeyActions(WorkbenchContext& ctx, float W, float marginX, float topMargin) {
    const float m = ctx.m;
    const float knopfH = std::round(42.0f * m);
    const float knopfGap = std::round(10.0f * m);
    const char* zurueckTxt = T("workbench.back_esc", "BACK [ESC]");
    const float zurueckB = std::round(166.0f * m);
    float rx = W - marginX - zurueckB;

    ImGui::SetCursorScreenPos(ImVec2(rx, topMargin));
    if (drawPillButton("##loadout_zurueck", zurueckTxt, ImVec2(zurueckB, knopfH), false, true, false, nullptr, nullptr, 0.90f)) {
        ctx.result.close = true;
    }
    ctx.recordCoord("weiter");

    if (ctx.data.testButton) {
        const float testB = std::round(196.0f * m);
        rx -= knopfGap + testB;
        ImGui::SetCursorScreenPos(ImVec2(rx, topMargin));
        if (drawPillButton("##loadout_schiessstand_test", T("workbench.test_at_shooting_range", "Test at Shooting Range"),
                             ImVec2(testB, knopfH), false, false, false, nullptr, nullptr, 0.88f)) {
            ctx.result.rangeTest = true;
        }
        ctx.recordCoord("schiessstand_testen");
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s", T("workbench.apply_this_build_to_the", "Apply this build to the Shooting Range.\nEsc or B brings you right back here."));
        }
    } else if (!ctx.data.fromMainMenu) {
        const float modusB = std::round(152.0f * m);
        if (!ctx.data.inWaveMode) {
            rx -= knopfGap + modusB;
            ImGui::SetCursorScreenPos(ImVec2(rx, topMargin));
            if (drawPillButton("##loadout_wellen", T("workbench.wave_mode", "Wave Mode"),
                                 ImVec2(modusB, knopfH), false, false, false, nullptr, nullptr, 0.86f)) {
                ctx.result.waves = true;
            }
            ctx.recordCoord("zum_wellen_modus");
        }
        if (!ctx.data.inRange) {
            rx -= knopfGap + modusB;
            ImGui::SetCursorScreenPos(ImVec2(rx, topMargin));
            if (drawPillButton("##loadout_schiessstand", T("workbench.shooting_range", "Shooting Range"),
                                 ImVec2(modusB, knopfH), false, false, false, nullptr, nullptr, 0.86f)) {
                ctx.result.range = true;
            }
            ctx.recordCoord("zum_schiessstand");
        } else {
            rx -= knopfGap + modusB;
            ImGui::SetCursorScreenPos(ImVec2(rx, topMargin));
            if (drawPillButton("##loadout_testmap", T("workbench.test_map", "Test Map"),
                                 ImVec2(modusB, knopfH), false, false, false, nullptr, nullptr, 0.86f)) {
                ctx.result.testmap = true;
            }
            ctx.recordCoord("zur_testmap");
        }
    }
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
        if (drawPillButton("##loadout_tab", tabLabel.c_str(), ImVec2(tabB, subH), aktiv, false, false, nullptr, nullptr, 0.82f)) {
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
        const bool plusKlick = ImGui::InvisibleButton("##loadout_hinzufuegen", ImVec2(subH, subH));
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

void drawWeaponsColumn(WorkbenchContext& ctx, float col1X, float gridTop, float col1W, float colH) {
    const float m = ctx.m;
    const bool pvp = ctx.data.pvpMode;
    const bool hasGunsmith = weaponSlotCount(ctx.loadout, ctx.values) >= 3;
    const float cardGap = std::round(12.0f * m);
    const float cardH = std::floor((colH - 2.0f * cardGap) / 3.0f);
    const float card3H = colH - 2.0f * (cardH + cardGap);

    const WeaponClass shownPrimary =
        (pvp && !Game::isPvpAllowedWeapon(ctx.loadout.primary)) ? WeaponClass::AssaultRifle : ctx.loadout.primary;
    const WeaponClass shownSecondary =
        (pvp && !Game::isPvpAllowedWeapon(ctx.loadout.secondary)) ? WeaponClass::Pistol : ctx.loadout.secondary;
    const WeaponClass shownSpecial =
        (pvp && !Game::isPvpAllowedWeapon(ctx.loadout.special)) ? WeaponClass::Crossbow : ctx.loadout.special;

    drawWeaponCard(ctx, ImVec2(col1X, gridTop), ImVec2(col1W, cardH),
                   0, T("workbench.primary_weapon", "PRIMARY WEAPON"), shownPrimary, false, false);
    drawWeaponCard(ctx, ImVec2(col1X, gridTop + cardH + cardGap), ImVec2(col1W, cardH),
                   1, T("workbench.secondary_weapon", "SECONDARY WEAPON"), shownSecondary, false, false);
    drawWeaponCard(ctx, ImVec2(col1X, gridTop + 2.0f * (cardH + cardGap)), ImVec2(col1W, card3H),
                   2, T("workbench.special_weapon", "SPECIAL WEAPON"), shownSpecial, true, !hasGunsmith);
}

void drawEquipmentColumn(WorkbenchContext& ctx, ImDrawList* dl, float col2X, float gridTop, float col2W, float colH) {
    const Style& s = ctx.st;
    const float m = ctx.m;
    const bool pvp = ctx.data.pvpMode;
    const bool showField = !pvp || ctx.values.pvp.fieldEnabled;
    const float boxGap = std::round(12.0f * m);
    const float boxH = showField ? std::floor((colH - 2.0f * boxGap) / 3.0f)
                                 : std::floor((colH - boxGap) / 2.0f);
    const float box2H = showField ? boxH : (colH - boxH - boxGap);
    const float box3H = showField ? (colH - 2.0f * (boxH + boxGap)) : 0.0f;
    const float rund = std::round(10.0f * m);
    const float pad = std::round(14.0f * m);
    const float kachelGap = std::round(8.0f * m);
    const float kopfG = 0.88f * s.fontSize;

    auto drawHeader = [&](ImVec2 pos, const char* title, const char* key) {
        dl->AddText(fontBold(), kopfG, ImVec2(pos.x + pad, pos.y + std::round(11.0f * m)), BRIGHT_COL, title);
        const ImVec2 ts = fontBold()->CalcTextSizeA(kopfG, 10000.0f, 0.0f, title);
        dl->AddText(fontRegular(), kopfG, ImVec2(pos.x + pad + ts.x + 8.0f * m, pos.y + std::round(11.0f * m)), MUTED_COL, key);
    };

    // 2a: Lethal [G] (4 tiles in PvE; 3 PvP-allowed tiles in 1v1 — no Claymore)
    {
        const ImVec2 p(col2X, gridTop);
        drawPanelBorder(dl, p, ImVec2(p.x + col2W, p.y + boxH), rund, 0.88f);
        drawHeader(p, T("workbench.lethal", "LETHAL"), "[G]");

        struct LethalEntry {
            LethalKind kind;
            const char* id;
            const char* icon;
            const char* shortKey;
            const char* shortDef;
            const char* longKey;
            const char* longDef;
            const char* infoKey;
            const char* infoDef;
        };
        static const LethalEntry ENTRIES[LETHAL_COUNT] = {
            {LethalKind::Frag, "splinter", "grenade_frag", "equipment.frag", "Frag",
             "equipment.frag_grenade", "Frag Grenade", "equipment.classic_frag_grenade_with_a",
             "Classic frag grenade with a strong blast radius."},
            {LethalKind::Molotov, "molotov", "grenade_molotov", "equipment.molotov", "Molotov",
             "equipment.molotov_cocktail", "Molotov Cocktail", "equipment.ignites_a_blazing_fire_zone",
             "Ignites a blazing fire zone on impact for area damage."},
            {LethalKind::C4, "c4", "grenade_c4", "equipment.c4", "C4",
             "equipment.c4_explosive_charge", "C4 Explosive Charge", "equipment.sticks_to_walls_and_floors",
             "Sticks to walls and floors - detonates manually on button press."},
            {LethalKind::Claymore, "claymore", "grenade_claymore", "equipment.claymore", "Claymore",
             "equipment.claymore_mine", "Claymore Mine", "equipment.directional_mine_with_laser_trigger",
             "Directional mine with laser trigger for flank protection."},
            {LethalKind::ThrowingKnife, "throwing_knife", "grenade_throwing_knife", "equipment.throwing_knife", "Knife",
             "equipment.throwing_knife_long", "Throwing Knife", "equipment.throwing_knife_desc",
             "Fast, silent lethal blade. 1-hit kills regular enemies and can be retrieved after impact."},
        };
        std::vector<const LethalEntry*> visible;
        visible.reserve(LETHAL_COUNT);
        for (int i = 0; i < LETHAL_COUNT; ++i) {
            if (pvp && !Game::isPvpAllowedLethal(ENTRIES[i].kind)) continue;
            visible.push_back(&ENTRIES[i]);
        }
        const LethalKind activeLethal =
            (pvp && !Game::isPvpAllowedLethal(ctx.loadout.lethal)) ? LethalKind::Frag : ctx.loadout.lethal;
        const int visCount = std::max(1, static_cast<int>(visible.size()));
        const float ky = p.y + std::round(40.0f * m);
        const float kh = boxH - std::round(52.0f * m);
        const float kb = std::floor((col2W - 2.0f * pad - static_cast<float>(visCount - 1) * kachelGap) /
                                    static_cast<float>(visCount));
        const float iconH = pvp ? std::min(std::round(56.0f * m), kh * 0.44f) : std::round(44.0f * m);
        for (int i = 0; i < static_cast<int>(visible.size()); ++i) {
            const LethalEntry& e = *visible[static_cast<std::size_t>(i)];
            const bool offen = !ctx.progress || isLethalUnlocked(ctx.values, *ctx.progress, e.kind);
            const bool aktiv = activeLethal == e.kind;
            const float kx = p.x + pad + static_cast<float>(i) * (kb + kachelGap);
            ImGui::SetCursorScreenPos(ImVec2(kx, ky));
            if (drawIconTile((std::string("##toedlich_") + e.id).c_str(), e.icon, ImVec2(kb, kh),
                             !offen ? 2 : (aktiv ? 1 : 0), iconH, T(e.shortKey, e.shortDef))) {
                if (ctx.loadout.lethal != e.kind) ctx.result.buildChanged = true;
                ctx.loadout.lethal = e.kind;
            }
            ctx.recordCoord(std::string("toedlich_") + e.id);
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                const char* lang = T(e.longKey, e.longDef);
                const char* info = T(e.infoKey, e.infoDef);
                if (offen) ImGui::SetTooltip("%s\n%s", lang, info);
                else {
                    const int abLvl = ctx.values.progress.lethalUnlockLevel[static_cast<std::size_t>(e.kind)];
                    ImGui::SetTooltip("%s\n%s\n%s", lang, info,
                                      Tf("equipment.from_player_level", "{0}: from Player Level {1}", {lang, std::to_string(abLvl)}).c_str());
                }
            }
        }
    }

    // 2b: Tactical [Q] (3 tiles)
    {
        const ImVec2 p(col2X, gridTop + boxH + boxGap);
        drawPanelBorder(dl, p, ImVec2(p.x + col2W, p.y + box2H), rund, 0.88f);
        drawHeader(p, T("workbench.tactical_2", "TACTICAL"), "[Q]");

        struct TacticalEntry {
            TacticalKind kind;
            const char* id;
            const char* icon;
            const char* shortKey;
            const char* shortDef;
            const char* longKey;
            const char* longDef;
            const char* infoKey;
            const char* infoDef;
        };
        static const TacticalEntry ENTRIES[TACTICAL_COUNT] = {
            {TacticalKind::Flash, "flash", "grenade_flash", "equipment.flash", "Flash",
             "equipment.flashbang", "Flashbang", "equipment.blinds_and_stuns_enemies_in",
             "Blinds and stuns enemies in the blast radius."},
            {TacticalKind::Smoke, "smoke", "grenade_smoke", "equipment.smoke", "Smoke",
             "equipment.smoke_grenade", "Smoke Grenade", "equipment.creates_a_dense_smoke_wall",
             "Creates a dense smoke wall for visual cover."},
            {TacticalKind::Stim, "stim", "tactical_stim", "equipment.stim", "Stim",
             "equipment.stim_shot", "Stim Shot", "equipment.heals_instantly_and_grants_a",
             "Heals instantly and grants a brief speed boost."},
            {TacticalKind::Emp, "emp", "grenade_emp", "equipment.emp", "EMP",
             "equipment.emp_grenade", "EMP Grenade", "equipment.emp_grenade_desc",
             "Electromagnetic pulse that stuns enemies, reveals stealth units, opens shields, and disables turrets & drones."},
            {TacticalKind::Cryo, "cryo", "grenade_cryo", "equipment.cryo", "Cryo",
             "equipment.cryo_grenade", "Cryo Grenade", "equipment.cryo_grenade_desc",
             "Frost blast that heavily slows enemies and reduces their accuracy and fire rate."},
        };
        std::vector<const TacticalEntry*> visible;
        visible.reserve(TACTICAL_COUNT);
        for (int i = 0; i < TACTICAL_COUNT; ++i) {
            if (pvp && !Game::isPvpAllowedTactical(ENTRIES[i].kind)) continue;
            visible.push_back(&ENTRIES[i]);
        }
        const TacticalKind aktuell = ctx.loadout.effectiveTactical();
        const int visCount = std::max(1, static_cast<int>(visible.size()));
        const float ky = p.y + std::round(40.0f * m);
        const float kh = box2H - std::round(52.0f * m);
        const float kb = std::floor((col2W - 2.0f * pad - static_cast<float>(visCount - 1) * kachelGap) /
                                    static_cast<float>(visCount));
        const float iconH = pvp ? std::min(std::round(56.0f * m), kh * 0.44f) : std::round(44.0f * m);
        for (int i = 0; i < static_cast<int>(visible.size()); ++i) {
            const TacticalEntry& e = *visible[static_cast<std::size_t>(i)];
            const bool offen = !ctx.progress || isTacticalUnlocked(ctx.values, *ctx.progress, e.kind);
            const bool aktiv = aktuell == e.kind;
            const float kx = p.x + pad + static_cast<float>(i) * (kb + kachelGap);
            ImGui::SetCursorScreenPos(ImVec2(kx, ky));
            if (drawIconTile((std::string("##taktik_") + e.id).c_str(), e.icon, ImVec2(kb, kh),
                             !offen ? 2 : (aktiv ? 1 : 0), iconH, T(e.shortKey, e.shortDef))) {
                if (aktuell != e.kind) ctx.result.buildChanged = true;
                ctx.loadout.tactical = e.kind;
                ctx.loadout.smoke = (e.kind == TacticalKind::Smoke);
            }
            ctx.recordCoord(e.id);
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                const char* lang = T(e.longKey, e.longDef);
                const char* info = T(e.infoKey, e.infoDef);
                if (offen) ImGui::SetTooltip("%s\n%s", lang, info);
                else {
                    const int abLvl = ctx.values.progress.tacticalUnlockLevel[static_cast<std::size_t>(e.kind)];
                    ImGui::SetTooltip("%s\n%s\n%s", lang, info,
                                      Tf("equipment.from_player_level", "{0}: from Player Level {1}", {lang, std::to_string(abLvl)}).c_str());
                }
            }
        }
    }

    // 2c: Field Upgrade [C] (hidden completely in 1v1 PvP when field upgrades are disabled)
    if (showField) {
        const ImVec2 p(col2X, gridTop + 2.0f * (boxH + boxGap));
        drawPanelBorder(dl, p, ImVec2(p.x + col2W, p.y + box3H), rund, 0.88f);
        drawHeader(p, T("workbench.field_upgrade", "FIELD UPGRADE"), "[C]");

        struct FieldEntry {
            FieldUpgradeKind kind;
            const char* id;
            const char* icon;
            const char* shortKey;
            const char* shortDef;
            const char* longKey;
            const char* longDef;
            const char* infoKey;
            const char* infoDef;
        };
        const float ky = p.y + std::round(40.0f * m);
        const float kh = box3H - std::round(52.0f * m);
        const float kb = std::floor((col2W - 2.0f * pad - static_cast<float>(FIELD_COUNT - 1) * kachelGap) /
                                    static_cast<float>(FIELD_COUNT));
        for (int i = 0; i < FIELD_COUNT; ++i) {
            const FieldUpgradeInfo fi = fieldUpgradeInfo(static_cast<FieldUpgradeKind>(i));
            const FieldEntry e{fi.kind, fi.id, fi.icon, fi.shortKey, fi.shortDefault,
                               fi.longKey, fi.longDefault, fi.infoKey, fi.infoDefault};
            const bool offen = !ctx.progress || isFieldUpgradeUnlocked(ctx.values, *ctx.progress, e.kind);
            const bool aktiv = ctx.loadout.field == e.kind;
            const float kx = p.x + pad + static_cast<float>(i) * (kb + kachelGap);
            ImGui::SetCursorScreenPos(ImVec2(kx, ky));
            if (drawIconTile((std::string("##feld_") + e.id).c_str(), e.icon, ImVec2(kb, kh),
                             !offen ? 2 : (aktiv ? 1 : 0), std::round(40.0f * m), T(e.shortKey, e.shortDef))) {
                if (ctx.loadout.field != e.kind) ctx.result.buildChanged = true;
                ctx.loadout.field = e.kind;
            }
            ctx.recordCoord(std::string("field_") + e.id);
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                const char* lang = T(e.longKey, e.longDef);
                const char* info = T(e.infoKey, e.infoDef);
                const int cdSek = static_cast<int>(std::lround(fieldUpgradeCooldownSec(ctx.values.field, e.kind)));
                char killBuf[16], hebBuf[16];
                std::snprintf(killBuf, sizeof killBuf, "%.1f", static_cast<double>(ctx.values.field.killBonus));
                std::snprintf(hebBuf, sizeof hebBuf, "%.0f", static_cast<double>(ctx.values.field.reviveBonus));
                const std::string cdText =
                    Tf("equipment.cooldown_s_kill_s_revive", "Cooldown: {0} s  (Kill -{1} s · Revive -{2} s)",
                       {std::to_string(cdSek), killBuf, hebBuf});
                if (offen) ImGui::SetTooltip("%s\n%s\n%s", lang, info, cdText.c_str());
                else {
                    const int abLvl = ctx.values.progress.fieldUnlockLevel[static_cast<std::size_t>(e.kind)];
                    ImGui::SetTooltip("%s\n%s\n%s\n%s", lang, info, cdText.c_str(),
                                      Tf("equipment.from_player_level", "{0}: from Player Level {1}", {lang, std::to_string(abLvl)}).c_str());
                }
            }
        }
    }
}

void drawPerksColumn(WorkbenchContext& ctx, ImDrawList* dl, float col3X, float gridTop, float col3W, float colH) {
    const Style& s = ctx.st;
    const float m = ctx.m;
    const bool pvp = ctx.data.pvpMode;
    std::vector<int> visibleSlots;
    visibleSlots.reserve(PERK_SLOTS);
    for (int i = 0; i < PERK_SLOTS; ++i) {
        if (pvp && !Game::isPvpAllowedPerkSlot(ctx.values, i)) continue;
        visibleSlots.push_back(i);
    }
    if (visibleSlots.empty()) return;
    if (std::find(visibleSlots.begin(), visibleSlots.end(), ctx.openPerkSlot) == visibleSlots.end()) {
        ctx.openPerkSlot = -1;
    }

    const ImVec2 panelPos(col3X, gridTop);
    const ImVec2 panelEnd(col3X + col3W, gridTop + colH);
    const float rund = std::round(10.0f * m);
    const float pad = std::round(16.0f * m);
    drawPanelBorder(dl, panelPos, panelEnd, rund, 0.88f);
    const std::string perksTitle =
        visibleSlots.size() == PERK_SLOTS
            ? std::string(T("workbench.perks_3_slots", "PERKS (3 SLOTS)"))
            : Tf("workbench.perks_n_slots", "PERKS ({0} SLOTS)", {std::to_string(visibleSlots.size())});
    dl->AddText(fontBold(), 0.90f * s.fontSize, ImVec2(panelPos.x + pad, panelPos.y + std::round(13.0f * m)),
                BRIGHT_COL, perksTitle.c_str());

    const float listeY = panelPos.y + std::round(44.0f * m);
    const float listeH = colH - std::round(58.0f * m);
    const float listeB = col3W - 2.0f * pad;
    const float kartenGap = std::round(12.0f * m);

    ImGui::SetCursorScreenPos(ImVec2(panelPos.x + pad, listeY));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, kartenGap));
    if (ImGui::BeginChild("##perks_spalte", ImVec2(listeB, listeH), false)) {
        ImDrawList* pdl = ImGui::GetWindowDrawList();
        const float availB = ImGui::GetContentRegionAvail().x;
        const bool einerOffen = ctx.openPerkSlot >= 0 && ctx.openPerkSlot < PERK_SLOTS;
        const int slotCount = static_cast<int>(visibleSlots.size());
        const float karteHNormal =
            std::floor((listeH - static_cast<float>(std::max(slotCount - 1, 0)) * kartenGap) /
                       static_cast<float>(slotCount));
        const float karteH = einerOffen ? std::round(76.0f * m) : karteHNormal;

        for (int slotOrdinal = 0; slotOrdinal < slotCount; ++slotOrdinal) {
            const int i = visibleSlots[static_cast<std::size_t>(slotOrdinal)];
            const bool platzOffen = !ctx.progress || isPerkSlotUnlocked(ctx.values, *ctx.progress, i);
            const bool ausgeklappt = ctx.openPerkSlot == i;
            std::string& gewaehltId = ctx.loadout.perks[static_cast<std::size_t>(i)];

            const PerkValues* aktivPerk = nullptr;
            for (const PerkValues& p : ctx.values.perks) {
                if (p.id == gewaehltId) {
                    if (!pvp || Game::isPvpAllowedPerk(p, ctx.values.pvp)) {
                        aktivPerk = &p;
                    }
                    break;
                }
            }

            // Check whether a new perk is waiting in this slot.
            bool platzNeu = false;
            for (const PerkValues& p : ctx.values.perks) {
                if (pvp && !Game::isPvpAllowedPerk(p, ctx.values.pvp)) continue;
                if (perkFitsSlot(ctx.values, p.id, i) && ctx.isNewEntry(unseenKeyPerk(p.id))) {
                    platzNeu = true;
                    break;
                }
            }

            const ImVec2 ka = ImGui::GetCursorScreenPos();
            const ImVec2 kb(ka.x + availB, ka.y + karteH);
            ImGui::PushID(4100 + i);
            const bool klick = ImGui::InvisibleButton("##perk_slot_card", ImVec2(availB, karteH));
            ImGui::PopID();
            ctx.recordCoord("perk_" + std::to_string(i + 1));
            const bool ueber = ImGui::IsItemHovered();
            const float t = styleSmooth(ImGui::GetItemID(), (ausgeklappt || ueber) ? 1.0f : 0.0f);
            if (klick) {
                ctx.openPerkSlot = ausgeklappt ? -1 : i;
                ctx.openKillstreakSlot = -1;
            }

            const float kRund = std::round(8.0f * m);
            pdl->AddRectFilled(ka, kb,
                               ausgeklappt ? IM_COL32(36, 33, 25, 238)
                                           : IM_COL32(23, 30, 39, static_cast<int>((0.82f + 0.14f * t) * 255.0f)),
                               kRund);
            pdl->AddRect(ka, kb,
                         ausgeklappt ? styleColor(s.accent, 0.95f)
                                     : (ueber ? styleColor(s.accent, 0.65f) : CARD_BORDER),
                         kRund, 0, ausgeklappt ? 1.6f : 1.0f);

            // Large perk icon on the left
            const float symFeld = std::round(64.0f * m);
            const float symH = std::min(std::round(42.0f * m), karteH - 22.0f * m);
            const float symMitteX = ka.x + 12.0f * m + 0.5f * symFeld;
            const float symMitteY = ka.y + 0.5f * karteH;
            if (aktivPerk) {
                menuIconCentered(pdl, ("perk_" + aktivPerk->id).c_str(), symMitteX, symMitteY, symH,
                                 platzOffen ? BRIGHT_COL : MUTED_COL);
            } else {
                menuIconCentered(pdl, platzOffen ? "challenge" : "lock", symMitteX, symMitteY, 0.78f * symH,
                                 styleColor(s.muted, 0.65f));
            }

            // Title line + 1-line effect (slot name in uppercase as in mockup: "1 · TEMPO — Fast Hands")
            const float textX = ka.x + symFeld + 22.0f * m;
            const float rechtsRand = kb.x - 36.0f * m;
            const float textB = std::max(60.0f * m, rechtsRand - textX);
            static const char* const PLATZ_GROSS[PERK_SLOTS] = {"TEMPO", "EQUIPMENT", "SURVIVAL"};
            std::string kopf = std::to_string(i + 1) + " · " + Tw(PLATZ_GROSS[i]);
            if (aktivPerk) kopf += " — " + Tw(aktivPerk->name);
            else kopf += std::string(" — ") + T("workbench.no_perk_selected", "No perk selected");

            float tG = 0.96f * s.fontSize;
            ImVec2 tGr = fontBold()->CalcTextSizeA(tG, 10000.0f, 0.0f, kopf.c_str());
            if (tGr.x > textB && tGr.x > 1.0f) {
                tG *= std::clamp(textB / tGr.x, 0.74f, 1.0f);
                tGr = fontBold()->CalcTextSizeA(tG, 10000.0f, 0.0f, kopf.c_str());
            }
            const float effG = 0.78f * s.fontSize;
            std::string effekt;
            if (!platzOffen) {
                effekt = Tf("workbench.slot_unlocks_at_player_level", "Slot „{0}“: unlocks at Player Level {1}",
                            {Tw(perkSlotName(i)), std::to_string(ctx.values.progress.perkSlotUnlockLevel[static_cast<std::size_t>(i)])});
            } else if (aktivPerk) {
                effekt = Tw(aktivPerk->description);
            } else {
                effekt = T("workbench.click_to_swap", "Click to swap");
            }
            const ImVec2 eGr = fontRegular()->CalcTextSizeA(effG, 10000.0f, 0.0f, effekt.c_str());
            const float blockH = tGr.y + 5.0f * m + eGr.y;
            const float startY = ka.y + 0.5f * (karteH - blockH);

            pdl->PushClipRect(ImVec2(textX, ka.y + 4.0f), ImVec2(rechtsRand, kb.y - 4.0f), true);
            pdl->AddText(fontBold(), tG, ImVec2(textX, std::round(startY)),
                         platzOffen ? (ausgeklappt ? styleColor(s.accentLight) : BRIGHT_COL) : MUTED_COL, kopf.c_str());
            pdl->AddText(fontRegular(), effG, ImVec2(textX, std::round(startY + tGr.y + 5.0f * m)),
                         platzOffen ? MUTED_COL : styleColor(s.muted, 0.75f), effekt.c_str());
            pdl->PopClipRect();

            if (platzNeu) {
                drawNewBadge(pdl, ka.x + 8.0f * m, ka.y + 6.0f * m, 0.58f * s.fontSize);
            }

            // Right: switch arrows (or lock if slot is locked)
            if (!platzOffen) {
                menuIconCentered(pdl, "lock", kb.x - 20.0f * m, ka.y + 0.5f * karteH, 0.86f * s.fontSize, MUTED_COL);
            } else {
                drawSwitchArrows(pdl, ImVec2(kb.x - 20.0f * m, ka.y + 0.5f * karteH), 16.0f * m,
                                 ausgeklappt ? styleColor(s.accentLight) : MUTED_COL);
            }

            if (ueber && aktivPerk) {
                ImGui::SetTooltip("%s\n%s", Tw(aktivPerk->name).c_str(), Tw(aktivPerk->description).c_str());
            }

            // Inline perk selection for this slot when expanded
            if (ausgeklappt) {
                const float optH = std::round(50.0f * m);
                const float optGap = std::round(5.0f * m);
                ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, optGap));
                for (const PerkValues& p : ctx.values.perks) {
                    if (pvp && !Game::isPvpAllowedPerk(p, ctx.values.pvp)) continue;
                    if (!perkFitsSlot(ctx.values, p.id, i)) continue;
                    if (p.slot == 0) {
                        int ort = 0;
                        for (int j = 0; j < PERK_SLOTS; ++j) {
                            if (ctx.loadout.perks[static_cast<std::size_t>(j)] == p.id) ort = j;
                        }
                        if (ort != i) continue;
                    }
                    const bool offen = platzOffen && (!ctx.progress || isPerkUnlocked(ctx.values, *ctx.progress, p.id));
                    const bool aktiv = gewaehltId == p.id;
                    const ImVec2 oa = ImGui::GetCursorScreenPos();
                    const ImVec2 ob(oa.x + availB, oa.y + optH);
                    ImGui::PushID(p.id.c_str());
                    const bool optKlick = ImGui::InvisibleButton("##perk_opt", ImVec2(availB, optH));
                    ImGui::PopID();
                    ctx.recordCoord("perkwahl_" + p.id);
                    const bool optUeber = ImGui::IsItemHovered();
                    if (optKlick && offen) {
                        gewaehltId = aktiv ? std::string() : p.id;
                        sanitize(ctx.loadout, ctx.values);
                        ctx.result.buildChanged = true;
                        ctx.openPerkSlot = -1;
                    }
                    const std::string neuKey = unseenKeyPerk(p.id);
                    if (optUeber) ctx.markSeen(neuKey);

                    const float oRund = std::round(6.0f * m);
                    pdl->AddRectFilled(oa, ob,
                                       aktiv ? IM_COL32(62, 47, 22, 236)
                                             : (optUeber && offen ? IM_COL32(34, 42, 54, 235) : IM_COL32(16, 22, 30, 225)),
                                       oRund);
                    pdl->AddRect(oa, ob,
                                 aktiv ? styleColor(s.accent, 0.95f) : (offen ? CARD_BORDER : IM_COL32(55, 62, 72, 110)),
                                 oRund);

                    const float oSymH = std::round(24.0f * m);
                    menuIconCentered(pdl, ("perk_" + p.id).c_str(), oa.x + 22.0f * m, oa.y + 0.5f * optH, oSymH,
                                     !offen ? styleColor(s.muted, 0.45f) : (aktiv ? styleColor(s.accentLight) : BRIGHT_COL));

                    const float oTextX = oa.x + 44.0f * m;
                    const float oRechts = ob.x - (offen ? 26.0f * m : 74.0f * m);
                    pdl->PushClipRect(ImVec2(oTextX, oa.y), ImVec2(std::max(oTextX + 20.0f, oRechts), ob.y), true);
                    pdl->AddText(fontBold(), 0.84f * s.fontSize, ImVec2(oTextX, oa.y + 6.0f * m),
                                 !offen ? styleColor(s.muted, 0.65f) : (aktiv ? styleColor(s.accentLight) : BRIGHT_COL), Tw(p.name).c_str());
                    pdl->AddText(fontRegular(), 0.72f * s.fontSize, ImVec2(oTextX, oa.y + 26.0f * m),
                                 !offen ? styleColor(s.muted, 0.55f) : MUTED_COL, Tw(p.description).c_str());
                    pdl->PopClipRect();

                    if (ctx.isNewEntry(neuKey)) {
                        drawNewBadge(pdl, ob.x - newBadgeWidth(0.55f * s.fontSize) - 8.0f * m, oa.y + 5.0f * m, 0.55f * s.fontSize);
                    }
                    if (!offen) {
                        const std::string lvTxt = "LV " + std::to_string(!platzOffen
                                                                              ? ctx.values.progress.perkSlotUnlockLevel[static_cast<std::size_t>(i)]
                                                                              : p.unlockLevel);
                        const ImVec2 lGr = fontBold()->CalcTextSizeA(0.72f * s.fontSize, 10000.0f, 0.0f, lvTxt.c_str());
                        pdl->AddText(fontBold(), 0.72f * s.fontSize,
                                     ImVec2(ob.x - lGr.x - 24.0f * m, oa.y + 0.5f * (optH - lGr.y)), MUTED_COL, lvTxt.c_str());
                        menuIconCentered(pdl, "lock", ob.x - 14.0f * m, oa.y + 0.5f * optH, 0.72f * s.fontSize, MUTED_COL);
                    } else if (aktiv) {
                        menuIconCentered(pdl, "check", ob.x - 16.0f * m, oa.y + 0.5f * optH, 0.76f * s.fontSize, styleColor(s.accentLight));
                    }
                    if (optUeber) {
                        if (!platzOffen) {
                            ImGui::SetTooltip("%s", Tf("workbench.slot_unlocks_at_player_level_2", "{0}\n{1}\nSlot „{2}“: unlocks at Player Level {3}",
                                                       {Tw(p.name), Tw(p.description), Tw(perkSlotName(i)),
                                                        std::to_string(ctx.values.progress.perkSlotUnlockLevel[static_cast<std::size_t>(i)])})
                                                        .c_str());
                        } else if (!offen) {
                            ImGui::SetTooltip("%s", Tf("workbench.unlocks_at_player_level", "{0}\n{1}\nUnlocks at Player Level {2}",
                                                       {Tw(p.name), Tw(p.description), std::to_string(p.unlockLevel)})
                                                        .c_str());
                        } else {
                            ImGui::SetTooltip("%s\n%s", Tw(p.name).c_str(), Tw(p.description).c_str());
                        }
                    }
                }
                ImGui::PopStyleVar();
            }
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
}

struct KillstreakPickerAnchor {
    ImVec2 panelA{};
    float pad = 0.0f;
    float slotY = 0.0f;
    float slotB = 0.0f;
    float slotGap = 0.0f;
    bool slotClicked = false;
};

void drawKillstreakPoolPicker(WorkbenchContext& ctx, const KillstreakPickerAnchor& anchor) {
    const Style& s = ctx.st;
    const float m = ctx.m;
    const int pIdx = ctx.openKillstreakSlot;
    const float popB = anchor.slotB;
    const float zeilenH = std::round(48.0f * m);
    const float rawPopH =
        std::round(36.0f * m) + static_cast<float>(KILLSTREAK_COUNT) * (zeilenH + 6.0f * m) + 12.0f * m;
    const float popH = std::min(rawPopH, std::max(160.0f * m, ctx.windowSize.y - 24.0f * m));
    const float popX = anchor.panelA.x + anchor.pad + static_cast<float>(pIdx) * (anchor.slotB + anchor.slotGap);
    const float popY = std::max(12.0f * m, anchor.slotY - popH - 8.0f * m);

    ImGui::SetNextWindowPos(ImVec2(popX, popY));
    ImGui::SetNextWindowSize(ImVec2(popB, popH));
    // Always keep the killstreak picker above the fullscreen loadout dashboard and all weapon/perk cards.
    if (!ctx.data.displayOnly) ImGui::SetNextWindowFocus();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f * m, 10.0f * m));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    const ImGuiWindowFlags popFlags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                      ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings |
                                      ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoBackground;
    bool pickerHovered = false;
    if (ImGui::Begin("##killstreak_picker", nullptr, popFlags)) {
        pickerHovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByPopup | ImGuiHoveredFlags_ChildWindows);
        ImDrawList* pdl = ImGui::GetWindowDrawList();
        const ImVec2 wa = ImGui::GetWindowPos();
        const ImVec2 wb(wa.x + popB, wa.y + popH);
        drawPanelBorder(pdl, wa, wb, std::round(8.0f * m), 0.96f, true, 1.4f);

        const std::string popTitel = Tf("workbench.choose_killstreak_for_slot", "Choose killstreak for slot {0}",
                                        {std::to_string(pIdx + 1)});
        pdl->AddText(fontBold(), 0.82f * s.fontSize, ImVec2(wa.x + 12.0f * m, wa.y + 9.0f * m),
                     styleColor(s.accentLight), popTitel.c_str());

        const int aktuellKs = readKillstreakSlot(ctx.loadout, pIdx);
        float oy = wa.y + std::round(34.0f * m);
        const float optB = popB - 20.0f * m;
        // Sort killstreaks by required kills ascending (uses live config kill costs).
        std::array<int, KILLSTREAK_COUNT> sortedKs{};
        for (int k = 0; k < KILLSTREAK_COUNT; ++k) sortedKs[static_cast<std::size_t>(k)] = k;
        std::stable_sort(sortedKs.begin(), sortedKs.end(), [&](int a, int b) {
            return killstreakKills(ctx.values.killstreaks, static_cast<KillstreakKind>(a)) <
                   killstreakKills(ctx.values.killstreaks, static_cast<KillstreakKind>(b));
        });
        for (int k : sortedKs) {
            const KsDisplay ki = ksDisplay(k);
            const KillstreakKind kArt = static_cast<KillstreakKind>(k);
            const bool frei = !ctx.progress || isKillstreakUnlocked(ctx.values, *ctx.progress, kArt);
            const bool aktiv = aktuellKs == k;
            const ImVec2 oa(wa.x + 10.0f * m, oy);
            const ImVec2 ob(oa.x + optB, oa.y + zeilenH);
            ImGui::SetCursorScreenPos(oa);
            ImGui::PushID(4700 + k);
            const bool ok = ImGui::InvisibleButton("##ks_opt", ImVec2(optB, zeilenH));
            ImGui::PopID();
            const bool oUeber = ImGui::IsItemHovered();
            ctx.recordCoord(std::string("killstreak_wahl_") + killstreakId(kArt));
            if (ok && frei) {
                writeKillstreakSlot(ctx.loadout, pIdx, k);
                ctx.result.buildChanged = true;
                ctx.openKillstreakSlot = -1;
            }
            if (oUeber && !frei) {
                const int abLvl = ctx.values.progress.killstreakUnlockLevel[static_cast<std::size_t>(k)];
                ImGui::SetTooltip("%s", Tf("equipment.from_player_level", "{0}: from Player Level {1}",
                                           {ki.title, std::to_string(abLvl)})
                                            .c_str());
            }
            pdl->AddRectFilled(oa, ob,
                               aktiv ? IM_COL32(62, 47, 22, 236)
                                     : (oUeber && frei ? IM_COL32(34, 42, 54, 235) : IM_COL32(18, 24, 32, 225)),
                               6.0f * m);
            pdl->AddRect(oa, ob, aktiv ? styleColor(s.accent) : CARD_BORDER, 6.0f * m);
            menuIconCentered(pdl, frei ? ki.symbol : "lock", oa.x + 22.0f * m, oa.y + 0.5f * zeilenH, 24.0f * m,
                             aktiv ? styleColor(s.accentLight) : (frei ? BRIGHT_COL : MUTED_COL));
            const char* kt = ki.title;
            const std::string kdGesperrt =
                frei ? std::string()
                     : Tf("equipment.from_player_level", "{0}: from Player Level {1}",
                          {ki.title, std::to_string(ctx.values.progress.killstreakUnlockLevel[static_cast<std::size_t>(k)])});
            const char* kd = frei ? ki.info : kdGesperrt.c_str();
            pdl->PushClipRect(ImVec2(oa.x + 42.0f * m, oa.y), ImVec2(ob.x - 66.0f * m, ob.y), true);
            pdl->AddText(fontBold(), 0.84f * s.fontSize, ImVec2(oa.x + 44.0f * m, oa.y + 5.0f * m),
                         aktiv ? styleColor(s.accentLight) : (frei ? BRIGHT_COL : MUTED_COL), kt);
            pdl->AddText(fontRegular(), 0.72f * s.fontSize, ImVec2(oa.x + 44.0f * m, oa.y + 25.0f * m), MUTED_COL, kd);
            pdl->PopClipRect();
            const std::string kn = std::to_string(killstreakKills(ctx.values.killstreaks, kArt)) + " K";
            const ImVec2 kgr = fontBold()->CalcTextSizeA(0.76f * s.fontSize, 10000.0f, 0.0f, kn.c_str());
            pdl->AddText(fontBold(), 0.76f * s.fontSize,
                         ImVec2(ob.x - kgr.x - 10.0f * m, oa.y + 0.5f * (zeilenH - kgr.y)),
                         styleColor(s.accentLight), kn.c_str());
            oy += zeilenH + 6.0f * m;
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);

    // Close picker when clicking outside of it (except when clicking a killstreak slot button, which toggles/switches it).
    if (!ctx.data.displayOnly && !anchor.slotClicked && !pickerHovered &&
        ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        ctx.openKillstreakSlot = -1;
    }
}

KillstreakPickerAnchor drawKillstreaksBar(WorkbenchContext& ctx, ImDrawList* dl, float marginX, float killY,
                                          float contentW, float killH) {
    const Style& s = ctx.st;
    const float m = ctx.m;
    const ImVec2 panelA(marginX, killY);
    const ImVec2 panelB(marginX + contentW, killY + killH);
    const float rund = std::round(10.0f * m);
    const float pad = std::round(16.0f * m);
    drawPanelBorder(dl, panelA, panelB, rund, 0.88f);
    dl->AddText(fontBold(), 0.90f * s.fontSize, ImVec2(panelA.x + pad, panelA.y + std::round(12.0f * m)),
                BRIGHT_COL, T("workbench.killstreaks_3_slots", "KILLSTREAKS (3 SLOTS)"));

    const float slotY = panelA.y + std::round(42.0f * m);
    const float slotH = killH - std::round(56.0f * m);
    const float slotGap = std::round(14.0f * m);
    const float slotB = std::floor((contentW - 2.0f * pad - 2.0f * slotGap) / 3.0f);
    bool slotClicked = false;

    for (int i = 0; i < 3; ++i) {
        const float sx = panelA.x + pad + static_cast<float>(i) * (slotB + slotGap);
        const ImVec2 sa(sx, slotY);
        const ImVec2 sb(sx + slotB, slotY + slotH);
        const int ksId = readKillstreakSlot(ctx.loadout, i);
        const KsDisplay info = ksDisplay(ksId);
        const bool offen = ctx.openKillstreakSlot == i;

        ImGui::SetCursorScreenPos(sa);
        ImGui::PushID(4500 + i);
        const bool klick = ImGui::InvisibleButton("##killstreak_slot", ImVec2(slotB, slotH));
        ImGui::PopID();
        ctx.recordCoord("killstreak_" + std::to_string(i + 1));
        const bool ueber = ImGui::IsItemHovered();
        const float t = styleSmooth(ImGui::GetItemID(), (offen || ueber) ? 1.0f : 0.0f);
        if (klick) {
            slotClicked = true;
            ctx.openKillstreakSlot = offen ? -1 : i;
            ctx.openPerkSlot = -1;
        }

        const float sRund = std::round(8.0f * m);
        dl->AddRectFilled(sa, sb,
                          offen ? IM_COL32(36, 33, 25, 238)
                                : IM_COL32(22, 28, 37, static_cast<int>((0.82f + 0.14f * t) * 255.0f)),
                          sRund);
        dl->AddRect(sa, sb, offen ? styleColor(s.accent, 0.95f) : (ueber ? styleColor(s.accent, 0.65f) : CARD_BORDER),
                    sRund, 0, offen ? 1.6f : 1.0f);

        // Top-left: actual key of the slot (default [5] / [6] / [7])
        const std::string hotkey = killstreakKey(ctx.data, i);
        dl->AddText(fontRegular(), 0.84f * s.fontSize, ImVec2(sa.x + 12.0f * m, sa.y + 8.0f * m), MUTED_COL, hotkey.c_str());

        // Top-right: gold pill "5 KILLS" / "9 KILLS" / "13 KILLS" (dynamic from config/waves.toml)
        const int benoetigteKills = killstreakKills(ctx.values.killstreaks, static_cast<KillstreakKind>(ksId));
        const std::string killsTxt = Tf("workbench.kills", "{0} KILLS", {std::to_string(benoetigteKills)});
        const float pillG = 0.74f * s.fontSize;
        const ImVec2 kts = fontBold()->CalcTextSizeA(pillG, 10000.0f, 0.0f, killsTxt.c_str());
        const float pillH = std::round(22.0f * m);
        const float pillB = kts.x + 18.0f * m;
        const ImVec2 pa(sb.x - 10.0f * m - pillB, sa.y + 8.0f * m);
        const ImVec2 pb(pa.x + pillB, pa.y + pillH);
        dl->AddRectFilled(pa, pb, styleColor(s.accent), 0.5f * pillH);
        dl->AddText(fontBold(), pillG, ImVec2(std::round(pa.x + 9.0f * m), std::round(pa.y + 0.5f * (pillH - kts.y))),
                    TEXT_DARK, killsTxt.c_str());

        // Center-bottom: icon left, title + 1-line description right
        const float inhaltY = sa.y + std::round(34.0f * m);
        const float inhaltH = sb.y - inhaltY - 8.0f * m;
        const float iconH = std::min(std::round(40.0f * m), inhaltH - 4.0f * m);
        const float iconMitteX = sa.x + 38.0f * m;
        const float iconMitteY = inhaltY + 0.5f * inhaltH;
        menuIconCentered(dl, info.symbol, iconMitteX, iconMitteY, iconH, BRIGHT_COL);

        const float tx = sa.x + 74.0f * m;
        const float tb = sb.x - 12.0f * m - tx;
        const char* titelTxt = info.title;
        const char* infoTxt = info.info;
        float tG = 0.98f * s.fontSize;
        ImVec2 tGr = fontBold()->CalcTextSizeA(tG, 10000.0f, 0.0f, titelTxt);
        if (tGr.x > tb && tGr.x > 1.0f) {
            tG *= std::clamp(tb / tGr.x, 0.74f, 1.0f);
            tGr = fontBold()->CalcTextSizeA(tG, 10000.0f, 0.0f, titelTxt);
        }
        const float iG = 0.78f * s.fontSize;
        const ImVec2 iGr = fontRegular()->CalcTextSizeA(iG, 10000.0f, 0.0f, infoTxt);
        const float bh = tGr.y + 3.0f * m + iGr.y;
        const float ty = inhaltY + 0.5f * (inhaltH - bh);
        dl->PushClipRect(ImVec2(tx, inhaltY), ImVec2(sb.x - 10.0f * m, sb.y - 4.0f), true);
        dl->AddText(fontBold(), tG, ImVec2(tx, std::round(ty)), BRIGHT_COL, titelTxt);
        dl->AddText(fontRegular(), iG, ImVec2(tx, std::round(ty + tGr.y + 3.0f * m)), MUTED_COL, infoTxt);
        dl->PopClipRect();

        if (ueber) {
            ImGui::SetTooltip("%s %s (%d Kills)\n%s", hotkey.c_str(), titelTxt, benoetigteKills, infoTxt);
        }
    }

    return KillstreakPickerAnchor{panelA, pad, slotY, slotB, slotGap, slotClicked};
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
                                   ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoBringToFrontOnFocus |
                                   ImGuiWindowFlags_NoFocusOnAppearing;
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
    const float gap = std::round(16.0f * m);
    const float contentW = W - 2.0f * marginX;

    // 1. Header: Title + key action buttons + Level/XP + 5 Loadout tabs
    const float titleSize = 1.92f * s.fontSize;
    const float titleH = std::round(44.0f * m);
    const char* titleTxt = T("workbench.workbench_loadout", "WORKBENCH · LOADOUT");
    dl->AddText(fontBold(), titleSize, ImVec2(marginX, topMargin), BRIGHT_COL, titleTxt);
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
    drawLoadoutKeyActions(ctx, W, marginX, topMargin);

    const float subY = topMargin + titleH + std::round(12.0f * m);
    const float subH = std::round(38.0f * m);
    drawLoadoutHeaderRow2(ctx, dl, marginX, subY, subH);

    // 2. Bento area: 3 columns on top + killstreaks below (hidden in 1v1 PvP so columns expand cleanly)
    const float gridTop = subY + subH + std::round(18.0f * m);
    const float totalH = std::max(260.0f * m, H - gridTop - bottomMargin);
    const bool showKillstreaks = !ctx.data.pvpMode || ctx.values.pvp.killstreaksEnabled;
    const float killH = showKillstreaks
                            ? std::clamp(std::round(totalH * 0.22f), std::round(146.0f * m), std::round(184.0f * m))
                            : 0.0f;
    const float colH = showKillstreaks ? (totalH - killH - gap) : totalH;

    const float col1W = std::floor((contentW - 2.0f * gap) * 0.355f);
    const float col2W = std::floor((contentW - 2.0f * gap) * 0.320f);
    const float col3W = contentW - 2.0f * gap - col1W - col2W;
    const float col1X = marginX;
    const float col2X = col1X + col1W + gap;
    const float col3X = col2X + col2W + gap;

    drawWeaponsColumn(ctx, col1X, gridTop, col1W, colH);
    drawEquipmentColumn(ctx, dl, col2X, gridTop, col2W, colH);
    drawPerksColumn(ctx, dl, col3X, gridTop, col3W, colH);
    KillstreakPickerAnchor ksAnchor{};
    if (showKillstreaks) {
        ksAnchor = drawKillstreaksBar(ctx, dl, marginX, gridTop + colH + gap, contentW, killH);
    } else {
        ctx.openKillstreakSlot = -1;
    }

    ImGui::End();
    ImGui::PopStyleVar(2);

    // Render killstreak pool picker as a separate top-level window after the dashboard ends so it always stays on top.
    if (showKillstreaks && ctx.openKillstreakSlot >= 0 && ctx.openKillstreakSlot < 3) {
        drawKillstreakPoolPicker(ctx, ksAnchor);
    }
}

} // namespace milly::workbench
