// Milly v4.0 "Operation Fortress": Pause-Only Deployment Shop, Base-Command HQ,
// and Warzone Loadout Drop 1-5 Preset Picker (Dear ImGui tactical overlay).
#include "client/shop_overlay.h"

#include "client/icons.h"
#include "client/style.h"
#include "client/text.h"
#include "core/fortress.h"
#include "core/values.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace milly {

namespace {

constexpr ImU32 COL_CASH = IM_COL32(72, 232, 142, 255);
constexpr ImU32 COL_CASH_BG = IM_COL32(14, 44, 28, 232);
constexpr ImU32 COL_GOLD = IM_COL32(255, 206, 72, 255);
constexpr ImU32 COL_CYAN = IM_COL32(82, 214, 255, 255);
constexpr ImU32 COL_CRIMSON = IM_COL32(246, 86, 76, 255);
constexpr ImU32 COL_WHITE = IM_COL32(240, 244, 250, 255);
constexpr ImU32 COL_MUTED = IM_COL32(162, 174, 190, 255);
constexpr ImU32 COL_CARD_BG = IM_COL32(15, 20, 28, 236);
constexpr ImU32 COL_CARD_INNER = IM_COL32(20, 27, 37, 232);
constexpr ImU32 COL_BORDER = IM_COL32(66, 78, 96, 155);

std::string formatCash(int amount) {
    const bool neg = amount < 0;
    const std::string digits = std::to_string(std::abs(amount));
    std::string out;
    out.reserve(digits.size() + digits.size() / 3 + 2);
    if (neg) out.push_back('-');
    out.push_back('$');
    for (std::size_t i = 0; i < digits.size(); ++i) {
        if (i > 0 && (digits.size() - i) % 3 == 0) out.push_back(',');
        out.push_back(digits[i]);
    }
    return out;
}

bool loadoutHasPerk(const Loadout* lo, const char* perkId) {
    if (!lo || !perkId) return false;
    for (const std::string& p : lo->perks) {
        if (p == perkId) return true;
    }
    return false;
}

float fieldEngineerRepairFactor(const Values& values, const Loadout* lo) {
    if (!lo) return 1.0f;
    float mod = 0.0f;
    for (const std::string& id : lo->perks) {
        if (const PerkValues* pv = findPerk(values, id)) mod += pv->repairCost;
    }
    return std::clamp(1.0f + mod, 0.2f, 1.5f);
}

const char* padTypeLabel(PadType type, int sectorId = 0) {
    switch (type) {
    case PadType::Choke:
        return (sectorId < 0) ? T("fortress.pad_wall", "WALL") : T("fortress.pad_choke", "CHOKE");
    case PadType::Defense: return T("fortress.pad_defense", "DEFENSE");
    case PadType::Heavy: return T("fortress.pad_heavy", "HEAVY");
    }
    return T("fortress.pad_defense", "DEFENSE");
}

ImU32 padTypeColor(PadType type) {
    switch (type) {
    case PadType::Choke: return COL_GOLD;
    case PadType::Defense: return COL_CYAN;
    case PadType::Heavy: return COL_CRIMSON;
    }
    return COL_CYAN;
}

const char* priorityLabel(TargetPriority prio) {
    switch (prio) {
    case TargetPriority::Nearest: return T("fortress.prio_nearest", "Nearest");
    case TargetPriority::Strongest: return T("fortress.prio_strongest", "Strongest");
    case TargetPriority::Fastest: return T("fortress.prio_fastest", "Fastest");
    case TargetPriority::Densest: return T("fortress.prio_densest", "Densest");
    }
    return T("fortress.prio_nearest", "Nearest");
}

std::string sectorDisplayName(int sectorId, const Map* map) {
    if (sectorId < 0) return T("sector.central", "Central Yard");
    if (map && sectorId < static_cast<int>(map->sectors.size())) {
        const SectorDef& sec = map->sectors[static_cast<std::size_t>(sectorId)];
        if (sec.nameKey && *sec.nameKey) return T(sec.nameKey, sec.name);
        if (sec.name && *sec.name) return sec.name;
    }
    switch (sectorId) {
    case 0: return T("sector.0", "North Bastion");
    case 1: return T("sector.1", "West Command Yard");
    case 2: return T("sector.2", "East Artillery Deck");
    case 3: return T("sector.3", "South Fortress");
    default: return T("sector.central", "Central Yard");
    }
}

const char* structureIconName(StructureKind kind) {
    return structureIcon(kind);
}

// Draws an icon centered at (cx, cy) while strictly preserving aspect ratio and clamping
// BOTH width <= maxW and height <= maxH so no icon can ever overflow its box or overlap text.
void drawIconInBox(ImDrawList* dl, const char* name, float cx, float cy, float maxW, float maxH, ImU32 color) {
    if (!dl || !name || maxW <= 0.0f || maxH <= 0.0f) return;
    const float ar = std::max(icons().aspectRatio(name), 0.1f);
    const float drawH = std::min(maxH, maxW / ar);
    menuIconCentered(dl, name, cx, cy, drawH, color);
}

// Draws a crisp square icon slot with a subtle recessed dark frame and strictly fitted icon.
void drawStructureIconSlot(ImDrawList* dl, const char* name, ImVec2 boxMin, ImVec2 boxMax, float padPx,
                           ImU32 accentCol) {
    if (!dl || !name) return;
    const float r = std::max(3.0f, (boxMax.x - boxMin.x) * 0.14f);
    const ImU32 borderCol = (accentCol & 0x00FFFFFFu) | 0x55000000u;
    dl->AddRectFilled(boxMin, boxMax, IM_COL32(10, 14, 21, 224), r);
    dl->AddRect(boxMin, boxMax, borderCol, r, 0, 1.0f);
    const float cx = 0.5f * (boxMin.x + boxMax.x);
    const float cy = 0.5f * (boxMin.y + boxMax.y);
    const float innerW = std::max(4.0f, (boxMax.x - boxMin.x) - 2.0f * padPx);
    const float innerH = std::max(4.0f, (boxMax.y - boxMin.y) - 2.0f * padPx);
    drawIconInBox(dl, name, cx, cy, innerW, innerH, accentCol);
}

ImU32 structureAccentColor(StructureKind kind) {
    switch (kind) {
    case StructureKind::SteelBarricade: return IM_COL32(236, 178, 56, 255);
    case StructureKind::FloorTrap: return IM_COL32(94, 224, 255, 255);
    case StructureKind::MineLaserBarrier: return IM_COL32(250, 96, 84, 255);
    case StructureKind::TwinAutocannon: return COL_CYAN;
    case StructureKind::InfernoThrower: return IM_COL32(255, 134, 52, 255);
    case StructureKind::TeslaCoil: return IM_COL32(142, 198, 255, 255);
    case StructureKind::RepairSupportHub: return COL_CASH;
    case StructureKind::SniperTurret: return IM_COL32(238, 108, 118, 255);
    case StructureKind::FlakShotgunTurret: return IM_COL32(255, 184, 72, 255);
    case StructureKind::SiegeHowitzer: return IM_COL32(255, 128, 58, 255);
    case StructureKind::HeavyRailgun: return IM_COL32(80, 208, 255, 255);
    case StructureKind::CiwsPhalanx: return IM_COL32(232, 240, 248, 255);
    case StructureKind::MlrsLauncher: return IM_COL32(255, 96, 72, 255);
    case StructureKind::HeliosLaser: return COL_GOLD;
    default: return COL_CYAN;
    }
}

const char* structureRoleFallback(StructureKind kind) {
    switch (kind) {
    case StructureKind::SteelBarricade: return "Armored embrasure wall blocking enemy lanes";
    case StructureKind::FloorTrap: return "Slowing floor emitter disrupting rushers";
    case StructureKind::MineLaserBarrier: return "Tripwire corridor blasts & automated mines";
    case StructureKind::TwinAutocannon: return "360-deg dual-barrel all-rounder turret";
    case StructureKind::InfernoThrower: return "Close-range flame projector + burn DoT";
    case StructureKind::TeslaCoil: return "Arc lightning turret chaining across squads";
    case StructureKind::RepairSupportHub: return "Auto-repair aura + player ammo/plate rack";
    case StructureKind::SniperTurret: return "Long-range precision specialist hunter";
    case StructureKind::FlakShotgunTurret: return "Brutal close-range heavy buckshot scatter";
    case StructureKind::SiegeHowitzer: return "Massive 155mm artillery shell + shockwave";
    case StructureKind::HeavyRailgun: return "Charged hyper-velocity piercing blue rail";
    case StructureKind::CiwsPhalanx: return "Giant 6-barrel Gatling rotary bullet hail";
    case StructureKind::MlrsLauncher: return "Multi-rocket salvo obliterating groups";
    case StructureKind::HeliosLaser: return "Continuous solar-energy focusing beam";
    default: return "";
    }
}

const char* branchDescFallback(StructureKind kind, Tier3Branch branch) {
    const bool a = (branch == Tier3Branch::PathA);
    switch (kind) {
    case StructureKind::SteelBarricade:
        return a ? "Extreme HP bunker wall + embrasure mini-laser" : "Copper Tesla ribs shock & stun melee attackers";
    case StructureKind::FloorTrap:
        return a ? "Cryo ice grid nearly freezes Rushers & K9" : "Molten thermite melts shields & heavy armor";
    case StructureKind::MineLaserBarrier:
        return a ? "Continuous lethal plasma beams slice the choke" : "Continuously deploys fresh directional Claymores";
    case StructureKind::TwinAutocannon:
        return a ? "4 barrels with blistering fire rate vs hordes" : "Armor-piercing explosive rounds vs shields/heavies";
    case StructureKind::InfernoThrower:
        return a ? "Dual nozzles leave burning napalm fire pools" : "Liquid-nitrogen cone freezes Rusher & K9 hordes";
    case StructureKind::TeslaCoil:
        return a ? "Triple storm coils chain lightning to 6 foes" : "EMP dish stuns specialists, shields & sentries";
    case StructureKind::RepairSupportHub:
        return a ? "2 flying repair drones rapidly weld nearby pads" : "+25% fire rate & damage aura for nearby turrets";
    case StructureKind::SniperTurret:
        return a ? "1-hit precision headshots vs Bombers/HVTs" : "20mm rail-assisted rounds pierce helmets & armor";
    case StructureKind::FlakShotgunTurret:
        return a ? "Incendiary volley ignites entire enemy cones" : "Pneumatic shockwave shoves Rushers & Bombers back";
    case StructureKind::SiegeHowitzer:
        return a ? "Shell splits into 5 cluster sub-munitions" : "Huge thermobaric blast + lingering fire crater";
    case StructureKind::HeavyRailgun:
        return a ? "Pierces full lines, shields & melts VEX" : "Dual alternating Gauss rails for rapid salvos";
    case StructureKind::CiwsPhalanx:
        return a ? "2,400 RPM tracer storm shreds massive hordes" : "Airburst flak shells detonate over cover";
    case StructureKind::MlrsLauncher:
        return a ? "Launches 8 homing swarm rockets at once" : "Gigantic guided cruise missile obliterates bosses";
    case StructureKind::HeliosLaser:
        return a ? "Ramps beam DPS exponentially vs Bosses/VEX" : "Prism crystal splits continuous beam onto 3 foes";
    default:
        return "";
    }
}

std::string localizedStructureName(StructureKind kind) {
    const std::string key = std::string("fortress.struct.") + structureId(kind) + ".name";
    return T(key.c_str(), structureName(kind));
}

std::string localizedStructureDesc(StructureKind kind) {
    const std::string key = std::string("fortress.struct.") + structureId(kind) + ".desc";
    return T(key.c_str(), structureRoleFallback(kind));
}

std::string localizedBranchName(StructureKind kind, Tier3Branch branch) {
    if (branch == Tier3Branch::None) return {};
    const std::string key = std::string("fortress.struct.") + structureId(kind) +
                            (branch == Tier3Branch::PathA ? ".a_name" : ".b_name");
    return T(key.c_str(), tier3BranchName(kind, branch));
}

std::string localizedBranchDesc(StructureKind kind, Tier3Branch branch) {
    if (branch == Tier3Branch::None) return {};
    const std::string key = std::string("fortress.struct.") + structureId(kind) +
                            (branch == Tier3Branch::PathA ? ".a_desc" : ".b_desc");
    return T(key.c_str(), branchDescFallback(kind, branch));
}

const char* branchMasteryFallback(StructureKind kind, Tier3Branch branch) {
    const bool a = (branch == Tier3Branch::PathA);
    switch (kind) {
    case StructureKind::SteelBarricade:
        return a ? "Mastery: Twin-pulse embrasure defense laser and apex bunker armor HP."
                 : "Mastery: Wider high-voltage shock radius with longer stun and chain arcs.";
    case StructureKind::FloorTrap:
        return a ? "Mastery: Deeper cryo stasis freeze with brittle bonus damage taken."
                 : "Mastery: Intensified thermite armor-shred across a wider scorching zone.";
    case StructureKind::MineLaserBarrier:
        return a ? "Mastery: Overdriven plasma beam array slices crossing squads much faster."
                 : "Mastery: Faster Auto-Claymore restock, higher mine cap, and heavier blasts.";
    case StructureKind::TwinAutocannon:
        return a ? "Mastery: Hyper-spool Quad Shredder unleashes extreme cyclic fire rate."
                 : "Mastery: Larger AP-Explosive blast radius with heavier armor penetration.";
    case StructureKind::InfernoThrower:
        return a ? "Mastery: Oversized, longer-burning napalm pools blanket the killzone."
                 : "Mastery: Deep-freeze cryo cone inflicts lethal brittle frostbite damage.";
    case StructureKind::TeslaCoil:
        return a ? "Mastery: Storm Coil chains high-voltage lightning across up to 9 targets."
                 : "Mastery: Wider EMP Disruptor blast radius with extended specialist stun.";
    case StructureKind::RepairSupportHub:
        return a ? "Mastery: Deploys 3 flying repair drones with accelerated welding speed."
                 : "Mastery: Boosts nearby turrets by +40% fire rate & damage across a wider aura.";
    case StructureKind::SniperTurret:
        return a ? "Mastery: Amplified lethal headshot multiplier with faster chamber cycle."
                 : "Mastery: Heavy 20mm rounds pierce multiple armored targets with boss bonus.";
    case StructureKind::FlakShotgunTurret:
        return a ? "Mastery: Wider Dragon's Breath flame cone with searing high-DoT burn."
                 : "Mastery: Massive pneumatic knockback wave staggers and stuns rushers.";
    case StructureKind::SiegeHowitzer:
        return a ? "Mastery: Cluster shell bursts into 8 devastating secondary bomblets."
                 : "Mastery: Colossal thermobaric blast leaves a wider, hotter fire crater.";
    case StructureKind::HeavyRailgun:
        return a ? "Mastery: Widened hyper-pierce plasma rail melts shields and Commander VEX."
                 : "Mastery: Faster alternating Twin Gauss salvos with plasma impact splash.";
    case StructureKind::CiwsPhalanx:
        return a ? "Mastery: Hyper-ROF Vulcan Storm floods lanes with relentless tracer hail."
                 : "Mastery: Expanded airburst flak dome shreds enemies hiding behind cover.";
    case StructureKind::MlrsLauncher:
        return a ? "Mastery: Unleashes a 12-rocket homing swarm salvo across enemy ranks."
                 : "Mastery: Twin-wave Bunker-Buster warhead obliterates bosses and squads.";
    case StructureKind::HeliosLaser:
        return a ? "Mastery: Accelerated thermal ramp climbs to a devastating apex melt cap."
                 : "Mastery: Crystalline Prism splits the beam onto up to 5 targets at once.";
    default:
        return "";
    }
}

std::string localizedBranchMastery(StructureKind kind, Tier3Branch branch) {
    if (branch == Tier3Branch::None) return {};
    const std::string key = std::string("fortress.struct.") + structureId(kind) +
                            (branch == Tier3Branch::PathA ? ".a_mastery" : ".b_mastery");
    return T(key.c_str(), branchMasteryFallback(kind, branch));
}

std::string formatRate(float rof) {
    char buf[24];
    if (rof >= 10.0f) std::snprintf(buf, sizeof buf, "%.0f", static_cast<double>(rof));
    else std::snprintf(buf, sizeof buf, "%.1f", static_cast<double>(rof));
    return buf;
}

int investedStructureCost(const FortressValues& fv, StructureKind kind, int tier) {
    return fv.structure(kind).totalInvestedCost(tier);
}

int structureRepairCost(const FortressValues& fv, const FortressPadState& pad, float repairDiscountFactor,
                        int costMult = 1) {
    if (!pad.active() || pad.hpMax <= 1.0f || pad.hp >= pad.hpMax - 0.5f) return 0;
    const float missingRatio = std::clamp(1.0f - (pad.hp / pad.hpMax), 0.0f, 1.0f);
    const int baseCost = investedStructureCost(fv, pad.kind, static_cast<int>(pad.tier)) * std::max(costMult, 1);
    const float raw = static_cast<float>(baseCost) * fv.repairCostRatio * missingRatio * repairDiscountFactor;
    return std::max(25, static_cast<int>(std::lround(raw)));
}

int structureSellRefund(const FortressValues& fv, const FortressPadState& pad, int costMult = 1) {
    if (!pad.active()) return 0;
    const int total = investedStructureCost(fv, pad.kind, static_cast<int>(pad.tier)) * std::max(costMult, 1);
    return std::max(0, static_cast<int>(std::lround(static_cast<float>(total) * fv.sellRefundRatio)));
}

void drawBadge(ImDrawList* dl, ImVec2 pos, const char* text, ImU32 textCol, ImU32 bgCol, ImU32 borderCol,
               float fontSize, float padX, float height) {
    ImFont* f = style().bold ? style().bold : ImGui::GetFont();
    const ImVec2 ts = f->CalcTextSizeA(fontSize, 10000.0f, 0.0f, text);
    const ImVec2 end(pos.x + ts.x + 2.0f * padX, pos.y + height);
    dl->AddRectFilled(pos, end, bgCol, 4.0f);
    dl->AddRect(pos, end, borderCol, 4.0f, 0, 1.1f);
    dl->AddText(f, fontSize, ImVec2(std::round(pos.x + padX), std::round(pos.y + 0.5f * (height - ts.y))), textCol,
                text);
}

// Vector 5-point golden star (no Unicode font-glyph dependency).
void drawGoldStar(ImDrawList* dl, ImVec2 center, float outerR, ImU32 col) {
    const float innerR = outerR * 0.42f;
    ImVec2 pts[10];
    constexpr float kPi = 3.14159265358979323846f;
    for (int i = 0; i < 10; ++i) {
        const float r = (i % 2 == 0) ? outerR : innerR;
        const float a = -0.5f * kPi + static_cast<float>(i) * (kPi / 5.0f);
        pts[i] = ImVec2(center.x + std::cos(a) * r, center.y + std::sin(a) * r);
    }
    for (int i = 0; i < 10; ++i) {
        dl->AddTriangleFilled(center, pts[i], pts[(i + 1) % 10], col);
    }
}

// Draws a crisp 6-pip tier progression strip (LV.1 -> LV.2 -> LV.3 -> LV.4 -> LV.5 A/B -> LV.6 Mastery).
float drawTierProgressPips(ImDrawList* dl, ImVec2 pos, int tier, Tier3Branch branch, float s, ImFont* fBold,
                           float fontSize, bool compact) {
    const float pipH = std::round((compact ? 14.0f : 18.0f) * s);
    const float gap = std::round((compact ? 3.0f : 4.0f) * s);
    const float lblFs = (compact ? 0.56f : 0.64f) * fontSize;
    float x = pos.x;
    for (int t = 1; t <= static_cast<int>(FORTRESS_MAX_TIER); ++t) {
        const bool reached = tier >= t;
        const bool isBranch = (t == static_cast<int>(FORTRESS_BRANCH_TIER));
        const bool isMastery = (t == static_cast<int>(FORTRESS_MASTERY_TIER));
        const float pipW = std::round((isMastery ? (compact ? 24.0f : 34.0f)
                                                 : (isBranch ? (compact ? 22.0f : 30.0f) : (compact ? 16.0f : 22.0f))) *
                                      s);
        const ImVec2 a(x, pos.y);
        const ImVec2 b(x + pipW, pos.y + pipH);

        ImU32 accent = COL_CYAN;
        if (isMastery) {
            accent = COL_GOLD;
        } else if (isBranch) {
            accent = (branch == Tier3Branch::PathB) ? COL_GOLD : COL_CYAN;
        }
        const ImU32 fill = reached ? ((accent & 0x00FFFFFFu) | (isMastery ? 0x58000000u : 0x42000000u))
                                   : IM_COL32(16, 22, 30, 210);
        const ImU32 border = reached ? accent : IM_COL32(68, 80, 98, 150);
        const ImU32 txtCol = reached ? (isMastery ? COL_GOLD : COL_WHITE) : IM_COL32(118, 128, 144, 190);
        dl->AddRectFilled(a, b, fill, 3.0f * s);
        dl->AddRect(a, b, border, 3.0f * s, 0, reached ? 1.2f : 0.9f);

        if (isMastery) {
            const float starR = (compact ? 3.6f : 4.5f) * s;
            drawGoldStar(dl, ImVec2(a.x + (compact ? 7.0f : 9.5f) * s, a.y + 0.5f * pipH), starR,
                         reached ? COL_GOLD : IM_COL32(130, 120, 88, 170));
            const char* lbl = "6";
            const ImVec2 ts = fBold->CalcTextSizeA(lblFs, 10000.0f, 0.0f, lbl);
            dl->AddText(fBold, lblFs,
                        ImVec2(std::round(a.x + (compact ? 13.5f : 18.0f) * s), std::round(a.y + 0.5f * (pipH - ts.y))),
                        txtCol, lbl);
        } else {
            const char* lbl = "1";
            if (t == 2) lbl = "2";
            else if (t == 3) lbl = "3";
            else if (t == 4) lbl = "4";
            else if (isBranch) {
                lbl = (reached && branch == Tier3Branch::PathA)
                          ? "5A"
                          : ((reached && branch == Tier3Branch::PathB) ? "5B" : "A/B");
            }
            const ImVec2 ts = fBold->CalcTextSizeA(lblFs, 10000.0f, 0.0f, lbl);
            dl->AddText(fBold, lblFs,
                        ImVec2(std::round(a.x + 0.5f * (pipW - ts.x)), std::round(a.y + 0.5f * (pipH - ts.y))),
                        txtCol, lbl);
        }
        x += pipW + gap;
    }
    return x - pos.x;
}

bool drawShopButton(const char* id, const char* label, ImVec2 size, bool enabled, bool highlighted,
                    ImU32 highlightCol = 0) {
    const Style& st = style();
    const ImU32 accent = highlightCol != 0 ? highlightCol : styleColor(st.accent);
    ImGui::PushID(id);
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const ImVec2 p1(p0.x + size.x, p0.y + size.y);
    const bool clicked = menuHotspot("##btn", size) && enabled;
    const bool hovered = enabled && ImGui::IsItemHovered();
    const bool held = enabled && ImGui::IsItemActive();
    const float t = styleSmooth(ImGui::GetItemID(), hovered ? 1.0f : 0.0f);
    ImGui::PopID();

    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImU32 fill = IM_COL32(28, 36, 48, 224);
    ImU32 border = COL_BORDER;
    ImU32 txtCol = COL_WHITE;
    if (!enabled) {
        fill = IM_COL32(18, 22, 29, 170);
        border = IM_COL32(55, 62, 74, 110);
        txtCol = IM_COL32(118, 126, 138, 180);
    } else if (highlighted) {
        const float boost = held ? 0.85f : (0.95f + 0.15f * t);
        const int r = std::clamp(static_cast<int>(((accent >> 0) & 0xFFu) * boost * 0.28f), 0, 255);
        const int g = std::clamp(static_cast<int>(((accent >> 8) & 0xFFu) * boost * 0.28f), 0, 255);
        const int b = std::clamp(static_cast<int>(((accent >> 16) & 0xFFu) * boost * 0.28f), 0, 255);
        fill = IM_COL32(r, g, b, 236);
        border = accent;
        txtCol = hovered ? COL_WHITE : accent;
    } else if (hovered) {
        fill = IM_COL32(40, 50, 66, 238);
        border = styleColor(st.accent, 0.88f);
        txtCol = COL_WHITE;
    }
    dl->AddRectFilled(p0, p1, fill, 5.0f);
    dl->AddRect(p0, p1, border, 5.0f, 0, highlighted ? 1.5f : 1.1f);
    ImFont* f = st.bold ? st.bold : ImGui::GetFont();
    float fg = st.fontSize * 0.80f;
    ImVec2 ts = f->CalcTextSizeA(fg, 10000.0f, 0.0f, label);
    const float maxW = std::max(24.0f, size.x - 12.0f);
    if (ts.x > maxW && ts.x > 1.0f) {
        fg *= std::clamp(maxW / ts.x, 0.72f, 1.0f);
        ts = f->CalcTextSizeA(fg, 10000.0f, 0.0f, label);
    }
    dl->AddText(f, fg, ImVec2(std::round(p0.x + 0.5f * (size.x - ts.x)), std::round(p0.y + 0.5f * (size.y - ts.y))),
                txtCol, label);
    return clicked;
}

void drawDeploymentShopTab(const ShopOverlayData& data, ShopOverlayResult& out, float availW, float availH) {
    const Style& st = style();
    const float s = st.scale;
    const GameState& gs = *data.state;
    const PlayerState& ps = gs.player;
    const FortressValues& fv = data.values->fortress;
    const int cash = ps.fortress.cash;
    const bool alive = !ps.dead && !ps.downed && !ps.bledOut;
    const bool shopAllowed =
        alive && (gs.waves.phase == WavePhase::Break || gs.waves.phase == WavePhase::Prep || data.sandbox || gs.waves.paused);
    ImFont* fBold = st.bold ? st.bold : ImGui::GetFont();
    ImFont* fReg = st.regular ? st.regular : ImGui::GetFont();

    const float gap = std::round(14.0f * s);
    const float colW = std::floor(0.5f * (availW - gap));

    if (!ImGui::BeginChild("##deployment_shop_scroll", ImVec2(availW, availH), ImGuiChildFlags_NavFlattened)) {
        ImGui::EndChild();
        return;
    }

    const float innerW = ImGui::GetContentRegionAvail().x;
    const float leftW = std::floor(0.52f * (innerW - gap));
    const float rightW = innerW - gap - leftW;
    const float startY = ImGui::GetCursorPosY();

    auto beginCard = [&](float x, float y, float w, float h, ImU32 accentEdge) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 wp = ImGui::GetWindowPos();
        const float scrollY = ImGui::GetScrollY();
        const ImVec2 a(wp.x + x, wp.y + y - scrollY);
        const ImVec2 b(a.x + w, a.y + h);
        dl->AddRectFilled(a, b, COL_CARD_BG, 8.0f * s);
        dl->AddRect(a, b, COL_BORDER, 8.0f * s, 0, 1.1f);
        dl->AddRectFilled(ImVec2(a.x + 1.0f, a.y + 6.0f * s), ImVec2(a.x + 4.5f * s, b.y - 6.0f * s), accentEdge,
                          2.0f * s);
        return a;
    };

    // --- LEFT COLUMN: Warzone Loadout Drop, Weapon Overclock, Permanent K9 Pack ---
    float ly = startY;
    const float pad = std::round(14.0f * s);

    // 1. Warzone Loadout Drop Card
    {
        const float cardH = std::round((ps.fortress.loadoutDropPending ? 152.0f : 118.0f) * s);
        const ImVec2 a = beginCard(0.0f, ly, leftW, cardH, COL_GOLD);
        ImDrawList* dl = ImGui::GetWindowDrawList();

        const float icoH = std::round(34.0f * s);
        drawIconInBox(dl, "loot_crate", a.x + pad + 22.0f * s, a.y + 38.0f * s, std::round(38.0f * s), icoH, COL_GOLD);

        const float tx = a.x + pad + 52.0f * s;
        const float btnW = std::round(148.0f * s);
        const float btnH = std::round(38.0f * s);
        dl->AddText(fBold, 0.98f * st.fontSize, ImVec2(tx, a.y + 12.0f * s), COL_GOLD,
                    T("fortress.shop_loadout_drop", "WARZONE LOADOUT DROP"));
        dl->AddText(fReg, 0.76f * st.fontSize, ImVec2(tx, a.y + 36.0f * s), COL_MUTED,
                    T("fortress.shop_loadout_drop_desc",
                      "Parachute crate with signal smoke. Swap to any 1-5 Workbench preset (Overclock kept)."),
                    nullptr, leftW - (tx - a.x) - btnW - 22.0f * s);

        const int cost = fv.loadoutDropCost;
        const bool canBuy = shopAllowed && cash >= cost;
        const std::string btnLabel = Tf("fortress.buy_price", "BUY {0}", {formatCash(cost)});
        ImGui::SetCursorScreenPos(ImVec2(a.x + leftW - pad - btnW, a.y + 18.0f * s));
        if (drawShopButton("buy_loadout_drop", btnLabel.c_str(), ImVec2(btnW, btnH), canBuy, canBuy, COL_GOLD)) {
            out.cmds.push_back({FortressCmd::BuyLoadoutDrop, 0, 0});
        }
        if (ps.fortress.loadoutDropPending) {
            ImGui::SetCursorScreenPos(ImVec2(tx, a.y + cardH - std::round(42.0f * s)));
            if (drawShopButton("open_preset_picker",
                               T("fortress.open_preset_picker", "OPEN LOADOUT PRESET PICKER"),
                               ImVec2(leftW - (tx - a.x) - pad, std::round(32.0f * s)), true, true, COL_CASH)) {
                out.openPresetPicker = true;
            }
        }
        ly += cardH + gap;
    }

    // 2. Weapon Overclock (Pack-a-Punch Lv.1-3)
    {
        const int slotCount = std::clamp(gs.weaponCount, 2, MAX_WEAPON_SLOTS);
        const float rowH = std::round(66.0f * s);
        const float rowGap = std::round(8.0f * s);
        const float headerH = std::round(50.0f * s);
        const float footerH = std::round(24.0f * s);
        const float cardH = headerH + static_cast<float>(slotCount) * rowH +
                            static_cast<float>(std::max(slotCount - 1, 0)) * rowGap + footerH + 14.0f * s;
        const ImVec2 a = beginCard(0.0f, ly, leftW, cardH, styleColor(st.accent));
        ImDrawList* dl = ImGui::GetWindowDrawList();

        dl->AddText(fBold, 0.98f * st.fontSize, ImVec2(a.x + pad + 4.0f * s, a.y + 12.0f * s), COL_WHITE,
                    T("fortress.shop_overclock_title", "WEAPON OVERCLOCK (PACK-A-PUNCH)"));
        dl->AddText(fReg, 0.74f * st.fontSize, ImVec2(a.x + pad + 4.0f * s, a.y + 33.0f * s), COL_MUTED,
                    T("fortress.shop_overclock_note", "Persists on each weapon slot across Loadout Drop swaps."));

        const char* slotLabels[MAX_WEAPON_SLOTS] = {
            T("fortress.slot_primary", "PRIMARY"),
            T("fortress.slot_secondary", "SECONDARY"),
            T("fortress.slot_special", "SPECIAL"),
        };

        float ry = a.y + headerH + 6.0f * s;
        for (int slot = 0; slot < slotCount; ++slot) {
            const ImVec2 ra(a.x + pad, ry);
            const ImVec2 rb(a.x + leftW - pad, ry + rowH);
            dl->AddRectFilled(ra, rb, COL_CARD_INNER, 6.0f * s);
            dl->AddRect(ra, rb, COL_BORDER, 6.0f * s);

            const int wcIdx = std::clamp(gs.weaponSlots[static_cast<std::size_t>(slot)].weaponClass, 0, WEAPON_COUNT - 1);
            const WeaponClass wc = static_cast<WeaponClass>(wcIdx);
            const std::string wIcon = std::string("weapon_") + weaponId(wc);
            const std::string wName = Tw(data.values->baseWeapon(wc).name);
            const int curLv = std::clamp<int>(ps.fortress.overclock[static_cast<std::size_t>(slot)], 0,
                                              FORTRESS_OVERCLOCK_MAX);

            // Weapon silhouette
            const float silAreaW = std::round(82.0f * s);
            drawIconInBox(dl, wIcon.c_str(), ra.x + 10.0f * s + 0.5f * silAreaW, ra.y + 0.5f * rowH,
                          silAreaW - 8.0f * s, std::round(34.0f * s), curLv > 0 ? COL_GOLD : COL_WHITE);

            const float infoX = ra.x + silAreaW + 20.0f * s;
            const float btnW = std::round(138.0f * s);
            const float btnH = std::round(36.0f * s);

            const std::string titleLine = std::string(slotLabels[slot]) + " · " + wName;
            dl->AddText(fBold, 0.86f * st.fontSize, ImVec2(infoX, ra.y + 8.0f * s), COL_WHITE, titleLine.c_str());

            // Level badge
            const std::string lvStr =
                curLv > 0 ? Tf("fortress.oc_level", "LV.{0}", {std::to_string(curLv)}) : std::string("LV.0");
            const ImU32 lvCol = curLv >= FORTRESS_OVERCLOCK_MAX ? COL_GOLD : (curLv > 0 ? COL_CYAN : COL_MUTED);
            const float titleW = fBold->CalcTextSizeA(0.86f * st.fontSize, 10000.0f, 0.0f, titleLine.c_str()).x;
            drawBadge(dl, ImVec2(std::min(infoX + titleW + 8.0f * s, rb.x - btnW - 72.0f * s), ra.y + 7.0f * s),
                      lvStr.c_str(), lvCol, IM_COL32(18, 28, 38, 220), lvCol, 0.70f * st.fontSize, 6.0f * s, 19.0f * s);

            // Stats line (shows next level boost if < max, else current max boost)
            const int showLv = std::min(curLv + 1, FORTRESS_OVERCLOCK_MAX);
            const int dmgPct = static_cast<int>(std::lround((fv.overclockDmgFactor(showLv) - 1.0f) * 100.0f));
            const int magPct = static_cast<int>(std::lround((fv.overclockMagFactor(showLv) - 1.0f) * 100.0f));
            const int relPct = static_cast<int>(std::lround((1.0f - fv.overclockReloadFactor(showLv)) * 100.0f));
            const std::string statStr =
                curLv >= FORTRESS_OVERCLOCK_MAX
                    ? Tf("fortress.oc_max_stats", "MAX: +{0}% DMG · +{1}% MAG · -{2}% RELOAD",
                         {std::to_string(dmgPct), std::to_string(magPct), std::to_string(relPct)})
                    : Tf("fortress.oc_next_stats", "Lv.{0}: +{1}% DMG · +{2}% MAG · -{3}% RELOAD",
                         {std::to_string(showLv), std::to_string(dmgPct), std::to_string(magPct),
                          std::to_string(relPct)});
            dl->AddText(fReg, 0.72f * st.fontSize, ImVec2(infoX, ra.y + 34.0f * s),
                        curLv >= FORTRESS_OVERCLOCK_MAX ? COL_GOLD : COL_MUTED, statStr.c_str());

            ImGui::SetCursorScreenPos(ImVec2(rb.x - btnW - 10.0f * s, ra.y + 0.5f * (rowH - btnH)));
            if (curLv >= FORTRESS_OVERCLOCK_MAX) {
                drawShopButton(("oc_max_" + std::to_string(slot)).c_str(), T("fortress.maxed", "MAXED"),
                               ImVec2(btnW, btnH), false, false);
            } else {
                const int cost = fv.overclockNextCost(curLv);
                const bool canBuy = shopAllowed && cash >= cost;
                const std::string lbl = Tf("fortress.upgrade_price", "LV.{0} {1}",
                                           {std::to_string(curLv + 1), formatCash(cost)});
                if (drawShopButton(("oc_buy_" + std::to_string(slot)).c_str(), lbl.c_str(), ImVec2(btnW, btnH),
                                   canBuy, canBuy, COL_CYAN)) {
                    out.cmds.push_back({FortressCmd::BuyOverclock, static_cast<std::uint8_t>(slot), 0});
                }
            }
            ry += rowH + rowGap;
        }
        ly += cardH + gap;
    }

    // --- RIGHT COLUMN: Permanent K9 Pack & Base Support ---
    float ry = startY;
    const float rx = leftW + gap;

    // 3. Permanent K9 Pack (Lv.1-4)
    {
        const float cardH = std::round(132.0f * s);
        const ImVec2 a = beginCard(rx, ry, rightW, cardH, COL_CYAN);
        ImDrawList* dl = ImGui::GetWindowDrawList();

        const int curLv = std::clamp<int>(ps.fortress.k9PackLevel, 0, FORTRESS_K9_PACK_MAX);
        const bool hasPackMaster = loadoutHasPerk(data.activeLoadout, "pack_master");

        drawIconInBox(dl, "streak_k9", a.x + pad + 24.0f * s, a.y + 44.0f * s, std::round(38.0f * s),
                      std::round(36.0f * s), COL_CYAN);
        const float tx = a.x + pad + 56.0f * s;
        const float btnW = std::round(148.0f * s);
        const float btnH = std::round(40.0f * s);

        const std::string k9Title =
            Tf("fortress.shop_k9_title", "PERMANENT K9 PACK (LV.{0}/{1})",
               {std::to_string(curLv), std::to_string(FORTRESS_K9_PACK_MAX)});
        dl->AddText(fBold, 0.96f * st.fontSize, ImVec2(tx, a.y + 12.0f * s), COL_CYAN, k9Title.c_str());

        if (hasPackMaster) {
            const float tw = fBold->CalcTextSizeA(0.96f * st.fontSize, 10000.0f, 0.0f, k9Title.c_str()).x;
            drawBadge(dl, ImVec2(std::min(tx + tw + 8.0f * s, a.x + rightW - pad - btnW - 96.0f * s), a.y + 11.0f * s),
                      T("fortress.pack_master_tag", "PACK MASTER"), COL_CASH, COL_CASH_BG, COL_CASH,
                      0.68f * st.fontSize, 6.0f * s, 19.0f * s);
        }

        const int showLv = std::min(curLv + 1, FORTRESS_K9_PACK_MAX);
        const int dogsNow = fv.k9CountForLevel(curLv);
        const int dogsNext = fv.k9CountForLevel(showLv);
        const int hpNext = static_cast<int>(std::lround(fv.k9HpForLevel(showLv) * (hasPackMaster ? 1.35f : 1.0f)));
        const int dmgNext = static_cast<int>(std::lround(fv.k9DmgForLevel(showLv) * (hasPackMaster ? 1.25f : 1.0f)));

        const std::string statsLine =
            curLv >= FORTRESS_K9_PACK_MAX
                ? Tf("fortress.k9_stats_max", "Active Pack: {0} Dogs · {1} HP · {2} Bite DMG",
                     {std::to_string(dogsNow), std::to_string(hpNext), std::to_string(dmgNext)})
                : Tf("fortress.k9_stats_next", "Next (Lv.{0}): {1} Dogs · {2} HP · {3} Bite DMG",
                     {std::to_string(showLv), std::to_string(dogsNext), std::to_string(hpNext),
                      std::to_string(dmgNext)});
        dl->AddText(fReg, 0.78f * st.fontSize, ImVec2(tx, a.y + 38.0f * s), COL_WHITE, statsLine.c_str());
        dl->AddText(fReg, 0.74f * st.fontSize, ImVec2(tx, a.y + 62.0f * s), COL_MUTED,
                    T("fortress.k9_respawn_note", "Fallen dogs automatically respawn at wave end."),
                    nullptr, rightW - (tx - a.x) - btnW - 22.0f * s);

        ImGui::SetCursorScreenPos(ImVec2(a.x + rightW - pad - btnW, a.y + 24.0f * s));
        if (curLv >= FORTRESS_K9_PACK_MAX) {
            drawShopButton("k9_max", T("fortress.maxed", "MAXED"), ImVec2(btnW, btnH), false, false);
        } else {
            const int cost = fv.k9NextCost(curLv);
            const bool canBuy = shopAllowed && cash >= cost;
            const std::string lbl = Tf("fortress.upgrade_price", "LV.{0} {1}",
                                       {std::to_string(curLv + 1), formatCash(cost)});
            if (drawShopButton("k9_buy", lbl.c_str(), ImVec2(btnW, btnH), canBuy, canBuy, COL_CYAN)) {
                out.cmds.push_back({FortressCmd::BuyK9Pack, 0, 0});
            }
        }
        ry += cardH + gap;
    }

    // 4. Base Support Card
    {
        int damagedCount = 0;
        for (const FortressPadState& padState : gs.fortress.pads) {
            if (padState.active() && padState.hp < padState.hpMax - 0.5f) ++damagedCount;
        }
        const float rowH = std::round(60.0f * s);
        const float rowGap = std::round(8.0f * s);
        const float headerH = std::round(42.0f * s);
        const float cardH = headerH + 2.0f * rowH + rowGap + 16.0f * s;
        const ImVec2 a = beginCard(rx, ry, rightW, cardH, COL_CASH);
        ImDrawList* dl = ImGui::GetWindowDrawList();

        dl->AddText(fBold, 0.98f * st.fontSize, ImVec2(a.x + pad + 4.0f * s, a.y + 12.0f * s), COL_CASH,
                    T("fortress.shop_base_support_title", "BASE SUPPORT"));

        const float btnW = std::round(138.0f * s);
        const float btnH = std::round(36.0f * s);

        // Row 1: Team Emergency Repair
        {
            const ImVec2 ra(a.x + pad, a.y + headerH);
            const ImVec2 rb(a.x + rightW - pad, ra.y + rowH);
            dl->AddRectFilled(ra, rb, COL_CARD_INNER, 6.0f * s);
            dl->AddRect(ra, rb, COL_BORDER, 6.0f * s);
            drawIconInBox(dl, "perk_field_engineer", ra.x + 24.0f * s, ra.y + 0.5f * rowH, std::round(30.0f * s),
                          std::round(26.0f * s), COL_CASH);
            const float tx = ra.x + 48.0f * s;
            dl->AddText(fBold, 0.86f * st.fontSize, ImVec2(tx, ra.y + 9.0f * s), COL_WHITE,
                        T("fortress.support_emergency_repair", "Team Emergency Repair"));
            const std::string desc =
                damagedCount > 0
                    ? Tf("fortress.support_repair_damaged", "Instantly restore {0} damaged structure(s) to 100% HP.",
                         {std::to_string(damagedCount)})
                    : std::string(T("fortress.support_repair_none", "All base structures are currently at full HP."));
            dl->AddText(fReg, 0.72f * st.fontSize, ImVec2(tx, ra.y + 32.0f * s), COL_MUTED, desc.c_str());

            const int cost = fv.emergencyRepairCost;
            const bool canBuy = shopAllowed && damagedCount > 0 && cash >= cost;
            const std::string lbl = damagedCount > 0 ? Tf("fortress.buy_price", "BUY {0}", {formatCash(cost)})
                                                     : std::string(T("fortress.full_hp", "FULL HP"));
            ImGui::SetCursorScreenPos(ImVec2(rb.x - btnW - 10.0f * s, ra.y + 0.5f * (rowH - btnH)));
            if (drawShopButton("support_repair", lbl.c_str(), ImVec2(btnW, btnH), canBuy, canBuy, COL_CASH)) {
                out.cmds.push_back({FortressCmd::BuyBaseSupport,
                                    static_cast<std::uint8_t>(FortressBaseSupport::EmergencyRepair), 0});
            }
        }

        // Row 2: Turret Overcharge Next Wave
        {
            const ImVec2 ra(a.x + pad, a.y + headerH + rowH + rowGap);
            const ImVec2 rb(a.x + rightW - pad, ra.y + rowH);
            dl->AddRectFilled(ra, rb, COL_CARD_INNER, 6.0f * s);
            dl->AddRect(ra, rb, COL_BORDER, 6.0f * s);
            drawIconInBox(dl, "streak_overdrive", ra.x + 24.0f * s, ra.y + 0.5f * rowH, std::round(30.0f * s),
                          std::round(26.0f * s), COL_GOLD);
            const float tx = ra.x + 48.0f * s;
            dl->AddText(fBold, 0.86f * st.fontSize, ImVec2(tx, ra.y + 9.0f * s), COL_WHITE,
                        T("fortress.support_overcharge", "Turret Overcharge (Next Wave)"));
            const int dmgPct = static_cast<int>(std::lround((fv.overchargeDamageFactor - 1.0f) * 100.0f));
            const int rofPct = static_cast<int>(std::lround((fv.overchargeFireRateFactor - 1.0f) * 100.0f));
            const std::string desc = Tf("fortress.support_overcharge_desc", "+{0}% damage & +{1}% fire rate for all base turrets.",
                                        {std::to_string(dmgPct), std::to_string(rofPct)});
            dl->AddText(fReg, 0.72f * st.fontSize, ImVec2(tx, ra.y + 32.0f * s), COL_MUTED, desc.c_str());

            const int cost = fv.overchargeNextWaveCost;
            const bool queued = gs.fortress.overchargeNextWave;
            const bool canBuy = shopAllowed && !queued && cash >= cost;
            const std::string lbl = queued ? std::string(T("fortress.queued_tag", "ACTIVE NEXT WAVE"))
                                           : Tf("fortress.buy_price", "BUY {0}", {formatCash(cost)});
            ImGui::SetCursorScreenPos(ImVec2(rb.x - btnW - 10.0f * s, ra.y + 0.5f * (rowH - btnH)));
            if (drawShopButton("support_overcharge", lbl.c_str(), ImVec2(btnW, btnH), canBuy, canBuy, COL_GOLD)) {
                out.cmds.push_back({FortressCmd::BuyBaseSupport,
                                    static_cast<std::uint8_t>(FortressBaseSupport::OverchargeNextWave), 0});
            }
        }
        ry += cardH + gap;
    }

    // Reserve scroll height for both columns cleanly
    ImGui::SetCursorPosY(std::max(ly, ry));
    ImGui::Dummy(ImVec2(1.0f, 4.0f));
    ImGui::EndChild();
}

void drawBaseCommandHqTab(const ShopOverlayData& data, ShopOverlayState& uiState, ShopOverlayResult& out, float availW,
                          float availH) {
    const Style& st = style();
    const float s = st.scale;
    const GameState& gs = *data.state;
    const PlayerState& ps = gs.player;
    const FortressValues& fv = data.values->fortress;
    const int cash = ps.fortress.cash;
    const bool alive = !ps.dead && !ps.downed && !ps.bledOut;
    const bool fortOnline = gs.fortress.fortificationOnline || data.sandbox;
    const float repairDisc = fieldEngineerRepairFactor(*data.values, data.activeLoadout);
    ImFont* fBold = st.bold ? st.bold : ImGui::GetFont();
    ImFont* fReg = st.regular ? st.regular : ImGui::GetFont();

    // Build pad layout metadata from Map if available, else canonical 23-pad fallback
    struct PadMeta {
        std::uint8_t padId = 0;
        PadType type = PadType::Defense;
        int sectorId = -1;
    };
    std::array<PadMeta, FORTRESS_PAD_COUNT> padMeta{};
    if (data.map && data.map->pads.size() >= FORTRESS_PAD_COUNT) {
        for (int i = 0; i < FORTRESS_PAD_COUNT; ++i) {
            const PadDef& pd = data.map->pads[static_cast<std::size_t>(i)];
            padMeta[static_cast<std::size_t>(i)] = {pd.padId, static_cast<PadType>(std::clamp<int>(pd.padType, 0, 2)),
                                                    static_cast<int>(pd.sectorId)};
        }
    } else {
        static constexpr std::array<int, FORTRESS_PAD_COUNT> SEC_IDS = {
            -1, -1, -1, 0, 0, 0, 0, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 3, 3, 3, 3, 3, 3};
        static constexpr std::array<PadType, FORTRESS_PAD_COUNT> TYPES = {
            PadType::Defense, PadType::Defense, PadType::Choke,
            PadType::Choke,   PadType::Defense, PadType::Defense, PadType::Heavy,
            PadType::Choke,   PadType::Choke,   PadType::Defense, PadType::Defense, PadType::Heavy,
            PadType::Choke,   PadType::Choke,   PadType::Defense, PadType::Defense, PadType::Heavy,
            PadType::Choke,   PadType::Choke,   PadType::Defense, PadType::Defense, PadType::Heavy, PadType::Heavy};
        for (int i = 0; i < FORTRESS_PAD_COUNT; ++i) {
            padMeta[static_cast<std::size_t>(i)] = {static_cast<std::uint8_t>(i), TYPES[static_cast<std::size_t>(i)],
                                                    SEC_IDS[static_cast<std::size_t>(i)]};
        }
    }

    // Filter bar
    const float filterH = std::round(32.0f * s);
    struct FilterEntry {
        int value;
        std::string label;
    };
    const std::array<FilterEntry, 6> filters = {{
        {-1, T("fortress.filter_all", "ALL (23)")},
        {0, T("fortress.filter_central", "CENTRAL (3)")},
        {1, T("fortress.filter_north", "NORTH (4)")},
        {2, T("fortress.filter_west", "WEST (5)")},
        {3, T("fortress.filter_east", "EAST (5)")},
        {4, T("fortress.filter_south", "SOUTH (6)")},
    }};
    const float startX = ImGui::GetCursorScreenPos().x;
    float fx = startX;
    const float fy = ImGui::GetCursorScreenPos().y;
    for (std::size_t i = 0; i < filters.size(); ++i) {
        const bool sel = (uiState.selectedSectorFilter == filters[i].value);
        const float bw = std::max(std::round(108.0f * s),
                                  fBold->CalcTextSizeA(0.78f * st.fontSize, 10000.0f, 0.0f, filters[i].label.c_str()).x +
                                      22.0f * s);
        ImGui::SetCursorScreenPos(ImVec2(fx, fy));
        if (drawShopButton(("hq_flt_" + std::to_string(i)).c_str(), filters[i].label.c_str(), ImVec2(bw, filterH), true,
                           sel, styleColor(st.accent))) {
            uiState.selectedSectorFilter = filters[i].value;
        }
        fx += bw + 8.0f * s;
    }
    ImGui::SetCursorScreenPos(ImVec2(startX, fy + filterH + 10.0f * s));

    if (!fortOnline) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 p0 = ImGui::GetCursorScreenPos();
        const float bh = std::round(32.0f * s);
        const ImVec2 p1(p0.x + availW, p0.y + bh);
        dl->AddRectFilled(p0, p1, IM_COL32(42, 32, 12, 220), 6.0f * s);
        dl->AddRect(p0, p1, COL_GOLD, 6.0f * s);
        dl->AddText(fBold, 0.80f * st.fontSize, ImVec2(p0.x + 12.0f * s, p0.y + 7.0f * s), COL_GOLD,
                    T("fortress.hq_unlocks_wave3", "FORTIFICATION OFFLINE — Starter pads & sector gates unlock at Wave 3 break."));
        ImGui::Dummy(ImVec2(availW, bh + 8.0f * s));
    }

    const float footerH = std::round(24.0f * s);
    const float listH = std::max(120.0f * s, availH - (ImGui::GetCursorScreenPos().y - fy) - footerH - 6.0f * s);
    if (!ImGui::BeginChild("##base_command_hq_scroll", ImVec2(availW, listH), ImGuiChildFlags_NavFlattened)) {
        ImGui::EndChild();
        ImGui::Dummy(ImVec2(availW, footerH));
        return;
    }

    const float listW = ImGui::GetContentRegionAvail().x;
    ImDrawList* dl = ImGui::GetWindowDrawList();

    for (int group = 0; group < 5; ++group) {
        if (uiState.selectedSectorFilter >= 0 && uiState.selectedSectorFilter != group) continue;
        const int sectorId = group - 1; // -1 = Central, 0..3 = A..D
        const bool isOuter = sectorId >= 0;
        const bool unlocked = !isOuter || ((gs.fortress.sectorUnlockedMask & static_cast<std::uint8_t>(1u << sectorId)) != 0u);
        const bool lost = isOuter && ((gs.fortress.sectorLostMask & static_cast<std::uint8_t>(1u << sectorId)) != 0u);
        const bool hasBreach = isOuter && ((data.map && sectorId < static_cast<int>(data.map->sectors.size()))
                                               ? data.map->sectors[static_cast<std::size_t>(sectorId)].hasBreach
                                               : (sectorId >= 2));

        // Next milestone wave that grants a Sector Unlock Token
        int nextTokenWave = 0;
        for (int m = 0; m < FORTRESS_SECTOR_COUNT; ++m) {
            if ((gs.fortress.sectorTokenMilestoneMask & static_cast<std::uint8_t>(1u << m)) == 0u) {
                nextTokenWave = fv.sectorUnlockWave(m);
                break;
            }
        }
        if (nextTokenWave <= 0 && isOuter) nextTokenWave = fv.sectorUnlockWave(sectorId);

        // Sector header band (Central Yard shows Main Base HP; unlocked outer sectors show Outpost HP)
        const float hdrH = std::round(((!isOuter || unlocked) ? 42.0f : 38.0f) * s);
        const ImVec2 ha = ImGui::GetCursorScreenPos();
        const ImVec2 hb(ha.x + listW, ha.y + hdrH);
        const float baseHp = isOuter ? gs.fortress.baseHp[static_cast<std::size_t>(sectorId)] : gs.fortress.mainBaseHp;
        const float baseMax = isOuter ? std::max(gs.fortress.baseHpMax[static_cast<std::size_t>(sectorId)], fv.baseHpMax)
                                      : std::max(gs.fortress.mainBaseHpMax, fv.mainBaseHpMax);
        const float baseRatio = (!isOuter || unlocked) && baseMax > 0.1f ? std::clamp(baseHp / baseMax, 0.0f, 1.0f) : 1.0f;
        const bool baseLost = isOuter ? (unlocked && (lost || baseHp <= 0.01f)) : (gs.fortress.baseDestroyed || baseHp <= 0.01f);
        dl->AddRectFilled(ha, hb,
                          baseLost ? IM_COL32(44, 14, 16, 236)
                                   : (unlocked ? IM_COL32(18, 28, 36, 232) : IM_COL32(28, 20, 22, 232)),
                          6.0f * s);
        dl->AddRect(ha, hb,
                    baseLost ? COL_CRIMSON
                             : (unlocked ? IM_COL32(72, 168, 128, 170)
                                         : (gs.fortress.sectorUnlockTokens > 0 ? COL_CASH : IM_COL32(180, 96, 68, 175))),
                    6.0f * s);

        const std::string secTitle = sectorDisplayName(sectorId, data.map);
        const float titleY = ha.y + std::round(0.5f * (hdrH - 0.90f * st.fontSize));
        dl->AddText(fBold, 0.90f * st.fontSize, ImVec2(ha.x + 12.0f * s, titleY),
                    baseLost ? COL_CRIMSON : (unlocked ? COL_WHITE : COL_GOLD), secTitle.c_str());

        float bx = ha.x + 22.0f * s + fBold->CalcTextSizeA(0.90f * st.fontSize, 10000.0f, 0.0f, secTitle.c_str()).x;
        if (isOuter) {
            const char* riskTag = hasBreach ? T("fortress.sector_high_risk", "HIGH RISK · BASALT BREACH")
                                            : T("fortress.sector_safe", "SAFE OUTPOST");
            const ImU32 riskCol = hasBreach ? COL_CRIMSON : COL_CASH;
            drawBadge(dl, ImVec2(bx, ha.y + std::round(0.5f * (hdrH - 20.0f * s))), riskTag, riskCol,
                      IM_COL32(14, 18, 24, 220), riskCol, 0.66f * st.fontSize, 7.0f * s, 20.0f * s);
        } else {
            drawBadge(dl, ImVec2(bx, ha.y + std::round(0.5f * (hdrH - 20.0f * s))),
                      T("fortress.main_base_tag", "MAIN BASE · DEFEND"), COL_GOLD,
                      IM_COL32(36, 28, 12, 228), COL_GOLD, 0.66f * st.fontSize, 7.0f * s, 20.0f * s);
        }

        if (isOuter && !unlocked) {
            if (gs.fortress.sectorUnlockTokens > 0 && alive) {
                const std::string openLbl = Tf("fortress.open_sector_btn", "OPEN SECTOR (×{0} FREE)",
                                               {std::to_string(gs.fortress.sectorUnlockTokens)});
                const float btnW = std::max(std::round(196.0f * s),
                                            fBold->CalcTextSizeA(0.76f * st.fontSize, 10000.0f, 0.0f, openLbl.c_str()).x +
                                                22.0f * s);
                const float btnH = std::round(26.0f * s);
                ImGui::SetCursorScreenPos(ImVec2(hb.x - btnW - 10.0f * s, ha.y + 0.5f * (hdrH - btnH)));
                if (drawShopButton(("open_sec_" + std::to_string(sectorId)).c_str(), openLbl.c_str(),
                                   ImVec2(btnW, btnH), true, true, COL_CASH)) {
                    out.cmds.push_back({FortressCmd::ContributeSector, static_cast<std::uint8_t>(sectorId), 0});
                }
            } else {
                const std::string waveLbl = Tf("fortress.next_token_wave", "NEXT CHOICE WAVE {0}",
                                               {std::to_string(nextTokenWave)});
                const float badgeFs = 0.72f * st.fontSize;
                const float bw = fBold->CalcTextSizeA(badgeFs, 10000.0f, 0.0f, waveLbl.c_str()).x + 18.0f * s;
                drawBadge(dl, ImVec2(hb.x - bw - 10.0f * s, ha.y + std::round(0.5f * (hdrH - 22.0f * s))), waveLbl.c_str(),
                          COL_GOLD, IM_COL32(42, 32, 12, 232), COL_GOLD, badgeFs, 9.0f * s, 22.0f * s);
            }
        } else {
            // Right-aligned Base / Outpost status: +12% REGEN/WAVE + FLAWLESS/DAMAGED/LOST + HP bar
            float rx = hb.x - 10.0f * s;
            const float badgeH = 22.0f * s;
            const float badgeY = ha.y + std::round(0.5f * (hdrH - badgeH));
            const float badgeFs = 0.66f * st.fontSize;

            if (!baseLost) {
                const int regenPct = static_cast<int>(std::lround(fv.baseWaveRegenFraction * 100.0f));
                const std::string regenTxt = Tf("fortress.base_regen_note", "+{0}% REGEN / WAVE", {std::to_string(regenPct)});
                const float regenW = fBold->CalcTextSizeA(badgeFs, 10000.0f, 0.0f, regenTxt.c_str()).x + 14.0f * s;
                rx -= regenW;
                drawBadge(dl, ImVec2(rx, badgeY), regenTxt.c_str(), COL_CYAN, IM_COL32(14, 26, 36, 228),
                          IM_COL32(72, 178, 220, 170), badgeFs, 7.0f * s, badgeH);
                rx -= 8.0f * s;
            }

            const bool damagedWave = isOuter
                                         ? ((gs.fortress.baseDamagedWaveMask & static_cast<std::uint8_t>(1u << sectorId)) != 0u)
                                         : gs.fortress.mainBaseDamagedWave;
            const std::string flawTxt =
                baseLost
                    ? (isOuter ? std::string(T("fortress.outpost_overrun_tag", "OUTPOST LOST · SECTOR OVERRUN"))
                               : std::string(T("fortress.base_destroyed_tag", "DESTROYED")))
                    : (damagedWave
                           ? std::string(T("fortress.base_damaged_no_bonus", "DAMAGED (NO BONUS)"))
                           : Tf("fortress.base_flawless_bonus_tag", "FLAWLESS (+{0})",
                                {formatCash(fv.baseFlawlessBonus)}));
            const ImU32 flawCol = baseLost ? COL_CRIMSON : (damagedWave ? COL_GOLD : COL_CASH);
            const ImU32 flawBg =
                baseLost ? IM_COL32(64, 16, 16, 236) : (damagedWave ? IM_COL32(46, 32, 12, 228) : COL_CASH_BG);
            const float flawW = fBold->CalcTextSizeA(badgeFs, 10000.0f, 0.0f, flawTxt.c_str()).x + 14.0f * s;
            rx -= flawW;
            drawBadge(dl, ImVec2(rx, badgeY), flawTxt.c_str(), flawCol, flawBg, flawCol, badgeFs, 7.0f * s, badgeH);
            rx -= 12.0f * s;

            if (!baseLost) {
                const int hpPct = static_cast<int>(std::lround(baseRatio * 100.0f));
                const ImU32 hpCol = baseRatio > 0.60f ? (isOuter ? COL_CYAN : COL_CASH) : (baseRatio > 0.30f ? COL_GOLD : COL_CRIMSON);
                const float barW = std::round(112.0f * s);
                const float barH = std::round(8.0f * s);
                const std::string hpLbl = Tf(isOuter ? "fortress.outpost_hp_label" : "fortress.main_base_hp_label",
                                             isOuter ? "OUTPOST {0}/{1} ({2}%)" : "HQ {0}/{1} ({2}%)",
                                             {std::to_string(static_cast<int>(std::lround(std::max(0.0f, baseHp)))),
                                              std::to_string(static_cast<int>(std::lround(baseMax))),
                                              std::to_string(hpPct)});
                const float hpLblW = fBold->CalcTextSizeA(0.68f * st.fontSize, 10000.0f, 0.0f, hpLbl.c_str()).x;
                const float blockW = std::max(barW, hpLblW);
                rx -= blockW;
                dl->AddText(fBold, 0.68f * st.fontSize, ImVec2(rx, ha.y + 5.0f * s), hpCol, hpLbl.c_str());
                const float barY = ha.y + 25.0f * s;
                dl->AddRectFilled(ImVec2(rx, barY), ImVec2(rx + blockW, barY + barH), IM_COL32(255, 255, 255, 32), 3.0f);
                dl->AddRectFilled(ImVec2(rx, barY), ImVec2(rx + blockW * baseRatio, barY + barH), hpCol, 3.0f);
            }
        }
        ImGui::SetCursorScreenPos(ImVec2(ha.x, hb.y + 6.0f * s));

        // Pads in this sector
        for (int idx = 0; idx < FORTRESS_PAD_COUNT; ++idx) {
            const PadMeta& pm = padMeta[static_cast<std::size_t>(idx)];
            if (pm.sectorId != sectorId) continue;

            const FortressPadState& pad = gs.fortress.pads[static_cast<std::size_t>(idx)];
            const bool padBuilt = pad.active();
            const bool padBuildable = alive && fortOnline && unlocked && !lost && pad.rebuildCooldown <= 0.01f;
            const bool buildExpanded = !padBuilt && uiState.expandedBuildPad == idx;

            const float baseRowH = std::round((padBuilt ? 68.0f : 48.0f) * s);
            const ImVec2 pa = ImGui::GetCursorScreenPos();
            const ImVec2 pb(pa.x + listW, pa.y + baseRowH);
            dl->AddRectFilled(pa, pb, COL_CARD_BG, 6.0f * s);
            dl->AddRect(pa, pb, padBuilt ? IM_COL32(76, 98, 126, 185) : COL_BORDER, 6.0f * s);
            dl->AddRectFilled(ImVec2(pa.x + 1.0f, pa.y + 5.0f * s), ImVec2(pa.x + 4.0f * s, pb.y - 5.0f * s),
                              padTypeColor(pm.type), 2.0f * s);

            // Pad # and Type pill
            const std::string numStr = "#" + std::to_string(idx + 1);
            dl->AddText(fBold, 0.84f * st.fontSize, ImVec2(pa.x + 12.0f * s, pa.y + 12.0f * s), COL_WHITE,
                        numStr.c_str());
            const bool isMainWall = isMainBaseWallPadDef(static_cast<std::int8_t>(pm.sectorId), static_cast<std::uint8_t>(pm.type));
            const int wallCostMult = isMainWall ? FORTRESS_MAIN_BASE_WALL_COST_MULT : 1;
            const float wallHpMult = isMainWall ? FORTRESS_MAIN_BASE_WALL_HP_MULT : 1.0f;
            drawBadge(dl, ImVec2(pa.x + 48.0f * s, pa.y + 10.0f * s), padTypeLabel(pm.type, pm.sectorId), padTypeColor(pm.type),
                      IM_COL32(16, 22, 30, 230), padTypeColor(pm.type), 0.68f * st.fontSize, 7.0f * s, 20.0f * s);

            const float infoX = pa.x + 132.0f * s;
            if (!padBuilt) {
                std::string status = T("fortress.pad_empty", "Empty Build Pad");
                ImU32 statusCol = COL_MUTED;
                if (!fortOnline) status = T("fortress.wave3_lock", "Fortification Offline");
                else if (lost) {
                    status = T("fortress.sector_lost_pad", "Sector Overrun (Pad Lost)");
                    statusCol = COL_CRIMSON;
                } else if (!unlocked) status = T("fortress.sector_locked", "Sector Locked");
                else if (pad.rebuildCooldown > 0.01f) {
                    char buf[32];
                    std::snprintf(buf, sizeof buf, "%.1f", static_cast<double>(pad.rebuildCooldown));
                    status = Tf("fortress.rebuilding_s", "Rebuilding ({0} s)", {buf});
                    statusCol = COL_GOLD;
                }
                dl->AddText(fReg, 0.80f * st.fontSize, ImVec2(infoX, pa.y + 14.0f * s), statusCol, status.c_str());

                const float btnW = std::round(134.0f * s);
                const float btnH = std::round(30.0f * s);
                ImGui::SetCursorScreenPos(ImVec2(pb.x - btnW - 10.0f * s, pa.y + 0.5f * (baseRowH - btnH)));
                const char* buildBtnTxt =
                    buildExpanded ? T("fortress.hide_catalog", "CLOSE CATALOG") : T("fortress.build_btn", "BUILD...");
                if (drawShopButton(("pad_open_build_" + std::to_string(idx)).c_str(), buildBtnTxt, ImVec2(btnW, btnH),
                                   padBuildable, buildExpanded, padTypeColor(pm.type))) {
                    uiState.expandedBuildPad = buildExpanded ? -1 : idx;
                }
                ImGui::SetCursorScreenPos(ImVec2(pa.x, pb.y + 5.0f * s));

                // Inline Build Catalog for this pad's PadType (Main Base Wall offers the 360-degree Perimeter Wall)
                if (buildExpanded && padBuildable) {
                    const int firstKind = (pm.type == PadType::Choke) ? 1 : (pm.type == PadType::Defense ? 4 : 10);
                    const int lastKind = isMainWall ? 1 : ((pm.type == PadType::Choke) ? 3 : (pm.type == PadType::Defense ? 9 : 14));
                    const int count = lastKind - firstKind + 1;
                    const int cols = isMainWall ? 1 : 3;
                    const float cGap = std::round(8.0f * s);
                    const float cW = std::floor((listW - 20.0f * s - static_cast<float>(cols - 1) * cGap) /
                                                static_cast<float>(cols));
                    const float cH = std::round(94.0f * s);
                    const int rows = (count + cols - 1) / cols;
                    const float boxH = static_cast<float>(rows) * cH + static_cast<float>(rows - 1) * cGap + 16.0f * s;
                    const ImVec2 ca = ImGui::GetCursorScreenPos();
                    dl->AddRectFilled(ca, ImVec2(ca.x + listW, ca.y + boxH), IM_COL32(12, 16, 24, 240), 6.0f * s);
                    dl->AddRect(ca, ImVec2(ca.x + listW, ca.y + boxH), padTypeColor(pm.type), 6.0f * s);

                    for (int k = firstKind; k <= lastKind; ++k) {
                        const int ord = k - firstKind;
                        const int col = ord % cols;
                        const int row = ord / cols;
                        const auto kind = static_cast<StructureKind>(k);
                        const StructureValues& sv = fv.structure(kind);
                        const ImU32 sCol = structureAccentColor(kind);
                        const float cx0 = ca.x + 10.0f * s + static_cast<float>(col) * (cW + cGap);
                        const float cy0 = ca.y + 8.0f * s + static_cast<float>(row) * (cH + cGap);
                        const ImVec2 ia(cx0, cy0);
                        const ImVec2 ib(cx0 + cW, cy0 + cH);
                        dl->AddRectFilled(ia, ib, COL_CARD_INNER, 5.0f * s);
                        dl->AddRect(ia, ib, COL_BORDER, 5.0f * s);
                        dl->AddRectFilled(ImVec2(ia.x + 1.0f, ia.y + 4.0f * s), ImVec2(ia.x + 3.5f * s, ib.y - 4.0f * s),
                                          sCol, 2.0f * s);

                        const float icoBox = std::round(28.0f * s);
                        drawStructureIconSlot(dl, structureIconName(kind), ImVec2(ia.x + 9.0f * s, ia.y + 8.0f * s),
                                              ImVec2(ia.x + 9.0f * s + icoBox, ia.y + 8.0f * s + icoBox), 4.0f * s,
                                              sCol);
                        const float tx = ia.x + 15.0f * s + icoBox;
                        dl->PushClipRect(ImVec2(tx, ia.y + 3.0f), ImVec2(ib.x - 6.0f * s, ib.y - 30.0f * s), true);
                        const std::string sName = isMainWall
                                                      ? std::string(T("fortress.struct.steel_barricade.wall_name",
                                                                      "Main Base Perimeter Wall"))
                                                      : localizedStructureName(kind);
                        dl->AddText(fBold, 0.78f * st.fontSize, ImVec2(tx, ia.y + 6.0f * s), COL_WHITE, sName.c_str());
                        const std::string sDesc = isMainWall
                                                      ? std::string(T("fortress.struct.steel_barricade.wall_desc",
                                                                      "Full 360-degree armored wall surrounding the Main Base on all four sides."))
                                                      : localizedStructureDesc(kind);
                        dl->AddText(fReg, 0.65f * st.fontSize, ImVec2(tx, ia.y + 24.0f * s), COL_MUTED, sDesc.c_str());
                        const std::string stats = Tf("fortress.struct_t1_stats", "HP {0} · DMG {1} · {2}m",
                                                     {std::to_string(static_cast<int>(std::lround(sv.hpT1 * wallHpMult))),
                                                      std::to_string(static_cast<int>(std::lround(sv.damageT1))),
                                                      std::to_string(static_cast<int>(std::lround(sv.range)))});
                        dl->AddText(fReg, 0.66f * st.fontSize, ImVec2(tx, ia.y + 41.0f * s), sCol, stats.c_str());
                        dl->PopClipRect();

                        const int buildCost = sv.costT1 * wallCostMult;
                        const bool canBuild = cash >= buildCost;
                        const std::string bLbl = Tf("fortress.build_price", "BUILD {0}", {formatCash(buildCost)});
                        ImGui::SetCursorScreenPos(ImVec2(ia.x + 8.0f * s, ib.y - 28.0f * s));
                        if (drawShopButton(("pad_b_" + std::to_string(idx) + "_" + std::to_string(k)).c_str(),
                                           bLbl.c_str(), ImVec2(cW - 16.0f * s, 22.0f * s), canBuild, canBuild,
                                           COL_CASH)) {
                            out.cmds.push_back({FortressCmd::PadBuild, static_cast<std::uint8_t>(idx),
                                                static_cast<std::uint8_t>(k)});
                            uiState.expandedBuildPad = -1;
                        }
                    }
                    ImGui::SetCursorScreenPos(ImVec2(ca.x, ca.y + boxH + 6.0f * s));
                }
            } else {
                // Active structure row: Icon + Name + Tier + Branch + Status Badges, HP bar, Kills, Priority, Repair, Upgrade, Sell
                const ImU32 sCol = structureAccentColor(pad.kind);
                const float icoBox = std::round(34.0f * s);
                const float icoY = pa.y + std::round(0.5f * (baseRowH - icoBox));
                drawStructureIconSlot(dl, structureIconName(pad.kind), ImVec2(infoX, icoY),
                                      ImVec2(infoX + icoBox, icoY + icoBox), 5.0f * s, sCol);
                const float txtX = infoX + icoBox + 10.0f * s;

                const bool isMastery = pad.tier >= FORTRESS_MASTERY_TIER;
                std::string sTitle =
                    (isMainWall ? std::string(T("fortress.struct.steel_barricade.wall_name", "Main Base Perimeter Wall"))
                                : localizedStructureName(pad.kind)) +
                    " · LV." + std::to_string(pad.tier);
                if (pad.tier >= FORTRESS_BRANCH_TIER && pad.branch != Tier3Branch::None) {
                    sTitle += " (" + localizedBranchName(pad.kind, pad.branch) + ")";
                }
                dl->AddText(fBold, 0.84f * st.fontSize, ImVec2(txtX, pa.y + 8.0f * s), isMastery ? COL_GOLD : COL_WHITE,
                            sTitle.c_str());

                float badgeX = txtX + fBold->CalcTextSizeA(0.84f * st.fontSize, 10000.0f, 0.0f, sTitle.c_str()).x + 8.0f * s;
                if (isMastery) {
                    const char* mTxt = T("fortress.pad_popup_mastery_badge", "MASTERY");
                    drawGoldStar(dl, ImVec2(badgeX + 5.0f * s, pa.y + 16.0f * s), 5.0f * s, COL_GOLD);
                    badgeX += 13.0f * s;
                    drawBadge(dl, ImVec2(badgeX, pa.y + 7.0f * s), mTxt, COL_GOLD, IM_COL32(48, 36, 10, 236), COL_GOLD,
                              0.64f * st.fontSize, 5.0f * s, 18.0f * s);
                    badgeX += fBold->CalcTextSizeA(0.64f * st.fontSize, 10000.0f, 0.0f, mTxt).x + 16.0f * s;
                }
                if ((pad.fxBits & PAD_FX_EMP) != 0u) {
                    const char* empTxt = T("fortress.pad_popup_emp", "EMP DISABLED");
                    drawBadge(dl, ImVec2(badgeX, pa.y + 7.0f * s), empTxt, IM_COL32(176, 128, 255, 255),
                              IM_COL32(28, 18, 48, 232), IM_COL32(176, 128, 255, 255), 0.64f * st.fontSize, 5.0f * s, 18.0f * s);
                    badgeX += fBold->CalcTextSizeA(0.64f * st.fontSize, 10000.0f, 0.0f, empTxt).x + 16.0f * s;
                }
                if ((pad.fxBits & PAD_FX_OVERCHARGE) != 0u) {
                    const char* ocTxt = T("fortress.pad_popup_overcharged", "OVERCHARGED");
                    drawBadge(dl, ImVec2(badgeX, pa.y + 7.0f * s), ocTxt, COL_GOLD,
                              IM_COL32(44, 34, 12, 232), COL_GOLD, 0.64f * st.fontSize, 5.0f * s, 18.0f * s);
                }

                const float hpRatio = pad.hpMax > 0.1f ? std::clamp(pad.hp / pad.hpMax, 0.0f, 1.0f) : 0.0f;
                const int hpPct = static_cast<int>(std::lround(hpRatio * 100.0f));
                const ImU32 hpCol = hpRatio > 0.6f ? COL_CASH : (hpRatio > 0.3f ? COL_GOLD : COL_CRIMSON);
                const float barW = std::round(108.0f * s);
                const float barH = std::round(8.0f * s);
                const float barY = pa.y + 39.0f * s;
                dl->AddRectFilled(ImVec2(txtX, barY), ImVec2(txtX + barW, barY + barH), IM_COL32(255, 255, 255, 30),
                                  3.0f);
                dl->AddRectFilled(ImVec2(txtX, barY), ImVec2(txtX + barW * hpRatio, barY + barH), hpCol, 3.0f);

                const std::string meta = Tf("fortress.pad_meta", "{0}% HP  ·  {1} Kills",
                                            {std::to_string(hpPct), std::to_string(pad.kills)});
                dl->AddText(fReg, 0.70f * st.fontSize, ImVec2(txtX + barW + 8.0f * s, pa.y + 34.0f * s), COL_MUTED,
                            meta.c_str());
                const float metaW = fReg->CalcTextSizeA(0.70f * st.fontSize, 10000.0f, 0.0f, meta.c_str()).x;
                drawTierProgressPips(dl, ImVec2(txtX + barW + metaW + 18.0f * s, pa.y + 36.0f * s),
                                     static_cast<int>(pad.tier), pad.branch, s, fBold, st.fontSize, true);

                // Right-aligned action buttons
                const float bH = std::round(28.0f * s);
                const float bY = pa.y + 0.5f * (baseRowH - bH);
                float bxRight = pb.x - 10.0f * s;

                // Sell button
                {
                    const int refund = structureSellRefund(fv, pad, wallCostMult);
                    const std::string sellLbl = Tf("fortress.sell_btn", "SELL +{0}", {formatCash(refund)});
                    const float wSell = std::round(96.0f * s);
                    bxRight -= wSell;
                    ImGui::SetCursorScreenPos(ImVec2(bxRight, bY));
                    if (drawShopButton(("pad_sell_" + std::to_string(idx)).c_str(), sellLbl.c_str(),
                                       ImVec2(wSell, bH), alive, false)) {
                        out.cmds.push_back({FortressCmd::PadSell, static_cast<std::uint8_t>(idx), 0});
                    }
                    bxRight -= 6.0f * s;
                }

                // Priority cycle button
                {
                    const std::string pLbl = std::string(priorityLabel(pad.priority));
                    const float wPrio = std::round(92.0f * s);
                    bxRight -= wPrio;
                    ImGui::SetCursorScreenPos(ImVec2(bxRight, bY));
                    if (drawShopButton(("pad_prio_" + std::to_string(idx)).c_str(), pLbl.c_str(), ImVec2(wPrio, bH),
                                       alive, false)) {
                        const std::uint8_t nextPrio = static_cast<std::uint8_t>((static_cast<int>(pad.priority) + 1) % 4);
                        out.cmds.push_back({FortressCmd::PadSetPriority, static_cast<std::uint8_t>(idx), nextPrio});
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s", T("fortress.prio_tip", "Click to cycle target priority"));
                    }
                    bxRight -= 6.0f * s;
                }

                // Repair button (if damaged)
                if (pad.hp < pad.hpMax - 0.5f) {
                    const int repCost = structureRepairCost(fv, pad, repairDisc, wallCostMult);
                    const bool canRep = alive && cash >= repCost;
                    const std::string repLbl = Tf("fortress.repair_btn", "REPAIR {0}", {formatCash(repCost)});
                    const float wRep = std::round(108.0f * s);
                    bxRight -= wRep;
                    ImGui::SetCursorScreenPos(ImVec2(bxRight, bY));
                    if (drawShopButton(("pad_rep_" + std::to_string(idx)).c_str(), repLbl.c_str(), ImVec2(wRep, bH),
                                       canRep, canRep, COL_CASH)) {
                        out.cmds.push_back({FortressCmd::PadRepair, static_cast<std::uint8_t>(idx), 0});
                    }
                    if (repairDisc < 0.999f && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                        const int pct = static_cast<int>(std::lround((1.0f - repairDisc) * 100.0f));
                        ImGui::SetTooltip("%s", Tf("fortress.pad_popup_field_eng", "FIELD ENGINEER -{0}%",
                                                   {std::to_string(pct)}).c_str());
                    }
                    bxRight -= 6.0f * s;
                }

                // Upgrade button(s): Lv.1->2->3->4 linear, Lv.4->5 Path A/B choice, Lv.5->6 Path Mastery
                const StructureValues& sv = fv.structure(pad.kind);
                const int curTier = static_cast<int>(pad.tier);
                if (curTier >= 1 && curTier < static_cast<int>(FORTRESS_BRANCH_TIER) - 1) {
                    const int nextTier = curTier + 1;
                    const int upgCost = sv.upgradeCost(curTier) * wallCostMult;
                    const bool canUpg = alive && cash >= upgCost;
                    const std::string uLbl =
                        Tf("fortress.upg_tier", "LV.{0} {1}", {std::to_string(nextTier), formatCash(upgCost)});
                    const float wUpg = std::round(110.0f * s);
                    bxRight -= wUpg;
                    ImGui::SetCursorScreenPos(ImVec2(bxRight, bY));
                    if (drawShopButton(("pad_up_" + std::to_string(idx)).c_str(), uLbl.c_str(), ImVec2(wUpg, bH),
                                       canUpg, canUpg, COL_CYAN)) {
                        out.cmds.push_back({FortressCmd::PadUpgrade, static_cast<std::uint8_t>(idx), 0});
                    }
                    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                        const std::string tip =
                            Tf("fortress.pad_popup_tier_preview", "Upgrade to LV.{0}: {1} HP · {2} DMG · {3}/s",
                               {std::to_string(nextTier),
                                std::to_string(static_cast<int>(std::lround(sv.hpFor(nextTier, Tier3Branch::None) * wallHpMult))),
                                std::to_string(static_cast<int>(std::lround(sv.damageFor(nextTier, Tier3Branch::None)))),
                                formatRate(sv.fireRateFor(nextTier, Tier3Branch::None))});
                        ImGui::SetTooltip("%s", tip.c_str());
                    }
                } else if (curTier == static_cast<int>(FORTRESS_BRANCH_TIER) - 1) {
                    const int upgCost = sv.upgradeCost(curTier) * wallCostMult;
                    const bool canUpg = alive && cash >= upgCost;
                    const float wBranch = std::round(120.0f * s);
                    // Path B button
                    bxRight -= wBranch;
                    ImGui::SetCursorScreenPos(ImVec2(bxRight, bY));
                    const std::string bLbl = Tf("fortress.upg_path_b", "LV.5-B {0}", {formatCash(upgCost)});
                    if (drawShopButton(("pad_u5b_" + std::to_string(idx)).c_str(), bLbl.c_str(), ImVec2(wBranch, bH),
                                       canUpg, canUpg, COL_GOLD)) {
                        out.cmds.push_back({FortressCmd::PadUpgrade, static_cast<std::uint8_t>(idx),
                                            static_cast<std::uint8_t>(Tier3Branch::PathB)});
                    }
                    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                        const std::string tip = localizedBranchName(pad.kind, Tier3Branch::PathB) + "\n" +
                                                localizedBranchDesc(pad.kind, Tier3Branch::PathB);
                        ImGui::SetTooltip("%s", tip.c_str());
                    }
                    bxRight -= 6.0f * s;
                    // Path A button
                    bxRight -= wBranch;
                    ImGui::SetCursorScreenPos(ImVec2(bxRight, bY));
                    const std::string aLbl = Tf("fortress.upg_path_a", "LV.5-A {0}", {formatCash(upgCost)});
                    if (drawShopButton(("pad_u5a_" + std::to_string(idx)).c_str(), aLbl.c_str(), ImVec2(wBranch, bH),
                                       canUpg, canUpg, COL_CYAN)) {
                        out.cmds.push_back({FortressCmd::PadUpgrade, static_cast<std::uint8_t>(idx),
                                            static_cast<std::uint8_t>(Tier3Branch::PathA)});
                    }
                    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                        const std::string tip = localizedBranchName(pad.kind, Tier3Branch::PathA) + "\n" +
                                                localizedBranchDesc(pad.kind, Tier3Branch::PathA);
                        ImGui::SetTooltip("%s", tip.c_str());
                    }
                } else if (curTier == static_cast<int>(FORTRESS_BRANCH_TIER)) {
                    const int upgCost = sv.upgradeCost(curTier) * wallCostMult;
                    const bool canUpg = alive && cash >= upgCost;
                    const std::string mLbl = Tf("fortress.upg_mastery", "MASTERY LV.6 {0}", {formatCash(upgCost)});
                    const float wMast = std::round(156.0f * s);
                    bxRight -= wMast;
                    ImGui::SetCursorScreenPos(ImVec2(bxRight, bY));
                    if (drawShopButton(("pad_u6_" + std::to_string(idx)).c_str(), mLbl.c_str(), ImVec2(wMast, bH),
                                       canUpg, canUpg, COL_GOLD)) {
                        out.cmds.push_back({FortressCmd::PadUpgrade, static_cast<std::uint8_t>(idx),
                                            static_cast<std::uint8_t>(pad.branch)});
                    }
                    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                        const std::string tip =
                            localizedBranchName(pad.kind, pad.branch) + "\n" +
                            localizedBranchMastery(pad.kind, pad.branch) + "\n" +
                            Tf("fortress.pad_popup_mastery_stats", "Mastery: {0} HP · {1} DMG · {2}/s",
                               {std::to_string(static_cast<int>(
                                    std::lround(sv.hpFor(FORTRESS_MASTERY_TIER, pad.branch) * wallHpMult))),
                                std::to_string(static_cast<int>(
                                    std::lround(sv.damageFor(FORTRESS_MASTERY_TIER, pad.branch)))),
                                formatRate(sv.fireRateFor(FORTRESS_MASTERY_TIER, pad.branch))});
                        ImGui::SetTooltip("%s", tip.c_str());
                    }
                }
                ImGui::SetCursorScreenPos(ImVec2(pa.x, pb.y + 5.0f * s));
            }
        }
        ImGui::Dummy(ImVec2(1.0f, 6.0f * s));
    }

    ImGui::Dummy(ImVec2(1.0f, 2.0f * s));
    ImGui::EndChild();
    const ImVec2 footPos(startX, ImGui::GetCursorScreenPos().y + 4.0f * s);
    ImGui::GetWindowDrawList()->AddText(
        fReg, 0.72f * st.fontSize, footPos, COL_MUTED,
        T("fortress.pad_popup_interact_hint",
          "Press [E] at any unlocked pad anytime (even during combat) for quick commands."));
    ImGui::Dummy(ImVec2(availW, footerH));
}

void drawPresetPickerModal(const ShopOverlayData& data, ShopOverlayResult& out) {
    const Style& st = style();
    const float s = st.scale;
    const GameState& gs = *data.state;
    const PlayerState& ps = gs.player;
    ImFont* fBold = st.bold ? st.bold : ImGui::GetFont();
    ImFont* fReg = st.regular ? st.regular : ImGui::GetFont();

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float winW = std::min(vp->Size.x * 0.78f, std::round(1020.0f * s));
    const float winH = std::min(vp->Size.y * 0.78f, std::round(660.0f * s));

    // Dim backdrop behind modal
    ImGui::GetBackgroundDrawList()->AddRectFilled(vp->Pos, ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y),
                                                  IM_COL32(4, 7, 12, 168));

    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(winW, winH), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20.0f * s, 18.0f * s));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoTitleBar |
                                   ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar |
                                   ImGuiWindowFlags_NoScrollWithMouse;

    if (ImGui::Begin("##warzone_loadout_drop_picker", nullptr, flags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 wp = ImGui::GetWindowPos();
        const ImVec2 we(wp.x + winW, wp.y + winH);
        stylePanel(dl, wp, we, 0.97f, true);

        // Header
        const float pad = std::round(20.0f * s);
        menuIconAt(dl, "loot_crate", wp.x + pad, wp.y + 18.0f * s, std::round(28.0f * s), COL_GOLD);
        dl->AddText(fBold, 1.28f * st.fontSize, ImVec2(wp.x + pad + 38.0f * s, wp.y + 16.0f * s), COL_GOLD,
                    T("fortress.loadout_picker_title", "WARZONE LOADOUT DROP · SELECT PRESET"));
        dl->AddText(fReg, 0.80f * st.fontSize, ImVec2(wp.x + pad + 38.0f * s, wp.y + 46.0f * s), COL_MUTED,
                    T("fortress.loadout_picker_sub",
                      "Swap weapons, equipment & perks instantly — your Weapon Overclock levels stay locked to each slot!"));

        // Preserved Overclock badges top-right
        float ocX = we.x - pad;
        const char* ocNames[MAX_WEAPON_SLOTS] = {"P", "S", "SP"};
        for (int slot = MAX_WEAPON_SLOTS - 1; slot >= 0; --slot) {
            const int lv = static_cast<int>(ps.fortress.overclock[static_cast<std::size_t>(slot)]);
            const std::string tag =
                std::string(ocNames[slot]) + " OC LV." + std::to_string(lv);
            const float tw = fBold->CalcTextSizeA(0.72f * st.fontSize, 10000.0f, 0.0f, tag.c_str()).x + 14.0f * s;
            ocX -= tw;
            const ImU32 col = lv > 0 ? COL_CYAN : COL_MUTED;
            drawBadge(dl, ImVec2(ocX, wp.y + 20.0f * s), tag.c_str(), col, IM_COL32(16, 24, 34, 232), col,
                      0.72f * st.fontSize, 7.0f * s, 22.0f * s);
            ocX -= 8.0f * s;
        }

        // Gather 1-5 presets from BuildStore
        int presetCount = 1;
        if (data.buildStore) {
            presetCount = std::clamp(loadoutSlotCount(*data.buildStore), 1, LOADOUT_PRESET_SLOTS);
        }

        const float listTop = wp.y + 78.0f * s;
        const float footerH = std::round(46.0f * s);
        const float listH = std::max(140.0f * s, we.y - listTop - footerH - 12.0f * s);
        ImGui::SetCursorScreenPos(ImVec2(wp.x + pad, listTop));
        if (ImGui::BeginChild("##loadout_drop_presets_list", ImVec2(winW - 2.0f * pad, listH), ImGuiChildFlags_NavFlattened)) {
            ImDrawList* cdl = ImGui::GetWindowDrawList();
            const float rowW = ImGui::GetContentRegionAvail().x;
            const float rowH = std::round(92.0f * s);
            const float rowGap = std::round(10.0f * s);

            for (int i = 0; i < presetCount; ++i) {
                Loadout raw{};
                if (data.buildStore && data.buildStore->occupied[static_cast<std::size_t>(i)]) {
                    raw = data.buildStore->slots[static_cast<std::size_t>(i)];
                } else if (data.buildStore) {
                    raw = data.buildStore->current;
                } else if (data.activeLoadout) {
                    raw = *data.activeLoadout;
                }
                const Loadout eff = effectiveLoadout(raw, *data.values, data.lock);
                const PerkEffect pk = computePerkEffect(*data.values, eff);

                const ImVec2 ra = ImGui::GetCursorScreenPos();
                const ImVec2 rb(ra.x + rowW, ra.y + rowH);
                ImGui::PushID(7200 + i);
                const bool clicked = menuHotspot("##preset_card", ImVec2(rowW, rowH));
                const bool hovered = ImGui::IsItemHovered();
                ImGui::PopID();

                cdl->AddRectFilled(ra, rb, hovered ? IM_COL32(28, 36, 48, 244) : COL_CARD_BG, 8.0f * s);
                cdl->AddRect(ra, rb, hovered ? COL_GOLD : COL_BORDER, 8.0f * s, 0, hovered ? 1.8f : 1.1f);
                cdl->AddRectFilled(ImVec2(ra.x + 1.0f, ra.y + 6.0f * s), ImVec2(ra.x + 5.0f * s, rb.y - 6.0f * s),
                                   hovered ? COL_GOLD : styleColor(st.accent), 2.0f * s);

                // Preset title
                const std::string pTitle = Tf("workbench.loadout_2", "LOADOUT {0}", {std::to_string(i + 1)});
                cdl->AddText(fBold, 0.96f * st.fontSize, ImVec2(ra.x + 16.0f * s, ra.y + 10.0f * s),
                             hovered ? COL_GOLD : COL_WHITE, pTitle.c_str());

                // Weapons row (Primary, Secondary, optional Special)
                float wx = ra.x + 16.0f * s;
                const float wy = ra.y + 42.0f * s;
                const std::array<WeaponClass, 3> weps = {eff.primary, eff.secondary, eff.special};
                const int wCount = pk.thirdWeaponSlot ? 3 : 2;
                for (int wIdx = 0; wIdx < wCount; ++wIdx) {
                    const std::string iconName = std::string("weapon_") + weaponId(weps[static_cast<std::size_t>(wIdx)]);
                    const std::string wName = Tw(data.values->baseWeapon(weps[static_cast<std::size_t>(wIdx)]).name);
                    const float ih = std::round(24.0f * s);
                    const float iw = icons().width(iconName, ih);
                    menuIconAt(cdl, iconName.c_str(), wx, wy, ih, COL_WHITE);
                    wx += iw + 8.0f * s;
                    cdl->AddText(fBold, 0.80f * st.fontSize, ImVec2(wx, wy + 2.0f * s), COL_WHITE, wName.c_str());
                    wx += fBold->CalcTextSizeA(0.80f * st.fontSize, 10000.0f, 0.0f, wName.c_str()).x + 6.0f * s;
                    const int ocLv = static_cast<int>(ps.fortress.overclock[static_cast<std::size_t>(wIdx)]);
                    if (ocLv > 0) {
                        const std::string ocTag = "OC" + std::to_string(ocLv);
                        drawBadge(cdl, ImVec2(wx, wy + 1.0f * s), ocTag.c_str(), COL_CYAN, IM_COL32(14, 26, 38, 225),
                                  COL_CYAN, 0.64f * st.fontSize, 5.0f * s, 18.0f * s);
                        wx += fBold->CalcTextSizeA(0.64f * st.fontSize, 10000.0f, 0.0f, ocTag.c_str()).x + 14.0f * s;
                    }
                    wx += 16.0f * s;
                }

                // Perks on right side of card
                float px = rb.x - std::round(156.0f * s);
                const float py = ra.y + 12.0f * s;
                float perkX = ra.x + 160.0f * s;
                for (const std::string& pid : eff.perks) {
                    if (pid.empty()) continue;
                    const PerkValues* pv = findPerk(*data.values, pid);
                    if (!pv) continue;
                    const std::string pIcon = "perk_" + pv->id;
                    const std::string pName = Tw(pv->name);
                    menuIconAt(cdl, pIcon.c_str(), perkX, py, std::round(18.0f * s), COL_CYAN);
                    perkX += icons().width(pIcon, std::round(18.0f * s)) + 5.0f * s;
                    cdl->AddText(fReg, 0.74f * st.fontSize, ImVec2(perkX, py + 1.0f * s), COL_MUTED, pName.c_str());
                    perkX += fReg->CalcTextSizeA(0.74f * st.fontSize, 10000.0f, 0.0f, pName.c_str()).x + 14.0f * s;
                }

                // Right CTA pill
                const float ctaW = std::round(128.0f * s);
                const float ctaH = std::round(34.0f * s);
                const ImVec2 ca(rb.x - ctaW - 14.0f * s, ra.y + 0.5f * (rowH - ctaH));
                const ImVec2 cb(ca.x + ctaW, ca.y + ctaH);
                cdl->AddRectFilled(ca, cb, hovered ? IM_COL32(68, 52, 18, 240) : IM_COL32(22, 30, 42, 225), 5.0f);
                cdl->AddRect(ca, cb, hovered ? COL_GOLD : COL_BORDER, 5.0f, 0, hovered ? 1.5f : 1.0f);
                const char* eqLbl = T("fortress.equip_preset", "EQUIP");
                const ImVec2 eqSz = fBold->CalcTextSizeA(0.84f * st.fontSize, 10000.0f, 0.0f, eqLbl);
                cdl->AddText(fBold, 0.84f * st.fontSize,
                             ImVec2(std::round(ca.x + 0.5f * (ctaW - eqSz.x)), std::round(ca.y + 0.5f * (ctaH - eqSz.y))),
                             hovered ? COL_GOLD : COL_WHITE, eqLbl);
                (void)px;

                if (clicked) {
                    out.pickedLoadoutPreset = true;
                    out.presetIndex = i;
                    out.presetLoadout = eff;
                    out.closePresetPicker = true;
                }
                ImGui::Dummy(ImVec2(1.0f, rowGap));
            }
        }
        ImGui::EndChild();

        // Footer Cancel button
        const float cancelW = std::round(160.0f * s);
        const float cancelH = std::round(34.0f * s);
        ImGui::SetCursorScreenPos(ImVec2(we.x - pad - cancelW, we.y - pad - cancelH + 4.0f * s));
        if (drawShopButton("preset_picker_cancel", T("fortress.cancel_esc", "CANCEL [ESC]"), ImVec2(cancelW, cancelH),
                           true, false)) {
            out.closePresetPicker = true;
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
}

// Crisp, fast In-World [E] Pad Command Popup (usable ANYTIME, even during active combat!).
void drawPadQuickPopup(const ShopOverlayData& data, int padId, ShopOverlayResult& out) {
    const Style& st = style();
    const float s = st.scale;
    const GameState& gs = *data.state;
    const PlayerState& ps = gs.player;
    const FortressValues& fv = data.values->fortress;
    const int cash = ps.fortress.cash;
    const bool alive = !ps.dead && !ps.downed && !ps.bledOut;
    const float repairDisc = fieldEngineerRepairFactor(*data.values, data.activeLoadout);
    ImFont* fBold = st.bold ? st.bold : ImGui::GetFont();
    ImFont* fReg = st.regular ? st.regular : ImGui::GetFont();

    PadType padType = PadType::Defense;
    int sectorId = -1;
    if (data.map && padId >= 0 && padId < static_cast<int>(data.map->pads.size())) {
        const PadDef& pd = data.map->pads[static_cast<std::size_t>(padId)];
        padType = static_cast<PadType>(std::clamp<int>(pd.padType, 0, 2));
        sectorId = static_cast<int>(pd.sectorId);
    }
    const FortressPadState& pad = gs.fortress.pads[static_cast<std::size_t>(padId)];
    const bool built = pad.active();
    const bool rebuilding = !built && pad.rebuildCooldown > 0.01f;
    const ImU32 typeCol = padTypeColor(padType);

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float winW = std::min(vp->Size.x * 0.80f, std::round((built ? 780.0f : 860.0f) * s));
    const float winH = std::min(vp->Size.y * 0.82f, std::round((rebuilding ? 210.0f : (built ? 482.0f : 430.0f)) * s));

    // Lighter tactical scrim so the player keeps peripheral vision of the live battlefield!
    ImGui::GetBackgroundDrawList()->AddRectFilled(vp->Pos, ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y),
                                                  IM_COL32(4, 7, 12, 92));

    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(winW, winH), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f * s, 16.0f * s));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoTitleBar |
                                   ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar |
                                   ImGuiWindowFlags_NoScrollWithMouse;

    if (ImGui::Begin("##fortress_pad_quick_popup", nullptr, flags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 wp = ImGui::GetWindowPos();
        const ImVec2 we(wp.x + winW, wp.y + winH);
        stylePanel(dl, wp, we, 0.95f, true);
        dl->AddRectFilled(ImVec2(wp.x + 2.0f, wp.y + 2.0f), ImVec2(we.x - 2.0f, wp.y + 5.0f * s), typeCol, 2.0f);

        const float padM = std::round(18.0f * s);
        const float topY = wp.y + 16.0f * s;

        const bool isMainWall = isMainBaseWallPadDef(static_cast<std::int8_t>(sectorId), static_cast<std::uint8_t>(padType));
        const int wallCostMult = isMainWall ? FORTRESS_MAIN_BASE_WALL_COST_MULT : 1;
        const float wallHpMult = isMainWall ? FORTRESS_MAIN_BASE_WALL_HP_MULT : 1.0f;

        // Header left: Pad # + Sector + PadType pill
        const std::string title = Tf("fortress.pad_popup_title", "PAD #{0}  ·  {1}",
                                     {std::to_string(padId + 1), sectorDisplayName(sectorId, data.map)});
        dl->AddText(fBold, 1.18f * st.fontSize, ImVec2(wp.x + padM, topY), COL_WHITE, title.c_str());
        const float titleW = fBold->CalcTextSizeA(1.18f * st.fontSize, 10000.0f, 0.0f, title.c_str()).x;
        drawBadge(dl, ImVec2(wp.x + padM + titleW + 10.0f * s, topY + 2.0f * s), padTypeLabel(padType, sectorId), typeCol,
                  IM_COL32(16, 22, 30, 235), typeCol, 0.72f * st.fontSize, 8.0f * s, 22.0f * s);

        // Header right: Close [E / ESC] + Emerald Cash pill
        float rx = we.x - padM;
        const float closeW = std::round(138.0f * s);
        const float hBtnH = std::round(30.0f * s);
        rx -= closeW;
        ImGui::SetCursorScreenPos(ImVec2(rx, topY - 1.0f * s));
        if (drawShopButton("qpad_close", T("fortress.pad_popup_close", "CLOSE [E / ESC]"), ImVec2(closeW, hBtnH), true,
                           false)) {
            out.closeQuickPad = true;
        }
        rx -= 10.0f * s;
        const std::string cashStr = formatCash(cash);
        const float cW = fBold->CalcTextSizeA(0.98f * st.fontSize, 10000.0f, 0.0f, cashStr.c_str()).x + 24.0f * s;
        rx -= cW;
        drawBadge(dl, ImVec2(rx, topY), cashStr.c_str(), COL_CASH, COL_CASH_BG, COL_CASH, 0.98f * st.fontSize,
                  12.0f * s, 28.0f * s);

        const float bodyY = topY + 42.0f * s;
        const float bodyW = winW - 2.0f * padM;
        dl->AddLine(ImVec2(wp.x + padM, bodyY - 6.0f * s), ImVec2(we.x - padM, bodyY - 6.0f * s), COL_BORDER, 1.0f);

        if (rebuilding) {
            char buf[32];
            std::snprintf(buf, sizeof buf, "%.1f", static_cast<double>(pad.rebuildCooldown));
            const std::string msg = Tf("fortress.pad_popup_rebuilding", "DESTROYED — PAD REBUILDING ({0}s)", {buf});
            const ImVec2 ba(wp.x + padM, bodyY + 12.0f * s);
            const ImVec2 bb(we.x - padM, ba.y + 68.0f * s);
            dl->AddRectFilled(ba, bb, IM_COL32(48, 16, 18, 232), 7.0f * s);
            dl->AddRect(ba, bb, COL_CRIMSON, 7.0f * s, 0, 1.4f);
            const ImVec2 ts = fBold->CalcTextSizeA(1.04f * st.fontSize, 10000.0f, 0.0f, msg.c_str());
            dl->AddText(fBold, 1.04f * st.fontSize,
                        ImVec2(std::round(ba.x + 0.5f * (bodyW - ts.x)), std::round(ba.y + 0.5f * (68.0f * s - ts.y))),
                        COL_CRIMSON, msg.c_str());
        } else if (!built) {
            // 1-Click Build Catalog filtered by this pad's PadType
            dl->AddText(fReg, 0.80f * st.fontSize, ImVec2(wp.x + padM, bodyY + 2.0f * s), COL_MUTED,
                        T("fortress.pad_popup_build_prompt", "Select a fortification to deploy on this pad:"));

            const int firstKind = (padType == PadType::Choke) ? 1 : (padType == PadType::Defense ? 4 : 10);
            const int lastKind = isMainWall ? 1 : ((padType == PadType::Choke) ? 3 : (padType == PadType::Defense ? 9 : 14));
            const int cols = isMainWall ? 1 : 3;
            const float gap = std::round(10.0f * s);
            const float cardW = std::floor((bodyW - static_cast<float>(cols - 1) * gap) / static_cast<float>(cols));
            const float cardH = std::round(142.0f * s);
            const float gridTop = bodyY + 28.0f * s;

            for (int k = firstKind; k <= lastKind; ++k) {
                const int ord = k - firstKind;
                const int col = ord % cols;
                const int row = ord / cols;
                const auto kind = static_cast<StructureKind>(k);
                const StructureValues& sv = fv.structure(kind);
                const ImU32 sCol = structureAccentColor(kind);

                const float cx = wp.x + padM + static_cast<float>(col) * (cardW + gap);
                const float cy = gridTop + static_cast<float>(row) * (cardH + gap);
                const ImVec2 ia(cx, cy);
                const ImVec2 ib(cx + cardW, cy + cardH);
                dl->AddRectFilled(ia, ib, COL_CARD_BG, 7.0f * s);
                dl->AddRect(ia, ib, COL_BORDER, 7.0f * s);
                dl->AddRectFilled(ImVec2(ia.x + 1.0f, ia.y + 5.0f * s), ImVec2(ia.x + 4.0f * s, ib.y - 5.0f * s), sCol,
                                  2.0f * s);

                const float icoBox = std::round(36.0f * s);
                drawStructureIconSlot(dl, structureIconName(kind), ImVec2(ia.x + 10.0f * s, ia.y + 10.0f * s),
                                      ImVec2(ia.x + 10.0f * s + icoBox, ia.y + 10.0f * s + icoBox), 5.0f * s, sCol);
                const float tx = ia.x + 18.0f * s + icoBox;
                const float textMaxW = std::max(40.0f * s, ib.x - tx - 10.0f * s);
                dl->PushClipRect(ImVec2(tx, ia.y + 6.0f * s), ImVec2(ib.x - 8.0f * s, ib.y - 54.0f * s), true);
                const std::string sName = isMainWall
                                              ? std::string(T("fortress.struct.steel_barricade.wall_name",
                                                              "Main Base Perimeter Wall"))
                                              : localizedStructureName(kind);
                dl->AddText(fBold, 0.84f * st.fontSize, ImVec2(tx, ia.y + 10.0f * s), COL_WHITE, sName.c_str());

                const std::string sDesc = isMainWall
                                              ? std::string(T("fortress.struct.steel_barricade.wall_desc",
                                                              "Full 360-degree armored wall surrounding the Main Base on all four sides."))
                                              : localizedStructureDesc(kind);
                dl->AddText(fReg, 0.70f * st.fontSize, ImVec2(tx, ia.y + 31.0f * s), COL_MUTED, sDesc.c_str(), nullptr,
                            textMaxW);
                dl->PopClipRect();

                const std::string stats = Tf("fortress.struct_t1_stats", "HP {0} · DMG {1} · {2}m",
                                             {std::to_string(static_cast<int>(std::lround(sv.hpT1 * wallHpMult))),
                                              std::to_string(static_cast<int>(std::lround(sv.damageT1))),
                                              std::to_string(static_cast<int>(std::lround(sv.range)))});
                dl->AddText(fBold, 0.70f * st.fontSize, ImVec2(ia.x + 12.0f * s, ib.y - 52.0f * s), sCol, stats.c_str());

                const int buildCost = sv.costT1 * wallCostMult;
                const bool canBuild = alive && cash >= buildCost;
                const std::string bLbl = Tf("fortress.build_price", "BUILD {0}", {formatCash(buildCost)});
                ImGui::SetCursorScreenPos(ImVec2(ia.x + 10.0f * s, ib.y - 34.0f * s));
                if (drawShopButton(("qpad_b_" + std::to_string(k)).c_str(), bLbl.c_str(),
                                   ImVec2(cardW - 20.0f * s, 26.0f * s), canBuild, canBuild, COL_CASH)) {
                    out.cmds.push_back({FortressCmd::PadBuild, static_cast<std::uint8_t>(padId),
                                        static_cast<std::uint8_t>(k)});
                }
            }
        } else {
            // Built structure management panel
            const StructureValues& sv = fv.structure(pad.kind);
            const ImU32 sCol = structureAccentColor(pad.kind);
            float y = bodyY + 4.0f * s;

            // 1. Structure overview card (Icon, Name, 6-pip Tier bar, Status badges, HP bar, live stats)
            const float infoH = std::round(122.0f * s);
            const ImVec2 ia(wp.x + padM, y);
            const ImVec2 ib(we.x - padM, y + infoH);
            const bool isMastery = pad.tier >= FORTRESS_MASTERY_TIER;
            dl->AddRectFilled(ia, ib, COL_CARD_BG, 7.0f * s);
            dl->AddRect(ia, ib, isMastery ? COL_GOLD : COL_BORDER, 7.0f * s, 0, isMastery ? 1.4f : 1.0f);
            dl->AddRectFilled(ImVec2(ia.x + 1.0f, ia.y + 6.0f * s), ImVec2(ia.x + 4.5f * s, ib.y - 6.0f * s),
                              isMastery ? COL_GOLD : sCol, 2.0f * s);

            const float icoBox = std::round(58.0f * s);
            const float icoY = ia.y + std::round(0.5f * (infoH - icoBox));
            drawStructureIconSlot(dl, structureIconName(pad.kind), ImVec2(ia.x + 13.0f * s, icoY),
                                  ImVec2(ia.x + 13.0f * s + icoBox, icoY + icoBox), 8.0f * s,
                                  isMastery ? COL_GOLD : sCol);
            const float tx = ia.x + 24.0f * s + icoBox;

            std::string titleLine =
                (isMainWall ? std::string(T("fortress.struct.steel_barricade.wall_name", "Main Base Perimeter Wall"))
                            : localizedStructureName(pad.kind)) +
                "  ·  LV." + std::to_string(pad.tier);
            if (pad.tier >= FORTRESS_BRANCH_TIER && pad.branch != Tier3Branch::None) {
                titleLine += "  (" + localizedBranchName(pad.kind, pad.branch) + ")";
            }
            dl->AddText(fBold, 1.00f * st.fontSize, ImVec2(tx, ia.y + 8.0f * s), isMastery ? COL_GOLD : COL_WHITE,
                        titleLine.c_str());

            // Status badges right-aligned inside info card
            float sbx = ib.x - 12.0f * s;
            if (isMastery) {
                const char* tM = T("fortress.pad_popup_mastery_badge", "MASTERY");
                const float w = fBold->CalcTextSizeA(0.68f * st.fontSize, 10000.0f, 0.0f, tM).x + 14.0f * s;
                sbx -= w;
                drawBadge(dl, ImVec2(sbx, ia.y + 8.0f * s), tM, COL_GOLD, IM_COL32(48, 36, 10, 236), COL_GOLD,
                          0.68f * st.fontSize, 7.0f * s, 20.0f * s);
                sbx -= 6.0f * s;
            }
            if ((pad.fxBits & PAD_FX_OVERCHARGE) != 0u) {
                const char* tOc = T("fortress.pad_popup_overcharged", "OVERCHARGED");
                const float w = fBold->CalcTextSizeA(0.68f * st.fontSize, 10000.0f, 0.0f, tOc).x + 14.0f * s;
                sbx -= w;
                drawBadge(dl, ImVec2(sbx, ia.y + 8.0f * s), tOc, COL_GOLD, IM_COL32(44, 34, 12, 232), COL_GOLD,
                          0.68f * st.fontSize, 7.0f * s, 20.0f * s);
                sbx -= 6.0f * s;
            }
            if ((pad.fxBits & PAD_FX_EMP) != 0u) {
                const char* tEmp = T("fortress.pad_popup_emp", "EMP DISABLED");
                const float w = fBold->CalcTextSizeA(0.68f * st.fontSize, 10000.0f, 0.0f, tEmp).x + 14.0f * s;
                sbx -= w;
                drawBadge(dl, ImVec2(sbx, ia.y + 8.0f * s), tEmp, IM_COL32(176, 128, 255, 255),
                          IM_COL32(28, 18, 48, 232), IM_COL32(176, 128, 255, 255), 0.68f * st.fontSize, 7.0f * s,
                          20.0f * s);
            }

            // 6-pip upgrade progression indicator
            drawTierProgressPips(dl, ImVec2(tx, ia.y + 32.0f * s), static_cast<int>(pad.tier), pad.branch, s, fBold,
                                 st.fontSize, false);

            // Live HP bar + kills + stats
            const float hpRatio = pad.hpMax > 0.1f ? std::clamp(pad.hp / pad.hpMax, 0.0f, 1.0f) : 0.0f;
            const int hpPct = static_cast<int>(std::lround(hpRatio * 100.0f));
            const ImU32 hpCol = hpRatio > 0.6f ? COL_CASH : (hpRatio > 0.3f ? COL_GOLD : COL_CRIMSON);
            const float barW = std::round(220.0f * s);
            const float barH = std::round(10.0f * s);
            const float barY = ia.y + 59.0f * s;
            dl->AddRectFilled(ImVec2(tx, barY), ImVec2(tx + barW, barY + barH), IM_COL32(255, 255, 255, 32), 3.0f);
            dl->AddRectFilled(ImVec2(tx, barY), ImVec2(tx + barW * hpRatio, barY + barH), hpCol, 3.0f);

            const std::string meta = Tf("fortress.pad_meta", "{0}% HP  ·  {1} Kills",
                                        {std::to_string(hpPct), std::to_string(pad.kills)});
            dl->AddText(fBold, 0.78f * st.fontSize, ImVec2(tx + barW + 12.0f * s, ia.y + 55.0f * s), COL_WHITE,
                        meta.c_str());

            const float curDmg = sv.damageFor(static_cast<int>(pad.tier), pad.branch);
            const float curRof = sv.fireRateFor(static_cast<int>(pad.tier), pad.branch);
            const std::string statStr = Tf("fortress.pad_popup_stats", "HP {0}/{1}  ·  DMG {2}  ·  {3}/s  ·  {4}m",
                                           {std::to_string(static_cast<int>(std::lround(pad.hp))),
                                            std::to_string(static_cast<int>(std::lround(pad.hpMax))),
                                            std::to_string(static_cast<int>(std::lround(curDmg))),
                                            formatRate(curRof),
                                            std::to_string(static_cast<int>(std::lround(sv.range)))});
            dl->AddText(fReg, 0.74f * st.fontSize, ImVec2(tx, ia.y + 77.0f * s), sCol, statStr.c_str());
            dl->AddText(fReg, 0.68f * st.fontSize, ImVec2(tx, ia.y + 98.0f * s), COL_MUTED,
                        T("fortress.pad_popup_no_autoheal", "No wave auto-heal — repair manually to restore HP."));

            y += infoH + 10.0f * s;

            // 2. Upgrade Section: Lv.1->2->3->4 linear, Lv.4->5 Path A vs B, Lv.5->6 Path Mastery, Lv.6 Maxed
            const float upgAreaH = std::round(148.0f * s);
            const int curTier = static_cast<int>(pad.tier);
            if (curTier >= 1 && curTier < static_cast<int>(FORTRESS_BRANCH_TIER) - 1) {
                const int nextTier = curTier + 1;
                const int upgCost = sv.upgradeCost(curTier) * wallCostMult;
                const ImVec2 ua(wp.x + padM, y);
                const ImVec2 ub(we.x - padM, y + upgAreaH);
                dl->AddRectFilled(ua, ub, COL_CARD_INNER, 7.0f * s);
                dl->AddRect(ua, ub, COL_CYAN, 7.0f * s, 0, 1.3f);

                const std::string prev =
                    Tf("fortress.pad_popup_tier_preview", "Upgrade to LV.{0}: {1} HP · {2} DMG · {3}/s",
                       {std::to_string(nextTier),
                        std::to_string(static_cast<int>(std::lround(sv.hpFor(nextTier, Tier3Branch::None) * wallHpMult))),
                        std::to_string(static_cast<int>(std::lround(sv.damageFor(nextTier, Tier3Branch::None)))),
                        formatRate(sv.fireRateFor(nextTier, Tier3Branch::None))});
                dl->AddText(fBold, 0.96f * st.fontSize, ImVec2(ua.x + 16.0f * s, ua.y + 18.0f * s), COL_CYAN,
                            prev.c_str());
                dl->AddText(fReg, 0.78f * st.fontSize, ImVec2(ua.x + 16.0f * s, ua.y + 46.0f * s), COL_MUTED,
                            isMainWall ? T("fortress.struct.steel_barricade.wall_desc",
                                           "Full 360-degree armored wall surrounding the Main Base on all four sides.")
                                       : localizedStructureDesc(pad.kind).c_str(),
                            nullptr, bodyW - 32.0f * s);

                const bool canUpg = alive && cash >= upgCost;
                const std::string uLbl =
                    Tf("fortress.upg_tier", "LV.{0} {1}", {std::to_string(nextTier), formatCash(upgCost)});
                ImGui::SetCursorScreenPos(ImVec2(ua.x + 16.0f * s, ub.y - 48.0f * s));
                if (drawShopButton("qpad_up", uLbl.c_str(), ImVec2(bodyW - 32.0f * s, 36.0f * s), canUpg, canUpg,
                                   COL_CYAN)) {
                    out.cmds.push_back({FortressCmd::PadUpgrade, static_cast<std::uint8_t>(padId), 0});
                }
            } else if (curTier == static_cast<int>(FORTRESS_BRANCH_TIER) - 1) {
                const int upgCost = sv.upgradeCost(curTier) * wallCostMult;
                dl->AddText(fBold, 0.84f * st.fontSize, ImVec2(wp.x + padM, y), COL_GOLD,
                            T("fortress.pad_popup_choose_t5", "CHOOSE LV.5 SPECIALIZATION"));
                const float brY = y + 22.0f * s;
                const float brH = upgAreaH - 22.0f * s;
                const float brGap = std::round(12.0f * s);
                const float brW = std::floor(0.5f * (bodyW - brGap));
                const bool canUpg = alive && cash >= upgCost;

                for (int bIdx = 0; bIdx < 2; ++bIdx) {
                    const Tier3Branch br = (bIdx == 0) ? Tier3Branch::PathA : Tier3Branch::PathB;
                    const ImU32 brCol = (bIdx == 0) ? COL_CYAN : COL_GOLD;
                    const ImVec2 ba(wp.x + padM + static_cast<float>(bIdx) * (brW + brGap), brY);
                    const ImVec2 bb(ba.x + brW, ba.y + brH);
                    dl->AddRectFilled(ba, bb, COL_CARD_INNER, 7.0f * s);
                    dl->AddRect(ba, bb, brCol, 7.0f * s, 0, 1.3f);

                    const char* tag = (bIdx == 0) ? T("fortress.pad_popup_branch_a", "PATH A")
                                                  : T("fortress.pad_popup_branch_b", "PATH B");
                    drawBadge(dl, ImVec2(ba.x + 10.0f * s, ba.y + 8.0f * s), tag, brCol, IM_COL32(14, 20, 28, 232),
                              brCol, 0.66f * st.fontSize, 6.0f * s, 18.0f * s);
                    const float tagW = fBold->CalcTextSizeA(0.66f * st.fontSize, 10000.0f, 0.0f, tag).x + 18.0f * s;
                    const std::string bName = localizedBranchName(pad.kind, br);
                    dl->AddText(fBold, 0.86f * st.fontSize, ImVec2(ba.x + 12.0f * s + tagW, ba.y + 8.0f * s), COL_WHITE,
                                bName.c_str());

                    const std::string bDesc = localizedBranchDesc(pad.kind, br);
                    dl->AddText(fReg, 0.72f * st.fontSize, ImVec2(ba.x + 12.0f * s, ba.y + 32.0f * s), COL_MUTED,
                                bDesc.c_str(), nullptr, brW - 24.0f * s);

                    const std::string bStats = Tf(
                        "fortress.pad_popup_t3_stats", "{0} HP · {1} DMG · {2}/s",
                        {std::to_string(static_cast<int>(std::lround(sv.hpFor(FORTRESS_BRANCH_TIER, br) * wallHpMult))),
                         std::to_string(static_cast<int>(std::lround(sv.damageFor(FORTRESS_BRANCH_TIER, br)))),
                         formatRate(sv.fireRateFor(FORTRESS_BRANCH_TIER, br))});
                    dl->AddText(fBold, 0.70f * st.fontSize, ImVec2(ba.x + 12.0f * s, bb.y - 52.0f * s), brCol,
                                bStats.c_str());

                    const std::string btnLbl = (bIdx == 0)
                                                   ? Tf("fortress.upg_path_a", "LV.5-A {0}", {formatCash(upgCost)})
                                                   : Tf("fortress.upg_path_b", "LV.5-B {0}", {formatCash(upgCost)});
                    ImGui::SetCursorScreenPos(ImVec2(ba.x + 10.0f * s, bb.y - 34.0f * s));
                    if (drawShopButton(bIdx == 0 ? "qpad_u5a" : "qpad_u5b", btnLbl.c_str(),
                                       ImVec2(brW - 20.0f * s, 26.0f * s), canUpg, canUpg, brCol)) {
                        out.cmds.push_back({FortressCmd::PadUpgrade, static_cast<std::uint8_t>(padId),
                                            static_cast<std::uint8_t>(br)});
                    }
                }
            } else if (curTier == static_cast<int>(FORTRESS_BRANCH_TIER)) {
                const int upgCost = sv.upgradeCost(curTier) * wallCostMult;
                const ImVec2 ua(wp.x + padM, y);
                const ImVec2 ub(we.x - padM, y + upgAreaH);
                dl->AddRectFilled(ua, ub, IM_COL32(34, 28, 12, 236), 7.0f * s);
                dl->AddRect(ua, ub, COL_GOLD, 7.0f * s, 0, 1.6f);

                drawGoldStar(dl, ImVec2(ua.x + 24.0f * s, ua.y + 22.0f * s), 8.0f * s, COL_GOLD);
                const std::string hdr =
                    std::string(T("fortress.pad_popup_mastery_title", "LV.6 PATH MASTERY UPGRADE")) + "  ·  " +
                    localizedBranchName(pad.kind, pad.branch);
                dl->AddText(fBold, 0.92f * st.fontSize, ImVec2(ua.x + 38.0f * s, ua.y + 12.0f * s), COL_GOLD,
                            hdr.c_str());

                const std::string mDesc = localizedBranchMastery(pad.kind, pad.branch);
                dl->AddText(fReg, 0.78f * st.fontSize, ImVec2(ua.x + 16.0f * s, ua.y + 40.0f * s), COL_WHITE,
                            mDesc.c_str(), nullptr, bodyW - 32.0f * s);

                const std::string mStats = Tf(
                    "fortress.pad_popup_mastery_stats", "Mastery: {0} HP · {1} DMG · {2}/s",
                    {std::to_string(static_cast<int>(std::lround(sv.hpFor(FORTRESS_MASTERY_TIER, pad.branch) * wallHpMult))),
                     std::to_string(static_cast<int>(std::lround(sv.damageFor(FORTRESS_MASTERY_TIER, pad.branch)))),
                     formatRate(sv.fireRateFor(FORTRESS_MASTERY_TIER, pad.branch))});
                dl->AddText(fBold, 0.74f * st.fontSize, ImVec2(ua.x + 16.0f * s, ub.y - 68.0f * s), COL_GOLD,
                            mStats.c_str());

                const bool canUpg = alive && cash >= upgCost;
                const std::string mLbl = Tf("fortress.upg_mastery", "MASTERY LV.6 {0}", {formatCash(upgCost)});
                ImGui::SetCursorScreenPos(ImVec2(ua.x + 16.0f * s, ub.y - 44.0f * s));
                if (drawShopButton("qpad_u6", mLbl.c_str(), ImVec2(bodyW - 32.0f * s, 34.0f * s), canUpg, canUpg,
                                   COL_GOLD)) {
                    out.cmds.push_back({FortressCmd::PadUpgrade, static_cast<std::uint8_t>(padId),
                                        static_cast<std::uint8_t>(pad.branch)});
                }
            } else {
                const ImVec2 ua(wp.x + padM, y);
                const ImVec2 ub(we.x - padM, y + std::round(108.0f * s));
                dl->AddRectFilled(ua, ub, IM_COL32(36, 29, 12, 236), 7.0f * s);
                dl->AddRect(ua, ub, COL_GOLD, 7.0f * s, 0, 1.6f);
                drawGoldStar(dl, ImVec2(ua.x + 24.0f * s, ua.y + 23.0f * s), 8.5f * s, COL_GOLD);
                dl->AddText(fBold, 0.94f * st.fontSize, ImVec2(ua.x + 38.0f * s, ua.y + 13.0f * s), COL_GOLD,
                            T("fortress.pad_popup_mastery_active", "LV.6 PATH MASTERY MAXED"));
                const std::string activeLine = localizedBranchName(pad.kind, pad.branch) + " — " +
                                               localizedBranchMastery(pad.kind, pad.branch);
                dl->AddText(fReg, 0.78f * st.fontSize, ImVec2(ua.x + 16.0f * s, ua.y + 44.0f * s), COL_WHITE,
                            activeLine.c_str(), nullptr, bodyW - 32.0f * s);
            }

            y += upgAreaH + 10.0f * s;

            // 3. Target Priority 4-segment selector
            dl->AddText(fBold, 0.74f * st.fontSize, ImVec2(wp.x + padM, y), COL_MUTED,
                        T("fortress.pad_popup_prio_label", "TARGET PRIORITY"));
            const float prioY = y + 20.0f * s;
            const float prioGap = std::round(8.0f * s);
            const float prioW = std::floor((bodyW - 3.0f * prioGap) / 4.0f);
            const float prioH = std::round(30.0f * s);
            for (int p = 0; p < 4; ++p) {
                const auto pr = static_cast<TargetPriority>(p);
                const bool sel = (pad.priority == pr);
                ImGui::SetCursorScreenPos(ImVec2(wp.x + padM + static_cast<float>(p) * (prioW + prioGap), prioY));
                if (drawShopButton(("qpad_prio_" + std::to_string(p)).c_str(), priorityLabel(pr),
                                   ImVec2(prioW, prioH), alive, sel, COL_CYAN)) {
                    out.cmds.push_back({FortressCmd::PadSetPriority, static_cast<std::uint8_t>(padId),
                                        static_cast<std::uint8_t>(p)});
                }
            }

            // 4. Bottom Action Row: Repair (with Field Engineer discount badge) & Sell (50%)
            const float actY = prioY + prioH + 14.0f * s;
            const float actH = std::round(36.0f * s);
            const bool damaged = pad.hp < pad.hpMax - 0.5f;
            const int repCost = structureRepairCost(fv, pad, repairDisc, wallCostMult);
            const bool canRep = alive && damaged && cash >= repCost;
            const std::string repLbl = damaged ? Tf("fortress.repair_btn", "REPAIR {0}", {formatCash(repCost)})
                                               : std::string(T("fortress.full_hp", "FULL HP"));
            const float repW = std::round(230.0f * s);
            ImGui::SetCursorScreenPos(ImVec2(wp.x + padM, actY));
            if (drawShopButton("qpad_repair", repLbl.c_str(), ImVec2(repW, actH), canRep, canRep, COL_CASH)) {
                out.cmds.push_back({FortressCmd::PadRepair, static_cast<std::uint8_t>(padId), 0});
            }
            if (repairDisc < 0.999f) {
                const int pct = static_cast<int>(std::lround((1.0f - repairDisc) * 100.0f));
                const std::string feTag = Tf("fortress.pad_popup_field_eng", "FIELD ENGINEER -{0}%",
                                             {std::to_string(pct)});
                drawBadge(dl, ImVec2(wp.x + padM + repW + 10.0f * s, actY + 6.0f * s), feTag.c_str(), COL_CASH,
                          COL_CASH_BG, COL_CASH, 0.70f * st.fontSize, 8.0f * s, 24.0f * s);
            }

            const int refund = structureSellRefund(fv, pad, wallCostMult);
            const std::string sellLbl = Tf("fortress.sell_btn", "SELL +{0}", {formatCash(refund)});
            const float sellW = std::round(170.0f * s);
            ImGui::SetCursorScreenPos(ImVec2(we.x - padM - sellW, actY));
            if (drawShopButton("qpad_sell", sellLbl.c_str(), ImVec2(sellW, actH), alive, true, COL_CRIMSON)) {
                out.cmds.push_back({FortressCmd::PadSell, static_cast<std::uint8_t>(padId), 0});
            }
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
}

void drawVictoryChoiceModal(const ShopOverlayData& data, ShopOverlayResult& out) {
    const Style& st = style();
    const float s = st.scale;
    const GameState& gs = *data.state;
    const FortressValues& fv = data.values->fortress;
    ImFont* fBold = st.bold ? st.bold : ImGui::GetFont();
    ImFont* fReg = st.regular ? st.regular : ImGui::GetFont();

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float winW = std::min(vp->Size.x * 0.76f, std::round(640.0f * s));
    const float winH = std::round(308.0f * s);

    ImGui::GetBackgroundDrawList()->AddRectFilled(vp->Pos, ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y),
                                                  IM_COL32(4, 10, 14, 178));

    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(winW, winH), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(22.0f * s, 20.0f * s));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoTitleBar |
                                   ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar;
    if (ImGui::Begin("##fortress_victory_modal", nullptr, flags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 wp = ImGui::GetWindowPos();
        const ImVec2 we(wp.x + winW, wp.y + winH);
        stylePanel(dl, wp, we, 0.97f, true);
        dl->AddRectFilled(wp, ImVec2(we.x, wp.y + std::max(4.0f, 5.0f * s)), COL_CASH);
        dl->AddRect(wp, we, COL_GOLD, 6.0f * s, 0, 1.5f);

        const float pad = std::round(24.0f * s);
        const std::string title = T("fortress.victory_modal_title", "OPERATION FORTRESS  ·  VICTORY!");
        const ImVec2 tsz = fBold->CalcTextSizeA(1.42f * st.fontSize, 10000.0f, 0.0f, title.c_str());
        dl->AddText(fBold, 1.42f * st.fontSize, ImVec2(wp.x + 0.5f * (winW - tsz.x), wp.y + 24.0f * s), COL_GOLD,
                    title.c_str());

        const std::string sub = Tf("fortress.victory_modal_sub",
                                   "Wave {0} cleared  ·  Commander VEX defeated  ·  +{1} Bonus XP",
                                   {std::to_string(fv.victoryWave), std::to_string(fv.victoryBonusXp)});
        const ImVec2 ssz = fReg->CalcTextSizeA(0.92f * st.fontSize, 10000.0f, 0.0f, sub.c_str());
        dl->AddText(fReg, 0.92f * st.fontSize, ImVec2(wp.x + 0.5f * (winW - ssz.x), wp.y + 68.0f * s), COL_CASH,
                    sub.c_str());

        const std::string desc = T("fortress.victory_modal_desc",
                                   "Claim victory now to finish the operation, or push into Endless Mode (Wave 21+) with your base intact.");
        dl->AddText(fReg, 0.84f * st.fontSize, ImVec2(wp.x + pad, wp.y + 106.0f * s), COL_WHITE, desc.c_str(),
                    nullptr, winW - 2.0f * pad);

        int claimVotes = 0, endlessVotes = 0;
        if (data.coopActive) {
            for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                const std::uint16_t b = static_cast<std::uint16_t>(1u << p);
                if ((gs.fortress.victoryVoteClaimMask & b) != 0u) ++claimVotes;
                if ((gs.fortress.victoryVoteEndlessMask & b) != 0u) ++endlessVotes;
            }
        }
        const int needed = data.coopActive ? (std::max(data.coopPlayerCount, 1) / 2 + 1) : 1;
        const std::uint16_t ownBit = static_cast<std::uint16_t>(1u << std::clamp(data.ownSlot, 0, MAX_COOP_PLAYERS - 1));
        const bool votedClaim = (gs.fortress.victoryVoteClaimMask & ownBit) != 0u;
        const bool votedEndless = (gs.fortress.victoryVoteEndlessMask & ownBit) != 0u;

        const std::string claimLbl =
            data.coopActive ? Tf("fortress.victory_claim_coop", "CLAIM VICTORY ({0}/{1})",
                                 {std::to_string(claimVotes), std::to_string(needed)})
                            : std::string(T("fortress.victory_claim", "CLAIM VICTORY (END RUN)"));
        const std::string endlessLbl =
            data.coopActive ? Tf("fortress.victory_endless_coop", "CONTINUE ENDLESS ({0}/{1})",
                                 {std::to_string(endlessVotes), std::to_string(needed)})
                            : std::string(T("fortress.victory_endless", "CONTINUE ENDLESS (WAVE 21+)"));

        const float btnGap = std::round(16.0f * s);
        const float btnW = std::floor(0.5f * (winW - 2.0f * pad - btnGap));
        const float btnH = std::round(52.0f * s);
        const float btnY = we.y - pad - btnH - 12.0f * s;

        ImGui::SetCursorScreenPos(ImVec2(wp.x + pad, btnY));
        if (drawShopButton("victory_claim", claimLbl.c_str(), ImVec2(btnW, btnH), true, votedClaim || !data.coopActive,
                           COL_CASH)) {
            out.cmds.push_back({FortressCmd::VictoryClaim, 0, 0});
        }
        ImGui::SetCursorScreenPos(ImVec2(wp.x + pad + btnW + btnGap, btnY));
        if (drawShopButton("victory_endless", endlessLbl.c_str(), ImVec2(btnW, btnH), true, votedEndless, COL_GOLD)) {
            out.cmds.push_back({FortressCmd::VictoryEndless, 0, 0});
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
}

} // namespace

ShopOverlayResult drawFortressShopUi(const ShopOverlayData& data, ShopOverlayState& uiState) {
    ShopOverlayResult out;
    if (!data.state || !data.values) return out;

    if (data.state->fortress.victoryChoiceActive) {
        drawVictoryChoiceModal(data, out);
        return out;
    }
    if (data.presetPickerOpen) {
        drawPresetPickerModal(data, out);
        return out;
    }
    if (uiState.quickPadId >= 0 && uiState.quickPadId < FORTRESS_PAD_COUNT) {
        drawPadQuickPopup(data, uiState.quickPadId, out);
        return out;
    }
    if (!data.shopOpen) return out;

    const Style& st = style();
    const float s = st.scale;
    const GameState& gs = *data.state;
    const PlayerState& ps = gs.player;
    ImFont* fBold = st.bold ? st.bold : ImGui::GetFont();

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float winW = std::min(vp->Size.x * 0.88f, std::round(1260.0f * s));
    const float winH = std::min(vp->Size.y * 0.86f, std::round(820.0f * s));

    // Soft dark scrim over live 3D game
    ImGui::GetBackgroundDrawList()->AddRectFilled(vp->Pos, ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y),
                                                  IM_COL32(4, 7, 12, 148));

    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(winW, winH), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f * s, 16.0f * s));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoTitleBar |
                                   ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar |
                                   ImGuiWindowFlags_NoScrollWithMouse;

    if (ImGui::Begin("##fortress_shop_overlay", nullptr, flags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 wp = ImGui::GetWindowPos();
        const ImVec2 we(wp.x + winW, wp.y + winH);
        stylePanel(dl, wp, we, 0.96f, true);

        const float pad = std::round(20.0f * s);
        const float topY = wp.y + 16.0f * s;

        // Title left
        const char* titleTxt = data.sandbox
                                   ? T("fortress.shop_title_sandbox", "OPERATION FORTRESS · SANDBOX SHOP")
                                   : T("fortress.shop_title", "OPERATION FORTRESS · TACTICAL SHOP");
        dl->AddText(fBold, 1.32f * st.fontSize, ImVec2(wp.x + pad, topY), COL_WHITE, titleTxt);

        // Right header cluster: Close, Ready [F8], Countdown, Cash ($)
        float rx = we.x - pad;
        const float hBtnH = std::round(34.0f * s);

        // Close button
        const char* closeTxt = data.sandbox ? T("fortress.close_sandbox", "CLOSE [N]")
                                            : T("fortress.close_waves", "CLOSE [B]");
        const float closeW = std::round(118.0f * s);
        rx -= closeW;
        ImGui::SetCursorScreenPos(ImVec2(rx, topY - 2.0f * s));
        if (drawShopButton("shop_close", closeTxt, ImVec2(closeW, hBtnH), true, false)) {
            out.closeShop = true;
        }
        rx -= 10.0f * s;

        // Ready [F8] button during Prep & Wave Break
        if (gs.waves.phase == WavePhase::Break || gs.waves.phase == WavePhase::Prep) {
            int readyCount = 0;
            if (!data.coopActive) {
                readyCount = ps.fortress.breakReady ? 1 : 0;
            } else {
                for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                    if ((gs.fortress.breakReadyMask & static_cast<std::uint16_t>(1u << p)) != 0u) ++readyCount;
                }
            }
            const int needed = data.coopActive ? (std::max(data.coopPlayerCount, 1) / 2 + 1) : 1;
            const std::string readyLbl =
                ps.fortress.breakReady
                    ? Tf("fortress.ready_on", "READY ({0}/{1}) [F8]", {std::to_string(readyCount), std::to_string(needed)})
                    : Tf("fortress.ready_off", "READY [F8] ({0}/{1})",
                         {std::to_string(readyCount), std::to_string(needed)});
            const float readyW = std::max(std::round(176.0f * s),
                                          fBold->CalcTextSizeA(0.80f * st.fontSize, 10000.0f, 0.0f, readyLbl.c_str()).x +
                                              24.0f * s);
            rx -= readyW;
            ImGui::SetCursorScreenPos(ImVec2(rx, topY - 2.0f * s));
            if (drawShopButton("shop_ready_f8", readyLbl.c_str(), ImVec2(readyW, hBtnH), !ps.bledOut,
                               ps.fortress.breakReady, COL_CASH)) {
                out.cmds.push_back({FortressCmd::ReadyBreak, 0, 0});
            }
            rx -= 10.0f * s;

            // Break countdown pill
            const int remSec = std::max(0, static_cast<int>(std::ceil(gs.waves.remaining)));
            const std::string timeStr = Tf("fortress.break_timer", "BREAK {0}s", {std::to_string(remSec)});
            const float tW = fBold->CalcTextSizeA(0.84f * st.fontSize, 10000.0f, 0.0f, timeStr.c_str()).x + 22.0f * s;
            rx -= tW;
            const ImU32 tCol = remSec <= 5 ? COL_CRIMSON : COL_GOLD;
            drawBadge(dl, ImVec2(rx, topY + 2.0f * s), timeStr.c_str(), tCol, IM_COL32(20, 24, 34, 236), tCol,
                      0.84f * st.fontSize, 11.0f * s, 28.0f * s);
            rx -= 10.0f * s;
        }

        // Emerald green Cash ($) pill
        {
            const std::string cashStr = formatCash(ps.fortress.cash);
            const float cW = fBold->CalcTextSizeA(1.06f * st.fontSize, 10000.0f, 0.0f, cashStr.c_str()).x + 28.0f * s;
            rx -= cW;
            drawBadge(dl, ImVec2(rx, topY - 1.0f * s), cashStr.c_str(), COL_CASH, COL_CASH_BG, COL_CASH,
                      1.06f * st.fontSize, 14.0f * s, 32.0f * s);
        }

        // Tab bar
        const float tabY = topY + 46.0f * s;
        const float tabH = std::round(36.0f * s);
        const float tabW = std::round(256.0f * s);

        int builtCount = 0;
        for (const FortressPadState& p : gs.fortress.pads) {
            if (p.active()) ++builtCount;
        }
        const std::string tab0Lbl = T("fortress.tab_deployment", "DEPLOYMENT SHOP");
        const std::string tab1Lbl = Tf("fortress.tab_base_hq", "BASE-COMMAND HQ ({0}/{1})",
                                       {std::to_string(builtCount), std::to_string(FORTRESS_PAD_COUNT)});

        ImGui::SetCursorScreenPos(ImVec2(wp.x + pad, tabY));
        if (drawShopButton("shop_tab_0", tab0Lbl.c_str(), ImVec2(tabW, tabH), true, uiState.activeTab == 0,
                           styleColor(st.accent))) {
            uiState.activeTab = 0;
        }
        ImGui::SetCursorScreenPos(ImVec2(wp.x + pad + tabW + 10.0f * s, tabY));
        if (drawShopButton("shop_tab_1", tab1Lbl.c_str(), ImVec2(tabW + 24.0f * s, tabH), true,
                           uiState.activeTab == 1, COL_CYAN)) {
            uiState.activeTab = 1;
        }

        // Divider line
        const float bodyY = tabY + tabH + 12.0f * s;
        dl->AddLine(ImVec2(wp.x + pad, bodyY - 5.0f * s), ImVec2(we.x - pad, bodyY - 5.0f * s), COL_BORDER, 1.0f);

        const float bodyW = winW - 2.0f * pad;
        const float bodyH = std::max(180.0f * s, we.y - bodyY - 16.0f * s);
        ImGui::SetCursorScreenPos(ImVec2(wp.x + pad, bodyY));
        if (uiState.activeTab == 0) {
            drawDeploymentShopTab(data, out, bodyW, bodyH);
        } else {
            drawBaseCommandHqTab(data, uiState, out, bodyW, bodyH);
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
    return out;
}

} // namespace milly
