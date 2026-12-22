// Workbench View 2: Weapon Switcher (after clicking "SWITCH" in the Loadout main menu).
//   Header: <- BACK TO LOADOUT, slot title, text-only categories (no icons!), BACK [ESC]
//   Left:   Scrollable weapon cards (silhouette, name, level, attachment count, IN LOADOUT, NEW, lock)
//   Right:  Free 3D preview in spotlight + compact comparison card (6 overview bars + TTK/hits/magazine)
//           + EQUIP / EQUIP & MODIFY (no Modify button for locked weapons)
#include "client/workbench_internal.h"
#include "client/menu_nav.h"
#include "core/game.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace milly::workbench {

namespace {

// Which categories are allowed for the current loadout slot?
std::vector<WeaponCategory> allowedCategories(const WorkbenchContext& ctx) {
    const bool hasThree = weaponSlotCount(ctx.loadout, ctx.values) >= 3;
    std::vector<WeaponCategory> list;
    auto pushIfUsable = [&](WeaponCategory k) {
        if (!ctx.data.pvpMode) {
            list.push_back(k);
            return;
        }
        for (int w = 0; w < WEAPON_COUNT; ++w) {
            const WeaponClass wc = static_cast<WeaponClass>(w);
            if (weaponCategory(wc) == k && Game::isPvpAllowedWeapon(wc)) {
                list.push_back(k);
                return;
            }
        }
    };
    if (ctx.switcherSlot == 0) {
        for (int i = 0; i < CATEGORY_COUNT; ++i) {
            const WeaponCategory k = static_cast<WeaponCategory>(i);
            if (isPrimaryCategory(k)) pushIfUsable(k);
        }
    } else if (ctx.switcherSlot == 2) {
        pushIfUsable(WeaponCategory::SpecialWeapons);
    } else {
        pushIfUsable(WeaponCategory::Pistols);
        if (!hasThree) pushIfUsable(WeaponCategory::SpecialWeapons);
    }
    return list;
}

WeaponClass currentSlotWeapon(const WorkbenchContext& ctx) {
    return ctx.loadout.weaponInSlot(std::clamp(ctx.switcherSlot, 0, 2));
}

void equipWeapon(WorkbenchContext& ctx, WeaponClass w) {
    if (ctx.switcherSlot == 0) {
        if (ctx.loadout.primary != w) ctx.result.buildChanged = true;
        ctx.loadout.primary = w;
    } else if (ctx.switcherSlot == 2) {
        if (ctx.loadout.special != w) ctx.result.buildChanged = true;
        ctx.loadout.special = w;
    } else {
        if (ctx.loadout.secondary != w) ctx.result.buildChanged = true;
        ctx.loadout.secondary = w;
    }
    ctx.weapon = w;
}

} // namespace

void drawWorkbenchSwitcher(WorkbenchContext& ctx) {
    const Style& s = ctx.st;
    const float m = ctx.m;
    const float B = ctx.windowSize.x;
    const float H = ctx.windowSize.y;
    const float randX = std::round(32.0f * m);
    const float headerH = std::round(82.0f * m);

    const bool hasThree = weaponSlotCount(ctx.loadout, ctx.values) >= 3;
    const WeaponClass equipped = currentSlotWeapon(ctx);
    const std::vector<WeaponCategory> categories = allowedCategories(ctx);
    if (categories.empty()) return;

    // Sync initial category (weapon list follows after the header so category clicks
    // take effect in the same frame).
    if (ctx.switcherCategory < 0 ||
        std::find(categories.begin(), categories.end(), static_cast<WeaponCategory>(ctx.switcherCategory)) == categories.end()) {
        const WeaponCategory wCat = weaponCategory(equipped);
        if (std::find(categories.begin(), categories.end(), wCat) != categories.end()) {
            ctx.switcherCategory = static_cast<int>(wCat);
        } else {
            ctx.switcherCategory = static_cast<int>(categories.front());
        }
    }
    const WeaponCategory activeCat = static_cast<WeaponCategory>(ctx.switcherCategory);

    // ===================== 1. HEADER (Back + Title + text-only categories + BACK [ESC]) =====================
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(B, headerH));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    const ImGuiWindowFlags festFlags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                                       ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoTitleBar |
                                       ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                                       ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoFocusOnAppearing;
    if (ImGui::Begin("##werkbank_wechsler_header", nullptr, festFlags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(B, headerH),
                                    IM_COL32(8, 12, 17, 232), IM_COL32(8, 12, 17, 232),
                                    IM_COL32(8, 12, 17, 130), IM_COL32(8, 12, 17, 130));

        const float knopfH = std::round(42.0f * m);
        const float ky = std::round(0.5f * (headerH - knopfH));

        // Left: <- BACK TO LOADOUT
        const float backB = std::round(224.0f * m);
        ImGui::SetCursorScreenPos(ImVec2(randX, ky));
        if (drawPillButton("##wechsler_zurueck_loadout", T("workbench.back_to_loadout", "BACK TO LOADOUT"),
                             ImVec2(backB, knopfH), false, false, false, "arrow_left", nullptr, 0.84f)) {
            ctx.page = WorkbenchPage::Loadout;
        }
        ctx.recordCoord("zurueck_loadout");

        // Title: CHOOSE PRIMARY WEAPON / CHOOSE SECONDARY WEAPON / CHOOSE PISTOL / CHOOSE SPECIAL WEAPON
        const char* titelTxt = T("workbench.choose_primary_weapon", "CHOOSE PRIMARY WEAPON");
        if (ctx.switcherSlot == 2) {
            titelTxt = T("workbench.choose_special_weapon", "CHOOSE SPECIAL WEAPON");
        } else if (ctx.switcherSlot == 1) {
            titelTxt = hasThree ? T("workbench.choose_pistol", "CHOOSE PISTOL")
                                : T("workbench.choose_secondary_weapon", "CHOOSE SECONDARY WEAPON");
        }
        const float titelG = 1.62f * s.fontSize;
        const ImVec2 titelGr = fontBold()->CalcTextSizeA(titelG, 10000.0f, 0.0f, titelTxt);
        const float titelX = randX + backB + std::round(22.0f * m);
        dl->AddText(fontBold(), titelG, ImVec2(titelX, std::round(0.5f * (headerH - titelGr.y))), BRIGHT_COL, titelTxt);

        // Right: BACK [ESC]
        const float zurueckB = std::round(166.0f * m);
        const float zurueckX = B - randX - zurueckB;
        ImGui::SetCursorScreenPos(ImVec2(zurueckX, ky));
        if (drawPillButton("##wechsler_schliessen", T("workbench.back_esc", "BACK [ESC]"),
                             ImVec2(zurueckB, knopfH), false, true, false, nullptr, nullptr, 0.88f)) {
            ctx.result.close = true;
        }
        ctx.recordCoord("weiter");

        // Center-right: TEXT-ONLY CATEGORIES (NO ICONS!) in dark pill bar
        const float pillG = 0.88f * s.fontSize;
        const float pillPadX = std::round(15.0f * m);
        const float pillH = std::round(34.0f * m);
        const float pillGap = std::round(4.0f * m);
        std::vector<float> pillWidths(categories.size());
        float totalPillW = 0.0f;
        for (std::size_t i = 0; i < categories.size(); ++i) {
            const char* lbl = categoryShortText(categories[i]);
            pillWidths[i] = std::ceil(fontBold()->CalcTextSizeA(pillG, 10000.0f, 0.0f, lbl).x) + 2.0f * pillPadX;
            totalPillW += pillWidths[i] + (i > 0 ? pillGap : 0.0f);
        }
        const float barPad = std::round(5.0f * m);
        const float barB = totalPillW + 2.0f * barPad;
        const float barH = pillH + 2.0f * barPad;
        const float maxBarRechts = zurueckX - std::round(24.0f * m);
        const float minBarLinks = titelX + titelGr.x + std::round(24.0f * m);
        const float barX = std::max(minBarLinks, maxBarRechts - barB);
        const float barY = std::round(0.5f * (headerH - barH));

        dl->AddRectFilled(ImVec2(barX, barY), ImVec2(barX + barB, barY + barH), IM_COL32(18, 24, 32, 224), 8.0f * m);
        dl->AddRect(ImVec2(barX, barY), ImVec2(barX + barB, barY + barH), CARD_BORDER, 8.0f * m);

        float px = barX + barPad;
        for (std::size_t i = 0; i < categories.size(); ++i) {
            const WeaponCategory kat = categories[i];
            const char* lbl = categoryShortText(kat);
            const bool aktiv = kat == activeCat;
            const float pb = pillWidths[i];
            const ImVec2 pa(px, barY + barPad);
            const ImVec2 pc(px + pb, pa.y + pillH);
            ImGui::SetCursorScreenPos(pa);
            ImGui::PushID(5100 + static_cast<int>(i));
            const bool klick = menuHotspot("##wechsler_kat", ImVec2(pb, pillH));
            ImGui::PopID();
            ctx.recordCoord(std::string("category_") + categoryShortText(kat));
            const bool ueber = ImGui::IsItemHovered();
            if (klick && !aktiv) {
                ctx.switcherCategory = static_cast<int>(kat);
                ctx.switcherSelectedWeapon = -1;
            }
            if (aktiv) {
                dl->AddRectFilled(pa, pc, styleColor(s.accent), 6.0f * m);
            } else if (ueber) {
                dl->AddRectFilled(pa, pc, IM_COL32(42, 50, 62, 180), 6.0f * m);
            }
            const ImVec2 ts = fontBold()->CalcTextSizeA(pillG, 10000.0f, 0.0f, lbl);
            dl->AddText(fontBold(), pillG,
                        ImVec2(std::round(pa.x + 0.5f * (pb - ts.x)), std::round(pa.y + 0.5f * (pillH - ts.y))),
                        aktiv ? TEXT_DARK : (ueber ? BRIGHT_COL : MUTED_COL), lbl);

            // Subtle NEW dot when a weapon in this category was newly unlocked
            if (ctx.progress && !aktiv) {
                bool katNeu = false;
                for (int wIdx = 0; wIdx < WEAPON_COUNT; ++wIdx) {
                    const WeaponClass wk = static_cast<WeaponClass>(wIdx);
                    if (ctx.data.pvpMode && !Game::isPvpAllowedWeapon(wk)) continue;
                    if (weaponCategory(wk) == kat && ctx.isNewEntry(unseenKeyWeapon(wk))) {
                        katNeu = true;
                        break;
                    }
                }
                if (katNeu) {
                    dl->AddCircleFilled(ImVec2(pc.x - 5.0f * m, pa.y + 5.0f * m), 3.0f * m, styleColor(s.accent), 10);
                }
            }
            if (ueber) ImGui::SetTooltip("%s", Tw(categoryName(kat)));
            px += pb + pillGap;
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);

    // Update weapon list & selection immediately for this frame after a category click.
    const WeaponCategory listCat = static_cast<WeaponCategory>(ctx.switcherCategory);
    std::vector<WeaponClass> weapons;
    for (int k = 0; k < WEAPON_COUNT; ++k) {
        const WeaponClass w = static_cast<WeaponClass>(k);
        if (ctx.data.pvpMode && !Game::isPvpAllowedWeapon(w)) continue;
        if (weaponCategory(w) == listCat) weapons.push_back(w);
    }
    if (weapons.empty()) weapons.push_back(equipped);

    if (ctx.switcherSelectedWeapon < 0 || ctx.switcherSelectedWeapon >= WEAPON_COUNT ||
        std::find(weapons.begin(), weapons.end(), static_cast<WeaponClass>(ctx.switcherSelectedWeapon)) == weapons.end()) {
        if (std::find(weapons.begin(), weapons.end(), equipped) != weapons.end()) {
            ctx.switcherSelectedWeapon = static_cast<int>(equipped);
        } else {
            ctx.switcherSelectedWeapon = static_cast<int>(weapons.front());
        }
    }

    // ===================== 2. LEFT: SCROLLABLE WEAPON CARDS =====================
    const float linksX = randX + std::round(12.0f * m);
    const float linksY = headerH + std::round(24.0f * m);
    const float linksB = std::clamp(std::round(B * 0.435f), std::round(440.0f * m), std::round(760.0f * m));
    const float linksH = H - linksY - std::round(28.0f * m);

    int hoverWaffe = -1;

    ImGui::SetNextWindowPos(ImVec2(linksX, linksY));
    ImGui::SetNextWindowSize(ImVec2(linksB, linksH));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, std::round(16.0f * m)));
    const ImGuiWindowFlags listeFlags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                                        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoTitleBar |
                                        ImGuiWindowFlags_NoBackground;
    if (ImGui::Begin("##werkbank_wechsler_liste", nullptr, listeFlags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float kartenB = ImGui::GetContentRegionAvail().x - std::round(8.0f * m);
        const float kartenH = std::round(154.0f * m);
        const float rund = std::round(12.0f * m);

        for (std::size_t idx = 0; idx < weapons.size(); ++idx) {
            const WeaponClass w = weapons[idx];
            const int wInt = static_cast<int>(w);
            const bool offen = ctx.isWeaponUnlocked(w);
            const bool imLoadout = w == equipped;
            const bool ausgewaehlt = ctx.switcherSelectedWeapon == wInt;
            const int abLevel = ctx.values.progress.weaponUnlockLevel[static_cast<std::size_t>(wInt)];
            const int teileAnzahl = static_cast<int>(partsOf(ctx.values, ctx.loadout.buildOf(w), w).size());
            const bool istFrisch = ctx.progress && ctx.isNewEntry(unseenKeyWeapon(w));

            const ImVec2 ka = ImGui::GetCursorScreenPos();
            const ImVec2 kb(ka.x + kartenB, ka.y + kartenH);
            ImGui::PushID(5400 + wInt);

            // Card background hit area FIRST with AllowOverlap so the inner action button
            // on top cleanly receives hover and clicks.
            const float btnB = std::round(142.0f * m);
            const float btnH = std::round(36.0f * m);
            const ImVec2 btnPos(kb.x - 18.0f * m - btnB, kb.y - 18.0f * m - btnH);

            ImGui::SetCursorScreenPos(ka);
            ImGui::SetNextItemAllowOverlap();
            const bool karteKlick = menuHotspot("##waffe_karte", ImVec2(kartenB, kartenH));
            ctx.recordCoord(std::string("weapon_") + weaponId(w));

            const bool karteUeber = menuNavVisible() ? ImGui::IsItemFocused()
                                                    : ImGui::IsMouseHoveringRect(ka, kb) && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows);
            if (karteUeber) {
                hoverWaffe = wInt;
                if (istFrisch) ctx.markSeen(unseenKeyWeapon(w));
            }
            const bool betont = ausgewaehlt || imLoadout;
            drawPanelBorder(dl, ka, kb, rund, !offen ? 0.80f : (betont ? 0.92f : 0.86f),
                               ausgewaehlt && offen, ausgewaehlt && offen ? 2.0f : (karteUeber ? 1.5f : 1.0f));
            if (ausgewaehlt && offen) {
                // Subtle gold glow border as in Mockup 2
                dl->AddRect(ImVec2(ka.x - 1.0f, ka.y - 1.0f), ImVec2(kb.x + 1.0f, kb.y + 1.0f),
                            styleColor(s.accent, 0.35f), rund + 1.0f, 0, 3.0f);
            }

            // Left half: weapon silhouette + LV X bottom-left
            const float silBereichB = std::round(kartenB * 0.43f);
            const float silH = std::round(78.0f * m);
            const char* sym = weaponIconName(w);
            const float ver = icons().aspectRatio(sym);
            const float drawH = std::min(silH, (silBereichB - 28.0f * m) / std::max(ver, 0.1f));
            const float silMitteX = ka.x + 18.0f * m + 0.5f * (silBereichB - 18.0f * m);
            const float silMitteY = ka.y + 0.48f * kartenH;
            menuIconCentered(dl, sym, silMitteX, silMitteY, drawH,
                             offen ? IM_COL32(236, 240, 246, 250) : IM_COL32(150, 158, 170, 96));
            if (!offen) {
                menuIconCentered(dl, "lock", silMitteX, silMitteY + 6.0f * m, std::round(32.0f * m),
                                 IM_COL32(224, 230, 240, 235));
            } else if (ctx.progress && ctx.values.progress.loaded) {
                const LevelInfo wl = weaponLevel(ctx.values.progress, ctx.progress->weapon(w).xp);
                const std::string lvStr = "LV " + std::to_string(wl.level);
                dl->AddText(fontBold(), 0.84f * s.fontSize, ImVec2(ka.x + 18.0f * m, kb.y - 30.0f * m),
                            styleColor(s.accentLight), lvStr.c_str());
            }

            // Right half: weapon name + badges + attachment count
            const float textX = ka.x + silBereichB + std::round(14.0f * m);
            const float nameG = 1.62f * s.fontSize;
            const std::string wName = Tw(ctx.values.baseWeapon(w).name);
            const ImVec2 nameGr = fontBold()->CalcTextSizeA(nameG, 10000.0f, 0.0f, wName.c_str());
            const float nameY = ka.y + std::round(24.0f * m);
            dl->AddText(fontBold(), nameG, ImVec2(textX, nameY),
                        offen ? BRIGHT_COL : IM_COL32(168, 175, 186, 210), wName.c_str());

            float badgeX = textX + nameGr.x + std::round(14.0f * m);
            if (imLoadout) {
                const char* badgeTxt = T("workbench.in_loadout", "IN LOADOUT");
                const float bgG = 0.74f * s.fontSize;
                const ImVec2 bGr = fontBold()->CalcTextSizeA(bgG, 10000.0f, 0.0f, badgeTxt);
                const float bh = std::round(26.0f * m);
                const float bb = bGr.x + 18.0f * m;
                const ImVec2 ba(badgeX, nameY + 0.5f * (nameGr.y - bh));
                dl->AddRectFilled(ba, ImVec2(ba.x + bb, ba.y + bh), styleColor(s.accent), 5.0f * m);
                dl->AddText(fontBold(), bgG, ImVec2(std::round(ba.x + 9.0f * m), std::round(ba.y + 0.5f * (bh - bGr.y))),
                            TEXT_DARK, badgeTxt);
                badgeX += bb + 8.0f * m;
            }
            if (istFrisch || (offen && hasNewPartsForWeapon(ctx, w))) {
                const float nh = 0.68f * s.fontSize;
                drawNewBadge(dl, badgeX, nameY + 0.5f * (nameGr.y - nh), nh);
            }

            // Subline (attachment count or locked hint)
            const float infoY = kb.y - std::round(42.0f * m);
            if (!offen) {
                const std::string spTxt = Tf("workbench.locked_unlocks_at_level", "LOCKED · UNLOCKS AT LEVEL {0}", {std::to_string(abLevel)});
                dl->AddText(fontBold(), 0.88f * s.fontSize, ImVec2(textX, nameY + nameGr.y + 10.0f * m),
                            IM_COL32(166, 174, 184, 215), spTxt.c_str());
            } else {
                const std::string teileTxt =
                    teileAnzahl == 0
                        ? T("workbench.no_attachments", "No attachments")
                        : (teileAnzahl == 1
                               ? T("workbench.k_1_attachment", "1 attachment")
                               : Tf("workbench.attachments", "{0} attachments", {std::to_string(teileAnzahl)}));
                dl->AddText(fontRegular(), 0.90f * s.fontSize, ImVec2(textX, infoY), MUTED_COL, teileTxt.c_str());
            }

            // Action button on the card (only for unlocked weapons!)
            bool aktionGeklickt = false;
            if (offen) {
                ImGui::SetCursorScreenPos(btnPos);
                if (imLoadout) {
                    if (drawPillButton("##karte_umbauen", T("workbench.modify", "MODIFY"), ImVec2(btnB, btnH),
                                         false, false, false, nullptr, "slot_conversion", 0.82f)) {
                        ctx.weapon = w;
                        ctx.page = WorkbenchPage::Modify;
                        ctx.popoverOpen = false;
                        aktionGeklickt = true;
                    }
                    ctx.recordCoord(std::string("wechsler_umbauen_") + weaponId(w));
                } else {
                    if (drawPillButton("##karte_ausruesten", T("workbench.select", "SELECT"), ImVec2(btnB, btnH),
                                         false, false, false, nullptr, nullptr, 0.82f)) {
                        equipWeapon(ctx, w);
                        ctx.page = WorkbenchPage::Loadout;
                        aktionGeklickt = true;
                    }
                    ctx.recordCoord(std::string("wechsler_ausruesten_") + weaponId(w));
                }
            }

            if (karteKlick && !aktionGeklickt) {
                ctx.switcherSelectedWeapon = wInt;
                ctx.weapon = w;
                if (istFrisch) ctx.markSeen(unseenKeyWeapon(w));
            }
            // Place cursor cleanly at the end of the card so the next card aligns properly.
            ImGui::SetCursorScreenPos(ImVec2(ka.x, kb.y));
            ImGui::Dummy(ImVec2(0.0f, 0.0f));
            ImGui::PopID();
        }

        // Only for test screenshots (--test-viele-waffen): placeholder cards for scroll verification.
        for (int i = 0; i < ctx.data.placeholderWeapons; ++i) {
            const ImVec2 ka = ImGui::GetCursorScreenPos();
            const ImVec2 kb(ka.x + kartenB, ka.y + kartenH);
            drawPanelBorder(dl, ka, kb, rund, 0.55f);
            const std::string pName = "Placeholder " + std::to_string(i + 1);
            dl->AddText(fontBold(), 1.3f * s.fontSize, ImVec2(ka.x + 24.0f * m, ka.y + 30.0f * m), MUTED_COL, pName.c_str());
            ImGui::Dummy(ImVec2(kartenB, kartenH));
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(3);

    // ===================== 3. RIGHT: 3D PREVIEW IN SPOTLIGHT + COMPACT COMPARISON CARD =====================
    const int zeigeIdx = (hoverWaffe >= 0 && hoverWaffe < WEAPON_COUNT)
                             ? hoverWaffe
                             : ((ctx.switcherSelectedWeapon >= 0 && ctx.switcherSelectedWeapon < WEAPON_COUNT)
                                    ? ctx.switcherSelectedWeapon
                                    : static_cast<int>(equipped));
    const WeaponClass zeigeWaffe = static_cast<WeaponClass>(std::clamp(zeigeIdx, 0, WEAPON_COUNT - 1));
    ctx.result.previewWeaponActive = true;
    ctx.result.previewWeapon = zeigeWaffe;

    const float buehneX = linksX + linksB + std::round(24.0f * m);
    const float buehneB = B - randX - buehneX;
    const float karteB = std::clamp(std::round(buehneB * 0.68f), std::round(360.0f * m), std::round(500.0f * m));
    const float karteH = std::round(396.0f * m);
    const float karteX = B - randX - karteB;
    const float karteY = H - std::round(32.0f * m) - karteH;

    // Free rotation & zoom on the upper-right 3D stage
    handleWeaponCamera(ctx, ImVec2(buehneX, headerH), ImVec2(B, karteY - 8.0f * m));

    // Compact comparison card bottom-right (exact match to Mockup 2)
    ImGui::SetNextWindowPos(ImVec2(karteX, karteY));
    ImGui::SetNextWindowSize(ImVec2(karteB, karteH));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    if (ImGui::Begin("##werkbank_wechsler_werte", nullptr, festFlags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 wa(karteX, karteY);
        const ImVec2 wb(karteX + karteB, karteY + karteH);
        const float pad = std::round(22.0f * m);
        drawPanelBorder(dl, wa, wb, std::round(12.0f * m), 0.90f, false, 1.2f);

        const bool zeigeFrei = ctx.isWeaponUnlocked(zeigeWaffe);
        const std::string kopf = Tw(ctx.values.baseWeapon(zeigeWaffe).name) + " · " + Tw(categoryName(weaponCategory(zeigeWaffe)));
        float kopfG = 1.22f * s.fontSize;
        ImVec2 kGr = fontBold()->CalcTextSizeA(kopfG, 10000.0f, 0.0f, kopf.c_str());
        if (kGr.x > karteB - 2.0f * pad && kGr.x > 1.0f) {
            kopfG *= std::clamp((karteB - 2.0f * pad) / kGr.x, 0.72f, 1.0f);
            kGr = fontBold()->CalcTextSizeA(kopfG, 10000.0f, 0.0f, kopf.c_str());
        }
        dl->AddText(fontBold(), kopfG, ImVec2(wa.x + pad, wa.y + std::round(18.0f * m)), BRIGHT_COL, kopf.c_str());

        const WeaponValues wZeige = computeWeapon(ctx.values, ctx.loadout.buildOf(zeigeWaffe), zeigeWaffe);
        const WeaponValues wBasis = computeWeapon(ctx.values, ctx.loadout.buildOf(equipped), equipped);
        const bool vergleiche = zeigeWaffe != equipped;
        // The six overview bars (shared widget with Modify, workbench_values.cpp).
        float y = wa.y + std::round(58.0f * m);
        drawCoreBarsBlock(ctx, dl, ImVec2(wa.x + pad, y), karteB - 2.0f * pad, wZeige, vergleiche ? &wBasis : nullptr, false);
        y += coreBarsBlockHeight(ctx);

        // Practical summary: TTK 25m · hits · magazine
        const PracticalStats ps = computePracticalStats(ctx.values, wZeige, 25.0f);
        char ttkBuf[32];
        std::snprintf(ttkBuf, sizeof(ttkBuf), "%.2f s", ps.ttkBody25m);
        const std::string ttkStr = ps.ttkBody25m <= 0.004f ? T("workbench_stats.instant", "Instant") : std::string(ttkBuf);
        const std::string praxisZeile = Tf("workbench.ttk_25m_hits_magazine", "TTK 25m: {0} · {1} hits · Magazine: {2}",
                                           {ttkStr, std::to_string(ps.bodyHits25m), std::to_string(ps.magazine)});
        float pG = 0.84f * s.fontSize;
        ImVec2 pGr = fontRegular()->CalcTextSizeA(pG, 10000.0f, 0.0f, praxisZeile.c_str());
        if (pGr.x > karteB - 2.0f * pad && pGr.x > 1.0f) {
            pG *= std::clamp((karteB - 2.0f * pad) / pGr.x, 0.72f, 1.0f);
        }
        dl->AddText(fontRegular(), pG, ImVec2(wa.x + pad, y + std::round(12.0f * m)), BRIGHT_COL, praxisZeile.c_str());

        // Bottom action buttons: EQUIP & MODIFY (and EQUIP) — NO Modify button for locked weapons!
        const float btnH = std::round(46.0f * m);
        const float btnY = wb.y - pad - btnH;
        const float availBtnB = karteB - 2.0f * pad;
        if (zeigeFrei) {
            if (zeigeWaffe != equipped) {
                const float gapBtn = std::round(10.0f * m);
                const float ausruestenB = std::round(availBtnB * 0.36f);
                const float umbauenB = availBtnB - ausruestenB - gapBtn;
                ImGui::SetCursorScreenPos(ImVec2(wa.x + pad, btnY));
                if (drawPillButton("##wechsler_ausruesten_unten", T("workbench.equip", "EQUIP"),
                                     ImVec2(ausruestenB, btnH), false, false, false, nullptr, nullptr, 0.86f)) {
                    equipWeapon(ctx, zeigeWaffe);
                    ctx.page = WorkbenchPage::Loadout;
                }
                ctx.recordCoord("wechsler_ausruesten");
                ImGui::SetCursorScreenPos(ImVec2(wa.x + pad + ausruestenB + gapBtn, btnY));
                if (drawPillButton("##wechsler_umbauen_unten", T("workbench.equip_modify", "EQUIP & MODIFY"),
                                     ImVec2(umbauenB, btnH), false, true, false, nullptr, nullptr, 0.86f)) {
                    equipWeapon(ctx, zeigeWaffe);
                    ctx.page = WorkbenchPage::Modify;
                    ctx.popoverOpen = false;
                }
                ctx.recordCoord("wechsler_ausruesten_umbauen");
            } else {
                ImGui::SetCursorScreenPos(ImVec2(wa.x + pad, btnY));
                if (drawPillButton("##wechsler_umbauen_voll", T("workbench.equip_modify", "EQUIP & MODIFY"),
                                     ImVec2(availBtnB, btnH), false, true, false, nullptr, nullptr, 0.92f)) {
                    ctx.weapon = zeigeWaffe;
                    ctx.page = WorkbenchPage::Modify;
                    ctx.popoverOpen = false;
                }
                ctx.recordCoord("wechsler_ausruesten_umbauen");
            }
        } else {
            // Locked weapon: lock banner, NO Modify button!
            const int abLvl = ctx.values.progress.weaponUnlockLevel[static_cast<std::size_t>(zeigeWaffe)];
            const std::string sperrTxt = Tf("workbench.locked_unlocks_at_level", "LOCKED · UNLOCKS AT LEVEL {0}", {std::to_string(abLvl)});
            const ImVec2 ba(wa.x + pad, btnY);
            const ImVec2 bb(wa.x + pad + availBtnB, btnY + btnH);
            dl->AddRectFilled(ba, bb, IM_COL32(28, 34, 42, 210), 6.0f * m);
            dl->AddRect(ba, bb, IM_COL32(74, 82, 94, 150), 6.0f * m);
            const float sh = 0.86f * s.fontSize;
            const ImVec2 tGr = fontBold()->CalcTextSizeA(0.86f * s.fontSize, 10000.0f, 0.0f, sperrTxt.c_str());
            const float ges = sh + 10.0f * m + tGr.x;
            const float sx = std::round(ba.x + 0.5f * (availBtnB - ges));
            menuIconAt(dl, "lock", sx, std::round(ba.y + 0.5f * (btnH - sh)), sh, MUTED_COL);
            dl->AddText(fontBold(), 0.86f * s.fontSize, ImVec2(sx + sh + 10.0f * m, std::round(ba.y + 0.5f * (btnH - tGr.y))),
                        MUTED_COL, sperrTxt.c_str());
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
}

} // namespace milly::workbench
