// Automated Sentry Turret (player sentry, 7 kills) and Hunter Drone Swarm (3 kamikaze drones, 8 kills) killstreaks.
#include "core/game.h"

#include "core/figures.h"
#include "core/game_helpers.h"
#include "core/net_bytes.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

namespace milly {

using namespace net_bytes;
using namespace game_helpers;

namespace {

constexpr Vec3 UP{0.0f, 1.0f, 0.0f};

// Same generous tolerances on head, chest, and arms as in game.cpp.
Mat4 ksHitBox(const FigurePart& part) {
    switch (part.kind) {
    case BodyPartKind::Head:
        return part.world * translation({0.0f, -0.06f, 0.0f}) * scaling({1.12f, 1.18f, 1.12f});
    case BodyPartKind::Chest:
        return part.world * scaling({1.12f, 1.08f, 1.12f});
    case BodyPartKind::UpperArmLeft:
    case BodyPartKind::LowerArmLeft:
    case BodyPartKind::UpperArmRight:
    case BodyPartKind::LowerArmRight:
        return part.world * scaling({1.14f, 1.06f, 1.14f});
    default:
        return part.world;
    }
}

Vec3 enemyChest(const SoldierState& g) {
    const float scale = g.type == EnemyType::CommanderVex ? std::max(1.0f, g.figure.bulk) : 1.0f;
    return g.figure.pos + Vec3{0.0f, (1.15f - 0.45f * std::clamp(g.figure.crouch, 0.0f, 1.0f)) * scale, 0.0f};
}

Vec3 lateral(Vec3 dir) {
    Vec3 s = cross(dir, UP);
    if (length(s) < 1.0e-4f) s = Vec3{1.0f, 0.0f, 0.0f};
    return normalized(s);
}

} // namespace

struct KsTurretLogic {
    static PlayerState* playerOf(Game& g, int slot) {
        if (!g.coopActive_) return slot == 0 ? &g.s_.player : nullptr;
        if (slot < 0 || slot >= MAX_COOP_PLAYERS) return nullptr;
        Game::PlayerSlot& sl = g.slots_[static_cast<std::size_t>(slot)];
        return sl.occupied ? &sl.player : nullptr;
    }

    static int ownSlot(const Game& g) { return g.coopActive_ ? g.activePlayer_ : 0; }

    static bool clear(const Game& g, Vec3 a, Vec3 b, bool withRailings = false) {
        const Vec3 d = b - a;
        const float l = length(d);
        if (l < 0.01f) return true;
        const RayHit t = g.physics_.raycast(a, d * (1.0f / l), l, withRailings);
        return !t.hit || t.distance >= l - 0.05f;
    }

    static bool clearWide(const Game& g, Vec3 a, Vec3 b, float r) {
        if (!clear(g, a, b, true)) return false;
        const Vec3 d = b - a;
        if (length(d) < 0.05f) return true;
        const Vec3 dir = normalized(d);
        const Vec3 side = lateral(dir);
        const Vec3 up = normalized(cross(side, dir));
        return clear(g, a + side * r, b + side * r, true) && clear(g, a - side * r, b - side * r, true) &&
               clear(g, a + up * r, b + up * r, true) && clear(g, a - up * r, b - up * r, true);
    }

    static KsSentryInternal& sentryInternal(Game& g, std::uint16_t id) {
        for (KsSentryInternal& si : g.ksTurretWorld_.sentries) {
            if (si.id == id) return si;
        }
        g.ksTurretWorld_.sentries.push_back({});
        g.ksTurretWorld_.sentries.back().id = id;
        return g.ksTurretWorld_.sentries.back();
    }
    static KsDroneInternal& droneInternal(Game& g, std::uint16_t id) {
        for (KsDroneInternal& di : g.ksTurretWorld_.drones) {
            if (di.id == id) return di;
        }
        g.ksTurretWorld_.drones.push_back({});
        g.ksTurretWorld_.drones.back().id = id;
        return g.ksTurretWorld_.drones.back();
    }
    static void forgetSentry(Game& g, std::uint16_t id) {
        std::erase_if(g.ksTurretWorld_.sentries, [id](const KsSentryInternal& si) { return si.id == id; });
    }
    static void forgetDrone(Game& g, std::uint16_t id) {
        std::erase_if(g.ksTurretWorld_.drones, [id](const KsDroneInternal& di) { return di.id == id; });
    }
    static std::uint16_t nextId(Game& g) {
        std::uint16_t id = g.ksTurretWorld_.nextId++;
        if (g.ksTurretWorld_.nextId == 0) g.ksTurretWorld_.nextId = 1;
        return id == 0 ? nextId(g) : id;
    }

    static void emitFor(Game& g, EventKind kind, Vec3 pos, std::int8_t slot, float strength = 1.0f, int value = 0) {
        g.emit(kind, pos, strength);
        g.events_.back().player = slot;
        g.events_.back().value = value;
    }

    static void setHint(Game& g, std::uint8_t hint) {
        g.s_.player.ksTurret.hint = hint;
        g.p_.ksTurret.hintRem = 2.2f;
    }

    static bool hasOwnSentry(const Game& g, int slot) {
        for (const PlayerSentry& se : g.s_.fieldKs.turret.sentries) {
            if (se.owner == slot) return true;
        }
        return false;
    }

    // Clear placement spot in front of the player (base on ground) or nullopt.
    static std::optional<Vec3> sentrySpot(const Game& g, const PlayerState& sp) {
        const PlayerSentryValues& se = g.values_->killstreaks.sentry;
        const Vec3 fwd{std::sin(sp.yaw), 0.0f, std::cos(sp.yaw)};
        const Vec3 right{-fwd.z, 0.0f, fwd.x};
        const float a = se.placeDistance;
        const std::array<Vec3, 5> attempts = {fwd * a, fwd * (0.75f * a), fwd * (0.8f * a) + right * 0.7f,
                                              fwd * (0.8f * a) - right * 0.7f, fwd * (1.25f * a)};
        const Vec3 chest = sp.pos + Vec3{0.0f, std::clamp(sp.eyeHeight * 0.75f, 0.6f, 1.25f), 0.0f};
        for (const Vec3& v : attempts) {
            const Vec3 p = sp.pos + v;
            const RayHit ground =
                g.physics_.raycast(Vec3{p.x, sp.pos.y + 1.1f, p.z}, Vec3{0.0f, -1.0f, 0.0f}, 2.0f, true);
            if (!ground.hit || ground.normal.y < 0.8f) continue;
            const Vec3 foot = ground.pos;
            if (std::fabs(foot.y - sp.pos.y) > 0.7f) continue;
            const Vec3 head = foot + Vec3{0.0f, SENTRY_MUZZLE_HEIGHT, 0.0f};
            if (!clear(g, chest, head, true)) continue;
            const Vec3 inside = foot + Vec3{0.0f, 0.08f, 0.0f};
            if (!clear(g, inside, foot + Vec3{0.0f, SENTRY_HEIGHT + 0.1f, 0.0f}, true)) continue;
            bool fits = true;
            for (int k = 0; k < 4 && fits; ++k) {
                const float w = static_cast<float>(k) * 0.5f * PI + 0.25f * PI;
                const Vec3 r{std::sin(w) * SENTRY_RADIUS, 0.0f, std::cos(w) * SENTRY_RADIUS};
                for (float h : {0.3f, 0.75f}) {
                    const Vec3 m = foot + Vec3{0.0f, h, 0.0f};
                    if (!clear(g, m, m + r, true)) {
                        fits = false;
                        break;
                    }
                }
            }
            if (!fits) continue;
            for (const PlayerSentry& other : g.s_.fieldKs.turret.sentries) {
                if (horizontalDistance(other.pos, foot) < 1.1f && std::fabs(other.pos.y - foot.y) < 1.0f) fits = false;
            }
            for (const SentryState& other : g.s_.sentries) {
                if (horizontalDistance(other.pos, foot) < 1.1f && std::fabs(other.pos.y - foot.y) < 1.0f) fits = false;
            }
            if (fits) return foot;
        }
        return std::nullopt;
    }

    static bool placeSentry(Game& g) {
        PlayerState& sp = g.s_.player;
        const int slot = ownSlot(g);
        if (hasOwnSentry(g, slot)) {
            setHint(g, KS_TURRET_HINT_ALREADY_PLACED);
            return false;
        }
        if (g.s_.fieldKs.turret.sentries.size() >= MAX_PLAYER_SENTRIES) {
            setHint(g, KS_TURRET_HINT_NO_SPACE);
            return false;
        }
        const std::optional<Vec3> foot = sentrySpot(g, sp);
        if (!foot) {
            setHint(g, KS_TURRET_HINT_NO_SPACE);
            return false;
        }
        const PlayerSentryValues& w = g.values_->killstreaks.sentry;
        PlayerSentry se;
        se.id = nextId(g);
        se.owner = static_cast<std::int8_t>(slot);
        se.pos = *foot;
        se.yaw = sp.yaw;
        se.pitch = 0.0f;
        se.health = se.healthMax = w.hp;
        se.ammo = w.ammo;
        se.remaining = w.duration;
        se.deployFraction = 0.0f;
        g.s_.fieldKs.turret.sentries.push_back(se);
        sentryInternal(g, se.id) = KsSentryInternal{se.id, 0.0f, 0.0f};
        sp.ksTurret.hint = KS_TURRET_HINT_NONE;
        sp.ksTurret.sentryPreview = false;
        sp.ksTurret.previewClear = false;
        g.p_.ksTurret.hintRem = 0.0f;
        emitFor(g, EventKind::PlayerSentryDeploy, se.pos, se.owner);
        return true;
    }

    static constexpr std::array<InputButton, KILLSTREAK_SLOTS> STREAK_KEYS = {
        BTN_STREAK_1,
        BTN_STREAK_2,
        BTN_STREAK_3,
    };

    static int sentrySlotIndex(const Game& g) {
        for (int p = 0; p < KILLSTREAK_SLOTS; ++p) {
            if (g.loadout_.killstreaks[static_cast<std::size_t>(p)] == KillstreakKind::PlayerSentry &&
                (g.s_.player.streakReadyMask & static_cast<std::uint8_t>(1u << p)) != 0u) {
                return p;
            }
        }
        return -1;
    }

    static bool busy(const Game& g, bool client) {
        const PlayerState& sp = g.s_.player;
        const bool knife = client ? sp.knifeRatio > 0.0f : g.p_.knifeTime >= 0.0f;
        return sp.dead || sp.downed || sp.bledOut || sp.empRemaining > 0.0f || sp.mantling || knife ||
               sp.grenadeInHand != 0 || sp.plateRatio > 0.0f || sp.stimRatio > 0.0f || sp.revivingRatio > 0.0f ||
               sp.ksJuggernaut.suitActive;
    }

    static void endPlacement(Game& g, float cooldown) {
        g.s_.player.ksTurret.sentryPreview = false;
        g.s_.player.ksTurret.previewClear = false;
        if (cooldown > 0.0f) g.p_.equipmentCooldown = std::max(g.p_.equipmentCooldown, cooldown);
    }

    static bool startPlacement(Game& g) {
        PlayerState& sp = g.s_.player;
        const int slot = ownSlot(g);
        if (hasOwnSentry(g, slot)) {
            setHint(g, KS_TURRET_HINT_ALREADY_PLACED);
            return false;
        }
        if (g.s_.fieldKs.turret.sentries.size() >= MAX_PLAYER_SENTRIES) {
            setHint(g, KS_TURRET_HINT_NO_SPACE);
            return false;
        }
        if (busy(g, false)) return false;
        sp.ksTurret.sentryPreview = true;
        sp.ksTurret.previewClear = sentrySpot(g, sp).has_value();
        sp.ksTurret.hint = KS_TURRET_HINT_NONE;
        g.p_.ksTurret.hintRem = 0.0f;
        g.p_.ksTurret.prevFieldCharge = sp.fieldCharge;
        sp.adsRatio = 0.0f;
        g.s_.weapon.reloading = false;
        g.s_.weapon.reloadRatio = 0.0f;
        g.p_.reloadRem = 0.0f;
        g.p_.switchTarget = -1;
        sp.swapRatio = 0.0f;
        g.p_.equipmentCooldown = std::max(g.p_.equipmentCooldown, 2.0f * DT);
        return false; // slot is consumed on [LMB] confirmation
    }

    static bool handlePlacement(Game& g, const Input& e) {
        PlayerState& sp = g.s_.player;
        if (!sp.ksTurret.sentryPreview) return false;
        const int slot = sentrySlotIndex(g);
        if (slot < 0 || busy(g, false) || hasOwnSentry(g, ownSlot(g))) {
            endPlacement(g, 0.0f);
            return true;
        }
        const std::uint32_t prev = g.p_.prevButtons;
        if (newlyPressed(e.buttons, prev, BTN_FIELD_UPGRADE) &&
            (sp.fieldCharge >= 0.999f || g.p_.ksTurret.prevFieldCharge - sp.fieldCharge > 0.5f)) {
            endPlacement(g, 0.0f);
            return false;
        }
        for (int q = 0; q < KILLSTREAK_SLOTS; ++q) {
            if (q == slot) continue;
            if ((sp.streakReadyMask & static_cast<std::uint8_t>(1u << q)) != 0u &&
                newlyPressed(e.buttons, prev, STREAK_KEYS[static_cast<std::size_t>(q)])) {
                endPlacement(g, 0.0f);
                return false;
            }
        }
        sp.ksTurret.previewClear = sentrySpot(g, sp).has_value();
        g.p_.equipmentCooldown = std::max(g.p_.equipmentCooldown, 2.0f * DT);
        g.p_.ksTurret.prevFieldCharge = sp.fieldCharge;

        const bool cancel = newlyPressed(e.buttons, prev, BTN_AIM) ||
                            newlyPressed(e.buttons, prev, STREAK_KEYS[static_cast<std::size_t>(slot)]) ||
                            newlyPressed(e.buttons, prev, BTN_WEAPON_1) ||
                            newlyPressed(e.buttons, prev, BTN_WEAPON_2) ||
                            newlyPressed(e.buttons, prev, BTN_WEAPON_3) ||
                            newlyPressed(e.buttons, prev, BTN_WEAPON_SWAP) ||
                            newlyPressed(e.buttons, prev, BTN_EQUIP_KNIFE);
        if (cancel) {
            endPlacement(g, 0.18f);
            g.emit(EventKind::WeaponDraw, g.eye());
            return true;
        }
        if (newlyPressed(e.buttons, prev, BTN_FIRE)) {
            if (placeSentry(g)) {
                sp.streakReadyMask = static_cast<std::uint8_t>(sp.streakReadyMask & ~(1u << slot));
                endPlacement(g, 0.25f);
            } else {
                g.emit(EventKind::DryFire, g.eye());
            }
        }
        return true;
    }

    static void clientPrediction(Game& g, const Input& e) {
        PlayerState& sp = g.s_.player;
        if (sp.ksTurret.sentryPreview) {
            const int slot = sentrySlotIndex(g);
            if (slot < 0 || busy(g, true) || sp.mortarAiming || sp.ksAirstrike.napalmAiming) {
                endPlacement(g, 0.0f);
                return;
            }
            const std::uint32_t prev = g.p_.prevButtons;
            if (newlyPressed(e.buttons, prev, BTN_FIELD_UPGRADE) && sp.fieldCharge >= 0.999f) {
                endPlacement(g, 0.0f);
                return;
            }
            for (int q = 0; q < KILLSTREAK_SLOTS; ++q) {
                if (q != slot && (sp.streakReadyMask & static_cast<std::uint8_t>(1u << q)) != 0u &&
                    newlyPressed(e.buttons, prev, STREAK_KEYS[static_cast<std::size_t>(q)])) {
                    endPlacement(g, 0.0f);
                    return;
                }
            }
            sp.ksTurret.previewClear = sentrySpot(g, sp).has_value();
            g.p_.equipmentCooldown = std::max(g.p_.equipmentCooldown, 2.0f * DT);
            const bool cancel = newlyPressed(e.buttons, prev, BTN_AIM) ||
                                newlyPressed(e.buttons, prev, STREAK_KEYS[static_cast<std::size_t>(slot)]) ||
                                newlyPressed(e.buttons, prev, BTN_WEAPON_1) ||
                                newlyPressed(e.buttons, prev, BTN_WEAPON_2) ||
                                newlyPressed(e.buttons, prev, BTN_WEAPON_3) ||
                                newlyPressed(e.buttons, prev, BTN_WEAPON_SWAP) ||
                                newlyPressed(e.buttons, prev, BTN_EQUIP_KNIFE);
            if (cancel) {
                endPlacement(g, 0.18f);
                return;
            }
            if (newlyPressed(e.buttons, prev, BTN_FIRE)) {
                if (sp.ksTurret.previewClear) {
                    endPlacement(g, 0.25f);
                } else {
                    g.emit(EventKind::DryFire, g.eye());
                }
            }
            return;
        }
        if (sp.mortarAiming || sp.ksAirstrike.napalmAiming || busy(g, true)) return;
        const int slot = sentrySlotIndex(g);
        if (slot < 0) return;
        if (!newlyPressed(e.buttons, g.p_.prevButtons, STREAK_KEYS[static_cast<std::size_t>(slot)])) return;
        if (g.s_.fieldKs.turret.sentries.size() >= MAX_PLAYER_SENTRIES) return;
        sp.ksTurret.sentryPreview = true;
        sp.ksTurret.previewClear = sentrySpot(g, sp).has_value();
        sp.adsRatio = 0.0f;
        g.s_.weapon.reloading = false;
        g.s_.weapon.reloadRatio = 0.0f;
        g.p_.reloadRem = 0.0f;
        g.p_.switchTarget = -1;
        sp.swapRatio = 0.0f;
        g.p_.equipmentCooldown = std::max(g.p_.equipmentCooldown, 2.0f * DT);
    }

    static bool launchDrones(Game& g) {
        const HunterDroneValues& w = g.values_->killstreaks.drones;
        KsTurretWorldInternal& wi = g.ksTurretWorld_;
        const std::size_t used = g.s_.fieldKs.turret.drones.size() + wi.launches.size();
        const int free = static_cast<int>(MAX_HUNTER_DRONES) - static_cast<int>(used);
        const int want = std::clamp(w.count, 1, 3);
        if (free < want) {
            setHint(g, KS_TURRET_HINT_AIRSPACE_FULL);
            return false;
        }
        for (int i = 0; i < want; ++i) {
            KsDroneLaunch st;
            st.owner = static_cast<std::int8_t>(ownSlot(g));
            st.timer = static_cast<float>(i) * w.launchInterval;
            st.index = i;
            wi.launches.push_back(st);
        }
        g.s_.player.ksTurret.hint = KS_TURRET_HINT_NONE;
        g.p_.ksTurret.hintRem = 0.0f;
        return true;
    }

    static void tick(Game& g) {
        maintainPlayerDisplays(g);
        KsTurretWorld& world = g.s_.fieldKs.turret;
        KsTurretWorldInternal& wi = g.ksTurretWorld_;
        if (world.sentries.empty() && world.drones.empty() && wi.launches.empty()) {
            wi.sentries.clear();
            wi.drones.clear();
            return;
        }
        std::erase_if(world.sentries, [&](const PlayerSentry& se) {
            if (playerOf(g, se.owner)) return false;
            forgetSentry(g, se.id);
            return true;
        });
        std::erase_if(world.drones, [&](const HunterDrone& d) {
            if (playerOf(g, d.owner)) return false;
            forgetDrone(g, d.id);
            return true;
        });
        std::erase_if(wi.launches, [&](const KsDroneLaunch& st) { return playerOf(g, st.owner) == nullptr; });

        launchWaitingDrones(g);
        for (std::size_t i = 0; i < world.sentries.size();) {
            if (moveSentry(g, i)) {
                ++i;
            } else {
                forgetSentry(g, world.sentries[i].id);
                world.sentries.erase(world.sentries.begin() + static_cast<std::ptrdiff_t>(i));
            }
        }
        for (std::size_t i = 0; i < world.drones.size();) {
            if (moveDrone(g, i)) {
                ++i;
            } else {
                forgetDrone(g, world.drones[i].id);
                world.drones.erase(world.drones.begin() + static_cast<std::ptrdiff_t>(i));
            }
        }
    }

    static void maintainPlayerDisplays(Game& g) {
        auto maintain = [&](PlayerState& sp, KsTurretPlayerInternal& in, const Loadout& lo, int slot) {
            if (in.hintRem > 0.0f) {
                in.hintRem -= DT;
                if (in.hintRem <= 0.0f) {
                    in.hintRem = 0.0f;
                    sp.ksTurret.hint = KS_TURRET_HINT_NONE;
                }
            }
            if (sp.ksTurret.sentryPreview) {
                bool ready = false;
                for (int k = 0; k < KILLSTREAK_SLOTS; ++k) {
                    if (lo.killstreaks[static_cast<std::size_t>(k)] == KillstreakKind::PlayerSentry &&
                        (sp.streakReadyMask & (1u << k)) != 0u) {
                        ready = true;
                    }
                }
                const bool valid = ready && !sp.dead && !sp.downed && !sp.bledOut && sp.empRemaining <= 0.0f &&
                                   !sp.ksJuggernaut.suitActive && !hasOwnSentry(g, slot);
                if (!valid) {
                    sp.ksTurret.sentryPreview = false;
                    sp.ksTurret.previewClear = false;
                } else {
                    sp.ksTurret.previewClear = sentrySpot(g, sp).has_value();
                }
            } else {
                sp.ksTurret.previewClear = false;
            }
        };
        if (!g.coopActive_) {
            maintain(g.s_.player, g.p_.ksTurret, g.loadout_, 0);
            return;
        }
        for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
            Game::PlayerSlot& sl = g.slots_[static_cast<std::size_t>(p)];
            if (!sl.occupied) continue;
            maintain(sl.player, sl.internal.ksTurret, sl.loadout, p);
        }
    }

    static void launchWaitingDrones(Game& g) {
        KsTurretWorldInternal& wi = g.ksTurretWorld_;
        KsTurretWorld& world = g.s_.fieldKs.turret;
        for (std::size_t i = 0; i < wi.launches.size();) {
            KsDroneLaunch& st = wi.launches[i];
            st.timer -= DT;
            if (st.timer > 0.0f) {
                ++i;
                continue;
            }
            const KsDroneLaunch start = st;
            wi.launches.erase(wi.launches.begin() + static_cast<std::ptrdiff_t>(i));
            const PlayerState* sp = playerOf(g, start.owner);
            if (!sp || world.drones.size() >= MAX_HUNTER_DRONES) continue;
            const Vec3 fwd{std::sin(sp->yaw), 0.0f, std::cos(sp->yaw)};
            const Vec3 right{-fwd.z, 0.0f, fwd.x};
            const float side = start.index == 0 ? 0.0f : (start.index == 1 ? 0.45f : -0.45f);
            const Vec3 shoulder = sp->pos + Vec3{0.0f, std::max(sp->eyeHeight - 0.2f, 0.7f), 0.0f};
            Vec3 pos = shoulder + right * side;
            if (!clear(g, shoulder, pos, true)) pos = shoulder;
            HunterDrone d;
            d.id = nextId(g);
            d.owner = start.owner;
            d.pos = pos;
            d.vel = UP * 2.2f + fwd * 2.5f + right * (side * 3.0f);
            d.phase = HUNTER_PHASE_LAUNCH;
            world.drones.push_back(d);
            KsDroneInternal& di = droneInternal(g, d.id);
            di = KsDroneInternal{};
            di.id = d.id;
            di.lastPos = pos;
            di.humTimer = 0.1f * static_cast<float>(start.index);
            emitFor(g, EventKind::HunterDroneLaunch, pos, start.owner);
        }
    }

    static bool moveSentry(Game& g, std::size_t i) {
        PlayerSentry& se = g.s_.fieldKs.turret.sentries[i];
        KsSentryInternal& si = sentryInternal(g, se.id);
        const PlayerSentryValues& w = g.values_->killstreaks.sentry;
        se.muzzleFlash = std::max(se.muzzleFlash - DT / 0.06f, 0.0f);

        if (se.health <= 0.0f) {
            const Vec3 center = se.pos + Vec3{0.0f, 0.55f * SENTRY_HEIGHT, 0.0f};
            g.s_.explosions.push_back({center, 2.2f, 0.0f});
            emitFor(g, EventKind::Explosion, center, -1, 2.2f, EXPLOSION_GRENADE);
            emitFor(g, EventKind::PlayerSentryDestroyed, center, se.owner, 1.0f, 1);
            return false;
        }
        if (se.deployFraction < 1.0f) {
            se.deployFraction = std::min(se.deployFraction + DT / std::max(w.deployTime, 0.05f), 1.0f);
            se.targetEnemy = -1;
            return true;
        }
        se.remaining -= DT;
        if (se.remaining <= 0.0f || se.ammo <= 0) {
            se.remaining = std::max(se.remaining, 0.0f);
            emitFor(g, EventKind::PlayerSentryDestroyed, se.pos + Vec3{0.0f, SENTRY_MUZZLE_HEIGHT, 0.0f},
                    se.owner, 1.0f, 2);
            return false;
        }

        const Vec3 muzzle = se.pos + Vec3{0.0f, SENTRY_MUZZLE_HEIGHT, 0.0f};
        auto targetValid = [&](int idx) {
            if (idx < 0 || static_cast<std::size_t>(idx) >= g.s_.soldiers.size()) return false;
            const SoldierState& e = g.s_.soldiers[static_cast<std::size_t>(idx)];
            if (!e.alive || e.dummy) return false;
            const Vec3 b = enemyChest(e);
            return length(b - muzzle) <= w.range && g.lineOfSightClear(muzzle, b);
        };

        si.targetTimer -= DT;
        const bool targetGood = targetValid(se.targetEnemy);
        if (!targetGood || si.targetTimer <= 0.0f) {
            si.targetTimer = 0.25f;
            int best = -1;
            float bestD = w.range + 1.0f;
            for (std::size_t k = 0; k < g.s_.soldiers.size(); ++k) {
                const SoldierState& e = g.s_.soldiers[k];
                if (!e.alive || e.dummy) continue;
                float d = length(enemyChest(e) - muzzle);
                if (d > w.range) continue;
                if (static_cast<int>(k) == se.targetEnemy) d -= 3.0f;
                if (d >= bestD) continue;
                if (!g.lineOfSightClear(muzzle, enemyChest(e))) continue;
                best = static_cast<int>(k);
                bestD = d;
            }
            if (best != se.targetEnemy && best >= 0) {
                emitFor(g, EventKind::PlayerSentryLock, muzzle, se.owner, 1.0f, best);
            }
            se.targetEnemy = static_cast<std::int16_t>(best);
        }

        if (se.targetEnemy < 0) {
            se.pitch = approach(se.pitch, 0.0f, 1.2f * DT);
            se.yaw += 0.55f * DT * std::sin(0.4f * se.remaining);
            si.shotTimer = std::max(si.shotTimer, 0.0f);
            return true;
        }

        const Vec3 targetPos = enemyChest(g.s_.soldiers[static_cast<std::size_t>(se.targetEnemy)]);
        const Vec3 to = targetPos - muzzle;
        const float targetYaw = std::atan2(to.x, to.z);
        const float flat = std::max(length(horizontal(to)), 0.05f);
        const float targetPitch = std::clamp(std::atan2(to.y, flat), -0.75f, 0.75f);
        const float turn = degToRad(w.turnSpeed) * DT;
        const float diffYaw = angleDiff(se.yaw, targetYaw);
        se.yaw += std::clamp(diffYaw, -turn, turn);
        se.pitch = approach(se.pitch, targetPitch, turn);
        const bool aligned = std::fabs(angleDiff(se.yaw, targetYaw)) < 0.06f &&
                             std::fabs(se.pitch - targetPitch) < 0.08f;
        if (!aligned) {
            si.shotTimer = std::max(si.shotTimer, 0.0f);
            return true;
        }
        si.shotTimer -= DT;
        const float interval = 60.0f / std::max(w.fireRate, 1.0f);
        while (si.shotTimer <= 0.0f && se.ammo > 0) {
            si.shotTimer += interval;
            fireSentry(g, se, muzzle);
        }
        return true;
    }

    static void fireSentry(Game& g, PlayerSentry& se, Vec3 muzzle) {
        const PlayerSentryValues& w = g.values_->killstreaks.sentry;
        const float spread = degToRad(w.spread) * std::sqrt(g.rng_.unit());
        const float around = 2.0f * PI * g.rng_.unit();
        const Vec3 dir = lookDirection(se.yaw + spread * std::cos(around), se.pitch + spread * std::sin(around));
        const float range = w.range + 8.0f;
        const RayHit wall = g.physics_.raycast(muzzle, dir, range);
        const float wallD = wall.hit ? wall.distance : range;

        int best = -1, part = -1;
        bool shield = false;
        float bestD = wallD;
        for (std::size_t k = 0; k < g.s_.soldiers.size(); ++k) {
            const SoldierState& e = g.s_.soldiers[k];
            if (!e.alive || e.dummy) continue;
            const bool vex = e.type == EnemyType::CommanderVex;
            const float scale = vex ? std::max(1.0f, e.figure.bulk) : 1.0f;
            const Vec3 center = e.figure.pos + Vec3{0.0f, 0.95f * scale, 0.0f};
            const float along = dot(center - muzzle, dir);
            if (along < -2.5f * scale || length(center - (muzzle + dir * along)) > 2.2f * scale) continue;
            const FigurePose pose = computePose(e.figure);
            const bool helmetGone = e.type == EnemyType::Juggernaut && !e.helmet;
            for (int t = 0; t < PARTS_PER_FIGURE; ++t) {
                const FigurePart& fp = pose[static_cast<std::size_t>(t)];
                if (fp.kind == BodyPartKind::Weapon || (helmetGone && fp.kind == BodyPartKind::Helmet)) continue;
                const float d = rayHitsBox(muzzle, dir, ksHitBox(fp));
                if (d >= 0.0f && d < bestD) {
                    bestD = d;
                    best = static_cast<int>(k);
                    part = t;
                    shield = false;
                }
            }
            if (e.type == EnemyType::Shieldbearer) {
                const ShieldGeometry sg = computeShield(e.figure, e.shieldOpen);
                const std::array<Mat4, 5> parts = {sg.plateBottom, sg.plateTop, sg.plateLeft, sg.plateRight, sg.window};
                const std::size_t count = e.shieldWindow ? 5u : 4u;
                for (std::size_t m = 0; m < count; ++m) {
                    const float d = rayHitsBox(muzzle, dir, parts[m]);
                    if (d >= 0.0f && d < bestD) {
                        bestD = d;
                        best = static_cast<int>(k);
                        shield = true;
                    }
                }
            }
        }

        const Game::PlayerContextScope ctx(g, se.owner);
        const Game::SourceScope source(g.source_, {KillSource::Killstreak, static_cast<int>(KillstreakKind::PlayerSentry)});
        Vec3 end = muzzle + dir * wallD;
        if (best >= 0 && shield) {
            end = muzzle + dir * bestD;
            g.emitImpact(EventKind::Impact, end, dir * -1.0f, dir, 0.7f, 0.0f);
            g.emit(EventKind::ShieldHit, end);
        } else if (best >= 0) {
            end = muzzle + dir * bestD;
            hitEnemy(g, static_cast<std::size_t>(best), part, end, dir, w.damage);
        } else if (wall.hit) {
            g.emitImpact(EventKind::Impact, wall.pos, wall.normal, dir, 0.8f, 0.0f);
        }
        const Vec3 barrel = lookDirection(se.yaw, se.pitch);
        const Vec3 tip = muzzle + barrel * 0.6f;
        g.s_.tracers.push_back({tip, end, 0.0f, true});
        --se.ammo;
        se.muzzleFlash = 1.0f;
        g.emit(EventKind::PlayerSentryShot, tip);
        g.events_.back().direction = dir;
        g.events_.back().player = se.owner;
        g.sound(muzzle, g.values_->perception.hearRangeShot * 0.75f, true);
    }

    static void hitEnemy(Game& g, std::size_t id, int part, Vec3 pos, Vec3 dir, float damage) {
        const SoldierState& e = g.s_.soldiers[id];
        const BodyPartKind pt = static_cast<BodyPartKind>(part);
        const bool head = pt == BodyPartKind::Head || pt == BodyPartKind::Helmet;
        const bool body = pt == BodyPartKind::Chest || pt == BodyPartKind::Hips;
        float prot = 1.0f;
        bool armor = false;
        const Values& w = *g.values_;
        if (isHeavyArmored(e.type)) {
            const bool jugg = e.type == EnemyType::Juggernaut;
            const float af = jugg ? w.juggernaut.armorFactor : w.armored.armorFactor;
            if (body || (head && e.helmet)) {
                prot = af;
                armor = true;
            } else if (jugg && !head) {
                prot = std::min(w.juggernaut.limbFactor, 1.0f);
                armor = true;
            }
        } else if (e.type == EnemyType::Pyro && body) {
            prot = w.pyro.armorFactor;
            armor = true;
        } else if (e.type == EnemyType::CommanderVex) {
            prot = body ? w.commanderVex.armorFactor : (head ? 1.0f : std::min(w.commanderVex.limbFactor, 1.0f));
            armor = !head;
        } else if (e.armored && (head || body)) {
            prot = w.dummy.armorFactor;
            armor = true;
        }
        const float zone = (head || body) ? 1.0f : 0.85f;
        const int partForDmg = head ? static_cast<int>(BodyPartKind::Chest) : part;

        HudState& hud = g.s_.hud;
        const float mark = hud.hitmarker;
        const bool markHead = hud.hitmarkerHead, markKill = hud.hitmarkerKill, markArmor = hud.hitmarkerArmor;
        const std::size_t evBefore = g.events_.size();
        const bool phantom = e.type == EnemyType::Phantom;
        const float prevCd = g.soldiers_[id].teleportCooldown;
        if (phantom) g.soldiers_[id].teleportCooldown = std::max(prevCd, 1.0f);
        g.damageSoldier(id, damage * zone * prot, partForDmg, pos, dir * (BULLET_IMPULSE * 0.8f),
                        Game::HitKind::Bullet, armor);
        if (phantom) g.soldiers_[id].teleportCooldown = prevCd;
        const bool kill = !g.s_.soldiers[id].alive;
        if (!kill) {
            hud.hitmarker = mark;
            hud.hitmarkerHead = markHead;
            hud.hitmarkerKill = markKill;
            hud.hitmarkerArmor = markArmor;
        }
        for (std::size_t k = g.events_.size(); k-- > evBefore;) {
            const EventKind a = g.events_[k].kind;
            if (a == EventKind::HitBody || a == EventKind::HitHead) {
                g.events_.erase(g.events_.begin() + static_cast<std::ptrdiff_t>(k));
            }
        }
    }

    static bool enemyShot(Game& g, std::size_t id, float offset) {
        KsTurretWorld& world = g.s_.fieldKs.turret;
        if (world.sentries.empty() || id >= g.s_.soldiers.size()) return false;
        SoldierState& e = g.s_.soldiers[id];
        if (e.type == EnemyType::CommanderVex || !e.alive) return false;
        const PlayerSentryValues& w = g.values_->killstreaks.sentry;
        Figure& f = e.figure;
        const FigurePose pose = computePose(f);
        const Vec3 muzzle = transformPoint(pose[static_cast<std::size_t>(BodyPartKind::Weapon)].world, {0.0f, 0.0f, 0.5f});

        int best = -1;
        float bestD = w.enemyRange;
        for (std::size_t i = 0; i < world.sentries.size(); ++i) {
            const PlayerSentry& se = world.sentries[i];
            if (se.health <= 0.0f) continue;
            const Vec3 center = se.pos + Vec3{0.0f, 0.6f * SENTRY_HEIGHT, 0.0f};
            const float d = length(center - muzzle);
            if (d >= bestD) continue;
            if (std::fabs(angleDiff(f.yaw, yawTo(f.pos, se.pos))) > degToRad(60.0f)) continue;
            if (!g.lineOfSightClear(muzzle, center)) continue;
            best = static_cast<int>(i);
            bestD = d;
        }
        if (best < 0) return false;

        const PlayerState& sp = g.s_.player;
        const bool playerPresent = !sp.dead && !sp.downed && !sp.bledOut;
        if (playerPresent) {
            const Vec3 chest = sp.pos + Vec3{0.0f, sp.eyeHeight * 0.7f, 0.0f};
            const Vec3 head = sp.pos + Vec3{0.0f, sp.eyeHeight, 0.0f};
            const bool playerVisible = g.lineOfSightClear(muzzle, chest) || g.lineOfSightClear(muzzle, head);
            if (playerVisible) {
                if (bestD > 0.85f * length(chest - muzzle)) return false;
                if (g.rng_.unit() >= 0.6f) return false;
            }
        }

        PlayerSentry& se = world.sentries[static_cast<std::size_t>(best)];
        const Vec3 center = se.pos + Vec3{0.0f, 0.6f * SENTRY_HEIGHT, 0.0f};
        f.yaw = yawTo(f.pos, se.pos);

        const Values& wv = *g.values_;
        float damage = wv.soldier.damage;
        EventKind sound = EventKind::EnemyShot;
        switch (e.type) {
        case EnemyType::Rusher:
            damage = wv.rusher.damage * static_cast<float>(std::max(wv.rusher.pellets, 1)) * 0.5f;
            sound = EventKind::EnemyShotgun;
            break;
        case EnemyType::Sniper:
            damage = wv.sniper.damage;
            sound = EventKind::EnemySniper;
            break;
        case EnemyType::Armored:
            damage = wv.armored.damage;
            sound = EventKind::EnemyMg;
            break;
        case EnemyType::Juggernaut:
            damage = wv.juggernaut.damage;
            sound = EventKind::EnemyLmg;
            break;
        case EnemyType::Infiltrator:
            damage = wv.infiltrator.damage;
            sound = EventKind::EnemySmg;
            break;
        case EnemyType::Shieldbearer:
            damage = wv.shieldbearer.damage;
            sound = EventKind::EnemyPistol;
            break;
        case EnemyType::Pyro:
            damage = wv.pyro.backupDamage;
            sound = EventKind::EnemyPistol;
            break;
        case EnemyType::Technician:
            damage = wv.technician.damage;
            break;
        default:
            break;
        }
        const float chance = lerp(w.enemyHitClose, w.enemyHitDistant,
                                  std::clamp((bestD - 10.0f) / std::max(w.enemyRange - 10.0f, 1.0f), 0.0f, 1.0f));
        Vec3 end = center;
        const Vec3 dir = normalized(center - muzzle);
        if (g.rng_.unit() < chance) {
            se.health -= damage;
            end = center + Vec3{g.rng_.range(-0.12f, 0.12f), g.rng_.range(-0.2f, 0.2f), 0.0f};
            g.emitImpact(EventKind::Impact, end, dir * -1.0f, dir, 0.7f, offset);
        } else {
            const Vec3 side = lateral(dir);
            const float off = g.rng_.range(0.4f, 1.0f) * (g.rng_.nextInt(2) == 0 ? 1.0f : -1.0f);
            const Vec3 r = normalized(center + side * off + Vec3{0.0f, g.rng_.range(-0.3f, 0.5f), 0.0f} - muzzle);
            const RayHit t = g.physics_.raycast(muzzle, r, 150.0f);
            end = t.hit ? t.pos : muzzle + r * 150.0f;
            if (t.hit) g.emitImpact(EventKind::Impact, end, t.normal, r, 0.6f, offset);
        }
        g.s_.tracers.push_back({muzzle, end, 0.0f, false});
        g.emit(sound, muzzle, 1.0f, offset);
        return true;
    }

    // ---------------------------------------------------------------------------------------------------------------
    // Hunter Drones
    // ---------------------------------------------------------------------------------------------------------------
    static float targetPriority(const Game& g, std::size_t k) {
        const HunterDroneValues& w = g.values_->killstreaks.drones;
        const SoldierState& e = g.s_.soldiers[k];
        const WaveState& ws = g.s_.waves;
        float p = 1.0f;
        if (ws.contractActive && ws.contractKind == MiniContractKind::Hvt && ws.contractTargetIndex == static_cast<int>(k)) {
            p = std::max(p, w.prioHvt);
        }
        if (e.type == EnemyType::Sniper) p = std::max(p, w.prioSniper);
        if (e.type == EnemyType::Grenadier) p = std::max(p, w.prioGrenadier);
        if (isBossEnemy(e.type)) p = std::max(p, w.prioBoss);
        int neighbors = 0;
        for (std::size_t j = 0; j < g.s_.soldiers.size(); ++j) {
            const SoldierState& o = g.s_.soldiers[j];
            if (j == k || !o.alive || o.dummy) continue;
            if (length(o.figure.pos - e.figure.pos) <= w.blastRadius) ++neighbors;
        }
        if (neighbors >= 2) p = std::max(p, w.prioGroup);
        return p;
    }

    static int chooseTarget(Game& g, std::size_t i) {
        const HunterDroneValues& w = g.values_->killstreaks.drones;
        const KsTurretWorld& world = g.s_.fieldKs.turret;
        const HunterDrone& d = world.drones[i];
        struct Candidate {
            float score = 0.0f;
            int index = -1;
        };
        std::vector<Candidate> list;
        for (std::size_t k = 0; k < g.s_.soldiers.size(); ++k) {
            const SoldierState& e = g.s_.soldiers[k];
            if (!e.alive || e.dummy) continue;
            const float dist = length(enemyChest(e) - d.pos);
            if (dist > w.searchRadius) continue;
            bool taken = false;
            for (std::size_t j = 0; j < world.drones.size(); ++j) {
                if (j != i && world.drones[j].targetEnemy == static_cast<int>(k)) taken = true;
            }
            const float score = (taken ? 0.0f : 1.0e6f) + targetPriority(g, k) * 1000.0f - dist;
            list.push_back({score, static_cast<int>(k)});
        }
        std::sort(list.begin(), list.end(), [](const Candidate& a, const Candidate& b) {
            return a.score != b.score ? a.score > b.score : a.index < b.index;
        });
        int checked = 0;
        for (const Candidate& cand : list) {
            if (++checked > 8) break;
            const SoldierState& e = g.s_.soldiers[static_cast<std::size_t>(cand.index)];
            if (clearWide(g, d.pos, enemyChest(e), HUNTER_RADIUS)) return cand.index;
            const auto from = g.nav_.nearestPoint(d.pos - Vec3{0.0f, w.flightHeight, 0.0f}, 3.0f, true);
            const auto to = g.nav_.nearestPoint(e.figure.pos, 3.0f, true);
            if (from && to && !g.nav_.findPath(*from, *to, false, true).empty()) return cand.index;
        }
        return -1;
    }

    static void planPath(Game& g, const HunterDrone& d, KsDroneInternal& di, Vec3 targetGround) {
        const float flight = g.values_->killstreaks.drones.flightHeight;
        di.path.clear();
        di.pathStep = 0;
        di.pathTarget = targetGround;
        di.pathTimer = 0.45f;
        const auto from = g.nav_.nearestPoint(d.pos - Vec3{0.0f, flight, 0.0f}, 3.0f, true);
        const auto to = g.nav_.nearestPoint(targetGround, 3.0f, true);
        if (!from || !to) return;
        di.path = g.nav_.findPath(*from, *to, false, true);
        if (di.path.size() > 1) di.pathStep = 1;
    }

    static Vec3 nextWaypoint(Game& g, HunterDrone& d, KsDroneInternal& di, Vec3 targetPoint, Vec3 targetGround) {
        if (clearWide(g, d.pos, targetPoint, HUNTER_RADIUS)) {
            di.path.clear();
            return targetPoint;
        }
        const float flight = g.values_->killstreaks.drones.flightHeight;
        di.pathTimer -= DT;
        if (di.path.empty() || di.pathTimer <= 0.0f || length(targetGround - di.pathTarget) > 1.5f) {
            planPath(g, d, di, targetGround);
        }
        if (di.path.empty()) return targetPoint;
        const Vec3 h{0.0f, flight, 0.0f};
        while (di.pathStep < di.path.size()) {
            const Vec3 p = di.path[di.pathStep] + h;
            if (horizontalDistance(d.pos, p) < 0.6f && std::fabs(d.pos.y - p.y) < 1.4f) {
                ++di.pathStep;
            } else {
                break;
            }
        }
        if (di.pathStep >= di.path.size()) return targetPoint;
        std::size_t best = di.pathStep;
        for (std::size_t k = di.pathStep + 1; k < di.path.size() && k <= di.pathStep + 4; ++k) {
            if (clearWide(g, d.pos, di.path[k] + h, HUNTER_RADIUS)) {
                best = k;
            } else {
                break;
            }
        }
        di.pathStep = best;
        return di.path[best] + h;
    }

    static Vec3 moveWithCollision(const Game& g, Vec3 pos, Vec3& vel) {
        Vec3 step = vel * DT;
        for (int attempt = 0; attempt < 3; ++attempt) {
            const float l = length(step);
            if (l < 1.0e-5f) return pos;
            const Vec3 dir = step * (1.0f / l);
            const RayHit t = g.physics_.raycast(pos, dir, l + HUNTER_RADIUS, true);
            if (!t.hit) return pos + step;
            const float dist = std::max(t.distance - HUNTER_RADIUS, 0.0f);
            pos = pos + dir * dist;
            Vec3 n = t.normal;
            if (length(n) < 0.5f) n = dir * -1.0f;
            n = normalized(n);
            Vec3 rest = step * (1.0f - dist / l);
            rest = rest - n * dot(rest, n);
            const float vn = dot(vel, n);
            if (vn < 0.0f) vel = vel - n * vn;
            step = rest;
        }
        return pos;
    }

    static void detonateDrone(Game& g, const HunterDrone& d) {
        const HunterDroneValues& w = g.values_->killstreaks.drones;
        const Game::PlayerContextScope ctx(g, d.owner);
        const Game::SourceScope source(g.source_, {KillSource::Killstreak, static_cast<int>(KillstreakKind::HunterDrones)});
        const std::size_t evBefore = g.events_.size();
        g.explode(d.pos, w.blastRadius, w.blastDamage, 0.0f, false);
        for (std::size_t k = evBefore; k < g.events_.size(); ++k) {
            if (g.events_[k].kind == EventKind::Explosion) {
                g.events_[k].value = EXPLOSION_HUNTER_DRONE;
                g.events_[k].player = d.owner;
                break;
            }
        }
        emitFor(g, EventKind::HunterDroneExplosion, d.pos, d.owner, w.blastRadius);
    }

    static bool moveDrone(Game& g, std::size_t i) {
        KsTurretWorld& world = g.s_.fieldKs.turret;
        HunterDrone& d = world.drones[i];
        KsDroneInternal& di = droneInternal(g, d.id);
        const HunterDroneValues& w = g.values_->killstreaks.drones;
        d.age += DT;

        if (d.targetEnemy >= 0) {
            const std::size_t k = static_cast<std::size_t>(d.targetEnemy);
            if (k >= g.s_.soldiers.size() || !g.s_.soldiers[k].alive) {
                d.targetEnemy = -1;
                di.path.clear();
                di.searchTimer = 0.0f;
            }
        }
        if (d.age >= w.lifetime) {
            detonateDrone(g, d);
            return false;
        }

        for (std::size_t k = 0; k < g.s_.soldiers.size(); ++k) {
            const SoldierState& e = g.s_.soldiers[k];
            if (!e.alive || e.dummy) continue;
            const float extra = e.type == EnemyType::CommanderVex ? 0.6f * std::max(1.0f, e.figure.bulk) : 0.0f;
            const float fuse = static_cast<int>(k) == d.targetEnemy ? w.detonateDistance : 0.55f;
            const Vec3 chest = enemyChest(e);
            if (length(chest - d.pos) <= fuse + extra && clear(g, d.pos, chest)) {
                detonateDrone(g, d);
                return false;
            }
        }

        const PlayerState* owner = playerOf(g, d.owner);
        if (d.phase == HUNTER_PHASE_LAUNCH) {
            if (d.age >= 0.45f) d.phase = HUNTER_PHASE_SEARCH;
            d.pos = moveWithCollision(g, d.pos, d.vel);
            d.vel = d.vel * (1.0f - 1.5f * DT);
            hum(g, d, di);
            return true;
        }

        if (d.targetEnemy < 0) {
            di.searchTimer -= DT;
            if (di.searchTimer <= 0.0f) {
                di.searchTimer = 0.3f;
                const int target = chooseTarget(g, i);
                if (target >= 0) {
                    d.targetEnemy = static_cast<std::int16_t>(target);
                    d.phase = HUNTER_PHASE_ATTACK;
                    di.path.clear();
                    di.stuckTime = 0.0f;
                    di.lastPos = d.pos;
                    di.progressTimer = 0.0f;
                    emitFor(g, EventKind::HunterDroneLock, d.pos, d.owner, 1.0f, target);
                }
            }
        }
        if (d.targetEnemy < 0) d.phase = HUNTER_PHASE_SEARCH;

        Vec3 desired = d.pos;
        float maxSpeed = w.speed;
        if (d.targetEnemy >= 0) {
            const SoldierState& e = g.s_.soldiers[static_cast<std::size_t>(d.targetEnemy)];
            desired = nextWaypoint(g, d, di, enemyChest(e), e.figure.pos);
        } else if (owner) {
            const float a0 = static_cast<float>(d.id % 7) * 0.9f + d.age * 0.9f;
            const Vec3 circle = owner->pos + Vec3{std::sin(a0) * 1.6f, 2.3f, std::cos(a0) * 1.6f};
            const Vec3 target = clear(g, owner->pos + Vec3{0.0f, 1.2f, 0.0f}, circle, true)
                                    ? circle
                                    : owner->pos + Vec3{0.0f, std::min(2.0f, owner->eyeHeight + 0.3f), 0.0f};
            desired = nextWaypoint(g, d, di, target, owner->pos);
            maxSpeed = std::min(w.speed, 6.0f);
        }

        const Vec3 to = desired - d.pos;
        const float l = length(to);
        Vec3 targetVel{};
        if (l > 0.02f) {
            const float v = d.targetEnemy >= 0 ? maxSpeed : std::min(maxSpeed, 2.5f * l);
            targetVel = to * (v / l);
        }
        d.vel = approach(d.vel, targetVel, 45.0f * DT);
        d.pos = moveWithCollision(g, d.pos, d.vel);

        di.progressTimer += DT;
        if (di.progressTimer >= 1.0f) {
            const float moving = length(d.pos - di.lastPos);
            if (d.targetEnemy >= 0 && moving < 0.6f) {
                di.stuckTime += di.progressTimer;
                di.path.clear();
                d.vel = d.vel + UP * 2.0f;
            } else {
                di.stuckTime = 0.0f;
            }
            di.progressTimer = 0.0f;
            di.lastPos = d.pos;
            if (di.stuckTime >= 4.0f) {
                detonateDrone(g, d);
                return false;
            }
        }
        hum(g, d, di);
        return true;
    }

    static void hum(Game& g, const HunterDrone& d, KsDroneInternal& di) {
        di.humTimer -= DT;
        if (di.humTimer > 0.0f) return;
        di.humTimer = 0.5f;
        emitFor(g, EventKind::HunterDroneLock, d.pos, -1, 0.0f, d.targetEnemy);
    }
};

bool Game::ksTurretActivate(KillstreakKind kind, int slot) {
    (void)slot;
    if (!map_.waves || s_.player.dead || s_.player.downed || s_.player.bledOut) return false;
    if (kind == KillstreakKind::PlayerSentry) return KsTurretLogic::startPlacement(*this);
    if (kind == KillstreakKind::HunterDrones) return KsTurretLogic::launchDrones(*this);
    return false;
}

bool Game::ksTurretAiming(const Input& e) {
    if (!map_.waves) return false;
    return KsTurretLogic::handlePlacement(*this, e);
}

void Game::ksTurretClientPrediction(const Input& e) {
    if (!map_.waves) return;
    KsTurretLogic::clientPrediction(*this, e);
}

void Game::ksTurretWorldTick() {
    if (!map_.waves) return;
    KsTurretLogic::tick(*this);
}

bool Game::ksTurretEnemyShot(std::size_t enemy, float offset) {
    return KsTurretLogic::enemyShot(*this, enemy, offset);
}

// ---------------------------------------------------------------------------------------------------------------------
// Network (Protocol v14+)
// ---------------------------------------------------------------------------------------------------------------------

std::uint8_t ksTurretTeammateBits(const KsTurretPlayer& s) {
    return static_cast<std::uint8_t>(s.sentryPreview ? 1u : 0u);
}

bool hasKsTurretPlayer(const KsTurretPlayer& s) {
    return s.sentryPreview || s.previewClear || s.hint != KS_TURRET_HINT_NONE;
}

void writeKsTurretPlayer(Writer& w, const KsTurretPlayer& s) {
    w.u8(static_cast<std::uint8_t>((s.sentryPreview ? 1u : 0u) | (s.previewClear ? 2u : 0u) |
                                   ((static_cast<unsigned>(s.hint) & 3u) << 2)));
}

bool readKsTurretPlayer(Reader& r, KsTurretPlayer& s) {
    s = KsTurretPlayer{};
    std::uint8_t f = 0;
    if (!r.u8(f)) return false;
    s.sentryPreview = (f & 1u) != 0u;
    s.previewClear = (f & 2u) != 0u;
    s.hint = static_cast<std::uint8_t>((f >> 2) & 3u);
    return true;
}

bool hasKsTurretWorld(const KsTurretWorld& w) {
    return !w.sentries.empty() || !w.drones.empty();
}

namespace {
std::uint16_t tenths16(float s) {
    return static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(s, 0.0f, 6500.0f) * 10.0f), 0l, 65000l));
}
} // namespace

void writeKsTurretWorld(Writer& w, const KsTurretWorld& world) {
    const std::size_t nS = std::min(world.sentries.size(), MAX_PLAYER_SENTRIES);
    w.u8(static_cast<std::uint8_t>(nS));
    for (std::size_t i = 0; i < nS; ++i) {
        const PlayerSentry& s = world.sentries[i];
        w.u16(s.id);
        w.i8(s.owner);
        w.pos16(s.pos);
        w.i16(packAngle16(s.yaw));
        w.i16(packAngle16(s.pitch));
        w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(s.health, 0.0f, 65535.0f)), 0l, 65535l)));
        w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(s.healthMax, 0.0f, 65535.0f)), 0l, 65535l)));
        w.uvar(static_cast<std::uint32_t>(std::max(s.ammo, 0)));
        w.u16(tenths16(s.remaining));
        w.u8(packNorm8(s.deployFraction));
        w.i16(s.targetEnemy);
        w.u8(packNorm8(s.muzzleFlash));
    }
    const std::size_t nD = std::min(world.drones.size(), MAX_HUNTER_DRONES);
    w.u8(static_cast<std::uint8_t>(nD));
    for (std::size_t i = 0; i < nD; ++i) {
        const HunterDrone& d = world.drones[i];
        w.u16(d.id);
        w.i8(d.owner);
        w.pos16(d.pos);
        w.pos16(d.vel);
        w.i16(d.targetEnemy);
        w.u8(d.phase);
        w.u8(packTenths8(d.age));
    }
}

bool readKsTurretWorld(Reader& r, KsTurretWorld& world) {
    world = KsTurretWorld{};
    std::uint8_t nS = 0;
    if (!r.u8(nS) || nS > MAX_PLAYER_SENTRIES) return false;
    world.sentries.resize(nS);
    for (PlayerSentry& s : world.sentries) {
        std::int16_t g = 0, n = 0;
        std::uint16_t hp = 0, hpMax = 0, rem = 0;
        std::uint32_t ammo = 0;
        std::uint8_t dep = 0, flash = 0;
        if (!r.u16(s.id) || !r.i8(s.owner) || !r.pos16(s.pos) || !r.i16(g) || !r.i16(n) || !r.u16(hp) ||
            !r.u16(hpMax) || !r.uvar(ammo) || !r.u16(rem) || !r.u8(dep) || !r.i16(s.targetEnemy) || !r.u8(flash)) {
            return false;
        }
        s.yaw = unpackAngle16(g);
        s.pitch = unpackAngle16(n);
        s.health = static_cast<float>(hp);
        s.healthMax = static_cast<float>(hpMax);
        s.ammo = static_cast<int>(std::min<std::uint32_t>(ammo, 100000u));
        s.remaining = static_cast<float>(rem) * 0.1f;
        s.deployFraction = unpackNorm8(dep);
        s.muzzleFlash = unpackNorm8(flash);
    }
    std::uint8_t nD = 0;
    if (!r.u8(nD) || nD > MAX_HUNTER_DRONES) return false;
    world.drones.resize(nD);
    for (HunterDrone& d : world.drones) {
        std::uint8_t age = 0;
        if (!r.u16(d.id) || !r.i8(d.owner) || !r.pos16(d.pos) || !r.pos16(d.vel) || !r.i16(d.targetEnemy) ||
            !r.u8(d.phase) || !r.u8(age)) {
            return false;
        }
        d.age = unpackTenths8(age);
    }
    return true;
}

} // namespace milly
