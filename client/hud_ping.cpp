// Track C (Co-op & Ping): 2D HUD for 3D pings, screen-edge arrows, distances, and downed pistol.
#include "client/hud_extras.h"

#include "client/icons.h"
#include "client/text.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace milly {

namespace {

struct PingDisplayInfo {
    const char* icon = "ping_location";
    std::string label;
    Color color{90, 228, 255, 255};
    bool isBoss = false;
    bool isHvt = false;
    int hpPercent = -1;
};

const char* pingEnemyIcon(EnemyType type, bool dummy) {
    if (dummy) return "dummy";
    switch (type) {
    case EnemyType::Rusher: return "enemy_rusher";
    case EnemyType::Armored: return "enemy_heavy";
    case EnemyType::Juggernaut: return "enemy_juggernaut";
    case EnemyType::Infiltrator: return "enemy_infiltrator";
    case EnemyType::Grenadier: return "enemy_grenadier";
    case EnemyType::Sniper: return "enemy_sniper";
    case EnemyType::Bomber: return "enemy_bomber";
    case EnemyType::Shieldbearer: return "enemy_shieldbearer";
    case EnemyType::Pyro: return "enemy_pyro";
    case EnemyType::Phantom: return "enemy_phantom";
    case EnemyType::Technician: return "enemy_technician";
    case EnemyType::CommanderVex: return "enemy_vex";
    case EnemyType::K9: return "enemy_k9";
    case EnemyType::Soldier:
    default: return "enemy_soldier";
    }
}

std::string pingEnemyName(EnemyType type, bool dummy) {
    if (dummy) return T("ping.enemy_dummy", "Training Dummy");
    switch (type) {
    case EnemyType::Rusher: return T("ping.enemy_rusher", "Rusher");
    case EnemyType::Armored: return T("ping.enemy_heavy", "Heavy");
    case EnemyType::Juggernaut: return T("ping.enemy_juggernaut", "Juggernaut");
    case EnemyType::Infiltrator: return T("ping.enemy_infiltrator", "Infiltrator");
    case EnemyType::Grenadier: return T("ping.enemy_grenadier", "Grenadier");
    case EnemyType::Sniper: return T("ping.enemy_sniper", "Sniper");
    case EnemyType::Bomber: return T("ping.enemy_bomber", "Bomber");
    case EnemyType::Shieldbearer: return T("ping.enemy_shieldbearer", "Shieldbearer");
    case EnemyType::Pyro: return T("bosses.pyro", "Pyro");
    case EnemyType::Phantom: return T("bosses.phantom", "Phantom");
    case EnemyType::Technician: return T("bosses.technician", "Technician");
    case EnemyType::CommanderVex: return T("bosses.commander_vex", "Commander VEX");
    case EnemyType::K9: return T("ping.enemy_k9", "K9 Dog");
    case EnemyType::Soldier:
    default: return T("ping.enemy_soldier", "Mercenary");
    }
}

Color pingEnemyColor(EnemyType type) {
    switch (type) {
    case EnemyType::CommanderVex: return Color{255, 58, 48, 255};
    case EnemyType::Juggernaut: return Color{255, 206, 72, 255};
    case EnemyType::Pyro: return Color{255, 138, 52, 255};
    case EnemyType::Phantom: return Color{96, 245, 200, 255};
    case EnemyType::Technician: return Color{88, 198, 255, 255};
    default:
        return isSpecialistEnemy(type) ? Color{255, 102, 66, 255} : Color{255, 76, 66, 255};
    }
}

PingDisplayInfo resolvePingInfo(const HudContext& ctx, const WorldPing& ping) {
    PingDisplayInfo info;
    switch (ping.kind) {
    case PingKind::Enemy: {
        bool resolved = false;
        EnemyType type = EnemyType::Soldier;
        bool dummy = false;
        if (ping.targetIndex >= 0 && ping.targetIndex < static_cast<int>(ctx.s.soldiers.size())) {
            const SoldierState& g = ctx.s.soldiers[static_cast<std::size_t>(ping.targetIndex)];
            if (g.alive) {
                type = g.type;
                dummy = g.dummy;
                resolved = true;
                if (!dummy && isBossEnemy(type)) {
                    const float maxHp = (type == EnemyType::CommanderVex && ctx.s.vex.active && ctx.s.vex.healthMax > 1.0f)
                                            ? ctx.s.vex.healthMax
                                            : std::max(g.maxHealth, g.health);
                    const float curHp = (type == EnemyType::CommanderVex && ctx.s.vex.active) ? ctx.s.vex.health : g.health;
                    if (maxHp > 1.0f && curHp > 0.0f && curHp < maxHp * 0.995f) {
                        info.hpPercent = std::clamp(static_cast<int>(std::lround((curHp / maxHp) * 100.0f)), 1, 99);
                    }
                }
            }
        }
        if (!resolved && ping.detail < static_cast<std::uint8_t>(ENEMY_TYPE_COUNT)) {
            type = static_cast<EnemyType>(ping.detail);
            resolved = true;
        }
        if (resolved) {
            info.icon = pingEnemyIcon(type, dummy);
            info.label = pingEnemyName(type, dummy);
            info.color = dummy ? Color{255, 200, 88, 255} : pingEnemyColor(type);
            info.isBoss = !dummy && isBossEnemy(type);
            info.isHvt = !dummy && ctx.s.waves.contractActive &&
                         ctx.s.waves.contractKind == MiniContractKind::Hvt &&
                         ctx.s.waves.contractTargetIndex == ping.targetIndex;
        } else {
            info.icon = "ping_danger";
            info.label = T("ping.enemy", "Enemy");
            info.color = Color{255, 76, 66, 255};
        }
        return info;
    }
    case PingKind::Sentry:
        info.icon = "streak_sentry";
        info.label = T("ping.sentry", "Sentry Gun");
        info.color = Color{255, 96, 72, 255};
        return info;
    case PingKind::Barrel:
        info.icon = "ping_barrel";
        info.label = T("ping.barrel", "Explosive Barrel");
        info.color = Color{255, 152, 54, 255};
        return info;
    case PingKind::Crate: {
        info.color = Color{82, 232, 134, 255};
        int crateKind = -1;
        if (ping.targetIndex >= static_cast<int>(WorldObjectKind::AmmoCrate) &&
            ping.targetIndex <= static_cast<int>(WorldObjectKind::SupplyCrate)) {
            crateKind = ping.targetIndex;
        } else if (ping.detail >= static_cast<std::uint8_t>(WorldObjectKind::AmmoCrate) &&
                   ping.detail <= static_cast<std::uint8_t>(WorldObjectKind::SupplyCrate)) {
            crateKind = static_cast<int>(ping.detail);
        } else {
            float bestD = 1.4f;
            for (const WorldObject& obj : ctx.s.worldObjects) {
                if (obj.kind != WorldObjectKind::AmmoCrate && obj.kind != WorldObjectKind::PlateCrate &&
                    obj.kind != WorldObjectKind::SupplyCrate) {
                    continue;
                }
                const float d = length(obj.pos + Vec3{0.0f, 0.65f, 0.0f} - ping.pos);
                if (d < bestD) {
                    bestD = d;
                    crateKind = static_cast<int>(obj.kind);
                }
            }
        }
        if (crateKind == static_cast<int>(WorldObjectKind::AmmoCrate)) {
            info.icon = "field_ammo";
            info.label = T("ping.crate_ammo", "Ammo Crate");
        } else if (crateKind == static_cast<int>(WorldObjectKind::PlateCrate)) {
            info.icon = "field_plates";
            info.label = T("ping.crate_plates", "Armor Crate");
        } else if (crateKind == static_cast<int>(WorldObjectKind::SupplyCrate)) {
            info.icon = "loot_crate";
            info.label = T("ping.crate_supply", "Supply Crate");
        } else {
            info.icon = "ping_location";
            info.label = T("ping.crate", "Crate");
        }
        return info;
    }
    case PingKind::LootDrop: {
        info.color = Color{255, 214, 78, 255};
        int lootKind = -1;
        int rentalWeapon = -1;
        if (ping.targetIndex >= 0) {
            lootKind = ping.targetIndex & 0x0F;
            rentalWeapon = (ping.targetIndex >> 4) - 1;
        } else {
            float bestD = 1.4f;
            for (const LootDrop& l : ctx.s.loot) {
                const float d = length(l.pos + Vec3{0.0f, 0.45f, 0.0f} - ping.pos);
                if (d < bestD) {
                    bestD = d;
                    lootKind = l.kind;
                    rentalWeapon = l.weapon;
                }
            }
        }
        switch (lootKind) {
        case LOOT_PLATE:
            info.icon = "plate";
            info.label = T("ping.loot_plate", "Armor Plate");
            info.color = Color{110, 200, 255, 255};
            break;
        case LOOT_MAG:
            info.icon = "magazine";
            info.label = T("ping.loot_mag", "Ammo Pack");
            info.color = Color{150, 238, 145, 255};
            break;
        case LOOT_BUFF_DAMAGE:
            info.icon = "ping_loot";
            info.label = T("ping.loot_damage_buff", "Damage Buff");
            info.color = Color{230, 110, 255, 255};
            break;
        case LOOT_BUFF_SPEED:
            info.icon = "ping_loot";
            info.label = T("ping.loot_speed_buff", "Speed Buff");
            info.color = Color{98, 224, 255, 255};
            break;
        case LOOT_BUFF_ARMOR:
            info.icon = "plate";
            info.label = T("ping.loot_armor_buff", "Armor Buff");
            info.color = Color{110, 200, 255, 255};
            break;
        case LOOT_RENTAL_WEAPON:
            info.icon = "ping_loot";
            if (rentalWeapon >= 0 && rentalWeapon < WEAPON_COUNT && ctx.extras.values) {
                info.label = Tf("ping.loot_rental_named", "Rental: {0}",
                                {ctx.extras.values->baseWeapon(static_cast<WeaponClass>(rentalWeapon)).name});
            } else {
                info.label = T("ping.loot_rental", "Rental Weapon");
            }
            info.color = Color{255, 204, 52, 255};
            break;
        default:
            info.icon = "ping_loot";
            info.label = T("ping.loot", "Loot");
            break;
        }
        return info;
    }
    case PingKind::FortressGate: {
        const bool isSectorBase = (ping.detail & 0x80u) != 0u;
        const int sid = (ping.targetIndex >= 0 && ping.targetIndex < FORTRESS_SECTOR_COUNT)
                            ? ping.targetIndex
                            : static_cast<int>(ping.detail & 0x0Fu);
        static constexpr const char* SEC_KEYS[FORTRESS_SECTOR_COUNT] = {
            "fortress.sector.north", "fortress.sector.west", "fortress.sector.east", "fortress.sector.south"};
        static constexpr const char* SEC_DEFS[FORTRESS_SECTOR_COUNT] = {
            "North Bastion", "West Command Yard", "East Artillery Deck", "South Fortress"};
        static constexpr int SEC_DEF_WAVES[FORTRESS_SECTOR_COUNT] = {3, 8, 13, 18};
        const int clampedSid = std::clamp(sid, 0, FORTRESS_SECTOR_COUNT - 1);
        const std::string sName = T(SEC_KEYS[clampedSid], SEC_DEFS[clampedSid]);
        const bool unlocked =
            (ctx.s.fortress.sectorUnlockedMask & static_cast<std::uint8_t>(1u << clampedSid)) != 0u;
        if (isSectorBase || unlocked) {
            const float hp = ctx.s.fortress.baseHp[static_cast<std::size_t>(clampedSid)];
            const float hpMax = std::max(ctx.s.fortress.baseHpMax[static_cast<std::size_t>(clampedSid)],
                                         ctx.extras.values ? ctx.extras.values->fortress.baseHpMax : 4000.0f);
            const int hpPct = hpMax > 0.1f ? std::clamp(static_cast<int>(std::lround(100.0f * hp / hpMax)), 0, 100) : 0;
            info.icon = "fortress_crest";
            info.color = hpPct <= 30 ? Color{255, 76, 62, 255}
                                     : (hpPct <= 60 ? Color{255, 198, 62, 255} : Color{82, 224, 255, 255});
            info.label = Tf("ping.fortress_base_defend", "Defend {0} Base ({1}% HP)",
                            {sName, std::to_string(hpPct)});
        } else {
            const int unlockWave = ctx.extras.values ? ctx.extras.values->fortress.sectorUnlockWave(clampedSid)
                                                     : SEC_DEF_WAVES[clampedSid];
            info.icon = "gate";
            info.color = (clampedSid >= 2) ? Color{255, 132, 72, 255} : Color{72, 232, 148, 255};
            info.label = Tf("ping.fortress_gate_wave", "{0} Gate (Opens Wave {1})",
                            {sName, std::to_string(unlockWave)});
        }
        return info;
    }
    case PingKind::FortressPad: {
        const int pid = ping.targetIndex;
        info.icon = "fortress_crest";
        if (pid >= 0 && pid < FORTRESS_PAD_COUNT) {
            const FortressPadState& pad = ctx.s.fortress.pads[static_cast<std::size_t>(pid)];
            if (pad.active()) {
                info.icon = structureIcon(pad.kind);
                const int hpPct = pad.hpMax > 0.1f
                                      ? std::clamp(static_cast<int>(std::lround(100.0f * pad.hp / pad.hpMax)), 1, 100)
                                      : 100;
                const std::string sKey = std::string("fortress.struct.") + structureId(pad.kind) + ".name";
                const std::string sName = T(sKey.c_str(), structureName(pad.kind));
                if ((pad.fxBits & PAD_FX_EMP) != 0u) {
                    info.color = Color{110, 210, 255, 255};
                    info.label = Tf("ping.fortress_pad_emp", "{0} (EMP · {1}% HP)", {sName, std::to_string(hpPct)});
                } else if (hpPct < 100) {
                    info.color = hpPct <= 45 ? Color{255, 86, 68, 255} : Color{255, 198, 68, 255};
                    info.label = Tf("ping.fortress_pad_damaged", "Repair {0} ({1}% HP)", {sName, std::to_string(hpPct)});
                } else {
                    const std::string tierLabel =
                        pad.tier >= FORTRESS_MASTERY_TIER
                            ? (std::to_string(pad.tier) + " MASTERY")
                            : std::to_string(pad.tier);
                    info.color = pad.tier >= FORTRESS_MASTERY_TIER ? Color{255, 206, 72, 255}
                                                                   : Color{82, 218, 255, 255};
                    info.label = Tf("ping.fortress_pad_active", "{0} (Lv.{1} · {2}% HP)",
                                    {sName, tierLabel, std::to_string(hpPct)});
                }
            } else {
                info.color = Color{82, 218, 255, 255};
                info.label = Tf("ping.fortress_pad_empty", "Build Pad #{0}", {std::to_string(pid + 1)});
            }
        } else {
            info.color = Color{82, 218, 255, 255};
            info.label = T("ping.fortress_pad_generic", "Build Pad");
        }
        return info;
    }
    case PingKind::Location:
    default:
        info.icon = "ping_location";
        info.label = T("ping.position", "Position");
        info.color = Color{90, 228, 255, 255};
        return info;
    }
}

std::string formatPingLabel(const PingDisplayInfo& info) {
    std::string out;
    if (info.isHvt) {
        out += T("ping.hvt_prefix", "HVT");
        out += " · ";
    } else if (info.isBoss) {
        out += T("bosses.boss", "BOSS");
        out += " · ";
    }
    out += info.label;
    if (info.hpPercent > 0) {
        out += " (" + std::to_string(info.hpPercent) + "%)";
    }
    return out;
}

std::string playerNameForPing(const HudContext& ctx, int slot) {
    if (!ctx.extras.coopActive && ctx.s.teammates.empty()) return {};
    for (const TeammateState& tm : ctx.s.teammates) {
        if (tm.active && tm.slot == slot) return tm.name;
    }
    return ctx.extras.ownName;
}

} // namespace

void drawHudPing(const HudContext& ctx) {
    const float m = ctx.m;
    const float w = static_cast<float>(ctx.width);
    const float h = static_cast<float>(ctx.height);
    const float aspect = w / std::max(h, 1.0f);
    const float halfTan = std::tan(degToRad(ctx.camera.fovDeg) * 0.5f);
    const Mat4 camPose = cameraTransform(ctx.camera);
    const Vec3 right{camPose.m[0], camPose.m[1], camPose.m[2]};
    const Vec3 up{camPose.m[4], camPose.m[5], camPose.m[6]};
    const Vec3 forward{camPose.m[8], camPose.m[9], camPose.m[10]};

    Icons& ico = icons();

    // 1. Context-sensitive 3D->2D ping markers (in-view or clamped to screen edge with directional arrow).
    for (const WorldPing& ping : ctx.s.pings) {
        const PingDisplayInfo info = resolvePingInfo(ctx, ping);
        const float fadeIn = std::clamp(ping.age / 0.14f, 0.0f, 1.0f);
        const float fadeOut = std::clamp((ping.duration - ping.age) / 0.55f, 0.0f, 1.0f);
        const float alpha = fadeIn * fadeOut;
        if (alpha <= 0.02f) continue;

        const float dist = length(ping.pos - ctx.camera.eye);
        const int meters = std::max(1, static_cast<int>(std::lround(dist)));
        const std::string distText = Tf("ping.m", "{0} m", {std::to_string(meters)});
        const std::string typeText = formatPingLabel(info);
        const std::string playerTag = playerNameForPing(ctx, ping.player);

        const Vec3 d = ping.pos - ctx.camera.eye;
        const float depth = dot(d, forward);
        const float rx = dot(d, right);
        const float ry = dot(d, up);

        bool inView = false;
        float sx = 0.5f * w;
        float sy = 0.5f * h;
        if (depth > 0.08f) {
            const float nx = 0.5f + 0.5f * rx / (depth * halfTan * std::max(aspect, 0.1f));
            const float ny = 0.5f - 0.5f * ry / (depth * halfTan);
            sx = nx * w;
            sy = ny * h;
            inView = (nx >= 0.04f && nx <= 0.96f && ny >= 0.06f && ny <= 0.92f);
        }

        const float pulse = 0.85f + 0.15f * std::sin(static_cast<float>(ctx.gameTime) * 7.5f);
        const Color color = withAlpha(info.color, alpha);
        const Color bg = withAlpha(Color{10, 15, 22, 198}, alpha);

        if (inView) {
            const float iconH = (info.isBoss ? 24.0f : 22.0f) * m;
            const float ringR = (info.isBoss ? 19.5f : 17.5f) * m;
            const float markerY = sy - 18.0f * m;

            // Pulsing outer SDF ring + dark disc + specific entity SVG icon
            ctx.hud.drawCircleAA(Vector2{sx, markerY}, ringR, bg);
            ctx.hud.drawRingAA(Vector2{sx, markerY}, ringR - 2.2f * m, ringR + 1.0f * m, 0.0f, 360.0f,
                               withAlpha(info.color, alpha * pulse));
            ico.drawCentered(info.icon, sx, markerY, iconH, color);

            // Specific entity label + distance below as a compact badge
            const std::string line = typeText + " · " + distText;
            const float sz = ctx.smallFont * 0.80f;
            const float tw = ctx.hud.textWidth(line, sz);
            const float padX = 8.0f * m;
            const float pillW = tw + 2.0f * padX;
            const float pillH = sz + 6.0f * m;
            const float pillY = markerY + ringR + 5.0f * m;
            ctx.hud.drawRoundedRectAA(Rectangle{sx - 0.5f * pillW, pillY, pillW, pillH}, 0.28f, 1.2f * m,
                                      bg, withAlpha(info.color, alpha * (info.isBoss ? 0.92f : 0.72f)));
            ctx.hud.text(line, sx - 0.5f * tw, pillY + 3.0f * m, sz,
                         withAlpha(info.isBoss ? info.color : Color{245, 248, 252, 255}, alpha));

            // In co-op, subtly show the player's name above the marker
            if (!playerTag.empty()) {
                const float nameSz = ctx.smallFont * 0.68f;
                const float nw = ctx.hud.textWidth(playerTag, nameSz);
                ctx.hud.text(playerTag, sx - 0.5f * nw, markerY - ringR - nameSz - 4.0f * m, nameSz,
                             withAlpha(Color{195, 225, 245, 225}, alpha));
            }
        } else {
            // Outside FOV: clamp to screen edge and draw directional arrow + specific label & distance.
            float dirX = rx / std::max(halfTan * aspect, 0.1f);
            float dirY = -ry / std::max(halfTan, 0.1f);
            const float norm = std::hypot(dirX, dirY);
            if (norm > 1.0e-4f) {
                dirX /= norm;
                dirY /= norm;
            } else {
                dirX = 0.0f;
                dirY = 1.0f;
            }
            const float cx = 0.5f * w;
            const float cy = 0.5f * h;
            const float edgeX = 62.0f * m;
            const float edgeY = 72.0f * m;
            const float maxX = std::max(cx - edgeX, 10.0f);
            const float maxY = std::max(cy - edgeY, 10.0f);
            const float tX = std::fabs(dirX) > 1.0e-4f ? maxX / std::fabs(dirX) : 1.0e9f;
            const float tY = std::fabs(dirY) > 1.0e-4f ? maxY / std::fabs(dirY) : 1.0e9f;
            const float scale = std::min(tX, tY);
            const float ex = cx + dirX * scale;
            const float ey = cy + dirY * scale;

            const float r = 16.0f * m;
            ctx.hud.drawCircleAA(Vector2{ex, ey}, r, bg);
            ctx.hud.drawRingAA(Vector2{ex, ey}, r - 2.0f * m, r + 0.8f * m, 0.0f, 360.0f,
                               withAlpha(info.color, alpha * pulse));
            ico.drawCentered(info.icon, ex, ey, 19.0f * m, color);

            // Directional arrow (triangle) on the outer rim of the circle pointing toward the ping
            const float perpX = -dirY;
            const float perpY = dirX;
            const Vector2 tip{ex + dirX * (r + 12.0f * m), ey + dirY * (r + 12.0f * m)};
            const Vector2 leftPt{ex + dirX * (r + 3.0f * m) + perpX * (6.5f * m),
                                 ey + dirY * (r + 3.0f * m) + perpY * (6.5f * m)};
            const Vector2 rightPt{ex + dirX * (r + 3.0f * m) - perpX * (6.5f * m),
                                  ey + dirY * (r + 3.0f * m) - perpY * (6.5f * m)};
            ctx.hud.drawTriangleAA(tip, leftPt, rightPt, color);

            // Specific label + distance compactly below the edge badge (clamped inside screen edges)
            const std::string edgeLine = info.label + " · " + distText;
            const float sz = ctx.smallFont * 0.68f;
            const float dw = ctx.hud.textWidth(edgeLine, sz);
            const float padX = 6.0f * m;
            const float pillW = dw + 2.0f * padX;
            const float pillH = sz + 4.0f * m;
            const float pillX = std::clamp(ex - 0.5f * pillW, 10.0f * m, std::max(10.0f * m, w - pillW - 10.0f * m));
            const float pillY = std::clamp(ey + r + 5.0f * m, 10.0f * m, std::max(10.0f * m, h - pillH - 10.0f * m));
            ctx.hud.drawRoundedRectAA(Rectangle{pillX, pillY, pillW, pillH}, 0.25f, 1.0f * m,
                                      bg, withAlpha(info.color, alpha * 0.70f));
            ctx.hud.text(edgeLine, pillX + padX, pillY + 2.0f * m, sz,
                         withAlpha(info.isBoss ? info.color : Color{240, 244, 248, 255}, alpha));
        }
    }

    // 1b. Compact fading ping callout feed above the bottom-left HUD stack (fresh pings < 3.6 s).
    if (!ctx.s.player.dead && !ctx.extras.scoreboardOpen && !ctx.s.pings.empty()) {
        constexpr float CALLOUT_DURATION = 3.6f;
        const float margin = 36.0f * m;
        float bottomY = ctx.hud.bottomLeftUntil() > 1.0f ? (ctx.hud.bottomLeftUntil() - 8.0f * m)
                                                         : (h - margin - 130.0f * m);
        const float sz = std::max(12.0f, std::round(ctx.smallFont * 0.78f));
        const float rowH = sz + 10.0f * m;
        const float icoH = std::round(sz * 1.05f);
        int shown = 0;

        for (auto it = ctx.s.pings.rbegin(); it != ctx.s.pings.rend() && shown < 3; ++it) {
            const WorldPing& ping = *it;
            if (ping.age >= CALLOUT_DURATION || ping.age >= ping.duration) continue;
            const float fadeIn = std::clamp(ping.age / 0.14f, 0.0f, 1.0f);
            const float fadeOut = std::clamp((CALLOUT_DURATION - ping.age) / 0.55f, 0.0f, 1.0f);
            const float alpha = fadeIn * fadeOut;
            if (alpha <= 0.02f) continue;

            const PingDisplayInfo info = resolvePingInfo(ctx, ping);
            const float dist = length(ping.pos - ctx.camera.eye);
            const int meters = std::max(1, static_cast<int>(std::lround(dist)));
            const std::string distText = Tf("ping.m", "{0} m", {std::to_string(meters)});
            const std::string fullLabel = formatPingLabel(info);
            const std::string playerTag = playerNameForPing(ctx, ping.player);
            const std::string callout =
                !playerTag.empty()
                    ? Tf("ping.callout_coop", "{0} marked: {1} ({2})", {playerTag, fullLabel, distText})
                    : Tf("ping.callout_solo", "Marked: {0} ({1})", {fullLabel, distText});

            const float icoW = ico.width(info.icon, icoH);
            const float tw = ctx.hud.textWidth(callout, sz);
            const float boxW = icoW + tw + 24.0f * m;
            const float bx = margin - (1.0f - fadeIn) * 24.0f * m;
            const float by = bottomY - rowH;

            DrawRectangleRec(Rectangle{bx, by, boxW, rowH}, withAlpha(Color{10, 15, 22, 185}, alpha));
            DrawRectangleRec(Rectangle{bx, by, std::max(2.5f, 3.0f * m), rowH}, withAlpha(info.color, 0.95f * alpha));
            ico.draw(info.icon, bx + 9.0f * m, by + 0.5f * (rowH - icoH), icoH, withAlpha(info.color, alpha));
            ctx.hud.text(callout, bx + 15.0f * m + icoW, by + 0.5f * (rowH - sz), sz,
                         withAlpha(info.isBoss ? info.color : Color{240, 246, 252, 255}, alpha));

            bottomY = by - 5.0f * m;
            ++shown;
        }
        if (shown > 0) {
            ctx.hud.occupyBottomLeftUntil(bottomY);
        }
    }

    // 2. Last-stand hint for the downed pistol (cleanly above the bleed-out/revive area, without covering the crosshair).
    const PlayerState& s = ctx.s.player;
    if (s.downed && !s.bledOut && !s.dead && isPistol(static_cast<WeaponClass>(ctx.s.weapon.weaponClass))) {
        const std::string title = T("coop_hud.downed_pistol_ready", "Downed – Pistol ready!");
        const float mx = 0.5f * w;
        const float bannerY = 0.365f * h;

        if (ctx.hardcore) {
            // Hardcore: minimalist single-line badge without ammo or extra text.
            const float sz = ctx.smallFont * 0.90f;
            const float tw = ctx.hud.textWidth(title, sz);
            const float boxW = tw + 24.0f * m;
            const float boxH = sz + 12.0f * m;
            ctx.hud.drawRoundedRectAA(Rectangle{mx - 0.5f * boxW, bannerY, boxW, boxH}, 0.25f, 1.4f * m,
                                      Color{18, 12, 12, 165}, Color{255, 195, 75, 190});
            ctx.hud.text(title, mx - 0.5f * tw, bannerY + 6.0f * m, sz, Color{255, 208, 92, 235});
        } else {
            const std::string hint =
                T("coop_hud.shooting_reloading_possible_teammate_can", "Shooting & reloading possible · Teammate can revive you");
            const float titleSz = ctx.mediumFont * 0.78f;
            const float hintSz = ctx.smallFont * 0.84f;
            const float wTitle = ctx.hud.textWidth(title, titleSz);
            const float wHint = ctx.hud.textWidth(hint, hintSz);
            const float boxW = std::max(wTitle, wHint) + 34.0f * m;
            const float boxH = titleSz + hintSz + 22.0f * m;
            const float bx = mx - 0.5f * boxW;

            ctx.hud.drawRoundedRectAA(Rectangle{bx, bannerY, boxW, boxH}, 0.22f, 1.8f * m,
                                      Color{18, 14, 16, 205}, Color{255, 195, 75, 225});
            ctx.hud.text(title, mx - 0.5f * wTitle, bannerY + 7.0f * m, titleSz, Color{255, 212, 95, 255});
            ctx.hud.text(hint, mx - 0.5f * wHint, bannerY + 11.0f * m + titleSz, hintSz,
                         Color{232, 238, 244, 240});
        }
    }
}

} // namespace milly
