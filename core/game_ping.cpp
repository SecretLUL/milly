// Context-sensitive ping system (Solo & Co-op) and
// Downed Pistol (Last Stand) in co-op mode.
#include "core/game.h"

#include "core/figures.h"
#include "core/game_helpers.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace milly {

using namespace game_helpers;

namespace {

constexpr float PING_COOLDOWN = 0.5f;
constexpr float PING_MAX_RANGE = 120.0f;
constexpr float PING_DURATION_WORLD = 10.0f;
constexpr float PING_DURATION_ENEMY = 8.0f;
constexpr std::size_t MAX_ACTIVE_PINGS = static_cast<std::size_t>(MAX_COOP_PLAYERS);

// Marker offset for p_.weaponBeforeDown: values >= 100 mean "downed pistol is active"
// and encode the original active weapon slot as (p_.weaponBeforeDown - 100).
constexpr int DOWNED_WEAPON_MARKER = 100;

float rayToPointDist(Vec3 start, Vec3 dir, Vec3 point, float* alongOut) {
    const Vec3 diff = point - start;
    const float along = dot(diff, dir);
    *alongOut = along;
    if (along <= 0.0f) return 1.0e9f;
    return length(point - (start + dir * along));
}

Vec3 enemyPingPos(const SoldierState& g) {
    const float vexScale = g.type == EnemyType::CommanderVex ? std::max(1.0f, g.figure.bulk) : 1.0f;
    const float standing = g.type == EnemyType::CommanderVex ? (2.22f * vexScale)
                         : (g.type == EnemyType::Juggernaut ? 1.98f
                         : (g.type == EnemyType::Pyro ? 1.88f : 1.72f));
    const float crouched = g.type == EnemyType::CommanderVex ? (1.50f * vexScale)
                         : (g.type == EnemyType::Juggernaut ? 1.35f
                         : (g.type == EnemyType::Pyro ? 1.25f : 1.15f));
    return g.figure.pos + Vec3{0.0f, lerp(standing, crouched, g.figure.crouch), 0.0f};
}

bool isPingableCrate(WorldObjectKind kind) {
    return kind == WorldObjectKind::SupplyCrate || kind == WorldObjectKind::AmmoCrate ||
           kind == WorldObjectKind::PlateCrate;
}

Build stripAkimboFromBuild(const Build& b, const Values& values, WeaponClass wc) {
    Build out = b;
    for (int i = 0; i < SLOT_COUNT; ++i) {
        const Slot sl = static_cast<Slot>(i);
        const std::string& id = out.in(sl);
        if (id.empty()) continue;
        if (const AttachmentValues* a = findAttachment(values, id, wc); a && a->akimbo) {
            out.in(sl).clear();
        }
    }
    return out;
}

} // namespace

void Game::handlePing(const Input& e) {
    p_.pingCooldown = std::max(p_.pingCooldown - DT, 0.0f);
    const PlayerState& s = s_.player;
    // Pings also work while downed, but not when dead/bled out or under EMP disruption.
    if (s.dead || s.bledOut || s.empRemaining > 0.0f) return;
    if (p_.pingCooldown > 0.0f || !newlyPressed(e.buttons, p_.prevButtons, BTN_PING)) return;

    const Vec3 start = eye();
    const float yaw = s.yaw + s.recoilYaw;
    const float pitch = std::clamp(s.pitch + s.recoilPitch, -MAX_PITCH, MAX_PITCH);
    const Vec3 dir = lookDirection(yaw, pitch);

    const RayHit wall = physics_.raycast(start, dir, PING_MAX_RANGE);
    const float wallDist = wall.hit ? wall.distance : PING_MAX_RANGE;

    PingKind kind = PingKind::Location;
    Vec3 pos = wall.hit ? (wall.pos + wall.normal * 0.06f) : (start + dir * PING_MAX_RANGE);
    int targetIndex = -1;
    std::uint8_t detail = 0;
    float duration = PING_DURATION_WORLD;

    // Priority 1: Living enemy (exact hitbox hit preferred, otherwise narrow aim cone with clear LOS).
    int bestEnemy = -1;
    bool enemyDirect = false;
    float bestEnemyScore = 1.0e9f;
    for (std::size_t i = 0; i < s_.soldiers.size(); ++i) {
        const SoldierState& g = s_.soldiers[i];
        if (!g.alive) continue;
        const float vexScale = g.type == EnemyType::CommanderVex ? std::max(1.0f, g.figure.bulk) : 1.0f;
        const float centerY = g.type == EnemyType::CommanderVex ? (1.15f * vexScale)
                            : (g.type == EnemyType::Juggernaut ? 1.22f
                            : (g.type == EnemyType::Pyro ? 1.12f : 1.05f));
        const Vec3 center = g.figure.pos + Vec3{0.0f, centerY, 0.0f};
        float along = 0.0f;
        const float perp = rayToPointDist(start, dir, center, &along);
        if (along < 0.25f || along > wallDist + 0.65f || along > PING_MAX_RANGE) continue;
        const float sizeMult = g.type == EnemyType::CommanderVex ? 2.4f
                             : (g.type == EnemyType::Juggernaut ? 1.35f
                             : (g.type == EnemyType::Pyro ? 1.15f : 1.0f));
        const float maxPerp = (0.58f + 0.014f * along) * sizeMult;
        const float hardPerp = g.type == EnemyType::CommanderVex ? 4.5f : 1.8f;
        if (perp > maxPerp && perp > hardPerp) continue;

        float directD = -1.0f;
        const FigurePose pose = computePose(g.figure);
        for (const FigurePart& part : pose) {
            if (part.kind == BodyPartKind::Weapon) continue;
            const float d = rayHitsBox(start, dir, part.world);
            if (d >= 0.0f && d <= wallDist + 0.45f && (directD < 0.0f || d < directD)) {
                directD = d;
            }
        }
        if (directD >= 0.0f) {
            if (!enemyDirect || directD < bestEnemyScore) {
                enemyDirect = true;
                bestEnemyScore = directD;
                bestEnemy = static_cast<int>(i);
            }
        } else if (!enemyDirect && perp <= maxPerp) {
            const Vec3 head = enemyPingPos(g);
            const Vec3 toEnemy = head - start;
            const float dHead = length(toEnemy);
            bool occluded = false;
            if (dHead > 0.2f) {
                const RayHit sight = physics_.raycast(start, toEnemy * (1.0f / dHead), dHead);
                occluded = sight.hit && sight.distance < dHead - 0.45f;
            }
            if (!occluded && perp < bestEnemyScore) {
                bestEnemyScore = perp;
                bestEnemy = static_cast<int>(i);
            }
        }
    }

    if (bestEnemy >= 0) {
        const SoldierState& target = s_.soldiers[static_cast<std::size_t>(bestEnemy)];
        kind = PingKind::Enemy;
        targetIndex = bestEnemy;
        detail = static_cast<std::uint8_t>(target.type);
        pos = enemyPingPos(target);
        duration = PING_DURATION_ENEMY;
    } else {
        // Priority 2: Enemy Technician Sentry Gun.
        int sentryIdx = -1;
        const float sentryD = rayHitsSentry(start, dir, std::min(wallDist + 0.55f, PING_MAX_RANGE), &sentryIdx);
        if (sentryD < 0.0f) {
            float bestPerp = 1.0e9f;
            for (std::size_t i = 0; i < s_.sentries.size(); ++i) {
                const SentryState& st = s_.sentries[i];
                if (st.health <= 0.0f) continue;
                const Vec3 center = st.pos + Vec3{0.0f, 0.55f * SENTRY_HEIGHT, 0.0f};
                float along = 0.0f;
                const float perp = rayToPointDist(start, dir, center, &along);
                if (along < 0.2f || along > wallDist + 0.55f || along > PING_MAX_RANGE) continue;
                const float tol = 0.55f + 0.012f * along;
                if (perp <= tol && perp < bestPerp) {
                    bestPerp = perp;
                    sentryIdx = static_cast<int>(i);
                }
            }
        }

        if (sentryIdx >= 0) {
            const SentryState& st = s_.sentries[static_cast<std::size_t>(sentryIdx)];
            kind = PingKind::Sentry;
            targetIndex = static_cast<int>(st.id);
            detail = static_cast<std::uint8_t>(EnemyType::Technician);
            pos = st.pos + Vec3{0.0f, SENTRY_HEIGHT + 0.25f, 0.0f};
            duration = PING_DURATION_ENEMY;
        } else {
            // Priority 3: Standing red barrel.
            int barrelIdx = -1;
            const float barrelD = rayHitsBarrel(start, dir, std::min(wallDist + 0.55f, PING_MAX_RANGE), &barrelIdx);
            if (barrelD < 0.0f) {
                float bestPerp = 1.0e9f;
                for (std::size_t i = 0; i < s_.barrels.size(); ++i) {
                    const Barrel& b = s_.barrels[i];
                    if (!b.standing) continue;
                    const Vec3 center = b.pos + Vec3{0.0f, 0.5f * BARREL_HEIGHT, 0.0f};
                    float along = 0.0f;
                    const float perp = rayToPointDist(start, dir, center, &along);
                    if (along < 0.2f || along > wallDist + 0.55f || along > PING_MAX_RANGE) continue;
                    const float tol = 0.45f + 0.010f * along;
                    if (perp <= tol && perp < bestPerp) {
                        bestPerp = perp;
                        barrelIdx = static_cast<int>(i);
                    }
                }
            }

            if (barrelIdx >= 0) {
                kind = PingKind::Barrel;
                targetIndex = barrelIdx;
                pos = s_.barrels[static_cast<std::size_t>(barrelIdx)].pos + Vec3{0.0f, BARREL_HEIGHT + 0.12f, 0.0f};
                duration = PING_DURATION_WORLD;
            } else {
                // Priority 4: World crate (Supply, Ammo, or Plate crate).
                int crateIdx = -1;
                float bestCratePerp = 1.0e9f;
                for (std::size_t i = 0; i < s_.worldObjects.size(); ++i) {
                    const WorldObject& obj = s_.worldObjects[i];
                    if (!isPingableCrate(obj.kind)) continue;
                    const Vec3 center = obj.pos + Vec3{0.0f, 0.36f, 0.0f};
                    float along = 0.0f;
                    const float perp = rayToPointDist(start, dir, center, &along);
                    if (along < 0.2f || along > wallDist + 0.60f || along > PING_MAX_RANGE) continue;
                    const float tol = 0.65f + 0.012f * along;
                    if (perp <= tol && perp < bestCratePerp) {
                        bestCratePerp = perp;
                        crateIdx = static_cast<int>(i);
                    }
                }

                if (crateIdx >= 0) {
                    const WorldObject& obj = s_.worldObjects[static_cast<std::size_t>(crateIdx)];
                    kind = PingKind::Crate;
                    detail = static_cast<std::uint8_t>(obj.kind);
                    targetIndex = static_cast<int>(obj.kind);
                    pos = obj.pos + Vec3{0.0f, 0.65f, 0.0f};
                    duration = PING_DURATION_WORLD;
                } else {
                    // Priority 5: LootDrop drop (normal or rare).
                    int lootIdx = -1;
                    float bestLootPerp = 1.0e9f;
                    for (std::size_t i = 0; i < s_.loot.size(); ++i) {
                        const LootDrop& l = s_.loot[i];
                        const Vec3 center = l.pos + Vec3{0.0f, 0.28f, 0.0f};
                        float along = 0.0f;
                        const float perp = rayToPointDist(start, dir, center, &along);
                        if (along < 0.2f || along > wallDist + 0.55f || along > PING_MAX_RANGE) continue;
                        const float tol = 0.55f + 0.012f * along;
                        if (perp <= tol && perp < bestLootPerp) {
                            bestLootPerp = perp;
                            lootIdx = static_cast<int>(i);
                        }
                    }

                    if (lootIdx >= 0) {
                        const LootDrop& l = s_.loot[static_cast<std::size_t>(lootIdx)];
                        kind = PingKind::LootDrop;
                        detail = static_cast<std::uint8_t>(std::clamp(l.kind, 0, 15));
                        if (l.kind == LOOT_RENTAL_WEAPON) {
                            const int wEnc = std::clamp(l.weapon + 1, 0, 63);
                            targetIndex = (l.kind & 0x0F) | (wEnc << 4);
                        } else {
                            targetIndex = l.kind & 0x0F;
                        }
                        pos = l.pos + Vec3{0.0f, 0.45f, 0.0f};
                        duration = PING_DURATION_WORLD;
                    } else if (map_.waves) {
                        // Priority 6: Closed Operation Fortress Sector Gates & Active Unlocked Sector Bases.
                        int gateSecId = -1;
                        bool pingedBase = false;
                        float bestGateScore = 1.0e9f;
                        for (const SectorDef& sec : map_.sectors) {
                            if (sec.id < 0 || sec.id >= FORTRESS_SECTOR_COUNT) continue;
                            const bool unlocked =
                                (s_.fortress.sectorUnlockedMask & static_cast<std::uint8_t>(1u << sec.id)) != 0u;
                            if (!unlocked) {
                                const Vec3 gateCenter = sec.gateBlock.center;
                                float along = 0.0f;
                                const float perp = rayToPointDist(start, dir, gateCenter, &along);
                                const bool rayHitGate =
                                    wall.hit &&
                                    std::fabs(wall.pos.x - gateCenter.x) <= 0.5f * sec.gateBlock.size.x + 0.65f &&
                                    std::fabs(wall.pos.y - gateCenter.y) <= 0.5f * sec.gateBlock.size.y + 0.65f &&
                                    std::fabs(wall.pos.z - gateCenter.z) <= 0.5f * sec.gateBlock.size.z + 0.65f;
                                const float tol = 2.4f + 0.022f * along;
                                if (rayHitGate ||
                                    (along >= 0.25f && along <= wallDist + 2.2f && along <= PING_MAX_RANGE && perp <= tol)) {
                                    const float score = rayHitGate ? (perp * 0.25f) : perp;
                                    if (score < bestGateScore) {
                                        bestGateScore = score;
                                        gateSecId = sec.id;
                                        pingedBase = false;
                                    }
                                }
                            } else if (s_.fortress.baseHp[static_cast<std::size_t>(sec.id)] > 0.0f) {
                                const Vec3 baseCenter = sec.basePos + Vec3{0.0f, 1.2f, 0.0f};
                                float along = 0.0f;
                                const float perp = rayToPointDist(start, dir, baseCenter, &along);
                                const bool rayHitBase =
                                    wall.hit &&
                                    std::hypot(wall.pos.x - sec.basePos.x, wall.pos.z - sec.basePos.z) <= 1.55f &&
                                    std::fabs(wall.pos.y - baseCenter.y) <= 1.65f;
                                const float tol = 1.65f + 0.020f * along;
                                if (rayHitBase ||
                                    (along >= 0.25f && along <= wallDist + 1.8f && along <= PING_MAX_RANGE && perp <= tol)) {
                                    const float score = rayHitBase ? (perp * 0.20f) : perp;
                                    if (score < bestGateScore) {
                                        bestGateScore = score;
                                        gateSecId = sec.id;
                                        pingedBase = true;
                                    }
                                }
                            }
                        }

                        if (gateSecId >= 0) {
                            const SectorDef* secPtr = nullptr;
                            for (const SectorDef& sec : map_.sectors) {
                                if (sec.id == gateSecId) {
                                    secPtr = &sec;
                                    break;
                                }
                            }
                            kind = PingKind::FortressGate;
                            targetIndex = gateSecId;
                            detail = static_cast<std::uint8_t>((gateSecId & 0x0F) | (pingedBase ? 0x80u : 0x00u));
                            pos = secPtr ? (pingedBase ? (secPtr->basePos + Vec3{0.0f, 2.2f, 0.0f})
                                                       : (secPtr->gateBlock.center + Vec3{0.0f, 0.45f, 0.0f}))
                                         : pos;
                            duration = PING_DURATION_WORLD;
                        } else {
                            // Priority 7: Unlocked Operation Fortress Build Pad (built/damaged or empty).
                            int bestPadId = -1;
                            float bestPadScore = 1.0e9f;
                            for (const PadDef& pd : map_.pads) {
                                if (pd.padId >= FORTRESS_PAD_COUNT) continue;
                                if (pd.sectorId >= 0 && pd.sectorId < FORTRESS_SECTOR_COUNT &&
                                    (s_.fortress.sectorUnlockedMask & static_cast<std::uint8_t>(1u << pd.sectorId)) == 0u) {
                                    continue;
                                }
                                const FortressPadState& stPad = s_.fortress.pads[pd.padId];
                                const Vec3 center = pd.pos + Vec3{0.0f, stPad.active() ? 1.05f : 0.35f, 0.0f};
                                float along = 0.0f;
                                const float perp = rayToPointDist(start, dir, center, &along);
                                const bool hitNearPad =
                                    wall.hit &&
                                    std::hypot(wall.pos.x - pd.pos.x, wall.pos.z - pd.pos.z) <= 1.75f &&
                                    std::fabs(wall.pos.y - pd.pos.y) <= (stPad.active() ? 3.2f : 1.1f);
                                const float tol = (stPad.active() ? 1.45f : 1.15f) + 0.018f * along;
                                if (hitNearPad || (along >= 0.25f && along <= wallDist + 1.6f && along <= PING_MAX_RANGE && perp <= tol)) {
                                    // Slightly favor damaged/active structures when aiming between overlapping pads.
                                    const bool damaged = stPad.active() && stPad.hpMax > 0.1f && stPad.hp < stPad.hpMax * 0.99f;
                                    const float score = perp * (damaged ? 0.65f : (stPad.active() ? 0.85f : 1.0f));
                                    if (score < bestPadScore) {
                                        bestPadScore = score;
                                        bestPadId = static_cast<int>(pd.padId);
                                    }
                                }
                            }
                            if (bestPadId >= 0) {
                                const PadDef* pdPtr = nullptr;
                                for (const PadDef& pd : map_.pads) {
                                    if (static_cast<int>(pd.padId) == bestPadId) {
                                        pdPtr = &pd;
                                        break;
                                    }
                                }
                                const FortressPadState& stPad = s_.fortress.pads[static_cast<std::size_t>(bestPadId)];
                                kind = PingKind::FortressPad;
                                targetIndex = bestPadId;
                                detail = static_cast<std::uint8_t>(stPad.kind);
                                pos = pdPtr ? (pdPtr->pos + Vec3{0.0f, stPad.active() ? 1.85f : 0.75f, 0.0f}) : pos;
                                duration = PING_DURATION_WORLD;
                            }
                        }
                    }
                }
            }
        }
    }

    const std::int8_t playerId =
        static_cast<std::int8_t>(coopActive_ ? std::clamp(activePlayer_, 0, MAX_COOP_PLAYERS - 1) : 0);

    // Replace previous ping of the same player (max 1 ping per player).
    std::erase_if(s_.pings, [playerId](const WorldPing& p) { return p.player == playerId; });
    while (s_.pings.size() >= MAX_ACTIVE_PINGS) {
        s_.pings.erase(s_.pings.begin());
    }

    WorldPing ping;
    ping.kind = kind;
    ping.player = playerId;
    ping.pos = pos;
    ping.targetIndex = targetIndex;
    ping.age = 0.0f;
    ping.duration = duration;
    ping.detail = detail;
    s_.pings.push_back(ping);

    p_.pingCooldown = PING_COOLDOWN;

    emit(EventKind::Ping, pos);
    events_.back().value = static_cast<int>(kind);
    events_.back().weapon = detail;
    events_.back().player = playerId;
}

void Game::movePings() {
    for (WorldPing& p : s_.pings) {
        p.age += DT;
        if (p.kind == PingKind::Enemy) {
            if (p.targetIndex < 0 || p.targetIndex >= static_cast<int>(s_.soldiers.size()) ||
                !s_.soldiers[static_cast<std::size_t>(p.targetIndex)].alive) {
                p.age = p.duration + 1.0f;
            } else {
                const SoldierState& g = s_.soldiers[static_cast<std::size_t>(p.targetIndex)];
                p.pos = enemyPingPos(g);
                p.detail = static_cast<std::uint8_t>(g.type);
            }
        } else if (p.kind == PingKind::Sentry) {
            const auto it = std::find_if(s_.sentries.begin(), s_.sentries.end(), [&](const SentryState& st) {
                return static_cast<int>(st.id) == p.targetIndex && st.health > 0.0f;
            });
            if (it == s_.sentries.end()) {
                p.age = p.duration + 1.0f;
            } else {
                p.pos = it->pos + Vec3{0.0f, SENTRY_HEIGHT + 0.25f, 0.0f};
            }
        } else if (p.kind == PingKind::Barrel) {
            if (p.targetIndex >= 0 && p.targetIndex < static_cast<int>(s_.barrels.size()) &&
                !s_.barrels[static_cast<std::size_t>(p.targetIndex)].standing) {
                p.age = p.duration + 1.0f;
            }
        } else if (p.kind == PingKind::FortressGate) {
            if (p.targetIndex >= 0 && p.targetIndex < FORTRESS_SECTOR_COUNT) {
                const bool unlocked =
                    (s_.fortress.sectorUnlockedMask & static_cast<std::uint8_t>(1u << p.targetIndex)) != 0u;
                const bool isBasePing = (p.detail & 0x80u) != 0u;
                if (isBasePing) {
                    if (!unlocked || s_.fortress.baseHp[static_cast<std::size_t>(p.targetIndex)] <= 0.0f) {
                        p.age = p.duration + 1.0f;
                    }
                } else if (unlocked) {
                    p.age = p.duration + 1.0f;
                }
            }
        } else if (p.kind == PingKind::FortressPad) {
            if (p.targetIndex >= 0 && p.targetIndex < FORTRESS_PAD_COUNT) {
                p.detail = static_cast<std::uint8_t>(s_.fortress.pads[static_cast<std::size_t>(p.targetIndex)].kind);
            }
        }
    }
    std::erase_if(s_.pings, [](const WorldPing& p) { return p.age >= p.duration; });
}

void Game::activateDownedPistol() {
    if (p_.weaponBeforeDown >= DOWNED_WEAPON_MARKER) return;

    // Cancel ongoing weapon switch and save active state.
    p_.switchTarget = -1;
    p_.switchTime = 0.0f;
    p_.switchDuration = 0.0f;
    p_.switchSwapped = false;
    s_.player.swapRatio = 0.0f;
    syncWeaponState();

    const int n = std::clamp(s_.weaponCount, 2, MAX_WEAPON_SLOTS);
    const int prev = std::clamp(s_.activeWeapon, 0, n - 1);
    p_.weaponBeforeDown = DOWNED_WEAPON_MARKER + prev;

    if (isPistol(weapons_[1].weaponClass) && !weapons_[1].akimbo) {
        p_.downedBackupPistolActive = false;
        p_.downedAkimboDisabled = false;
        if (s_.activeWeapon != 1) {
            swapWeapon(1);
        } else {
            weapon_ = weapons_[1];
            s_.weapon.reloading = false;
            s_.weapon.reloadRatio = 0.0f;
            s_.weapon.akimboReloadMask = 0;
            s_.weapon.underbarrelActive = false;
            syncWeaponState();
        }
    } else if (isPistol(weapons_[1].weaponClass) && weapons_[1].akimbo) {
        // Co-op Last-Stand: disable Akimbo while downed and drop to a normal single pistol.
        const WeaponClass wc = weapons_[1].weaponClass;
        p_.savedSecondaryWeapon = weapons_[1];
        p_.savedSecondaryState = (s_.activeWeapon == 1) ? s_.weapon : s_.weaponSlots[1];
        p_.downedBackupPistolActive = false;
        p_.downedSingleBuild = stripAkimboFromBuild(buildAtSlot(1), *values_, wc);
        p_.downedAkimboDisabled = true;

        WeaponValues singleW = computeWeapon(*values_, p_.downedSingleBuild, wc);
        singleW.reloadTime *= perk_.reloadFactor;
        singleW.reloadEmpty *= perk_.reloadFactor;
        singleW.sprintToFire *= perk_.sprintToFireFactor;
        singleW.akimbo = false;
        weapons_[1] = singleW;

        WeaponState ds = p_.savedSecondaryState;
        const int maxSingleAmmo = singleW.magazine + (singleW.openBolt ? 0 : 1);
        ds.akimbo = false;
        ds.magazine = singleW.magazine;
        ds.ammo = (ds.ammo > 0) ? std::min(ds.ammo, maxSingleAmmo) : std::min(ds.ammoLeft, maxSingleAmmo);
        ds.ammoLeft = 0;
        ds.muzzleFlashLeft = 0.0f;
        ds.akimboReloadMask = 0;
        ds.reloading = false;
        ds.reloadRatio = 0.0f;
        ds.underbarrelActive = false;
        ds.fireMode = singleW.defaultFireMode();
        ds.muzzleFlashStrength = singleW.muzzleFlashFactor;
        ds.shotNumber = s_.weapon.shotNumber;
        s_.weaponSlots[1] = ds;

        if (s_.activeWeapon == 1) {
            weapon_ = weapons_[1];
            s_.weapon = ds;
            p_.shotTimer = p_.shotTimerLeft = p_.reloadRem = 0.0f;
            p_.shotInBurst = p_.shotInBurstLeft = 0;
            p_.shotQueued = p_.shotQueuedLeft = 0;
            p_.fireIdle = p_.fireIdleLeft = p_.fireIdleRight = 10.0f;
            p_.reloadWithChambered = p_.reloadWithChamberedLeft = false;
            p_.underbarrelTimer = 0.0f;
            p_.shellsLoaded = 0;
            p_.pumpTimer = -1.0f;
            syncWeaponState();
        } else {
            swapWeapon(1);
        }
    } else {
        // Save special weapon (M32 GL / Crossbow / RPG-7) in slot 1 and equip standard Glock with 1+2 mags.
        p_.savedSecondaryWeapon = weapons_[1];
        p_.savedSecondaryState = (s_.activeWeapon == 1) ? s_.weapon : s_.weaponSlots[1];
        p_.downedBackupPistolActive = true;
        p_.downedAkimboDisabled = false;
        p_.downedSingleBuild = Build{};

        WeaponValues glock = computeWeapon(*values_, Build{}, WeaponClass::Pistol);
        glock.reloadTime *= perk_.reloadFactor;
        glock.reloadEmpty *= perk_.reloadFactor;
        glock.sprintToFire *= perk_.sprintToFireFactor;
        weapons_[1] = glock;

        WeaponState gs;
        gs.weaponClass = static_cast<int>(WeaponClass::Pistol);
        gs.magazine = gs.ammo = glock.magazine;
        gs.fireMode = glock.defaultFireMode();
        gs.muzzleFlashStrength = glock.muzzleFlashFactor;
        gs.reserve = gs.reserveMax = map_.waves ? glock.magazine * 2 : -1;
        gs.underbarrelReserve = gs.underbarrelReserveMax = map_.waves ? 0 : -1;
        gs.shotNumber = s_.weapon.shotNumber;
        s_.weaponSlots[1] = gs;

        if (s_.activeWeapon == 1) {
            weapon_ = weapons_[1];
            s_.weapon = gs;
            p_.shotTimer = p_.reloadRem = 0.0f;
            p_.shotInBurst = 0;
            p_.shotQueued = 0;
            p_.underbarrelTimer = 0.0f;
            p_.shellsLoaded = 0;
            p_.pumpTimer = -1.0f;
            syncWeaponState();
        } else {
            swapWeapon(1);
        }
    }

    s_.player.adsRatio = 0.0f;
    s_.player.sprintRatio = 0.0f;
    s_.player.plateRatio = 0.0f;
    s_.player.grenadeInHand = 0;
    s_.player.grenadeCook = 0.0f;
    s_.player.holdingBreath = false;
    p_.knifeTime = -1.0f;
    s_.player.knifeRatio = 0.0f;
    s_.player.knifeEquipped = false;
    s_.player.knifeStabKind = 0;
    p_.knifeTarget = -1;
    p_.knifeHit = false;
    p_.lungeVel = {};
    s_.player.stimRatio = 0.0f;
    s_.player.stimRemaining = 0.0f;
    s_.player.inspect = 0.0f;
    s_.player.inspectReturn = 0.0f;
    p_.equipmentCooldown = 0.0f;
    emit(EventKind::WeaponDraw, eye());
}

void Game::endDownedPistol() {
    if (p_.weaponBeforeDown < DOWNED_WEAPON_MARKER) return;

    const int n = std::clamp(s_.weaponCount, 2, MAX_WEAPON_SLOTS);
    const int targetSlot = std::clamp(p_.weaponBeforeDown - DOWNED_WEAPON_MARKER, 0, n - 1);
    p_.weaponBeforeDown = 0;

    p_.switchTarget = -1;
    p_.switchTime = 0.0f;
    p_.switchDuration = 0.0f;
    p_.switchSwapped = false;
    s_.player.swapRatio = 0.0f;
    s_.weapon.reloading = false;
    s_.weapon.reloadRatio = 0.0f;

    if (p_.downedBackupPistolActive || p_.downedAkimboDisabled) {
        const int shotsSoFar = s_.weapon.shotNumber;
        const int shotsLeftSoFar = s_.weapon.shotNumberLeft;
        const int remainingReserve = s_.weapon.reserve;
        const bool wasAkimboDisabled = p_.downedAkimboDisabled;
        weapons_[1] = p_.savedSecondaryWeapon;
        s_.weaponSlots[1] = p_.savedSecondaryState;
        s_.weaponSlots[1].shotNumber = shotsSoFar;
        s_.weaponSlots[1].shotNumberLeft = shotsLeftSoFar;
        if (wasAkimboDisabled && s_.weaponSlots[1].reserve >= 0 && remainingReserve >= 0) {
            s_.weaponSlots[1].reserve = std::min(s_.weaponSlots[1].reserve, remainingReserve);
        }
        p_.downedBackupPistolActive = false;
        p_.downedAkimboDisabled = false;
        p_.downedSingleBuild = Build{};
        if (s_.activeWeapon == 1) {
            weapon_ = weapons_[1];
            s_.weapon = s_.weaponSlots[1];
        }
    }

    if (s_.activeWeapon != targetSlot) {
        swapWeapon(targetSlot);
    } else {
        weapon_ = weapons_[static_cast<std::size_t>(targetSlot)];
        s_.weapon = s_.weaponSlots[static_cast<std::size_t>(targetSlot)];
        syncWeaponState();
    }

    p_.shotTimer = p_.shotTimerLeft = p_.reloadRem = 0.0f;
    p_.shotInBurst = p_.shotInBurstLeft = 0;
    p_.shotQueued = p_.shotQueuedLeft = 0;
    p_.fireIdle = p_.fireIdleLeft = p_.fireIdleRight = 10.0f;
    p_.reloadWithChambered = p_.reloadWithChamberedLeft = false;
    p_.knifeTime = -1.0f;
    s_.player.knifeRatio = 0.0f;
    s_.player.knifeEquipped = false;
    s_.player.knifeStabKind = 0;
    p_.knifeTarget = -1;
    p_.knifeHit = false;
    p_.lungeVel = {};
    s_.player.adsRatio = 0.0f;
}

bool Game::isDownedActionable() const {
    const PlayerState& s = s_.player;
    return !s.dead && s.downed && !s.bledOut && s.reviveProgress <= 0.0f &&
           isPistol(weapon_.weaponClass) && p_.switchTarget < 0;
}

} // namespace milly
