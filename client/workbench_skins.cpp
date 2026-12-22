// Workbench View 4: Skins & Charms Catalog Dock.
//
// Upper ~60%: completely free 3D weapon stage (free rotation & zoom for all 53 camos
// including animated/reactive skins as well as all 3D charms and trophies).
// Lower ~38%: full-width semi-transparent catalog dock with category pills
// (ALL, TACTICAL, DESIGN, METAL, ANIMATED, REACTIVE), toggle "Camos | Charms",
// large 2x6 preview tile grid with procedural pattern previews (ImDrawList) and
// right-side info / progress / equip panel.
#include "client/workbench_internal.h"

#include "client/menu_helpers.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace milly::workbench {

namespace {

// Truncates a UTF-8 string cleanly with "..." if it is wider than maxWidth.
std::string truncateDockText(ImFont* font, float size, const std::string& text, float maxWidth) {
    if (maxWidth <= 4.0f || text.empty()) return {};
    if (font->CalcTextSizeA(size, 10000.0f, 0.0f, text.c_str()).x <= maxWidth) return text;
    static const char* ELLIPSIS = "\xE2\x80\xA6";
    const float ellW = font->CalcTextSizeA(size, 10000.0f, 0.0f, ELLIPSIS).x;
    if (ellW >= maxWidth) return ELLIPSIS;
    std::size_t end = text.size();
    while (end > 0) {
        --end;
        while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xC0u) == 0x80u) --end;
        const std::string part = text.substr(0, end) + ELLIPSIS;
        if (font->CalcTextSizeA(size, 10000.0f, 0.0f, part.c_str()).x <= maxWidth) return part;
    }
    return ELLIPSIS;
}

inline ImU32 rgbaScale(int r, int g, int b, int a, float dim) {
    const int rr = std::clamp(static_cast<int>(static_cast<float>(r) * dim), 0, 255);
    const int gg = std::clamp(static_cast<int>(static_cast<float>(g) * dim), 0, 255);
    const int bb = std::clamp(static_cast<int>(static_cast<float>(b) * dim), 0, 255);
    return IM_COL32(rr, gg, bb, std::clamp(a, 0, 255));
}

inline ImU32 hexScale(unsigned int hex, float factor, int alpha = 255) {
    const int r = static_cast<int>((hex >> 16) & 0xFFu);
    const int g = static_cast<int>((hex >> 8) & 0xFFu);
    const int b = static_cast<int>(hex & 0xFFu);
    return rgbaScale(r, g, b, alpha, factor);
}

// Real GPU skin preview tile (from Renderer::updateSkinPreviews) or fallback.
void drawSkinTileReal(ImDrawList* dl, ImVec2 a, ImVec2 b, unsigned int texId, bool unlocked, float rounding) {
    if (texId != 0) {
        const ImU32 tint = unlocked ? IM_COL32(255, 255, 255, 255) : IM_COL32(126, 126, 126, 255);
        dl->AddImageRounded(ImTextureID(static_cast<std::uintptr_t>(texId)), a, b,
                            ImVec2(0.0f, 1.0f), ImVec2(1.0f, 0.0f), tint, rounding);
    } else {
        dl->AddRectFilled(a, b, unlocked ? IM_COL32(34, 40, 48, 255) : IM_COL32(20, 24, 30, 255), rounding);
    }
}

// Procedural preview tile for charms & trophy charms.
void drawCharmTilePattern(ImDrawList* dl, ImVec2 a, ImVec2 b, const AttachmentValues* part, bool unlocked) {
    const float h = b.y - a.y;
    const float dim = unlocked ? 1.0f : 0.48f;
    const float mx = 0.5f * (a.x + b.x);
    const float my = a.y + 0.42f * h;

    dl->PushClipRect(a, b, true);
    dl->AddRectFilledMultiColor(a, b, rgbaScale(28, 35, 46, 255, dim), rgbaScale(20, 26, 36, 255, dim),
                                rgbaScale(12, 16, 24, 255, dim), rgbaScale(18, 24, 32, 255, dim));

    if (!part) {
        dl->AddCircle(ImVec2(mx, my), h * 0.20f, rgbaScale(130, 142, 158, 120, dim), 24, 1.5f);
        menuIconCentered(dl, "cross", mx, my, h * 0.22f, rgbaScale(155, 166, 180, 180, dim));
        dl->PopClipRect();
        return;
    }

    const unsigned int hex = part->hasColor ? part->color : 0xD4AF37u;
    const bool isTrophy = part->id.rfind("trophy_", 0) == 0;
    // Soft background halo in the charm color.
    dl->AddCircleFilled(ImVec2(mx, my), h * 0.30f, hexScale(hex, dim, 52), 28);
    dl->AddCircle(ImVec2(mx, my), h * 0.26f, hexScale(hex, dim, isTrophy ? 190 : 120), 28, isTrophy ? 1.8f : 1.2f);

    const char* sym = "slot_charm";
    if (part->id == "trophy_juggernaut_helmet") sym = "enemy_juggernaut";
    else if (part->id == "trophy_red_barrel") sym = "barrel";
    else if (part->id == "trophy_sniper_round") sym = "enemy_sniper";
    else if (part->id == "trophy_bomber_detonator") sym = "enemy_bomber";
    else if (part->id == "trophy_hardcore_skull") sym = "hardcore";
    else if (part->id == "trophy_overdrive_hazard") sym = "warning";
    else if (part->id == "trophy_mini_cannon") sym = "trophy_mini_cannon";
    else if (isTrophy) sym = "trophy";

    menuIconCentered(dl, sym, mx, my, h * 0.36f, hexScale(hex, dim, 255));
    if (isTrophy) {
        const float th = std::max(12.0f, h * 0.14f);
        menuIconAt(dl, "trophy", a.x + 8.0f, a.y + 8.0f, th, rgbaScale(246, 198, 72, 230, dim));
    }
    dl->PopClipRect();
}

// Computes progress (0..1) and short text for the right-side info panel.
struct UnlockState {
    bool unlocked = true;
    float ratio = 1.0f;
    std::string statusText;
    std::string conditionText;
};

UnlockState computeUnlockState(const WorkbenchContext& ctx, WeaponClass weaponClass, const AttachmentValues* part, bool charm) {
    UnlockState out;
    if (!part) {
        out.unlocked = true;
        out.ratio = 1.0f;
        out.statusText = T("workbench.unlocked", "Unlocked");
        return out;
    }

    const Values& values = ctx.values;
    const Progress* f = ctx.progress;
    const bool weaponUnlocked = ctx.isWeaponUnlocked(weaponClass);
    out.unlocked = ctx.isPartUnlocked(weaponClass, part->id) && weaponUnlocked;
    if (out.unlocked || !f) {
        out.unlocked = true;
        out.ratio = 1.0f;
        out.statusText = T("workbench.unlocked", "Unlocked");
        return out;
    }

    if (!weaponUnlocked) {
        out.ratio = 0.0f;
        out.statusText = T("workbench.weapon_locked", "Weapon locked");
        out.conditionText = ctx.partLockReason(weaponClass, part->id);
        return out;
    }

    // 1. Check trophy charms.
    if (charm) {
        for (const TrophyChallenge& ta : values.progress.trophyChallenges) {
            if (ta.partId != part->id) continue;
            int current = 0;
            for (const auto& [tid, n] : f->trophyProgress) {
                if (tid == ta.partId) current = n;
            }
            const int target = std::max(ta.target, 1);
            out.ratio = std::clamp(static_cast<float>(current) / static_cast<float>(target), 0.0f, 1.0f);
            out.statusText = formatThousands(current) + " / " + formatThousands(target);
            out.conditionText = trophyLockReason(values, *f, part->id);
            return out;
        }
    }

    // 2. Check camo challenges.
    if (!charm) {
        for (const CamoChallenge& t : values.progress.camoChallenges) {
            if (t.partId != part->id) continue;
            if (t.allGold) {
                int current = 0;
                if (!t.prerequisite.empty()) {
                    for (const WeaponProgress& wf : f->weapons) {
                        bool all = true;
                        for (const std::string& req : t.prerequisite) {
                            if (std::find(wf.unlockedCamos.begin(), wf.unlockedCamos.end(), req) == wf.unlockedCamos.end()) {
                                all = false;
                                break;
                            }
                        }
                        current += all ? 1 : 0;
                    }
                }
                out.ratio = std::clamp(static_cast<float>(current) / static_cast<float>(WEAPON_COUNT), 0.0f, 1.0f);
                out.statusText = std::to_string(current) + " / " + std::to_string(WEAPON_COUNT);
                out.conditionText = ctx.partLockReason(weaponClass, part->id);
                return out;
            }
            const WeaponProgress& wf = f->weapon(weaponClass);
            bool ready = true;
            for (const std::string& prev : t.prerequisite) {
                if (std::find(wf.unlockedCamos.begin(), wf.unlockedCamos.end(), prev) == wf.unlockedCamos.end()) {
                    ready = false;
                    break;
                }
            }
            if (!ready) {
                out.ratio = 0.0f;
                out.statusText = T("progress.unlock_the_camos_before_it", "unlock the camos before it first");
                out.conditionText = ctx.partLockReason(weaponClass, part->id);
                return out;
            }
            int current = 0;
            for (const auto& [tid, n] : wf.camoProgress) {
                if (tid == t.partId) current = n;
            }
            const int target = std::max(t.target, 1);
            out.ratio = std::clamp(static_cast<float>(current) / static_cast<float>(target), 0.0f, 1.0f);
            out.statusText = formatThousands(current) + " / " + formatThousands(target);
            out.conditionText = ctx.partLockReason(weaponClass, part->id);
            return out;
        }
    }

    // 3. Weapon-level or player-level unlock.
    const int atWeapon = partUnlockWeaponLevel(values, weaponClass, part->id);
    if (atWeapon > 1) {
        const int current = weaponLevel(values.progress, f->weapon(weaponClass).xp).level;
        out.ratio = std::clamp(static_cast<float>(current) / static_cast<float>(atWeapon), 0.0f, 1.0f);
        out.statusText = ctx.partLockReason(weaponClass, part->id);
        return out;
    }
    const int atPlayer = partUnlockPlayerLevel(values, part->id);
    if (atPlayer > 0) {
        const int current = playerLevel(values.progress, f->playerXp).level;
        out.ratio = std::clamp(static_cast<float>(current) / static_cast<float>(atPlayer), 0.0f, 1.0f);
        out.statusText = ctx.partLockReason(weaponClass, part->id);
        return out;
    }

    out.ratio = 0.0f;
    out.statusText = ctx.partLockReason(weaponClass, part->id);
    return out;
}

const char* skinPillText(int filter) {
    switch (filter) {
    case 0: return T("workbench.tactical_3", "TACTICAL");
    case 1: return T("workbench.design_2", "DESIGN");
    case 2: return T("workbench.metal_2", "METAL");
    case 3: return T("workbench.animated_2", "ANIMATED");
    case 4: return T("workbench.reactive_2", "REACTIVE");
    default: return T("workbench.all_2", "ALL");
    }
}

} // namespace

void drawWorkbenchSkins(WorkbenchContext& ctx) {
    const Values& werte = ctx.values;
    const Style& s = ctx.st;
    const WeaponClass klasse = ctx.weapon;
    Build& bau = ctx.loadout.buildOf(klasse);
    const float m = ctx.m;
    const float W = ctx.windowSize.x;
    const float H = ctx.windowSize.y;
    const bool waffeGesperrt = !ctx.isWeaponUnlocked(klasse);

    // 1. Shared weapon header (identical to View 3).
    const float headerH = drawWeaponHeader(ctx);

    // Respect test toggle for charm view.
    if (ctx.data.testCharms && !ctx.charmMode) {
        ctx.charmMode = true;
    }
    const Slot zielSlot = ctx.charmMode ? Slot::Charm : Slot::Cosmetic;
    ctx.activeSlot = static_cast<int>(zielSlot);
    ctx.skinCategoryFilter = std::clamp(ctx.skinCategoryFilter, -1, SKIN_CATEGORY_COUNT - 1);

    // 2. Geometry of the lower ~38% catalog dock (upper ~60% remains 100% free 3D stage!).
    const float padX = std::round(28.0f * m);
    const float padUnten = std::round(16.0f * m);
    const float dockH = std::clamp(std::round(H * 0.385f), std::round(256.0f * m), std::round(426.0f * m));
    const float dockY = H - dockH - padUnten;
    const float dockW = W - 2.0f * padX;

    // 3. Collect all skins / charms for this weapon & compute category counts.
    const std::vector<const AttachmentValues*> alleTeile = partsFor(werte, klasse);
    std::array<int, SKIN_CATEGORY_COUNT> katGesamt{}, katFrei{};
    std::array<bool, SKIN_CATEGORY_COUNT> katNeu{};
    int alleGesamt = 0, alleFrei = 0;
    bool alleNeu = false;

    std::vector<const AttachmentValues*> gefiltert;
    for (const AttachmentValues* a : alleTeile) {
        if (a->slot != zielSlot) continue;
        const bool offen = ctx.isPartUnlocked(klasse, a->id) && !waffeGesperrt;
        const bool frisch = offen && ctx.isNewEntry(unseenKeyPart(klasse, a->id));
        ++alleGesamt;
        if (offen) ++alleFrei;
        if (frisch) alleNeu = true;

        if (!ctx.charmMode) {
            const int ki = std::clamp(static_cast<int>(a->skinCategory), 0, SKIN_CATEGORY_COUNT - 1);
            ++katGesamt[static_cast<std::size_t>(ki)];
            if (offen) ++katFrei[static_cast<std::size_t>(ki)];
            if (frisch) katNeu[static_cast<std::size_t>(ki)] = true;
            if (ctx.skinCategoryFilter >= 0 && ki != ctx.skinCategoryFilter) continue;
        }
        gefiltert.push_back(a);
    }

    // Initialize current selection in info panel sensibly (equipped part or first visible).
    const std::string& ausgeruestetId = bau.in(zielSlot);
    auto idPasstZuSlot = [&](const std::string& id) -> bool {
        if (id.empty()) return true; // "Default" / "No Charm"
        const AttachmentValues* a = findAttachment(werte, id, klasse);
        return a != nullptr && a->slot == zielSlot;
    };
    if (!idPasstZuSlot(ctx.skinSelectedId)) {
        ctx.skinSelectedId = ausgeruestetId;
    }

    std::string vorschauId = ausgeruestetId;
    bool hatVorschau = false;
    bool hoveredStandard = false;
    const AttachmentValues* hoveredTeil = nullptr;

    // 4. Draw full-width catalog dock.
    const ImGuiWindowFlags dockFlags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;

    ImGui::SetNextWindowPos(ImVec2(padX, dockY));
    ImGui::SetNextWindowSize(ImVec2(dockW, dockH));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    if (ImGui::Begin("##werkbank_skins_dock", nullptr, dockFlags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 dockMin(padX, dockY);
        const ImVec2 dockMax(padX + dockW, dockY + dockH);
        const float rund = std::round(10.0f * m);

        // Dark semi-transparent dock housing with fine border (as in Mockup 4).
        dl->AddRectFilled(ImVec2(dockMin.x + 2.0f * m, dockMin.y + 4.0f * m),
                          ImVec2(dockMax.x + 2.0f * m, dockMax.y + 4.0f * m), IM_COL32(0, 0, 0, 115), rund);
        dl->AddRectFilled(dockMin, dockMax, IM_COL32(15, 20, 28, 232), rund);
        dl->AddRect(dockMin, dockMax, IM_COL32(66, 78, 94, 210), rund, 0, 1.2f * m);

        const float pad = std::round(14.0f * m);
        const float kopfH = std::round(44.0f * m);
        const float trennY = dockY + kopfH;
        dl->AddLine(ImVec2(dockMin.x + 1.0f, trennY), ImVec2(dockMax.x - 1.0f, trennY), IM_COL32(58, 70, 86, 185));

        // --- Dock header: left category pills, right toggle "Camos | Charms" ---
        const float pillH = std::round(28.0f * m);
        const float pillY = dockY + std::round(0.5f * (kopfH - pillH));
        const float pillG = 0.78f * s.fontSize;

        // Measure right side first so the left pills always fit cleanly.
        const char* lblTarn = T("workbench.camos_2", "Camos");
        const char* lblAnh = T("workbench.charms", "Charms");
        const float swG = 0.84f * s.fontSize;
        const float swTarnB = fontBold()->CalcTextSizeA(swG, 10000.0f, 0.0f, lblTarn).x;
        const float swAnhB = fontBold()->CalcTextSizeA(swG, 10000.0f, 0.0f, lblAnh).x;
        const float toggleW = std::round(44.0f * m);
        const float toggleH = std::round(22.0f * m);
        const float swGap = std::round(10.0f * m);
        const float switchGesB = swTarnB + swGap + toggleW + swGap + swAnhB;
        const float switchX = dockMax.x - pad - switchGesB;

        // Toggle "Camos  (O  )  Charms" (as in Mockup 4).
        {
            const float mitteY = dockY + 0.5f * kopfH;
            ImGui::SetCursorScreenPos(ImVec2(switchX, dockY + 4.0f * m));
            if (menuHotspot("##dock_tarn_btn", ImVec2(swTarnB + 4.0f * m, kopfH - 8.0f * m))) {
                if (ctx.charmMode) {
                    ctx.charmMode = false;
                    ctx.skinSelectedId = bau.in(Slot::Cosmetic);
                }
            }
            ctx.recordCoord("dock_tarnmuster");
            const bool tarnUeber = ImGui::IsItemHovered();
            dl->AddText(fontBold(), swG, ImVec2(std::round(switchX), std::round(mitteY - 0.5f * swG)),
                        !ctx.charmMode ? styleColor(s.accentLight) : (tarnUeber ? BRIGHT_COL : MUTED_COL), lblTarn);

            const float togX = switchX + swTarnB + swGap;
            const float togY = std::round(mitteY - 0.5f * toggleH);
            ImGui::SetCursorScreenPos(ImVec2(togX, togY));
            if (menuHotspot("##dock_mode_toggle", ImVec2(toggleW, toggleH))) {
                ctx.charmMode = !ctx.charmMode;
                ctx.skinSelectedId = bau.in(ctx.charmMode ? Slot::Charm : Slot::Cosmetic);
            }
            const bool togUeber = ImGui::IsItemHovered();
            dl->AddRectFilled(ImVec2(togX, togY), ImVec2(togX + toggleW, togY + toggleH),
                              IM_COL32(28, 36, 48, 240), toggleH * 0.5f);
            dl->AddRect(ImVec2(togX, togY), ImVec2(togX + toggleW, togY + toggleH),
                        togUeber ? styleColor(s.accent, 0.9f) : IM_COL32(90, 104, 122, 200), toggleH * 0.5f);
            const float knopfT = styleSmooth(ImGui::GetID("dock_toggle_anim"), ctx.charmMode ? 1.0f : 0.0f);
            const float kRad = 0.38f * toggleH;
            const float kx = togX + kRad + 3.5f * m + knopfT * (toggleW - 2.0f * (kRad + 3.5f * m));
            dl->AddCircleFilled(ImVec2(kx, togY + 0.5f * toggleH), kRad, styleColor(s.accentLight), 18);

            const float anhX = togX + toggleW + swGap;
            ImGui::SetCursorScreenPos(ImVec2(anhX, dockY + 4.0f * m));
            if (menuHotspot("##dock_anh_btn", ImVec2(swAnhB + 4.0f * m, kopfH - 8.0f * m))) {
                if (!ctx.charmMode) {
                    ctx.charmMode = true;
                    ctx.skinSelectedId = bau.in(Slot::Charm);
                }
            }
            ctx.recordCoord("dock_anhaenger");
            const bool anhUeber = ImGui::IsItemHovered();
            dl->AddText(fontBold(), swG, ImVec2(std::round(anhX), std::round(mitteY - 0.5f * swG)),
                        ctx.charmMode ? styleColor(s.accentLight) : (anhUeber ? BRIGHT_COL : MUTED_COL), lblAnh);
        }

        // Left: category pills (camo mode) or charm header.
        float px = dockMin.x + pad;
        if (!ctx.charmMode) {
            const float gap = std::round(7.0f * m);
            const float maxLinksX = switchX - std::round(16.0f * m);
            for (int i = 0; i <= SKIN_CATEGORY_COUNT; ++i) {
                const int filter = i - 1;
                std::string label = skinPillText(filter);
                if (filter < 0) label += " (" + std::to_string(alleGesamt) + ")";
                const ImVec2 ts = fontBold()->CalcTextSizeA(pillG, 10000.0f, 0.0f, label.c_str());
                const float pb = std::ceil(ts.x) + std::round(22.0f * m);
                if (px + pb > maxLinksX) break;

                const ImVec2 pa(px, pillY);
                const ImVec2 pc(px + pb, pillY + pillH);
                ImGui::SetCursorScreenPos(pa);
                ImGui::PushID(7200 + i);
                const bool klick = menuHotspot("##skin_pill", ImVec2(pb, pillH));
                ImGui::PopID();
                if (klick) ctx.skinCategoryFilter = filter;

                const bool aktiv = ctx.skinCategoryFilter == filter;
                const bool ueber = ImGui::IsItemHovered();
                const ImU32 bg = aktiv ? styleColor(s.accent, 0.96f)
                                       : (ueber ? IM_COL32(38, 48, 62, 235) : IM_COL32(22, 29, 39, 210));
                const ImU32 rand = aktiv ? styleColor(s.accentLight) : (ueber ? styleColor(s.accent, 0.7f) : IM_COL32(72, 84, 100, 185));
                dl->AddRectFilled(pa, pc, bg, pillH * 0.45f);
                dl->AddRect(pa, pc, rand, pillH * 0.45f, 0, 1.0f);
                dl->AddText(fontBold(), pillG,
                            ImVec2(std::round(pa.x + 0.5f * (pb - ts.x)), std::round(pa.y + 0.5f * (pillH - ts.y))),
                            aktiv ? TEXT_DARK : (ueber ? BRIGHT_COL : MUTED_COL), label.c_str());

                const bool hatNeu = (filter >= 0 && katNeu[static_cast<std::size_t>(filter)]) ||
                                    (filter < 0 && alleNeu && ctx.skinCategoryFilter != -1);
                if (hatNeu) {
                    dl->AddCircleFilled(ImVec2(pc.x - 4.0f * m, pa.y + 4.0f * m), 3.2f * m, styleColor(s.accentLight), 10);
                }
                if (ueber) {
                    const char* voll = filter < 0 ? T("workbench.all_camos", "All Camos")
                                                  : Tw(skinCategoryName(static_cast<SkinCategory>(filter)));
                    const int ges = filter < 0 ? alleGesamt : katGesamt[static_cast<std::size_t>(filter)];
                    const int fr = filter < 0 ? alleFrei : katFrei[static_cast<std::size_t>(filter)];
                    if (ctx.progress) {
                        ImGui::SetTooltip("%s", Tf("workbench.of_unlocked", "{0}\n{1} of {2} unlocked",
                                                   {voll, std::to_string(fr), std::to_string(ges)})
                                                    .c_str());
                    } else {
                        ImGui::SetTooltip("%s", Tf("workbench.camos", "{0}\n{1} camos",
                                                   {voll, std::to_string(ges)})
                                                    .c_str());
                    }
                }
                px += pb + gap;
            }
            // Compact counter "X / Y unlocked" if there is still room to the right of the pills.
            if (ctx.progress) {
                const std::string zaehler = Tf("workbench.unlocked_2", "{0} / {1} unlocked",
                                               {std::to_string(alleFrei), std::to_string(alleGesamt)});
                const ImVec2 zTs = fontRegular()->CalcTextSizeA(pillG, 10000.0f, 0.0f, zaehler.c_str());
                if (px + zTs.x + 12.0f * m < maxLinksX) {
                    dl->AddText(fontRegular(), pillG,
                                ImVec2(std::round(px + 6.0f * m), std::round(dockY + 0.5f * (kopfH - zTs.y))),
                                MUTED_COL, zaehler.c_str());
                }
            }
        } else {
            const std::string titel = std::string(lblAnh) + " (" + std::to_string(alleGesamt) + ")";
            dl->AddText(fontBold(), swG, ImVec2(std::round(px), std::round(dockY + 0.5f * (kopfH - swG))),
                        styleColor(s.accentLight), titel.c_str());
            if (ctx.progress) {
                const float tw = fontBold()->CalcTextSizeA(swG, 10000.0f, 0.0f, titel.c_str()).x;
                const std::string zaehler = Tf("workbench.unlocked_2", "{0} / {1} unlocked",
                                               {std::to_string(alleFrei), std::to_string(alleGesamt)});
                dl->AddText(fontRegular(), pillG,
                            ImVec2(std::round(px + tw + 14.0f * m), std::round(dockY + 0.5f * (kopfH - pillG))),
                            MUTED_COL, zaehler.c_str());
            }
        }

        // --- Dock main area: left 2x6 tile grid (~76%), right info panel (~24%) ---
        const float bodyY = trennY + pad;
        const float bodyH = std::max(80.0f, dockMax.y - pad - bodyY);
        const float infoW = std::clamp(std::round(dockW * 0.235f), std::round(240.0f * m), std::round(370.0f * m));
        const float trennX = dockMax.x - pad - infoW - std::round(12.0f * m);
        const float gridW = std::max(240.0f, trennX - (dockMin.x + pad) - std::round(12.0f * m));

        dl->AddLine(ImVec2(trennX, trennY + 1.0f), ImVec2(trennX, dockMax.y - 1.0f), IM_COL32(58, 70, 86, 175));

        // --- Left: 2x6 visual tile grid (12 large cards visible at once, smooth scroll) ---
        ImGui::SetCursorScreenPos(ImVec2(dockMin.x + pad, bodyY));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        if (ImGui::BeginChild("##dock_kachel_raster", ImVec2(gridW, bodyH), ImGuiChildFlags_NavFlattened)) {
            ImDrawList* gdl = ImGui::GetWindowDrawList();
            // List of tiles: entry 0 = Default (only in "ALL" or charm mode), then all filtered.
            struct TileEntry {
                const AttachmentValues* part = nullptr; // nullptr = Default / No Charm
            };
            std::vector<TileEntry> tiles;
            if (ctx.charmMode || ctx.skinCategoryFilter < 0) {
                tiles.push_back({nullptr});
            }
            for (const AttachmentValues* a : gefiltert) {
                tiles.push_back({a});
            }

            const float availW = ImGui::GetContentRegionAvail().x;
            constexpr int COLS = 6;
            const float gapX = std::round(10.0f * m);
            const float gapY = std::round(10.0f * m);
            const float scrollReserve = (tiles.size() > 12u) ? (ImGui::GetStyle().ScrollbarSize + 2.0f * m) : 0.0f;
            const float tileW = std::floor((availW - scrollReserve - gapX * static_cast<float>(COLS - 1) - 4.0f * m) /
                                           static_cast<float>(COLS));
            const float tileH = std::max(std::round(74.0f * m), std::floor((bodyH - gapY - 2.0f * m) / 2.0f));
            const float nameG = 0.80f * s.fontSize;
            const float tileRound = std::round(7.0f * m);

            if (tiles.empty()) {
                const ImVec2 p = ImGui::GetCursorScreenPos();
                gdl->AddText(fontRegular(), s.fontSize * 0.94f, ImVec2(p.x + 6.0f * m, p.y + 10.0f * m), MUTED_COL,
                             T("workbench.no_camos_in_this_category", "No camos in this category."));
            } else {
                const ImVec2 start = ImGui::GetCursorScreenPos();
                const bool hatTestFokus = !ctx.data.testPreviewPart.empty() && ctx.data.testPreviewPart != "ui_aus";
                const std::string effektiveAuswahl =
                    hatTestFokus ? (ctx.data.testPreviewPart == "-" ? std::string() : ctx.data.testPreviewPart)
                                 : (ctx.skinSelectedId.empty() ? ausgeruestetId : ctx.skinSelectedId);
                for (std::size_t idx = 0; idx < tiles.size(); ++idx) {
                    const AttachmentValues* a = tiles[idx].part;
                    const std::string id = a ? a->id : std::string();
                    const bool offen = !a || (ctx.isPartUnlocked(klasse, id) && !waffeGesperrt);
                    const bool angebaut = ausgeruestetId == id;
                    const bool ausgewaehlt = effektiveAuswahl == id;

                    const int sp = static_cast<int>(idx % COLS);
                    const int rh = static_cast<int>(idx / COLS);
                    const ImVec2 ka(start.x + static_cast<float>(sp) * (tileW + gapX),
                                    start.y + static_cast<float>(rh) * (tileH + gapY));
                    const ImVec2 kb(ka.x + tileW, ka.y + tileH);

                    ImGui::SetCursorScreenPos(ka);
                    ImGui::PushID(static_cast<int>(idx));
                    const bool klick = menuHotspot("##skin_tile", ImVec2(tileW, tileH));
                    ImGui::PopID();
                    ctx.recordCoord(a ? ("teil_" + id) : "teil_nichts");

                    const bool ueber = ImGui::IsItemHovered();
                    const std::string neuKey = a ? unseenKeyPart(klasse, id) : std::string();
                    if (ueber) {
                        vorschauId = id;
                        hatVorschau = true;
                        hoveredTeil = a;
                        hoveredStandard = (a == nullptr);
                        if (a) ctx.markSeen(neuKey);
                    }
                    if (klick) {
                        ctx.skinSelectedId = id;
                        if (offen) {
                            if (bau.in(zielSlot) != id) {
                                bau.in(zielSlot) = id;
                                ctx.result.buildChanged = true;
                                if (!id.empty()) {
                                    ctx.result.installed = true;
                                    ctx.result.installedSlot = static_cast<int>(zielSlot);
                                }
                            }
                        }
                    }

                    // Real GPU skin texture or charm preview across the entire tile.
                    const ImVec2 innenA(ka.x + 1.5f, ka.y + 1.5f);
                    const ImVec2 innenB(kb.x - 1.5f, kb.y - 1.5f);
                    if (ctx.charmMode) {
                        drawCharmTilePattern(gdl, innenA, innenB, a, offen);
                    } else {
                        drawSkinTileReal(gdl, innenA, innenB, ctx.skinPreviewTexture(id), offen,
                                         std::max(0.0f, tileRound - 1.5f));
                    }

                    // Dark gradient strip at bottom for crisp name legibility.
                    const float balkenH = std::round(28.0f * m);
                    gdl->AddRectFilledMultiColor(ImVec2(innenA.x, kb.y - balkenH - 8.0f * m), innenB,
                                                 IM_COL32(8, 12, 18, 0), IM_COL32(8, 12, 18, 0),
                                                 IM_COL32(8, 12, 18, 228), IM_COL32(8, 12, 18, 228));

                    // Left gold accent bar on active/equipped skin (as in Mockup 4).
                    if (angebaut || ausgewaehlt) {
                        gdl->AddRectFilled(ImVec2(innenA.x, innenA.y + 2.0f),
                                           ImVec2(innenA.x + std::max(3.0f, 4.0f * m), innenB.y - 2.0f),
                                           angebaut ? styleColor(s.accentLight) : styleColor(s.accent, 0.78f));
                    }

                    // Tile border (gold glow on selection/hover/equipped).
                    const bool hervorgehoben = ueber || ausgewaehlt || angebaut;
                    if (ausgewaehlt || ueber) {
                        gdl->AddRect(ImVec2(ka.x - 1.5f, ka.y - 1.5f), ImVec2(kb.x + 1.5f, kb.y + 1.5f),
                                     styleColor(s.accent, 0.28f), tileRound + 1.0f, 0, 3.5f * m);
                    }
                    const ImU32 randCol = (ausgewaehlt || ueber) ? styleColor(s.accentLight)
                                                                 : (angebaut ? styleColor(s.accent, 0.92f)
                                                                             : IM_COL32(74, 88, 106, offen ? 195 : 115));
                    gdl->AddRect(ka, kb, randCol, tileRound, 0, hervorgehoben ? std::max(1.8f, 2.0f * m) : 1.1f);

                    // Status badges top-right: checkmark (equipped) or lock (locked).
                    if (angebaut) {
                        const float br = std::round(10.0f * m);
                        const ImVec2 bc(kb.x - br - 5.0f * m, ka.y + br + 5.0f * m);
                        gdl->AddCircleFilled(bc, br, styleColor(s.accent, 0.95f), 16);
                        menuIconCentered(gdl, "check", bc.x, bc.y, br * 1.15f, TEXT_DARK);
                    } else if (!offen) {
                        const float lh = std::round(13.0f * m);
                        const ImVec2 la(kb.x - lh - 10.0f * m, ka.y + 5.0f * m);
                        gdl->AddRectFilled(la, ImVec2(kb.x - 5.0f * m, la.y + lh + 6.0f * m), IM_COL32(10, 14, 20, 210), 4.0f * m);
                        menuIconAt(gdl, "lock", la.x + 2.5f * m, la.y + 3.0f * m, lh, MUTED_COL);
                    }

                    // NEW badge top-left if newly unlocked.
                    if (a && offen && ctx.isNewEntry(neuKey)) {
                        const float nh = std::round(0.58f * s.fontSize);
                        drawNewBadge(gdl, ka.x + 7.0f * m, ka.y + 6.0f * m, nh);
                    }

                    // Name bottom-left on the tile.
                    const std::string kachelName =
                        a ? Tw(a->name)
                          : std::string(ctx.charmMode ? T("workbench.no_charm", "No Charm")
                                                           : T("workbench.default_2", "Default"));
                    const std::string kurzName = truncateDockText(fontBold(), nameG, kachelName, tileW - 16.0f * m);
                    gdl->AddText(fontBold(), nameG,
                                 ImVec2(std::round(ka.x + 9.0f * m), std::round(kb.y - nameG - 7.0f * m)),
                                 offen ? BRIGHT_COL : MUTED_COL, kurzName.c_str());
                }
                const int rows = static_cast<int>((tiles.size() + COLS - 1) / COLS);
                const float totalH = static_cast<float>(rows) * (tileH + gapY) - gapY + 4.0f * m;
                ImGui::SetCursorScreenPos(ImVec2(start.x, start.y + totalH));
                ImGui::Dummy(ImVec2(1.0f, 1.0f));
            }
        }
        ImGui::EndChild();
        ImGui::PopStyleVar();

        // Simulate screenshot preview if requested via CLI.
        if (!hatVorschau && !ctx.data.testPreviewPart.empty() && ctx.data.testPreviewPart != "ui_aus") {
            if (ctx.data.testPreviewPart == "-") {
                vorschauId.clear();
                hatVorschau = true;
                hoveredStandard = true;
            } else if (const AttachmentValues* tp = findAttachment(werte, ctx.data.testPreviewPart, klasse);
                       tp && tp->slot == zielSlot) {
                vorschauId = tp->id;
                hatVorschau = true;
                hoveredTeil = tp;
            }
        }

        if (hatVorschau) {
            ctx.result.previewActive = true;
            ctx.result.previewSlot = static_cast<int>(zielSlot);
            ctx.result.previewPart = vorschauId;
        }

        // --- Right: info, progress & equip panel (as in Mockup 4!) ---
        const AttachmentValues* fokusTeil = nullptr;
        if (hatVorschau) {
            fokusTeil = hoveredStandard ? nullptr : hoveredTeil;
        } else if (!ctx.skinSelectedId.empty()) {
            fokusTeil = findAttachment(werte, ctx.skinSelectedId, klasse);
            if (fokusTeil && fokusTeil->slot != zielSlot) fokusTeil = nullptr;
        } else if (!ausgeruestetId.empty()) {
            fokusTeil = findAttachment(werte, ausgeruestetId, klasse);
        } else if (!gefiltert.empty()) {
            fokusTeil = gefiltert.front();
        }

        const std::string fokusId = fokusTeil ? fokusTeil->id : std::string();
        const float infoX = trennX + std::round(14.0f * m);
        const float infoB = dockMax.x - pad - infoX;
        float iy = bodyY;

        // 1. Large title
        const std::string fokusName =
            fokusTeil ? Tw(fokusTeil->name)
                      : std::string(ctx.charmMode ? T("workbench.no_charm", "No Charm")
                                                       : T("workbench.default_2", "Default"));
        const float titelG = 1.24f * s.fontSize;
        const std::string titelKurz = truncateDockText(fontBold(), titelG, fokusName, infoB);
        dl->AddText(fontBold(), titelG, ImVec2(std::round(infoX), std::round(iy)), BRIGHT_COL, titelKurz.c_str());
        iy += titelG + std::round(6.0f * m);

        // 2. Category / style tag
        const char* katTag = nullptr;
        if (fokusTeil) {
            if (ctx.charmMode) {
                const bool istTrophaee = fokusTeil->id.rfind("trophy_", 0) == 0;
                katTag = istTrophaee ? T("workbench.trophy_charm", "Trophy Charm")
                                     : T("workbench.player_level_charm", "Player Level Charm");
            } else {
                katTag = Tw(skinCategoryName(fokusTeil->skinCategory));
            }
        }
        if (katTag && katTag[0] != '\0') {
            const float tagG = 0.72f * s.fontSize;
            const ImVec2 tTs = fontBold()->CalcTextSizeA(tagG, 10000.0f, 0.0f, katTag);
            const float tagH = std::round(20.0f * m);
            const float tagB = std::min(infoB, tTs.x + 14.0f * m);
            dl->AddRectFilled(ImVec2(infoX, iy), ImVec2(infoX + tagB, iy + tagH), IM_COL32(30, 38, 50, 220), 4.0f * m);
            dl->AddRect(ImVec2(infoX, iy), ImVec2(infoX + tagB, iy + tagH), styleColor(s.accent, 0.55f), 4.0f * m);
            dl->AddText(fontBold(), tagG, ImVec2(std::round(infoX + 7.0f * m), std::round(iy + 0.5f * (tagH - tTs.y))),
                        styleColor(s.accentLight), katTag);
            iy += tagH + std::round(8.0f * m);
        }

        // 3. Description
        const float aktionH = std::round(42.0f * m);
        const float aktionY = dockMax.y - pad - aktionH;
        const float statusBereichH = std::round(46.0f * m);
        const float statusY = aktionY - statusBereichH - std::round(10.0f * m);

        const std::string beschreibung =
            fokusTeil ? Tw(fokusTeil->description)
                      : std::string(ctx.charmMode ? T("workbench.no_charm_attached_to_the", "No charm attached to the weapon.")
                                                       : T("workbench.the_weapon_s_untouched_factory", "The weapon's untouched factory finish."));
        if (!beschreibung.empty() && statusY > iy + 12.0f * m) {
            dl->PushClipRect(ImVec2(infoX, iy), ImVec2(infoX + infoB, statusY - 4.0f * m), true);
            dl->AddText(fontRegular(), 0.84f * s.fontSize, ImVec2(std::round(infoX), std::round(iy)), MUTED_COL,
                        beschreibung.c_str(), nullptr, infoB);
            dl->PopClipRect();
        }

        // 4. Unlock status & progress bar
        const UnlockState stand = computeUnlockState(ctx, klasse, fokusTeil, ctx.charmMode);
        {
            const float stG = 0.82f * s.fontSize;
            const float sh = std::round(14.0f * m);
            float sx = infoX;
            if (stand.unlocked) {
                menuIconAt(dl, "check", sx, statusY + 0.5f * (stG - sh), sh, styleColor(s.accentLight));
                sx += icons().width("check", sh) + 6.0f * m;
            } else {
                menuIconAt(dl, "lock", sx, statusY + 0.5f * (stG - sh), sh, MUTED_COL);
                sx += icons().width("lock", sh) + 6.0f * m;
            }
            const std::string stKurz = truncateDockText(fontBold(), stG, Tw(stand.statusText), std::max(30.0f, infoX + infoB - sx));
            dl->AddText(fontBold(), stG, ImVec2(std::round(sx), std::round(statusY)),
                        stand.unlocked ? styleColor(s.accentLight) : BRIGHT_COL, stKurz.c_str());

            const float balkenY = statusY + stG + std::round(7.0f * m);
            const float balkenH = std::round(5.0f * m);
            dl->AddRectFilled(ImVec2(infoX, balkenY), ImVec2(infoX + infoB, balkenY + balkenH), IM_COL32(36, 44, 56, 235), 2.5f * m);
            const float fuellB = infoB * std::clamp(stand.ratio, 0.0f, 1.0f);
            if (fuellB > 1.0f) {
                dl->AddRectFilled(ImVec2(infoX, balkenY), ImVec2(infoX + fuellB, balkenY + balkenH),
                                  stand.unlocked ? styleColor(s.accent) : styleColor(s.accentLight, 0.85f), 2.5f * m);
            }
            if (!stand.unlocked && !stand.conditionText.empty()) {
                const float bedG = 0.72f * s.fontSize;
                const std::string bedKurz = truncateDockText(fontRegular(), bedG, Tw(stand.conditionText), infoB);
                dl->AddText(fontRegular(), bedG, ImVec2(std::round(infoX), std::round(balkenY + balkenH + 4.0f * m)),
                            MUTED_COL, bedKurz.c_str());
            }
        }

        // 5. Main action button: EQUIP (gold) / REMOVE / LOCKED / EQUIPPED.
        const bool fokusAusgeruestet = ausgeruestetId == fokusId;
        const bool kannAktion = stand.unlocked && !(fokusId.empty() && fokusAusgeruestet);
        const char* aktionText = !stand.unlocked
                                     ? T("workbench.locked_2", "LOCKED")
                                     : (fokusAusgeruestet
                                            ? (fokusId.empty() ? T("workbench.equipped", "EQUIPPED")
                                                               : T("workbench.remove", "REMOVE"))
                                            : T("workbench.equip_2", "EQUIP"));
        const bool betont = stand.unlocked && !fokusAusgeruestet;

        ImGui::SetCursorScreenPos(ImVec2(infoX, aktionY));
        if (drawPillButton("##dock_aktion_btn", aktionText, ImVec2(infoB, aktionH), false, betont, !kannAktion,
                           !stand.unlocked ? "lock" : nullptr, nullptr, 0.94f)) {
            if (fokusAusgeruestet && !fokusId.empty()) {
                bau.in(zielSlot).clear();
                ctx.result.buildChanged = true;
            } else if (!fokusAusgeruestet && stand.unlocked) {
                bau.in(zielSlot) = fokusId;
                ctx.result.buildChanged = true;
                if (!fokusId.empty()) {
                    ctx.result.installed = true;
                    ctx.result.installedSlot = static_cast<int>(zielSlot);
                }
            }
        }
        ctx.recordCoord("dock_aktion");
    }
    ImGui::End();
    ImGui::PopStyleVar(2);

    // 5. Free rotation & zoom of the 3D weapon across the entire upper 60% stage area.
    handleWeaponCamera(ctx, ImVec2(0.0f, headerH), ImVec2(W, dockY));
}

} // namespace milly::workbench
