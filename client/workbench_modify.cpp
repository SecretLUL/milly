// Workbench – View 3: Weapon Modify ("Tactical Blueprint").
//
// Free-floating callout cards above and below the 3D weapon, connected via precise
// 45° leader lines to the real 3D attachment points. Clicking a card opens the floating
// selection popover next to the card (without covering the weapon) with live 3D preview and
// green/red EffectItem chips. Bottom-right: the weapon stats card with the same six bars as in the
// Weapon Switcher; hovering a part shows green/red what it changes. With [1] or the
// "Details" button, the card expands into the column with practical table and all exact stats; the weapon
// shifts left for it, while cards and selection remain usable. Bottom-left: "Details", "Random Build", "Strip All".
#include "client/workbench_internal.h"
#include "client/scene_frame.h"
#include "core/game.h"

#include "client/menu_helpers.h"
#include "client/menu_kit.h"
#include "client/menu_nav.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace milly::workbench {

namespace {

// Converts labels cleanly to uppercase (including UTF-8 umlauts ä/ö/ü).
std::string toUpperUtf8(const std::string& input) {
    std::string out;
    out.reserve(input.size());
    for (std::size_t i = 0; i < input.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(input[i]);
        if (c >= 'a' && c <= 'z') {
            out.push_back(static_cast<char>(c - ('a' - 'A')));
        } else if (c == 0xC3u && i + 1 < input.size()) {
            const unsigned char c2 = static_cast<unsigned char>(input[i + 1]);
            if (c2 == 0xA4u) { // ä -> Ä
                out.push_back(static_cast<char>(0xC3u));
                out.push_back(static_cast<char>(0x84u));
                ++i;
            } else if (c2 == 0xB6u) { // ö -> Ö
                out.push_back(static_cast<char>(0xC3u));
                out.push_back(static_cast<char>(0x96u));
                ++i;
            } else if (c2 == 0xBCu) { // ü -> Ü
                out.push_back(static_cast<char>(0xC3u));
                out.push_back(static_cast<char>(0x9Cu));
                ++i;
            } else {
                out.push_back(static_cast<char>(c));
            }
        } else {
            out.push_back(static_cast<char>(c));
        }
    }
    return out;
}

// Truncates a UTF-8 string cleanly with "..." if it is wider than maxWidth.
std::string truncateText(ImFont* font, float size, const std::string& text, float maxWidth) {
    if (maxWidth <= 4.0f || text.empty()) return {};
    if (font->CalcTextSizeA(size, 10000.0f, 0.0f, text.c_str()).x <= maxWidth) return text;
    static const char* ELLIPSIS = "\xE2\x80\xA6";
    const float ellW = font->CalcTextSizeA(size, 10000.0f, 0.0f, ELLIPSIS).x;
    if (ellW >= maxWidth) return ELLIPSIS;
    std::size_t end = text.size();
    while (end > 0) {
        // Find UTF-8 character start.
        --end;
        while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xC0u) == 0x80u) --end;
        const std::string part = text.substr(0, end) + ELLIPSIS;
        if (font->CalcTextSizeA(size, 10000.0f, 0.0f, part.c_str()).x <= maxWidth) return part;
    }
    return ELLIPSIS;
}

// Preferred row (top vs. bottom) per functional slot - matching weapon anatomy
// and the blueprint layout (max 5 top, max 6 bottom).
bool slotBelongsOnTop(Slot s) {
    switch (s) {
    case Slot::Optic:
    case Slot::Barrel:
    case Slot::SideRail:
    case Slot::Muzzle:
    case Slot::ConversionKit:
        return true;
    default:
        return false;
    }
}

// Anatomical fallback order from left (stock) to right (muzzle), in case a 3D anchor
// is not projectable or two anchors share the exact same X coordinate.
int slotAnatomyRank(Slot s) {
    switch (s) {
    case Slot::Stock:         return 0;
    case Slot::ConversionKit: return 1;
    case Slot::Grip:          return 2;
    case Slot::Trigger:       return 3;
    case Slot::Optic:         return 4;
    case Slot::Magazine:      return 5;
    case Slot::Barrel:        return 6;
    case Slot::Underbarrel:   return 7;
    case Slot::SideRail:      return 8;
    case Slot::Ammo:          return 9;
    case Slot::Muzzle:        return 10;
    default:                  return 11;
    }
}

// Draws a tactical callout card with a chamfered top-right corner (blueprint look).
void drawCalloutShape(ImDrawList* dl, ImVec2 a, ImVec2 b, float corner, ImU32 fill, ImU32 border, float borderWidth,
                      ImU32 glowColor = 0, float glowWidth = 0.0f) {
    const float k = std::clamp(corner, 0.0f, std::min(b.x - a.x, b.y - a.y) * 0.35f);
    const ImVec2 pts[5] = {
        ImVec2(a.x, a.y),
        ImVec2(b.x - k, a.y),
        ImVec2(b.x, a.y + k),
        ImVec2(b.x, b.y),
        ImVec2(a.x, b.y),
    };
    if (glowColor != 0 && glowWidth > 0.5f) {
        dl->AddPolyline(pts, 5, glowColor, ImDrawFlags_Closed, glowWidth);
    }
    dl->AddConvexPolyFilled(pts, 5, fill);
    dl->AddPolyline(pts, 5, border, ImDrawFlags_Closed, borderWidth);
}

struct CalloutCard {
    Slot slot = Slot::Optic;
    int slotIndex = 0;
    bool top = true;
    bool anchorValid = false;
    ImVec2 anchor{};
    ImVec2 rectMin{};
    ImVec2 rectMax{};
    bool hovered = false;
    bool active = false;
};

// Deterministic, guaranteed non-overlapping 1D layout solver for a row of cards.
// Preserves the left-to-right order of anchors (crossing-free leader lines) and
// spreads compact weapons (e.g. Glock 17, RPG-7) cleanly without card overlap.
void solveRowLayout(std::vector<CalloutCard>& row, float leftEdge, float rightEdge, float topY,
                    float cardH, float cardW, float gapX) {
    if (row.empty()) return;
    const int n = static_cast<int>(row.size());
    const float halfW = 0.5f * cardW;
    const float minCx = leftEdge + halfW;
    const float maxCx = rightEdge - halfW;
    const float step = cardW + gapX;

    // Determine target centers from the 3D anchors.
    std::vector<float> cx(static_cast<std::size_t>(n));
    float targetSum = 0.0f;
    for (int i = 0; i < n; ++i) {
        cx[static_cast<std::size_t>(i)] = std::clamp(row[static_cast<std::size_t>(i)].anchor.x, minCx, maxCx);
        targetSum += cx[static_cast<std::size_t>(i)];
    }
    const float targetCenter = targetSum / static_cast<float>(n);

    // Forward sweep: strictly enforce minimum spacing.
    for (int i = 1; i < n; ++i) {
        const float minAllowed = cx[static_cast<std::size_t>(i - 1)] + step;
        if (cx[static_cast<std::size_t>(i)] < minAllowed) {
            cx[static_cast<std::size_t>(i)] = minAllowed;
        }
    }

    // Respect right edge (shift left if needed).
    if (cx[static_cast<std::size_t>(n - 1)] > maxCx) {
        const float overhang = cx[static_cast<std::size_t>(n - 1)] - maxCx;
        for (int i = 0; i < n; ++i) cx[static_cast<std::size_t>(i)] -= overhang;
    }

    // Backward sweep: guarantee minimum spacing on the left after adjustment.
    if (cx[0] < minCx) {
        cx[0] = minCx;
        for (int i = 1; i < n; ++i) {
            const float minAllowed = cx[static_cast<std::size_t>(i - 1)] + step;
            if (cx[static_cast<std::size_t>(i)] < minAllowed) {
                cx[static_cast<std::size_t>(i)] = minAllowed;
            }
        }
    }

    // Gently center the entire block on the anchor centroid
    // if all cards were tightly packed (e.g. compact pistol in screen center).
    const float blockCenter = 0.5f * (cx[0] + cx[static_cast<std::size_t>(n - 1)]);
    const float desiredShift = targetCenter - blockCenter;
    const float maxLeftShift = minCx - cx[0];
    const float maxRightShift = maxCx - cx[static_cast<std::size_t>(n - 1)];
    const float shift = std::clamp(desiredShift, maxLeftShift, maxRightShift);
    for (int i = 0; i < n; ++i) {
        const float mX = std::round(cx[static_cast<std::size_t>(i)] + shift);
        row[static_cast<std::size_t>(i)].rectMin = ImVec2(mX - halfW, topY);
        row[static_cast<std::size_t>(i)].rectMax = ImVec2(mX + halfW, topY + cardH);
    }
}

// Draws a precise 45° leader line from the 3D anchor to the callout card.
void drawLeaderLine(ImDrawList* dl, const CalloutCard& k, bool occupied, float m, const Style& s, float installPulse) {
    const ImVec2 a = k.anchor;
    const float edgeY = k.top ? k.rectMax.y : k.rectMin.y;
    const float pad = std::round(18.0f * m);
    const float edgeX = std::clamp(a.x, k.rectMin.x + pad, k.rectMax.x - pad);

    const bool highlighted = k.active || k.hovered || installPulse > 0.05f;
    const ImU32 lineColor = highlighted ? styleColor(s.accentLight, 0.96f)
                                        : (occupied ? IM_COL32(190, 206, 224, 165) : IM_COL32(138, 152, 170, 110));
    const ImU32 shadowColor = IM_COL32(6, 10, 16, highlighted ? 190 : 130);
    const float thickness = (highlighted ? 1.85f : 1.25f) * m;

    // Compute 45° bend:
    // Start from the anchor at a clean 45° angle, then connect straight into the card edge.
    const float dy = std::fabs(edgeY - a.y);
    const float dx = edgeX - a.x;
    const float absDx = std::fabs(dx);
    const float dirY = k.top ? -1.0f : 1.0f;
    const float stem = std::min(std::round(10.0f * m), dy * 0.28f);
    const float entryY = edgeY - dirY * stem;
    const float restY = std::max(0.0f, std::fabs(entryY - a.y));

    ImVec2 pts[4];
    int count = 0;
    if (dy < 4.0f * m) {
        pts[0] = a;
        pts[1] = ImVec2(edgeX, edgeY);
        count = 2;
    } else if (absDx <= 5.0f * m) {
        // Nearly vertical: a clean straight line without tiny zigzags.
        pts[0] = a;
        pts[1] = ImVec2(edgeX, edgeY);
        count = 2;
    } else if (absDx <= restY) {
        // 45° diagonal from anchor to card X line, then vertical into the card.
        const ImVec2 bend(edgeX, a.y + dirY * absDx);
        pts[0] = a;
        pts[1] = bend;
        pts[2] = ImVec2(edgeX, edgeY);
        count = 3;
    } else {
        // 45° diagonal until just before the card row, then horizontal + short stem.
        const float diagX = a.x + (dx > 0.0f ? restY : -restY);
        pts[0] = a;
        pts[1] = ImVec2(diagX, entryY);
        pts[2] = ImVec2(edgeX, entryY);
        pts[3] = ImVec2(edgeX, edgeY);
        count = 4;
    }

    dl->AddPolyline(pts, count, shadowColor, 0, thickness + 1.8f * m);
    dl->AddPolyline(pts, count, lineColor, 0, thickness);

    // Glow dot directly at the 3D anchor point on the weapon.
    const float dotR = (highlighted ? 3.8f : 2.9f) * m * (1.0f + 0.35f * installPulse);
    dl->AddCircleFilled(a, dotR + 2.2f * m, IM_COL32(6, 10, 16, 195), 20);
    if (highlighted) {
        dl->AddCircleFilled(a, dotR + 4.8f * m, styleColor(s.accent, 0.28f), 20);
    }
    dl->AddCircleFilled(a, dotR, highlighted ? styleColor(s.accentLight) : (occupied ? IM_COL32(232, 238, 246, 235) : IM_COL32(162, 174, 190, 195)), 20);
    if (installPulse > 0.02f) {
        dl->AddCircle(a, dotR + 12.0f * m * (1.0f - installPulse), styleColor(s.accentLight, installPulse), 24, 1.8f * m);
    }
}

// Compact effect chips (max 2-3 concise percentage/number pills) for each popover row.
struct MiniChip {
    std::string text;
    int rating = 0; // +1 green, -1 red, 0 neutral
};

std::vector<MiniChip> collectMiniChips(const AttachmentValues& a) {
    const std::vector<EffectItem> all = effectsOf(a);
    std::vector<MiniChip> good, bad;
    for (const EffectItem& w : all) {
        if (!w.icon || w.shortText.empty()) continue;
        // Remove space before % for compact pills like "+10%" / "-4%" (Mockup 3).
        std::string compact = w.shortText;
        const std::size_t pos = compact.find(" %");
        if (pos != std::string::npos) compact.erase(pos, 1);
        if (w.rating > 0) {
            good.push_back({compact, 1});
        } else if (w.rating < 0) {
            bad.push_back({compact, -1});
        }
    }
    std::vector<MiniChip> ergebnis;
    if (a.akimbo) {
        ergebnis.push_back({T("workbench.akimbo_short", "Dual-Wield"), 1});
    }
    if (!good.empty() && ergebnis.size() < 2) ergebnis.push_back(good.front());
    if (!bad.empty() && ergebnis.size() < 2) ergebnis.push_back(bad.front());
    if (ergebnis.size() < 2 && good.size() > 1) ergebnis.push_back(good[1]);
    if (ergebnis.size() < 2 && bad.size() > 1) ergebnis.push_back(bad[1]);
    return ergebnis;
}

struct UmbauLayout {
    float headerH = 0.0f;
    float padX = 0.0f;
    float footerH = 0.0f;
    float footerTop = 0.0f;
    bool alleValuesAktiv = false;
    float karteLuecke = 0.0f;
    float karteB = 0.0f;
    float kartePad = 0.0f;
    float karteTitelH = 0.0f;
    float karteInfoZeileH = 0.0f;
    int karteInfoZeilen = 3;
    float karteBlockH = 0.0f;
    float karteX = 0.0f;
    float karteUnten = 0.0f;
    float karteOben = 0.0f;
    float detailsAnteil = 0.0f;
    float buehneRechtsUnten = 0.0f;
    float buehneRechtsOben = 0.0f;
    float buehneMitteX = 0.0f;
    float buehneMitteY = 0.0f;
};

struct CalloutSammlung {
    std::vector<CalloutCard> oben;
    std::vector<CalloutCard> unten;
    int ersterFunktionalerSlot = -1;
};

struct BuehneErgebnis {
    const CalloutCard* aktiveKarte = nullptr;
    bool mausAufKarte = false;
};

struct PopoverErgebnis {
    std::string vorschauTeil;
    bool hatVorschau = false;
    bool mausAufPopover = false;
};

CalloutSammlung sammleUndOrdneCallouts(WorkbenchContext& ctx, const WorkbenchProjection& proj, const UmbauLayout& layout) {
    CalloutSammlung ergebnis;
    const float m = ctx.m;
    const float W = ctx.windowSize.x;
    const WeaponClass klasse = ctx.weapon;
    bool activeSlotGueltig = false;

    for (int i = 0; i < SLOT_COUNT; ++i) {
        const Slot sl = static_cast<Slot>(i);
        if (isCosmeticSlot(sl)) continue;
        if (!hasSlot(ctx.values, klasse, sl)) continue;
        if (ctx.data.pvpMode) {
            bool anyAllowed = false;
            for (const AttachmentValues* a : partsFor(ctx.values, klasse)) {
                if (a->slot == sl && Game::isPvpAllowedAttachment(*a)) {
                    anyAllowed = true;
                    break;
                }
            }
            if (!anyAllowed) continue;
        }
        if (ergebnis.ersterFunktionalerSlot < 0) ergebnis.ersterFunktionalerSlot = i;
        if (ctx.activeSlot == i) activeSlotGueltig = true;

        const WorkbenchSlotProjection& sp = proj.slots[static_cast<std::size_t>(i)];
        CalloutCard k;
        k.slot = sl;
        k.slotIndex = i;
        k.top = sp.available ? sp.preferTop : slotBelongsOnTop(sl);
        k.anchorValid = sp.visible;
        if (sp.visible) {
            k.anchor = ImVec2(sp.screenX, sp.screenY);
        } else if (ctx.data.slotVisible[i]) {
            k.anchorValid = true;
            k.anchor = ImVec2(ctx.data.slotX[i], ctx.data.slotY[i]);
        } else {
            // Deterministischer anatomischer Fallback, falls Anker hinter der Kamera liegt.
            const float norm = (static_cast<float>(slotAnatomyRank(sl)) - 5.0f) / 5.5f;
            k.anchor = ImVec2(layout.buehneMitteX + norm * 0.26f * W, layout.buehneMitteY + (k.top ? -40.0f * m : 40.0f * m));
        }
        if (k.top) {
            ergebnis.oben.push_back(k);
        } else {
            ergebnis.unten.push_back(k);
        }
    }

    if (!activeSlotGueltig && ergebnis.ersterFunktionalerSlot >= 0) {
        ctx.activeSlot = ergebnis.ersterFunktionalerSlot;
    }

    // Jede Zeile streng nach Anker-X von links nach rechts sortieren (kreuzungsfreie Linien!).
    auto nachAnkerX = [](const CalloutCard& a, const CalloutCard& b) {
        if (std::fabs(a.anchor.x - b.anchor.x) > 1.5f) return a.anchor.x < b.anchor.x;
        return slotAnatomyRank(a.slot) < slotAnatomyRank(b.slot);
    };
    std::sort(ergebnis.oben.begin(), ergebnis.oben.end(), nachAnkerX);
    std::sort(ergebnis.unten.begin(), ergebnis.unten.end(), nachAnkerX);

    // Compute non-overlapping layout for top and bottom card rows (keeps the 3D weapon clear).
    const float kartenH = std::round(62.0f * m);
    const float kartenLuecke = std::round(12.0f * m);
    const float idealKartenB = std::clamp(std::round(228.0f * m), 160.0f * m, 250.0f * m);
    auto kartenBreiteFuer = [&](std::size_t anzahl, float rechtsRand) {
        const int n = std::max<int>(1, static_cast<int>(anzahl));
        const float passend = std::floor((rechtsRand - layout.padX - kartenLuecke * static_cast<float>(n - 1)) / static_cast<float>(n));
        return std::min(idealKartenB, std::max(80.0f * m, passend));
    };
    const float kartenBOben = kartenBreiteFuer(ergebnis.oben.size(), layout.buehneRechtsOben);
    const float kartenBUnten = kartenBreiteFuer(ergebnis.unten.size(), layout.buehneRechtsUnten);

    float obenReiheY = layout.headerH + std::round(22.0f * m);
    float untenReiheY = layout.footerTop - kartenH - std::round(20.0f * m);
    if (proj.hasWeaponBounds) {
        // Cards always stay above or below the 3D weapon without touching header or footer.
        const float maxObenY = proj.weaponMinY - kartenH - std::round(18.0f * m);
        obenReiheY = std::clamp(obenReiheY, layout.headerH + std::round(12.0f * m),
                                std::max(layout.headerH + std::round(12.0f * m), maxObenY));
        const float minUntenY = proj.weaponMaxY + std::round(18.0f * m);
        untenReiheY = std::clamp(untenReiheY, std::min(layout.footerTop - kartenH - std::round(12.0f * m), minUntenY),
                                 layout.footerTop - kartenH - std::round(12.0f * m));
    }

    solveRowLayout(ergebnis.oben, layout.padX, layout.buehneRechtsOben, obenReiheY, kartenH, kartenBOben, kartenLuecke);
    solveRowLayout(ergebnis.unten, layout.padX, layout.buehneRechtsUnten, untenReiheY, kartenH, kartenBUnten, kartenLuecke);
    return ergebnis;
}

BuehneErgebnis zeichneCalloutBuehne(WorkbenchContext& ctx, const UmbauLayout& layout, bool popoverAktiv,
                                    std::vector<CalloutCard>& obenKarten, std::vector<CalloutCard>& untenKarten) {
    BuehneErgebnis ergebnis;
    const Values& werte = ctx.values;
    const Style& s = ctx.st;
    const WeaponClass klasse = ctx.weapon;
    const Build& bau = ctx.loadout.buildOf(klasse);
    const float m = ctx.m;
    const float W = ctx.windowSize.x;

    const ImGuiWindowFlags buehneFlags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
        ImGuiWindowFlags_NoBringToFrontOnFocus;

    const bool popoverJustClosed =
        !ctx.data.displayOnly && menuPrevious("modify_popover", ctx.popoverOpen ? 1 : 0) == 1 && !ctx.popoverOpen;
    ImGui::SetNextWindowPos(ImVec2(0.0f, layout.headerH));
    ImGui::SetNextWindowSize(ImVec2(W, std::max(1.0f, layout.footerTop - layout.headerH)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    if (ImGui::Begin("##werkbank_umbau_buehne", nullptr, buehneFlags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float ecke = std::round(9.0f * m);
        const float titelG = 0.72f * s.fontSize;
        const float teilG = 0.94f * s.fontSize;
        const float iconH = std::round(13.5f * m);
        const float kartenPadX = std::round(12.0f * m);

        auto zeichneReihe = [&](std::vector<CalloutCard>& reihe) {
            for (CalloutCard& k : reihe) {
                const bool akimboBlocked = isSlotBlockedByBuild(werte, bau, klasse, k.slot);
                k.active = !akimboBlocked && popoverAktiv && ctx.activeSlot == k.slotIndex;
                const AttachmentValues* teil = akimboBlocked ? nullptr : findAttachment(werte, bau.in(k.slot), klasse);
                if (teil && ctx.data.pvpMode && !Game::isPvpAllowedAttachment(*teil)) teil = nullptr;
                const bool belegt = teil != nullptr;
                const float einbauPuls = (ctx.view.installSlot == k.slotIndex) ? std::clamp(ctx.view.install, 0.0f, 1.0f) : 0.0f;

                // Interactive button directly over the card (usable even when the Details column is open).
                ImGui::SetCursorScreenPos(k.rectMin);
                ImGui::PushID(2000 + k.slotIndex);
                const bool klick = menuHotspot("##callout", ImVec2(k.rectMax.x - k.rectMin.x, k.rectMax.y - k.rectMin.y));
                ImGui::PopID();
                if (popoverJustClosed && ctx.activeSlot == k.slotIndex) menuFocusLastItem(); // highlight returns to its card
                const bool ueber = ImGui::IsItemHovered();
                k.hovered = ueber;
                if (ueber) ergebnis.mausAufKarte = true;

                // Register click points for automated tests.
                const float mx = 0.5f * (k.rectMin.x + k.rectMax.x);
                const float my = 0.5f * (k.rectMin.y + k.rectMax.y);
                ctx.recordCoordPoint(std::string("slot_") + slotId(k.slot), mx, my);
                ctx.recordCoordPoint(std::string("punkt_") + slotId(k.slot), mx, my);

                if (klick && !akimboBlocked) {
                    if (ctx.popoverOpen && ctx.activeSlot == k.slotIndex) {
                        ctx.popoverOpen = false;
                    } else {
                        ctx.activeSlot = k.slotIndex;
                        ctx.popoverOpen = true;
                    }
                    k.active = ctx.popoverOpen && ctx.activeSlot == k.slotIndex;
                }
                if (ueber && akimboBlocked) {
                    ImGui::SetTooltip("%s\n%s",
                                      T("workbench.akimbo_incompatible", "Incompatible with Akimbo"),
                                      T("workbench.akimbo_blocks_slots", "Blocks Optic, Underbarrel & Stock"));
                }

                // Draw 45° leader line behind the card.
                drawLeaderLine(dl, k, belegt, m, s, einbauPuls);

                // Card background & border (gold glow on active/hover, dimmed steel when blocked by Akimbo).
                const float anim = styleSmooth(ImGui::GetID((std::string("co_") + slotId(k.slot)).c_str()),
                                             (!akimboBlocked && (k.active || ueber)) ? 1.0f : 0.0f);
                const ImVec4 bgVec = akimboBlocked
                                         ? ImVec4(0.055f, 0.062f, 0.078f, 0.72f)
                                         : (k.active
                                                ? ImVec4(s.surface.x * 0.52f + s.accent.x * 0.20f,
                                                         s.surface.y * 0.52f + s.accent.y * 0.20f,
                                                         s.surface.z * 0.52f + s.accent.z * 0.20f, 0.90f)
                                                : ImVec4(0.068f + 0.045f * anim, 0.088f + 0.045f * anim, 0.118f + 0.045f * anim,
                                                         0.84f + 0.08f * anim));
                const ImU32 randFarbe = akimboBlocked
                                            ? (ueber ? IM_COL32(168, 92, 84, 190) : IM_COL32(84, 62, 62, 145))
                                            : (k.active ? styleColor(s.accentLight, 0.98f)
                                                        : (ueber ? styleColor(s.accent, 0.90f)
                                                                 : (belegt ? IM_COL32(94, 110, 132, 205) : IM_COL32(62, 74, 90, 165))));
                const float randDicke = k.active ? std::max(1.8f, 2.0f * m) : (ueber && !akimboBlocked ? 1.5f * m : 1.0f);
                const ImU32 schein = k.active ? styleColor(s.accent, 0.24f) : (einbauPuls > 0.05f ? styleColor(s.accentLight, 0.28f * einbauPuls) : 0);

                drawCalloutShape(dl, k.rectMin, k.rectMax, ecke, styleColor(bgVec), randFarbe, randDicke, schein, 5.0f * m);

                // Top row: slot icon + uppercase title + optional lock or NEW badge.
                const float zeile1Y = k.rectMin.y + std::round(9.0f * m);
                const float iconX = k.rectMin.x + kartenPadX;
                const ImU32 kopfFarbe = akimboBlocked ? styleColor(s.muted, 0.58f)
                                                      : (k.active ? styleColor(s.accentLight)
                                                                  : (belegt ? IM_COL32(166, 178, 194, 240) : MUTED_COL));
                menuIconAt(dl, slotIcon(k.slot).c_str(), iconX, zeile1Y + 0.5f * (titelG - iconH), iconH,
                           akimboBlocked ? styleColor(s.muted, 0.55f)
                                         : (k.active ? styleColor(s.accentLight) : (belegt ? styleColor(s.accent, 0.85f) : MUTED_COL)));

                const float iconB = icons().width(slotIcon(k.slot), iconH);
                const float textX = iconX + iconB + std::round(7.0f * m);
                float kopfRechts = k.rectMax.x - kartenPadX - std::round(4.0f * m);

                if (akimboBlocked) {
                    const float lh = std::round(12.0f * m);
                    menuIconAt(dl, "lock", kopfRechts - lh, zeile1Y + 0.5f * (titelG - lh), lh, IM_COL32(215, 118, 108, 210));
                    kopfRechts -= lh + std::round(6.0f * m);
                } else if (hasNewPartsForSlot(ctx, klasse, k.slot)) {
                    const float nh = std::round(0.64f * s.fontSize);
                    const float nb = newBadgeWidth(nh);
                    drawNewBadge(dl, kopfRechts - nb, zeile1Y + 0.5f * (titelG - nh), nh);
                    kopfRechts -= nb + std::round(6.0f * m);
                }

                const std::string slotKopf = toUpperUtf8(Tw(slotTitle(k.slot))) + " \xC2\xB7";
                const std::string kopfKurz = truncateText(fontBold(), titelG, slotKopf, std::max(24.0f, kopfRechts - textX));
                dl->AddText(fontBold(), titelG, ImVec2(std::round(textX), std::round(zeile1Y)), kopfFarbe, kopfKurz.c_str());

                // Bottom row: equipped attachment name, "Incompatible with Akimbo", or "Default".
                const float zeile2Y = k.rectMax.y - teilG - std::round(10.0f * m);
                const std::string teilName = akimboBlocked
                                                 ? std::string(T("workbench.akimbo_incompatible", "Incompatible with Akimbo"))
                                                 : (teil ? Tw(teil->name) : std::string(T("workbench.default", "Default")));
                const float row2Font = akimboBlocked ? (0.82f * s.fontSize) : teilG;
                const ImU32 teilFarbe = akimboBlocked ? IM_COL32(215, 128, 118, 215)
                                                      : (k.active ? BRIGHT_COL : (belegt ? BRIGHT_COL : styleColor(s.muted, 0.72f)));
                const std::string teilKurz = truncateText(belegt ? fontBold() : fontRegular(), row2Font, teilName,
                                                        std::max(30.0f, (k.rectMax.x - k.rectMin.x) - 2.0f * kartenPadX));
                dl->AddText(belegt ? fontBold() : fontRegular(), row2Font,
                            ImVec2(std::round(k.rectMin.x + kartenPadX),
                                   std::round(zeile2Y + 0.5f * (teilG - row2Font))),
                            teilFarbe, teilKurz.c_str());

                if (k.active) ergebnis.aktiveKarte = &k;
            }
        };

        zeichneReihe(obenKarten);
        zeichneReihe(untenKarten);
    }
    ImGui::End();
    ImGui::PopStyleVar(2);

    // Falls kein Callout-Treffer, aktiveKarte aus dem aktuellen Slot bestimmen.
    if (popoverAktiv && !ergebnis.aktiveKarte) {
        for (const CalloutCard& k : obenKarten) {
            if (k.slotIndex == ctx.activeSlot) ergebnis.aktiveKarte = &k;
        }
        for (const CalloutCard& k : untenKarten) {
            if (k.slotIndex == ctx.activeSlot) ergebnis.aktiveKarte = &k;
        }
    }
    return ergebnis;
}

PopoverErgebnis zeichneAuswahlPopover(WorkbenchContext& ctx, const UmbauLayout& layout, const CalloutCard* aktiveKarte,
                                      bool popoverAktiv, bool waffeGesperrt, bool mausAufKarte, bool mausAufValuesKarte) {
    const Values& werte = ctx.values;
    const Style& s = ctx.st;
    const WeaponClass klasse = ctx.weapon;
    Build& build = ctx.loadout.buildOf(klasse);
    const float m = ctx.m;
    const float W = ctx.windowSize.x;
    const Slot activeSlotEnum = static_cast<Slot>(std::clamp(ctx.activeSlot, 0, SLOT_COUNT - 1));

    PopoverErgebnis ergebnis;
    ergebnis.vorschauTeil = build.in(activeSlotEnum);
    if (!popoverAktiv || !aktiveKarte || isSlotBlockedByBuild(werte, build, klasse, activeSlotEnum)) return ergebnis;

    const std::vector<const AttachmentValues*> alleTeile = partsFor(werte, klasse);
    std::vector<const AttachmentValues*> slotTeile;
    for (const AttachmentValues* a : alleTeile) {
        if (a->slot != activeSlotEnum) continue;
        if (ctx.data.pvpMode && !Game::isPvpAllowedAttachment(*a)) continue;
        slotTeile.push_back(a);
    }

    const float popW = std::clamp(std::round(368.0f * m), 296.0f * m, 430.0f * m);
    const float zeileH = std::round(34.0f * m);
    const float kopfH = std::round(32.0f * m);
    const float infoH = std::round(78.0f * m);
    const float padInnen = std::round(10.0f * m);
    const float listeWunschH = static_cast<float>(1 + slotTeile.size()) * (zeileH + std::round(3.0f * m)) + 4.0f * m;
    const float maxPopH = std::min(std::round(416.0f * m), std::max(210.0f * m, layout.footerTop - layout.headerH - 28.0f * m));
    const float maxListeH = std::max(std::round(105.0f * m), maxPopH - kopfH - infoH - 2.0f * padInnen - 8.0f * m);
    const float listeH = std::min(listeWunschH, maxListeH);
    const float popH = std::min(maxPopH, kopfH + listeH + infoH + 2.0f * padInnen + 8.0f * m);

    // Intelligente Positionierung neben der aktiven Karte (weg vom Waffenzentrum, sicher im Bildschirm).
    float popY = aktiveKarte->top ? aktiveKarte->rectMin.y : (aktiveKarte->rectMax.y - popH);
    popY = std::clamp(popY, layout.headerH + std::round(10.0f * m), layout.footerTop - popH - std::round(10.0f * m));

    // The weapon stats card always stays clear: that's where the hovered part's changes are shown.
    const bool nebenValuesKarte = popY + popH > layout.karteOben - layout.karteLuecke;
    const float popRechtsRand = nebenValuesKarte ? layout.karteX - layout.karteLuecke : W - layout.padX;
    const float abstandX = std::round(12.0f * m);
    const float xLinks = aktiveKarte->rectMin.x - popW - abstandX;
    const float xRechts = aktiveKarte->rectMax.x + abstandX;
    const bool linksPasst = xLinks >= layout.padX;
    const bool rechtsPasst = xRechts + popW <= popRechtsRand;
    const float karteMitteX = 0.5f * (aktiveKarte->rectMin.x + aktiveKarte->rectMax.x);

    float popX = layout.padX;
    if (linksPasst && rechtsPasst) {
        // Cards in the left half of the stage open to the left (like OPTIC in Mockup 3), right half to the right.
        popX = (karteMitteX <= 0.52f * (layout.padX + popRechtsRand)) ? xLinks : xRechts;
    } else if (linksPasst) {
        popX = xLinks;
    } else if (rechtsPasst) {
        popX = xRechts;
    } else {
        popX = std::clamp(karteMitteX - 0.5f * popW, layout.padX, std::max(layout.padX, popRechtsRand - popW));
    }

    const ImVec2 maus = ImGui::GetIO().MousePos;
    const ImVec2 popMin(std::round(popX), std::round(popY));
    const ImVec2 popMax(popMin.x + popW, popMin.y + popH);
    ergebnis.mausAufPopover = maus.x >= popMin.x && maus.x <= popMax.x && maus.y >= popMin.y && maus.y <= popMax.y;

    const ImGuiWindowFlags popFlags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;

    ImGui::SetNextWindowPos(popMin);
    ImGui::SetNextWindowSize(ImVec2(popW, popH));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(padInnen, padInnen));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    if (ImGui::Begin("##werkbank_umbau_popover", nullptr, popFlags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        // Schatten & Rahmen (Taktische Blaupause-Glasoptik).
        dl->AddRectFilled(ImVec2(popMin.x + 3.0f * m, popMin.y + 5.0f * m),
                          ImVec2(popMax.x + 3.0f * m, popMax.y + 5.0f * m), IM_COL32(0, 0, 0, 125), 8.0f * m);
        dl->AddRectFilled(popMin, popMax, IM_COL32(14, 19, 27, 240), 7.0f * m);
        dl->AddRect(popMin, popMax, IM_COL32(82, 96, 116, 215), 7.0f * m, 0, 1.25f * m);

        // Header in popover: slot icon + title + close button.
        const float titelG = 0.86f * s.fontSize;
        const float sh = std::round(15.0f * m);
        const ImVec2 kopfPos(popMin.x + padInnen, popMin.y + padInnen);
        menuIconAt(dl, slotIcon(activeSlotEnum).c_str(), kopfPos.x, kopfPos.y + 0.5f * (kopfH - sh - 4.0f * m), sh,
                       styleColor(s.accentLight));
        const float symB = icons().width(slotIcon(activeSlotEnum), sh);
        dl->AddText(fontBold(), titelG,
                    ImVec2(std::round(kopfPos.x + symB + 8.0f * m), std::round(kopfPos.y + 0.5f * (kopfH - titelG - 4.0f * m))),
                    styleColor(s.accentLight), toUpperUtf8(Tw(slotTitle(activeSlotEnum))).c_str());

        const float zuKante = std::round(22.0f * m);
        const ImVec2 zuPos(popMax.x - padInnen - zuKante, popMin.y + padInnen + 1.0f * m);
        ImGui::SetCursorScreenPos(zuPos);
        if (menuHotspot("##pop_schliessen", ImVec2(zuKante, zuKante))) {
            ctx.popoverOpen = false;
        }
        const bool zuUeber = ImGui::IsItemHovered();
        dl->AddRectFilled(zuPos, ImVec2(zuPos.x + zuKante, zuPos.y + zuKante),
                          zuUeber ? IM_COL32(55, 65, 80, 220) : IM_COL32(30, 38, 48, 160), 4.0f * m);
        menuIconCentered(dl, "cross", zuPos.x + 0.5f * zuKante, zuPos.y + 0.5f * zuKante, 0.52f * zuKante,
                         zuUeber ? BRIGHT_COL : MUTED_COL);

        const float trennY = popMin.y + padInnen + kopfH - 2.0f * m;
        dl->AddLine(ImVec2(popMin.x + padInnen, trennY), ImVec2(popMax.x - padInnen, trennY), IM_COL32(60, 72, 88, 165));

        // Scrollbare Teile-Liste.
        ImGui::SetCursorScreenPos(ImVec2(popMin.x + padInnen, trennY + 4.0f * m));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, std::round(3.0f * m)));
        if (ImGui::BeginChild("##pop_teile_liste", ImVec2(popW - 2.0f * padInnen, listeH), ImGuiChildFlags_NavFlattened)) {
            ImDrawList* ldl = ImGui::GetWindowDrawList();
            const float zeilenB = ImGui::GetContentRegionAvail().x;
            const float chipG = 0.74f * s.fontSize;
            const float chipH = std::round(20.0f * m);
            const float textG = 0.90f * s.fontSize;

            // Entry 0: "Empty"
            {
                const bool isEmpty = build.in(activeSlotEnum).empty();
                const ImVec2 ra = ImGui::GetCursorScreenPos();
                const ImVec2 rb(ra.x + zeilenB, ra.y + zeileH);
                if (menuHotspot("##teil_leer", ImVec2(zeilenB, zeileH))) {
                    if (!isEmpty) {
                        build.in(activeSlotEnum).clear();
                        ctx.result.buildChanged = true;
                    }
                }
                if (isEmpty && ImGui::IsWindowAppearing()) menuFocusLastItem();
                ctx.recordCoord("teil_nichts");
                const bool ueber = ImGui::IsItemHovered();
                if (ueber) {
                    ergebnis.vorschauTeil.clear();
                    ergebnis.hatVorschau = true;
                }
                const ImU32 bg = isEmpty ? styleColor(s.accent, 0.94f)
                                         : (ueber ? IM_COL32(42, 52, 66, 225) : IM_COL32(22, 28, 38, 160));
                ldl->AddRectFilled(ra, rb, bg, 5.0f * m);
                const ImU32 tf = isEmpty ? TEXT_DARK : (ueber ? BRIGHT_COL : MUTED_COL);
                ldl->AddText(isEmpty ? fontBold() : fontRegular(), textG,
                             ImVec2(std::round(ra.x + 10.0f * m), std::round(ra.y + 0.5f * (zeileH - textG))),
                             tf, T("workbench.empty", "Empty"));
            }

            // All compatible parts for this slot.
            for (const AttachmentValues* teil : slotTeile) {
                const AttachmentValues& a = *teil;
                const bool angebaut = build.in(activeSlotEnum) == a.id;
                const bool offen = ctx.isPartUnlocked(klasse, a.id) && !waffeGesperrt;
                const ImVec2 ra = ImGui::GetCursorScreenPos();
                const ImVec2 rb(ra.x + zeilenB, ra.y + zeileH);

                ImGui::PushID(a.id.c_str());
                const bool klick = menuHotspot("##teil_btn", ImVec2(zeilenB, zeileH));
                ImGui::PopID();
                if (angebaut && ImGui::IsWindowAppearing()) menuFocusLastItem();
                ctx.recordCoord("teil_" + a.id);

                const bool ueber = ImGui::IsItemHovered();
                const std::string neuKey = unseenKeyPart(klasse, a.id);
                if (ueber) {
                    ergebnis.vorschauTeil = a.id;
                    ergebnis.hatVorschau = true;
                    ctx.markSeen(neuKey);
                }
                if (klick && offen) {
                    if (angebaut) {
                        // Existing Milly UX: clicking the equipped part again removes it.
                        build.in(activeSlotEnum).clear();
                        ctx.result.buildChanged = true;
                    } else {
                        build.in(activeSlotEnum) = a.id;
                        sanitize(build, werte, klasse);
                        ctx.result.buildChanged = true;
                        ctx.result.installed = true;
                        ctx.result.installedSlot = ctx.activeSlot;
                    }
                }

                // Row background: equipped = warm gold pill as in Mockup 3.
                const ImU32 bg = angebaut ? styleColor(s.accent, 0.96f)
                                          : (!offen ? (ueber ? IM_COL32(34, 40, 50, 210) : IM_COL32(18, 23, 31, 145))
                                                    : (ueber ? IM_COL32(44, 54, 70, 230) : IM_COL32(22, 29, 39, 175)));
                ldl->AddRectFilled(ra, rb, bg, 5.0f * m);
                if (ueber && !angebaut) {
                    ldl->AddRect(ra, rb, styleColor(s.accent, 0.72f), 5.0f * m, 0, 1.0f);
                }

                // Right-aligned: either lock hint + lock icon OR green/red effect pills.
                float rechtsX = rb.x - std::round(8.0f * m);
                if (!offen) {
                    const float lh = std::round(13.5f * m);
                    rechtsX -= lh;
                    menuIconAt(ldl, "lock", rechtsX, ra.y + 0.5f * (zeileH - lh), lh, MUTED_COL);
                    const std::string stand = !waffeGesperrt ? shortLockState(werte, ctx.progress, klasse, a.id) : std::string();
                    if (!stand.empty()) {
                        const ImVec2 stG = fontBold()->CalcTextSizeA(chipG, 10000.0f, 0.0f, stand.c_str());
                        rechtsX -= stG.x + std::round(6.0f * m);
                        ldl->AddText(fontBold(), chipG,
                                     ImVec2(std::round(rechtsX), std::round(ra.y + 0.5f * (zeileH - stG.y))),
                                     MUTED_COL, stand.c_str());
                    }
                    rechtsX -= std::round(6.0f * m);
                } else {
                    const std::vector<MiniChip> chips = collectMiniChips(a);
                    for (int ci = static_cast<int>(chips.size()) - 1; ci >= 0; --ci) {
                        const MiniChip& ch = chips[static_cast<std::size_t>(ci)];
                        const ImVec2 ts = fontBold()->CalcTextSizeA(chipG, 10000.0f, 0.0f, ch.text.c_str());
                        const float cb = std::max(std::round(40.0f * m), std::ceil(ts.x) + std::round(12.0f * m));
                        rechtsX -= cb;
                        const ImVec2 ca(rechtsX, std::round(ra.y + 0.5f * (zeileH - chipH)));
                        const ImVec2 cc(ca.x + cb, ca.y + chipH);
                        const ImU32 chipBg = ch.rating > 0 ? IM_COL32(72, 188, 92, 240) : IM_COL32(216, 72, 66, 240);
                        const ImU32 chipTx = ch.rating > 0 ? IM_COL32(12, 26, 14, 255) : IM_COL32(252, 244, 244, 255);
                        ldl->AddRectFilled(ca, cc, chipBg, chipH * 0.48f);
                        ldl->AddText(fontBold(), chipG,
                                     ImVec2(std::round(ca.x + 0.5f * (cb - ts.x)), std::round(ca.y + 0.5f * (chipH - ts.y))),
                                     chipTx, ch.text.c_str());
                        rechtsX -= std::round(5.0f * m);
                    }
                }

                // Links: optionales NEU-Abzeichen + Teilname.
                float linksX = ra.x + std::round(10.0f * m);
                if (offen && ctx.isNewEntry(neuKey)) {
                    const float nh = std::round(0.62f * s.fontSize);
                    drawNewBadge(ldl, linksX, ra.y + 0.5f * (zeileH - nh), nh);
                    linksX += newBadgeWidth(nh) + std::round(6.0f * m);
                }
                const ImU32 nameFarbe = angebaut ? TEXT_DARK : (offen ? BRIGHT_COL : styleColor(s.muted, 0.68f));
                const std::string kurzName = truncateText(angebaut ? fontBold() : fontRegular(), textG, Tw(a.name),
                                                        std::max(32.0f, rechtsX - linksX));
                ldl->AddText(angebaut ? fontBold() : fontRegular(), textG,
                             ImVec2(std::round(linksX), std::round(ra.y + 0.5f * (zeileH - textG))),
                             nameFarbe, kurzName.c_str());

                if (ueber) {
                    if (!offen) {
                        ImGui::SetTooltip("%s", Tf("workbench.locked", "Locked: {0}",
                                                   {waffeGesperrt ? std::string(T("workbench.weapon_locked", "Weapon locked"))
                                                                  : Tw(ctx.partLockReason(klasse, a.id))})
                                                    .c_str());
                    } else if (a.akimbo) {
                        ImGui::SetTooltip("%s\n%s%s",
                                          T("workbench.akimbo_dual_wield_no_ads", "Dual-Wield (LMB left / RMB right · No ADS)"),
                                          T("workbench.akimbo_blocks_slots", "Blocks Optic, Underbarrel & Stock"),
                                          angebaut ? (std::string("\n") + T("workbench.click_to_remove", "Click to remove")).c_str() : "");
                    } else if (angebaut) {
                        ImGui::SetTooltip("%s", T("workbench.click_to_remove", "Click to remove"));
                    }
                }
            }
        }
        ImGui::EndChild();
        ImGui::PopStyleVar();

        // Resolve test screenshot preview here already so the popover info strip also shows the previewed part.
        if (!ergebnis.hatVorschau && !ctx.data.testPreviewPart.empty() && ctx.data.testPreviewPart != "ui_aus") {
            if (ctx.data.testPreviewPart == "-") {
                ergebnis.vorschauTeil.clear();
                ergebnis.hatVorschau = true;
            } else if (const AttachmentValues* tp = findAttachment(werte, ctx.data.testPreviewPart, klasse);
                       tp && tp->slot == activeSlotEnum) {
                ergebnis.vorschauTeil = tp->id;
                ergebnis.hatVorschau = true;
            }
        }

        // Compact description & EffectItems line of the hovered/equipped part at the bottom of the popover.
        const float infoY = trennY + 6.0f * m + listeH + 4.0f * m;
        dl->AddLine(ImVec2(popMin.x + padInnen, infoY - 3.0f * m), ImVec2(popMax.x - padInnen, infoY - 3.0f * m),
                    IM_COL32(60, 72, 88, 150));

        const float infoB = popW - 2.0f * padInnen;
        const float descG = 0.78f * s.fontSize;
        if (const AttachmentValues* infoTeil = findAttachment(werte, ergebnis.vorschauTeil, klasse)) {
            dl->PushClipRect(ImVec2(popMin.x + padInnen, infoY), ImVec2(popMax.x - padInnen, popMax.y - padInnen), true);
            const std::string besch = Tw(infoTeil->description);
            if (!besch.empty()) {
                dl->AddText(fontRegular(), descG, ImVec2(popMin.x + padInnen, infoY + 1.0f * m), MUTED_COL,
                            besch.c_str(), nullptr, infoB);
            }
            // Kompakte Detail-EffectItemen ganz unten im Info-Streifen.
            const std::vector<EffectItem> wirk = effectsOf(*infoTeil);
            float wx = popMin.x + padInnen;
            const float wy = popMax.y - padInnen - std::round(19.0f * m);
            const float wSh = std::round(13.0f * m);
            for (const EffectItem& w : wirk) {
                if (!w.icon || w.shortText.empty()) continue;
                const ImVec2 ts = fontBold()->CalcTextSizeA(descG, 10000.0f, 0.0f, w.shortText.c_str());
                const float wb = wSh + ts.x + 12.0f * m;
                if (wx + wb > popMax.x - padInnen) break;
                const ImU32 wf = w.rating > 0 ? GREEN_COL : (w.rating < 0 ? RED_TONE : MUTED_COL);
                menuIconAt(dl, w.icon, wx, wy + 0.5f * (18.0f * m - wSh), wSh, wf);
                dl->AddText(fontBold(), descG, ImVec2(std::round(wx + wSh + 4.0f * m), std::round(wy + 1.0f * m)), wf, w.shortText.c_str());
                wx += wb + 4.0f * m;
            }
            dl->PopClipRect();
        } else {
            dl->AddText(fontRegular(), descG, ImVec2(popMin.x + padInnen, infoY + 8.0f * m), MUTED_COL,
                        T("workbench.nothing_is_attached_to_this", "Nothing is attached to this slot."));
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);

    // Clicking empty stage outside popover & cards closes the popover.
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ergebnis.mausAufPopover && !mausAufKarte && !mausAufValuesKarte &&
        maus.y > layout.headerH && maus.y < layout.footerTop) {
        ctx.popoverOpen = false;
    }
    return ergebnis;
}

void zeichneUmbauValuesKarte(WorkbenchContext& ctx, const UmbauLayout& layout, const WeaponValues& wJetzt,
                            const WeaponValues& wDann, bool zeigtVorschau, const std::string& vorschauTeil) {
    const Values& werte = ctx.values;
    const Style& s = ctx.st;
    const WeaponClass klasse = ctx.weapon;
    const float m = ctx.m;

    const ImGuiWindowFlags werteFlags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
        ImGuiWindowFlags_NoFocusOnAppearing;
    ImGui::SetNextWindowPos(ImVec2(layout.karteX, layout.karteOben));
    ImGui::SetNextWindowSize(ImVec2(layout.karteB, layout.karteUnten - layout.karteOben));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    if (ImGui::Begin("##werkbank_umbau_werte", nullptr, werteFlags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 ka(layout.karteX, layout.karteOben);
        const ImVec2 kb(layout.karteX + layout.karteB, layout.karteUnten);
        drawPanelBorder(dl, ka, kb, std::round(12.0f * m), 0.92f, layout.alleValuesAktiv, 1.2f);
        const float innenX = layout.karteX + layout.kartePad;
        const float innenB = layout.karteB - 2.0f * layout.kartePad;
        const float blockOben = layout.karteUnten - layout.kartePad - layout.karteBlockH;

        // 7a. Details: Praxis-Tabelle und alle genauen Values (nur solange die Spalte offen ist bzw. aufklappt).
        if (layout.detailsAnteil > 0.02f) {
            const float kopfG = 0.90f * s.fontSize;
            const float kopfY = layout.karteOben + layout.kartePad;
            dl->AddText(fontBold(), kopfG, ImVec2(innenX, kopfY), styleColor(s.accentLight), T("workbench.details", "DETAILS"));

            const float zuKante = std::round(24.0f * m);
            const ImVec2 zuPos(kb.x - layout.kartePad - zuKante, kopfY - 3.0f * m);
            ImGui::SetCursorScreenPos(zuPos);
            if (menuHotspot("##details_zu", ImVec2(zuKante, zuKante))) {
                ctx.allStatsOpen = false;
            }
            const bool zuUeber = ImGui::IsItemHovered();
            dl->AddRectFilled(zuPos, ImVec2(zuPos.x + zuKante, zuPos.y + zuKante),
                              zuUeber ? IM_COL32(55, 65, 80, 220) : IM_COL32(28, 36, 46, 175), 4.0f * m);
            menuIconCentered(dl, "cross", zuPos.x + 0.5f * zuKante, zuPos.y + 0.5f * zuKante, 0.52f * zuKante,
                             zuUeber ? BRIGHT_COL : MUTED_COL);

            const float kindY = kopfY + kopfG + std::round(14.0f * m);
            const float trennY = blockOben - std::round(9.0f * m);
            const float kindH = trennY - std::round(8.0f * m) - kindY;
            if (kindH > 40.0f * m) {
                ImGui::SetCursorScreenPos(ImVec2(innenX, kindY));
                // Zeilen dicht an dicht: So passen Praxis-Tabelle und alle Values ohne Scrollen in die Spalte.
                ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, std::round(1.0f * m)));
                if (ImGui::BeginChild("##umbau_details", ImVec2(innenB, kindH), ImGuiChildFlags_NavFlattened)) {
                    auto abschnitt = [&](const char* titel) {
                        const ImVec2 p = ImGui::GetCursorScreenPos();
                        ImGui::GetWindowDrawList()->AddText(fontBold(), 0.78f * s.fontSize, p, MUTED_COL, titel);
                        ImGui::Dummy(ImVec2(1.0f, std::round(22.0f * m)));
                    };
                    abschnitt(T("workbench.range_2", "RANGE"));
                    // (Comparison against bare weapon is off: color belongs solely to the preview.)
                    drawPracticeTable(ctx, wJetzt, wJetzt, wDann, zeigtVorschau);
                    ImGui::Dummy(ImVec2(1.0f, std::round(8.0f * m)));
                    abschnitt(T("workbench.all_values", "ALL VALUES"));
                    drawAllStatsList(ctx, wJetzt, wDann, zeigtVorschau);
                }
                ImGui::EndChild();
                ImGui::PopStyleVar();
            }
            dl->AddLine(ImVec2(innenX, trennY), ImVec2(innenX + innenB, trennY), IM_COL32(58, 70, 86, 180));
        }

        // 7b. Fester Block am unteren Rand: Titel, sechs Balken, darunter „Außerdem“ bzw. die Praxis-Kurzzeile.
        const float titelG = 0.90f * s.fontSize;
        const char* werteTitel = T("workbench.weapon_stats", "WEAPON STATS");
        dl->AddText(fontBold(), titelG, ImVec2(innenX, blockOben + 2.0f * m), styleColor(s.accentLight), werteTitel);
        if (zeigtVorschau) {
            // Right next to the title: which part the preview currently applies to.
            const AttachmentValues* vt = findAttachment(werte, vorschauTeil, klasse);
            const std::string voll = Tf("workbench.preview", "Preview: {0}",
                                        {vt ? Tw(vt->name) : std::string(T("workbench.empty", "Empty"))});
            const float titelB = fontBold()->CalcTextSizeA(titelG, 10000.0f, 0.0f, werteTitel).x;
            const float vG = 0.80f * s.fontSize;
            const std::string kurz = truncateText(fontRegular(), vG, voll, innenB - titelB - 16.0f * m);
            const ImVec2 vGr = fontRegular()->CalcTextSizeA(vG, 10000.0f, 0.0f, kurz.c_str());
            dl->AddText(fontRegular(), vG,
                        ImVec2(std::round(innenX + innenB - vGr.x), std::round(blockOben + 2.0f * m + 0.5f * (titelG - vG))),
                        BRIGHT_COL, kurz.c_str());
        }

        const float balkenY = blockOben + layout.karteTitelH;
        drawCoreBarsBlock(ctx, dl, ImVec2(innenX, balkenY), innenB, wDann, zeigtVorschau ? &wJetzt : nullptr, true);

        const float infoTrennY = balkenY + coreBarsBlockHeight(ctx) + std::round(5.0f * m);
        dl->AddLine(ImVec2(innenX, infoTrennY), ImVec2(innenX + innenB, infoTrennY), IM_COL32(58, 70, 86, 150));
        const ImVec2 infoOrt(innenX, balkenY + coreBarsBlockHeight(ctx) + std::round(12.0f * m));
        const float infoG = 0.82f * s.fontSize;
        auto infoZeile = [&](int zeile, ImU32 farbe, const std::string& text) {
            float g = infoG;
            ImVec2 gr = fontRegular()->CalcTextSizeA(g, 10000.0f, 0.0f, text.c_str());
            if (gr.x > innenB && gr.x > 1.0f) {
                g *= std::clamp(innenB / gr.x, 0.72f, 1.0f);
                gr = fontRegular()->CalcTextSizeA(g, 10000.0f, 0.0f, text.c_str());
            }
            const float mitteY = infoOrt.y + (static_cast<float>(zeile) + 0.5f) * layout.karteInfoZeileH;
            dl->AddText(fontRegular(), g, ImVec2(infoOrt.x, std::round(mitteY - 0.5f * gr.y)), farbe, text.c_str());
        };
        if (zeigtVorschau) {
            if (drawOtherChanges(ctx, dl, infoOrt, innenB, wJetzt, wDann, layout.karteInfoZeilen) == 0) {
                infoZeile(0, MUTED_COL, T("workbench.nothing_else_changes", "Nothing else changes."));
            }
        } else {
            const PracticalStats pw = computePracticalStats(werte, wJetzt);
            const std::string ttk = pw.ttkBody25m <= 0.004f ? std::string(T("workbench_stats.instant", "Instant"))
                                                            : (formatNumber(pw.ttkBody25m, 2) + " s");
            infoZeile(0, BRIGHT_COL, Tf("workbench.ttk_25m_hits_magazine", "TTK 25m: {0} · {1} hits · Magazine: {2}",
                                  {ttk, std::to_string(pw.bodyHits25m), std::to_string(pw.magazine)}));
            if (wJetzt.akimbo) {
                infoZeile(1, styleColor(s.accentLight),
                          T("workbench.akimbo_dual_wield_no_ads", "Dual-Wield (LMB left / RMB right · No ADS)"));
                infoZeile(2, MUTED_COL, T("workbench.akimbo_blocks_slots", "Blocks Optic, Underbarrel & Stock"));
            } else {
                infoZeile(1, MUTED_COL, T("workbench.hover_over_a_part_the", "Hover over a part: the bars show what it changes."));
            }
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
}

void zeichneUmbauFussleiste(WorkbenchContext& ctx, const UmbauLayout& layout, bool waffeGesperrt) {
    Build& build = ctx.loadout.buildOf(ctx.weapon);
    const float m = ctx.m;
    const ImGuiWindowFlags fussFlags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
        ImGuiWindowFlags_NoFocusOnAppearing;
    const float knopfLuecke = std::round(10.0f * m);
    const float knopfB = std::clamp(std::floor((layout.buehneRechtsUnten - layout.padX - 2.0f * knopfLuecke) / 3.0f),
                                    110.0f * m, 176.0f * m);

    ImGui::SetNextWindowPos(ImVec2(layout.padX, layout.footerTop));
    ImGui::SetNextWindowSize(ImVec2(3.0f * knopfB + 2.0f * knopfLuecke, layout.footerH));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    if (ImGui::Begin("##werkbank_umbau_fuss", nullptr, fussFlags)) {
        ImGui::SetCursorScreenPos(ImVec2(layout.padX, layout.footerTop));
        if (drawPillButton("##umbau_details", T("workbench.k_1_details", "[1] Details"), ImVec2(knopfB, layout.footerH),
                           layout.alleValuesAktiv, false, false, nullptr, nullptr, 0.86f)) {
            ctx.allStatsOpen = !ctx.allStatsOpen;
        }
        ctx.recordCoord("details");
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s", T("workbench.show_or_hide_all_exact", "Show or hide all exact weapon values (1 key).\nYou can still switch parts while here."));
        }

        ImGui::SetCursorScreenPos(ImVec2(layout.padX + knopfB + knopfLuecke, layout.footerTop));
        if (drawPillButton("##umbau_zufall", T("workbench_stats.random_build", "Random Build"),
                           ImVec2(knopfB, layout.footerH), false, false, waffeGesperrt, nullptr, nullptr, 0.86f)) {
            applyRandomBuild(ctx);
        }
        ctx.recordCoord("zufalls_bau");
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
            ImGui::SetTooltip("%s", waffeGesperrt
                                        ? T("workbench_stats.the_weapon_is_still_locked", "The weapon is still locked.")
                                        : T("workbench_stats.randomly_picks_unlocked_parts_for", "Randomly picks unlocked parts for this weapon."));
        }

        ImGui::SetCursorScreenPos(ImVec2(layout.padX + 2.0f * (knopfB + knopfLuecke), layout.footerTop));
        if (drawPillButton("##umbau_alles_abbauen", T("workbench.remove_all", "Remove All"),
                           ImVec2(knopfB, layout.footerH), false, false, build.empty(), nullptr, nullptr, 0.86f)) {
            if (!build.empty()) {
                build = Build{};
                ctx.result.buildChanged = true;
            }
        }
        ctx.recordCoord("alles_abbauen");
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
            ImGui::SetTooltip("%s", T("workbench_stats.remove_all_attached_parts_from", "Remove all attached parts from this weapon."));
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
}

} // namespace

void drawWorkbenchModify(WorkbenchContext& ctx) {
    const Values& werte = ctx.values;
    const WeaponClass klasse = ctx.weapon;
    Build& build = ctx.loadout.buildOf(klasse);
    const float m = ctx.m;
    const float W = ctx.windowSize.x;
    const float H = ctx.windowSize.y;
    const bool waffeGesperrt = !ctx.isWeaponUnlocked(klasse);

    // 1. Shared weapon header & 3D-to-2D projection of all functional slots.
    UmbauLayout layout;
    layout.headerH = drawWeaponHeader(ctx);
    const WorkbenchProjection proj = projectWorkbenchSlots(werte, build, ctx.view, klasse, W, H);

    // 2. Compute layout geometry for stage, weapon stats card / details column, and footer.
    layout.padX = std::round(28.0f * m);
    layout.footerH = std::round(46.0f * m);
    const float footerUntenPad = std::round(14.0f * m);
    layout.footerTop = H - layout.footerH - footerUntenPad;

    if (ctx.data.testAllStats) ctx.allStatsOpen = true;
    layout.alleValuesAktiv = ctx.allStatsOpen;
    layout.karteLuecke = std::round(12.0f * m);
    layout.karteB = std::round(std::clamp(0.27f * W, 380.0f * m, 504.0f * m));
    layout.kartePad = std::round(18.0f * m);
    layout.karteTitelH = std::round(34.0f * m);
    layout.karteInfoZeileH = std::round(22.0f * m);
    layout.karteInfoZeilen = 3;
    layout.karteBlockH = layout.karteTitelH + coreBarsBlockHeight(ctx) + std::round(12.0f * m) +
                         static_cast<float>(layout.karteInfoZeilen) * layout.karteInfoZeileH;
    layout.karteX = W - layout.padX - layout.karteB;
    layout.karteUnten = H - footerUntenPad;
    const float karteObenZu = layout.karteUnten - layout.karteBlockH - 2.0f * layout.kartePad;
    const float karteObenAuf = layout.headerH + std::round(12.0f * m);
    // The camera shifts the weapon left by half the column width (scene_frame.h: WorkbenchView).
    ctx.view.detailsOpen = layout.alleValuesAktiv;
    ctx.view.detailsOffset = 0.5f * (layout.karteB + layout.karteLuecke) / std::max(H, 1.0f);
    const float detailsT = std::clamp(ctx.view.detailsRatio, 0.0f, 1.0f);
    layout.detailsAnteil = detailsT * detailsT * (3.0f - 2.0f * detailsT);
    layout.karteOben = std::round(karteObenZu + (karteObenAuf - karteObenZu) * layout.detailsAnteil);
    layout.buehneRechtsUnten = layout.karteX - layout.karteLuecke;
    layout.buehneRechtsOben = W - layout.padX - layout.detailsAnteil * (layout.karteB + layout.karteLuecke);
    layout.buehneMitteX = proj.hasWeaponBounds ? proj.weaponCenterX : (0.5f * W);
    layout.buehneMitteY = proj.hasWeaponBounds
                              ? proj.weaponCenterY
                              : (ctx.data.weaponCenterY > layout.headerH + 20.0f && ctx.data.weaponCenterY < layout.footerTop - 20.0f
                                     ? ctx.data.weaponCenterY
                                     : 0.5f * (layout.headerH + layout.footerTop));

    // 3. Collect, sort, and arrange callout cards without overlap.
    CalloutSammlung callouts = sammleUndOrdneCallouts(ctx, proj, layout);
    const bool popoverAktiv = (ctx.popoverOpen || ctx.data.testPopoverOpen) && callouts.ersterFunktionalerSlot >= 0;
    if (ctx.data.testPopoverOpen && !ctx.popoverOpen) {
        ctx.popoverOpen = true;
    }

    // 4. Draw callout cards + 45° leader lines and floating selection popover.
    const ImVec2 maus = ImGui::GetIO().MousePos;
    const bool mausAufValuesKarte = maus.x >= layout.karteX && maus.x <= layout.karteX + layout.karteB &&
                                   maus.y >= layout.karteOben && maus.y <= layout.karteUnten;
    const BuehneErgebnis buehne = zeichneCalloutBuehne(ctx, layout, popoverAktiv, callouts.oben, callouts.unten);
    PopoverErgebnis popover = zeichneAuswahlPopover(ctx, layout, buehne.aktiveKarte, popoverAktiv, waffeGesperrt,
                                                    buehne.mausAufKarte, mausAufValuesKarte);

    // Simulate test screenshot preview if requested via CLI.
    const Slot activeSlotEnum = static_cast<Slot>(std::clamp(ctx.activeSlot, 0, SLOT_COUNT - 1));
    if (!popover.hatVorschau && !ctx.data.testPreviewPart.empty() && ctx.data.testPreviewPart != "ui_aus") {
        if (ctx.data.testPreviewPart == "-") {
            popover.vorschauTeil.clear();
            popover.hatVorschau = true;
        } else if (const AttachmentValues* tp = findAttachment(werte, ctx.data.testPreviewPart, klasse);
                   tp && tp->slot == activeSlotEnum) {
            popover.vorschauTeil = tp->id;
            popover.hatVorschau = true;
        }
    }
    if (popover.hatVorschau) {
        ctx.result.previewActive = true;
        ctx.result.previewSlot = ctx.activeSlot;
        ctx.result.previewPart = popover.vorschauTeil;
    }

    // 5. Draw weapon stats card / details column and footer.
    Build vorschauBau = build;
    if (popover.hatVorschau) {
        vorschauBau.in(activeSlotEnum) = popover.vorschauTeil;
        sanitize(vorschauBau, werte, klasse);
    }
    const WeaponValues wJetzt = computeWeapon(werte, build, klasse);
    const WeaponValues wDann = computeWeapon(werte, vorschauBau, klasse);
    const bool zeigtVorschau = popover.hatVorschau && popover.vorschauTeil != build.in(activeSlotEnum);

    zeichneUmbauValuesKarte(ctx, layout, wJetzt, wDann, zeigtVorschau, popover.vorschauTeil);
    zeichneUmbauFussleiste(ctx, layout, waffeGesperrt);

    // 6. Free rotation & zoom of the 3D weapon via mouse on the open stage.
    if (!buehne.mausAufKarte && !popover.mausAufPopover && !mausAufValuesKarte) {
        handleWeaponCamera(ctx, ImVec2(0.0f, layout.headerH), ImVec2(W, layout.footerTop));
    }
}

} // namespace milly::workbench
