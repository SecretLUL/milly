// Jammer Pulse (EMP flyover), Napalm Strike, and A-10 "BRRRT" Strafing Run killstreaks.
#include "core/game.h"

#include "core/game_helpers.h"
#include "core/net_bytes.h"

#include <algorithm>
#include <cmath>

namespace milly {

using namespace net_bytes;
using namespace game_helpers;

namespace {

constexpr float NAPALM_AFTERBURN = 1.5f;     // seconds an enemy keeps burning after leaving the carpet
constexpr float NAPALM_AFTERBURN_DPS_FACTOR = 0.5f; // afterburn DPS fraction relative to carpet DPS
constexpr float NAPALM_CRACKLE_INTERVAL = 2.5f; // seconds between crackle events per carpet (audio)
constexpr float NAPALM_HEIGHT_BELOW = 0.6f;  // enemy feet may be this far below impact height
constexpr float NAPALM_HEIGHT_ABOVE = 1.8f;  // ...and this far above (step, crate), else no burn
constexpr int NAPALM_REPORTS_PER_TICK = 2;   // throttle "enemy catches fire" events

constexpr std::array<InputButton, KILLSTREAK_SLOTS> STREAK_KEYS = {BTN_STREAK_1, BTN_STREAK_2, BTN_STREAK_3};

bool maskBit(const std::vector<std::uint8_t>& m, std::size_t i) {
    const std::size_t b = i / 8;
    return b < m.size() && ((m[b] >> (i % 8)) & 1u) != 0u;
}

std::uint16_t packHundredths16(float seconds) {
    return static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(seconds, 0.0f, 655.0f) * 100.0f), 0l, 65500l));
}

float unpackHundredths16(std::uint16_t v) {
    return static_cast<float>(v) * 0.01f;
}

} // namespace

// ---------------------------------------------------------------------------------------------------------------------
// Carpet geometry (core and renderer compute identically)
// ---------------------------------------------------------------------------------------------------------------------

NapalmAxes napalmCoord(const NapalmZone& z, Vec3 point) {
    const float dx = std::sin(z.dir), dz = std::cos(z.dir); // flight direction (yaw 0 = +Z)
    const float px = point.x - z.center.x, pz = point.z - z.center.z;
    return {px * dx + pz * dz, -px * dz + pz * dx};
}

NapalmAxes a10RunCoord(const A10StrafeRun& r, Vec3 point) {
    const float dx = std::sin(r.dir), dz = std::cos(r.dir); // flight direction (yaw 0 = +Z)
    const float px = point.x - r.center.x, pz = point.z - r.center.z;
    return {px * dx + pz * dz, -px * dz + pz * dx};
}

bool inNapalmCarpet(const NapalmZone& z, Vec3 point, float margin) {
    const NapalmAxes c = napalmCoord(z, point);
    return std::fabs(c.along) <= 0.5f * z.length + margin && std::fabs(c.across) <= 0.5f * z.width + margin;
}

bool inA10Corridor(const A10StrafeRun& r, Vec3 point, float margin) {
    const NapalmAxes c = a10RunCoord(r, point);
    return std::fabs(c.along) <= 0.5f * r.length + margin && std::fabs(c.across) <= 0.5f * r.width + margin;
}

float napalmIgniteFraction(const NapalmZone& z) {
    if (z.warning > 0.0f) return 0.0f;
    return std::clamp(z.age / NAPALM_IGNITE_DURATION, 0.0f, 1.0f);
}

bool napalmBurningAt(const NapalmZone& z, Vec3 point) {
    if (z.warning > 0.0f || z.age >= z.duration || !inNapalmCarpet(z, point)) return false;
    const NapalmAxes c = napalmCoord(z, point);
    return c.along + 0.5f * z.length <= napalmIgniteFraction(z) * z.length;
}

int napalmCellsAlong(const NapalmZone& z) {
    return std::clamp(static_cast<int>(std::ceil(z.length / NAPALM_CELL - 0.01f)), 1, 64);
}

int napalmCellsAcross(const NapalmZone& z) {
    return std::clamp(static_cast<int>(std::ceil(z.width / NAPALM_CELL - 0.01f)), 1, 32);
}

Vec3 napalmCellCenter(const NapalmZone& z, int i, int j) {
    const int nl = napalmCellsAlong(z), nq = napalmCellsAcross(z);
    const float along = -0.5f * z.length + (static_cast<float>(i) + 0.5f) * z.length / static_cast<float>(nl);
    const float across = -0.5f * z.width + (static_cast<float>(j) + 0.5f) * z.width / static_cast<float>(nq);
    const float dx = std::sin(z.dir), dz = std::cos(z.dir);
    return {z.center.x + along * dx - across * dz, z.center.y, z.center.z + along * dz + across * dx};
}

NapalmMapBounds napalmMapBounds(const Map& map) {
    // Industrial Compound + Operation Fortress M2 outer sectors (North/West/East/South).
    if (map.waves && !map.buildings.empty()) {
        return {-90.0f, 92.0f, -72.0f, 77.0f};
    }
    // Derive bounds from floor blocks (inset by 5 m matching addFloorAndPerimeter) or wall extents for other/test maps.
    bool hasFloor = false;
    float minX = 1.0e9f, maxX = -1.0e9f, minZ = 1.0e9f, maxZ = -1.0e9f;
    for (const Block& b : map.blocks) {
        if (b.kind != BlockKind::Floor) continue;
        const float hx = 0.5f * std::fabs(b.size.x);
        const float hz = 0.5f * std::fabs(b.size.z);
        minX = std::min(minX, b.center.x - hx);
        maxX = std::max(maxX, b.center.x + hx);
        minZ = std::min(minZ, b.center.z - hz);
        maxZ = std::max(maxZ, b.center.z + hz);
        hasFloor = true;
    }
    if (hasFloor && (maxX - minX) > 12.0f && (maxZ - minZ) > 12.0f) {
        const float insetX = (maxX - minX) > 20.0f ? 5.0f : 1.0f;
        const float insetZ = (maxZ - minZ) > 20.0f ? 5.0f : 1.0f;
        return {minX + insetX, maxX - insetX, minZ + insetZ, maxZ - insetZ};
    }
    return {-40.0f, 40.0f, -40.0f, 40.0f};
}

bool jamPulseAffected(const KsAirstrikeWorld& w, std::size_t enemy) {
    return maskBit(w.jammerMask, enemy);
}

// ---------------------------------------------------------------------------------------------------------------------
// Logic helpers with full access to Game (friend)
// ---------------------------------------------------------------------------------------------------------------------

float KsAirstrikeLogic::debuffRem(const Game& game, std::size_t enemy) {
    const std::vector<float>& d = game.ksAirstrikeWorld_.enemyDebuff;
    return enemy < d.size() ? d[enemy] : 0.0f;
}

float KsAirstrikeLogic::hitFactor(const Game& game, std::size_t enemy) {
    return game.ksJamPulseHitFactor(enemy);
}

float KsAirstrikeLogic::speedFactor(const Game& game, std::size_t enemy) {
    return game.ksJamPulseSpeedFactor(enemy);
}

int KsAirstrikeLogic::napalmSlot(const Game& game) {
    for (int slot = 0; slot < KILLSTREAK_SLOTS; ++slot) {
        if (game.loadout_.killstreaks[static_cast<std::size_t>(slot)] == KillstreakKind::Napalm &&
            (game.s_.player.streakReadyMask & static_cast<std::uint8_t>(1u << slot)) != 0u) {
            return slot;
        }
    }
    return -1;
}

int KsAirstrikeLogic::a10Slot(const Game& game) {
    for (int slot = 0; slot < KILLSTREAK_SLOTS; ++slot) {
        if (game.loadout_.killstreaks[static_cast<std::size_t>(slot)] == KillstreakKind::A10Strafe &&
            (game.s_.player.streakReadyMask & static_cast<std::uint8_t>(1u << slot)) != 0u) {
            return slot;
        }
    }
    return -1;
}

std::vector<float> KsAirstrikeLogic::napalmHeights(const Game& game, std::size_t zone) {
    const auto& h = game.ksAirstrikeWorld_.napalmHeights;
    return zone < h.size() ? h[zone] : std::vector<float>{};
}

bool KsAirstrikeLogic::busy(const Game& game, bool client) {
    const PlayerState& s = game.s_.player;
    const bool knife = client ? s.knifeRatio > 0.0f : game.p_.knifeTime >= 0.0f;
    return s.mantling || knife || s.grenadeInHand != 0 || s.plateRatio > 0.0f || s.stimRatio > 0.0f ||
           s.revivingRatio > 0.0f || s.mortarAiming;
}

void KsAirstrikeLogic::updateTarget(Game& game) {
    PlayerState& s = game.s_.player;
    KsAirstrikePlayer& k = s.ksAirstrike;
    if (!k.tabletOpen()) {
        k.napalmTargetValid = false;
        k.napalmRoofBlocked = false;
        return;
    }
    const NapalmMapBounds b = napalmMapBounds(game.map_);
    k.napalmTargetPos = {std::clamp(s.pos.x, b.minX, b.maxX), s.pos.y, std::clamp(s.pos.z, b.minZ, b.maxZ)};
    k.napalmDir = s.yaw;
    k.napalmTargetValid = true;
    k.napalmRoofBlocked = false;
}

void KsAirstrikeLogic::endAiming(Game& game, float cooldown) {
    KsAirstrikePlayer& k = game.s_.player.ksAirstrike;
    k.napalmAiming = false;
    k.a10Aiming = false;
    k.napalmTargetValid = false;
    k.napalmRoofBlocked = false;
    game.p_.ksAirstrike.napalmSlot = -1;
    if (cooldown > 0.0f) game.p_.equipmentCooldown = std::max(game.p_.equipmentCooldown, cooldown);
}

void KsAirstrikeLogic::drawDesignator(Game& game, int slot, bool isA10) {
    PlayerState& s = game.s_.player;
    s.ksAirstrike.napalmAiming = !isA10;
    s.ksAirstrike.a10Aiming = isA10;
    game.p_.ksAirstrike.napalmSlot = slot;
    s.adsRatio = 0.0f;
    s.knifeEquipped = false;
    s.inspect = 0.0f;
    game.s_.weapon.reloading = false;
    game.s_.weapon.reloadRatio = 0.0f;
    game.p_.reloadRem = 0.0f;
    game.p_.switchTarget = -1;
    s.swapRatio = 0.0f;
    game.p_.equipmentCooldown = std::max(game.p_.equipmentCooldown, 2.0f * DT);
    game.p_.ksAirstrike.prevFieldCharge = s.fieldCharge;
    updateTarget(game);
}

void KsAirstrikeLogic::confirm(Game& game, int slot, bool isA10) {
    PlayerState& s = game.s_.player;
    const KsAirstrikePlayer& k = s.ksAirstrike;
    KsAirstrikeWorld& w = game.s_.fieldKs.airstrike;

    if (isA10) {
        const A10StrafeValues& aw = game.values_->killstreaks.a10;
        while (w.a10Runs.size() >= MAX_A10_RUNS) {
            w.a10Runs.erase(w.a10Runs.begin());
        }
        A10StrafeRun r;
        r.owner = static_cast<std::int8_t>(game.activePlayer_);
        r.center = k.napalmTargetPos;
        r.dir = k.napalmDir;
        r.length = std::max(aw.length, 4.0f);
        r.width = std::max(aw.width, 2.0f);
        r.warning = std::max(aw.warningTime, 0.2f);
        r.age = 0.0f;
        r.duration = std::max(aw.strafeDuration, 0.15f);
        w.a10Runs.push_back(r);

        s.streakReadyMask = static_cast<std::uint8_t>(s.streakReadyMask & ~(1u << slot));

        game.emit(EventKind::A10Call, r.center, r.length);
        game.events_.back().player = r.owner;
        game.events_.back().direction = lookDirection(r.dir, 0.0f);
        endAiming(game, 0.25f);
        return;
    }

    const NapalmValues& nw = game.values_->killstreaks.napalm;
    auto& heights = game.ksAirstrikeWorld_.napalmHeights;
    heights.resize(w.napalm.size());
    while (w.napalm.size() >= MAX_NAPALM_ZONES) {
        w.napalm.erase(w.napalm.begin());
        heights.erase(heights.begin());
    }

    NapalmZone z;
    z.owner = static_cast<std::int8_t>(game.activePlayer_);
    z.center = k.napalmTargetPos;
    z.dir = k.napalmDir;
    z.length = std::max(nw.length, 1.0f);
    z.width = std::max(nw.width, 1.0f);
    z.warning = std::max(nw.warningTime, 0.2f);
    z.age = 0.0f;
    z.duration = std::max(nw.duration, 0.5f);

    const int nl = napalmCellsAlong(z), nq = napalmCellsAcross(z);
    std::vector<float> h(static_cast<std::size_t>(nl * nq), z.center.y);
    for (int i = 0; i < nl; ++i) {
        for (int j = 0; j < nq; ++j) {
            const Vec3 c = napalmCellCenter(z, i, j);
            const RayHit t =
                game.physics_.raycast(Vec3{c.x, z.center.y + 30.0f, c.z}, Vec3{0.0f, -1.0f, 0.0f}, 60.0f);
            if (t.hit) h[static_cast<std::size_t>(i * nq + j)] = t.pos.y;
        }
    }
    w.napalm.push_back(z);
    heights.push_back(std::move(h));

    s.streakReadyMask = static_cast<std::uint8_t>(s.streakReadyMask & ~(1u << slot));

    game.emit(EventKind::NapalmCall, z.center, z.length);
    game.events_.back().direction = lookDirection(z.dir, 0.0f);
    endAiming(game, 0.25f);
}

bool KsAirstrikeLogic::handleAiming(Game& game, const Input& e) {
    PlayerState& s = game.s_.player;
    if (!s.ksAirstrike.tabletOpen()) return false;
    const bool isA10 = s.ksAirstrike.a10Aiming;
    const int slot = isA10 ? a10Slot(game) : napalmSlot(game);
    if (slot < 0 || busy(game, false)) {
        endAiming(game, 0.0f);
        return true;
    }
    const std::uint32_t prev = game.p_.prevButtons;
    if (!s.ksJuggernaut.suitActive && newlyPressed(e.buttons, prev, BTN_FIELD_UPGRADE) &&
        (s.fieldCharge >= 0.999f || game.p_.ksAirstrike.prevFieldCharge - s.fieldCharge > 0.5f)) {
        endAiming(game, 0.0f);
        return false;
    }
    if (mortarKeyPressed(game, e)) {
        endAiming(game, 0.0f);
        return false;
    }
    updateTarget(game);
    game.p_.equipmentCooldown = std::max(game.p_.equipmentCooldown, 2.0f * DT);
    game.p_.ksAirstrike.prevFieldCharge = s.fieldCharge;

    const bool cancel = newlyPressed(e.buttons, prev, BTN_AIM) ||
                        newlyPressed(e.buttons, prev, STREAK_KEYS[static_cast<std::size_t>(slot)]) ||
                        newlyPressed(e.buttons, prev, BTN_WEAPON_1) ||
                        newlyPressed(e.buttons, prev, BTN_WEAPON_2) ||
                        newlyPressed(e.buttons, prev, BTN_WEAPON_3) ||
                        newlyPressed(e.buttons, prev, BTN_WEAPON_SWAP) ||
                        newlyPressed(e.buttons, prev, BTN_EQUIP_KNIFE);
    if (cancel) {
        endAiming(game, 0.18f);
        game.emit(EventKind::WeaponDraw, game.eye());
        return true;
    }
    if (e.hasNapalmOrder) {
        const NapalmMapBounds b = napalmMapBounds(game.map_);
        const float tx = std::clamp(std::isfinite(e.napalmX) ? e.napalmX : s.pos.x, b.minX, b.maxX);
        const float tz = std::clamp(std::isfinite(e.napalmZ) ? e.napalmZ : s.pos.z, b.minZ, b.maxZ);
        const float dir = std::isfinite(e.napalmDir) ? e.napalmDir : s.yaw;
        float ty = 0.0f;
        const RayHit ground = game.physics_.raycast(Vec3{tx, 35.0f, tz}, Vec3{0.0f, -1.0f, 0.0f}, 70.0f);
        if (ground.hit) ty = ground.pos.y;
        s.ksAirstrike.napalmTargetPos = {tx, ty, tz};
        s.ksAirstrike.napalmDir = dir;
        s.ksAirstrike.napalmTargetValid = true;
        s.ksAirstrike.napalmRoofBlocked = false;
        confirm(game, slot, isA10);
    }
    return true;
}

bool KsAirstrikeLogic::mortarKeyPressed(const Game& game, const Input& e) {
    for (int slot = 0; slot < KILLSTREAK_SLOTS; ++slot) {
        if (game.loadout_.killstreaks[static_cast<std::size_t>(slot)] == KillstreakKind::MortarStrike &&
            (game.s_.player.streakReadyMask & static_cast<std::uint8_t>(1u << slot)) != 0u &&
            newlyPressed(e.buttons, game.p_.prevButtons, STREAK_KEYS[static_cast<std::size_t>(slot)])) {
            return true;
        }
    }
    return false;
}

bool KsAirstrikeLogic::startJamPulse(Game& game) {
    KsAirstrikeWorld& w = game.s_.fieldKs.airstrike;
    if (w.jammerIncoming > 0.0f) return false;
    const JammerPulseValues& sw = game.values_->killstreaks.jammerPulse;
    w.jammerIncoming = std::max(sw.warningTime, 0.1f);
    w.jammerOwner = static_cast<std::int8_t>(game.activePlayer_);
    game.emit(EventKind::JammerPulseIncoming, game.s_.player.pos, w.jammerIncoming);
    return true;
}

void KsAirstrikeLogic::triggerPulse(Game& game) {
    const JammerPulseValues& sw = game.values_->killstreaks.jammerPulse;
    KsAirstrikeWorld& w = game.s_.fieldKs.airstrike;
    std::vector<float>& debuff = game.ksAirstrikeWorld_.enemyDebuff;
    debuff.resize(std::max(debuff.size(), game.s_.soldiers.size()), 0.0f);
    int affected = 0;
    for (std::size_t i = 0; i < game.s_.soldiers.size(); ++i) {
        SoldierState& g = game.s_.soldiers[i];
        Game::SoldierInternal& in = game.soldiers_[i];
        if (!g.alive || g.dummy || in.free) continue;
        const float f = isBossEnemy(g.type) ? std::clamp(sw.bossFactor, 0.0f, 1.0f) : 1.0f;
        const float stun = std::max(sw.stunDuration, 0.0f) * f;
        const float deb = std::max(sw.debuffDuration, 0.0f) * f;
        if (stun > 0.0f) {
            g.blinded = std::max(g.blinded, stun);
            in.flashlightTime = 0.0f;
            if (game.map_.waves) game.navForSoldier(i).stopAgent(in.agent);
        }
        debuff[i] = std::max(debuff[i], deb);
        g.figure.flinch = 1.0f;
        switch (g.type) {
        case EnemyType::Shieldbearer:
            in.staggerTimer = std::max(in.staggerTimer, std::max(stun, game.values_->shieldbearer.staggerFlash));
            g.shieldOpen = std::max(g.shieldOpen, 0.85f);
            break;
        case EnemyType::Juggernaut:
            in.aimTimer = 0.0f;
            in.inBurst = 0;
            in.shotTimer = 0.0f;
            in.pause = std::max(in.pause, std::max(game.values_->juggernaut.cooldown, stun));
            break;
        case EnemyType::Sniper:
        case EnemyType::Grenadier:
            in.aimTimer = 0.0f;
            break;
        default:
            break;
        }
        ++affected;
    }
    w.jammerRemaining = std::max(sw.debuffDuration, 0.0f);
    game.emit(EventKind::JammerPulseHit, JAMMER_PULSE_CENTER, std::max(sw.stunDuration, 0.0f));
    game.events_.back().player = w.jammerOwner;
    game.events_.back().value = affected;
}

void KsAirstrikeLogic::tickJamPulse(Game& game) {
    KsAirstrikeWorld& w = game.s_.fieldKs.airstrike;
    std::vector<float>& debuff = game.ksAirstrikeWorld_.enemyDebuff;
    debuff.resize(std::max(debuff.size(), game.s_.soldiers.size()), 0.0f);
    for (std::size_t i = 0; i < debuff.size(); ++i) {
        if (i >= game.s_.soldiers.size() || !game.s_.soldiers[i].alive || game.soldiers_[i].free) {
            debuff[i] = 0.0f;
            continue;
        }
        debuff[i] = std::max(debuff[i] - DT, 0.0f);
    }
    w.jammerRemaining = std::max(w.jammerRemaining - DT, 0.0f);
    if (w.jammerIncoming > 0.0f) {
        w.jammerIncoming -= DT;
        if (w.jammerIncoming <= 0.0f) {
            w.jammerIncoming = 0.0f;
            triggerPulse(game);
        }
    }
    w.jammerMask.clear();
    const std::size_t n = std::min(debuff.size(), MAX_JAMMER_MASK_BYTES * 8);
    for (std::size_t i = 0; i < n; ++i) {
        if (debuff[i] <= 0.0f) continue;
        if (w.jammerMask.size() <= i / 8) w.jammerMask.resize(i / 8 + 1, 0u);
        w.jammerMask[i / 8] = static_cast<std::uint8_t>(w.jammerMask[i / 8] | (1u << (i % 8)));
    }
    if (w.jammerIncoming <= 0.0f && w.jammerRemaining <= 0.0f && w.jammerMask.empty()) w.jammerOwner = -1;
}

bool KsAirstrikeLogic::standingInCarpet(const NapalmZone& z, const std::vector<float>& heights, Vec3 feet) {
    const NapalmAxes c = napalmCoord(z, feet);
    if (std::fabs(c.along) > 0.5f * z.length || std::fabs(c.across) > 0.5f * z.width) return false;
    const int nl = napalmCellsAlong(z), nq = napalmCellsAcross(z);
    const int i = std::clamp(static_cast<int>((c.along + 0.5f * z.length) / z.length * static_cast<float>(nl)), 0, nl - 1);
    const int j = std::clamp(static_cast<int>((c.across + 0.5f * z.width) / z.width * static_cast<float>(nq)), 0, nq - 1);
    const std::size_t idx = static_cast<std::size_t>(i * nq + j);
    const float h = idx < heights.size() ? heights[idx] : z.center.y;
    return feet.y >= h - NAPALM_HEIGHT_BELOW && feet.y <= h + NAPALM_HEIGHT_ABOVE;
}

void KsAirstrikeLogic::tickNapalm(Game& game) {
    KsAirstrikeWorld& w = game.s_.fieldKs.airstrike;
    const NapalmValues& nw = game.values_->killstreaks.napalm;
    auto& heights = game.ksAirstrikeWorld_.napalmHeights;
    heights.resize(w.napalm.size());
    std::vector<float>& burn = game.ksAirstrikeWorld_.enemyBurn;
    std::vector<std::int8_t>& burnOwner = game.ksAirstrikeWorld_.enemyBurnOwner;
    burn.resize(std::max(burn.size(), game.s_.soldiers.size()), 0.0f);
    burnOwner.resize(burn.size(), static_cast<std::int8_t>(-1));
    std::vector<std::uint8_t> inCarpet(game.s_.soldiers.size(), 0u);

    int reports = 0;
    for (std::size_t k = 0; k < w.napalm.size();) {
        NapalmZone& z = w.napalm[k];
        if (z.warning > 0.0f) {
            z.warning -= DT;
            if (z.warning > 0.0f) {
                ++k;
                continue;
            }
            z.warning = 0.0f;
            z.age = 0.0f;
            game.emit(EventKind::NapalmImpact, z.center, z.length);
            game.events_.back().player = z.owner;
            game.events_.back().direction = lookDirection(z.dir, 0.0f);
        } else {
            const float prev = z.age;
            z.age += DT;
            if (std::floor(prev / NAPALM_CRACKLE_INTERVAL) != std::floor(z.age / NAPALM_CRACKLE_INTERVAL) &&
                z.age < z.duration - 0.5f) {
                game.emit(EventKind::NapalmBurn, z.center, 1.0f);
                game.events_.back().player = z.owner;
                game.events_.back().value = 1;
            }
        }
        if (z.age >= z.duration) {
            w.napalm.erase(w.napalm.begin() + static_cast<std::ptrdiff_t>(k));
            heights.erase(heights.begin() + static_cast<std::ptrdiff_t>(k));
            continue;
        }
        const NapalmZone zl = z;
        const std::vector<float> fh = heights[k];

        {
            const Game::PlayerContextScope ctx(game, zl.owner);
            const Game::SourceScope source(game.source_, {KillSource::Killstreak, static_cast<int>(KillstreakKind::Napalm)});
            const float dmg = std::max(nw.damagePerSec, 0.0f) * DT;
            for (std::size_t i = 0; i < game.s_.soldiers.size(); ++i) {
                SoldierState& g = game.s_.soldiers[i];
                if (!g.alive || g.dummy || game.soldiers_[i].free) continue;
                if (!napalmBurningAt(zl, g.figure.pos) || !standingInCarpet(zl, fh, g.figure.pos)) continue;
                const bool fresh = i < burn.size() && burn[i] <= 0.0f;
                if (i < burn.size()) {
                    burn[i] = NAPALM_AFTERBURN;
                    burnOwner[i] = zl.owner;
                }
                if (i < inCarpet.size()) inCarpet[i] = 1u;
                g.burning = std::max(g.burning, NAPALM_AFTERBURN);
                const Vec3 pos = g.figure.pos + Vec3{0.0f, 0.85f, 0.0f};
                if (dmg > 0.0f) {
                    game.damageSoldier(i, dmg, static_cast<int>(BodyPartKind::Chest), pos, {}, Game::HitKind::Burn,
                                       false);
                }
                if (fresh && reports < NAPALM_REPORTS_PER_TICK) {
                    ++reports;
                    game.emit(EventKind::NapalmBurn, pos, 0.6f);
                    game.events_.back().player = zl.owner;
                    game.events_.back().value = 0;
                }
            }
        }

        const float playerDmg = std::max(nw.damagePerSec, 0.0f) * std::max(nw.playerDamageFactor, 0.0f) * DT;
        if (playerDmg > 0.0f) {
            auto checkPlayer = [&]() {
                const PlayerState& s = game.s_.player;
                if (s.dead || s.bledOut || game.invulnerable_) return;
                if (napalmBurningAt(zl, s.pos) && standingInCarpet(zl, fh, s.pos)) {
                    const Game::PlayerDamageScope dmgCtx(game.playerDamage_,
                                                         {DownedCause::SelfNapalm, EnemyType::Soldier});
                    game.damagePlayer(playerDmg, zl.center);
                }
            };
            if (!game.coopActive_) {
                checkPlayer();
            } else {
                for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                    if (!game.isPlayerTargetable(p)) continue;
                    const Game::PlayerContextScope ctx(game, p);
                    checkPlayer();
                }
            }
        }
        ++k;
    }

    const float afterburnDmg = std::max(nw.damagePerSec, 0.0f) * NAPALM_AFTERBURN_DPS_FACTOR * DT;
    for (std::size_t i = 0; i < burn.size(); ++i) {
        if (burn[i] <= 0.0f) continue;
        if (i < inCarpet.size() && inCarpet[i] != 0u) continue;
        if (i >= game.s_.soldiers.size() || !game.s_.soldiers[i].alive || game.soldiers_[i].free) {
            burn[i] = 0.0f;
            burnOwner[i] = -1;
            continue;
        }
        burn[i] = std::max(burn[i] - DT, 0.0f);
        SoldierState& g = game.s_.soldiers[i];
        if (burn[i] > 0.0f) {
            g.burning = std::max(game.soldiers_[i].burnRem, burn[i]);
            if (afterburnDmg > 0.0f) {
                const Game::PlayerContextScope ctx(game, burnOwner[i] >= 0 ? static_cast<int>(burnOwner[i]) : 0);
                const Game::SourceScope source(game.source_,
                                               {KillSource::Killstreak, static_cast<int>(KillstreakKind::Napalm)});
                const Vec3 pos = g.figure.pos + Vec3{0.0f, 0.85f, 0.0f};
                game.damageSoldier(i, afterburnDmg, static_cast<int>(BodyPartKind::Chest), pos, {}, Game::HitKind::Burn,
                                   false);
            }
        } else {
            burnOwner[i] = -1;
            if (game.soldiers_[i].burnRem <= 0.0f) g.burning = 0.0f;
        }
    }
}

void KsAirstrikeLogic::tickA10Strafe(Game& game) {
    KsAirstrikeWorld& w = game.s_.fieldKs.airstrike;
    if (w.a10Runs.empty()) return;
    const A10StrafeValues& aw = game.values_->killstreaks.a10;
    const float impactInterval = 4.0f * DT; // ~10 high-explosive 30mm cannon bursts across 0.65 s
    const float splashRad = std::max(aw.splashRadius, 1.5f);
    const float baseBurstDmg = std::max(aw.damagePerBurst, 1.0f);
    const float armorPenMult = std::max(aw.shieldArmorFactor, 1.0f);

    for (std::size_t k = 0; k < w.a10Runs.size();) {
        A10StrafeRun& r = w.a10Runs[k];
        float prevAge = -1.0f;
        bool triggerImpact = false;
        if (r.warning > 0.0f) {
            r.warning -= DT;
            if (r.warning > 0.0f) {
                ++k;
                continue;
            }
            r.warning = 0.0f;
            r.age = 0.0f;
            triggerImpact = true;
        } else {
            prevAge = r.age;
            r.age += DT;
            if (r.age <= r.duration + 0.5f * DT &&
                std::floor(prevAge / impactInterval) != std::floor(r.age / impactInterval)) {
                triggerImpact = true;
            }
        }

        // Iconic delayed GAU-8 "BRRRRRRRT!" sonic roar (~0.35 s after impact start).
        const float brrrtDelay = std::clamp(aw.brrrtDelay, 0.05f, r.duration + 0.5f);
        if (prevAge >= 0.0f && prevAge < brrrtDelay && r.age >= brrrtDelay) {
            game.emit(EventKind::A10Brrrt, r.center, r.length);
            game.events_.back().player = r.owner;
            game.events_.back().direction = lookDirection(r.dir, 0.0f);
        }

        if (triggerImpact && r.age <= r.duration + 0.5f * DT) {
            const float u = std::clamp(r.age / std::max(r.duration, 0.05f), 0.0f, 1.0f);
            const int stepIdx = static_cast<int>(std::floor(r.age / impactInterval + 0.001f));
            const float along = (-0.5f + u) * r.length;
            const float across = ((stepIdx % 2 == 0) ? 1.0f : -1.0f) * 0.22f * r.width;
            const Vec3 fwd{std::sin(r.dir), 0.0f, std::cos(r.dir)};
            const Vec3 right{-fwd.z, 0.0f, fwd.x};
            Vec3 impactPos = r.center + fwd * along + right * across;
            const RayHit ground =
                game.physics_.raycast(Vec3{impactPos.x, r.center.y + 30.0f, impactPos.z}, Vec3{0.0f, -1.0f, 0.0f}, 60.0f);
            if (ground.hit) impactPos.y = ground.pos.y;

            game.emit(EventKind::A10Impact, impactPos, splashRad);
            game.events_.back().value = EXPLOSION_A10;
            game.events_.back().player = r.owner;
            game.events_.back().direction = lookDirection(r.dir, -0.35f);

            const A10StrafeRun rl = r;
            const Game::PlayerContextScope ctx(game, rl.owner);
            const Game::SourceScope source(game.source_,
                                           {KillSource::Killstreak, static_cast<int>(KillstreakKind::A10Strafe)});

            for (std::size_t i = 0; i < game.s_.soldiers.size(); ++i) {
                SoldierState& g = game.s_.soldiers[i];
                Game::SoldierInternal& in = game.soldiers_[i];
                if (!g.alive || g.dummy || in.free) continue;
                const Vec3 enemyPos = g.figure.pos + Vec3{0.0f, 0.9f, 0.0f};
                const float hDist = horizontalDistance(impactPos, g.figure.pos);
                const float vDist = std::fabs(g.figure.pos.y - impactPos.y);
                const NapalmAxes ax = a10RunCoord(rl, g.figure.pos);
                const bool inSweepBand =
                    (hDist <= splashRad) ||
                    (std::fabs(ax.across) <= 0.5f * rl.width + 1.0f && std::fabs(ax.along - along) <= splashRad);
                if (!inSweepBand || vDist > 4.5f) continue;

                const float effDist = std::min(hDist, splashRad);
                const float falloff = std::clamp(1.0f - 0.55f * (effDist / splashRad), 0.40f, 1.0f);
                float dmg = baseBurstDmg * falloff;
                const bool armoredOrShield =
                    g.type == EnemyType::Armored || g.type == EnemyType::Juggernaut ||
                    g.type == EnemyType::Shieldbearer || g.type == EnemyType::Pyro ||
                    g.type == EnemyType::Technician || g.type == EnemyType::CommanderVex ||
                    in.helmetRem > 0.0f || g.shieldFieldActive;
                if (armoredOrShield) {
                    dmg *= armorPenMult;
                }
                if (g.type == EnemyType::Shieldbearer) {
                    in.staggerTimer = std::max(in.staggerTimer, 2.5f);
                    g.shieldOpen = 1.0f;
                }
                const Vec3 impulse = normalized((enemyPos - impactPos) + Vec3{0.0f, 0.8f, 0.0f}) * 14.0f;
                game.damageSoldier(i, dmg, static_cast<int>(BodyPartKind::Chest), enemyPos, impulse,
                                   Game::HitKind::Explosion, armoredOrShield);
            }

            // Shred barrels and enemy technician sentries in the 30mm blast zone.
            for (std::size_t b = 0; b < game.s_.barrels.size(); ++b) {
                if (!game.s_.barrels[b].standing) continue;
                if (length(game.s_.barrels[b].pos - impactPos) <= splashRad) {
                    game.damageBarrel(b, baseBurstDmg);
                }
            }
            for (std::size_t sn = 0; sn < game.s_.sentries.size();) {
                if (length(game.s_.sentries[sn].pos - impactPos) <= splashRad + 1.0f) {
                    const std::size_t before = game.s_.sentries.size();
                    game.damageSentry(sn, baseBurstDmg * armorPenMult, impactPos, fwd);
                    if (game.s_.sentries.size() < before) continue;
                }
                ++sn;
            }

            const float selfFactor = std::max(aw.playerDamageFactor, 0.0f);
            if (selfFactor > 0.0f) {
                auto checkPlayer = [&]() {
                    const PlayerState& ps = game.s_.player;
                    if (ps.dead || ps.bledOut || game.invulnerable_) return;
                    const float d = length((ps.pos + Vec3{0.0f, 0.9f, 0.0f}) - impactPos);
                    if (d <= splashRad) {
                        const float falloff = std::clamp(1.0f - d / splashRad, 0.25f, 1.0f);
                        const Game::PlayerDamageScope dmgCtx(game.playerDamage_,
                                                             {DownedCause::SelfMortar, EnemyType::Soldier});
                        game.damagePlayer(baseBurstDmg * selfFactor * falloff, impactPos);
                    }
                };
                if (!game.coopActive_) {
                    checkPlayer();
                } else {
                    for (int p = 0; p < MAX_COOP_PLAYERS; ++p) {
                        if (!game.isPlayerTargetable(p)) continue;
                        const Game::PlayerContextScope pctx(game, p);
                        checkPlayer();
                    }
                }
            }
        }

        if (r.age >= r.duration + A10_CLIMBOUT_DURATION) {
            w.a10Runs.erase(w.a10Runs.begin() + static_cast<std::ptrdiff_t>(k));
            continue;
        }
        ++k;
    }
}

void KsAirstrikeLogic::maintainDesignators(Game& game) {
    auto check = [](PlayerState& s) {
        if (!s.ksAirstrike.tabletOpen()) return;
        if (s.dead || s.downed || s.bledOut || s.empRemaining > 0.0f) s.ksAirstrike = KsAirstrikePlayer{};
    };
    if (!game.coopActive_) {
        check(game.s_.player);
        return;
    }
    for (Game::PlayerSlot& sl : game.slots_) {
        if (sl.occupied) check(sl.player);
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Hooks
// ---------------------------------------------------------------------------------------------------------------------

bool Game::ksAirstrikeActivate(KillstreakKind kind, int slot) {
    if (kind == KillstreakKind::JammerPulse) return KsAirstrikeLogic::startJamPulse(*this);
    if (kind == KillstreakKind::Napalm || kind == KillstreakKind::A10Strafe) {
        if (KsAirstrikeLogic::busy(*this, false)) return false;
        const bool isA10 = (kind == KillstreakKind::A10Strafe);
        KsAirstrikeLogic::drawDesignator(*this, slot, isA10);
        emit(EventKind::NapalmAiming, eye());
        events_.back().value = isA10 ? 1 : 0;
        emit(EventKind::WeaponDraw, eye());
        return false;
    }
    return false;
}

bool Game::ksAirstrikeAiming(const Input& e) {
    return KsAirstrikeLogic::handleAiming(*this, e);
}

void Game::ksAirstrikeWorldTick() {
    KsAirstrikeLogic::maintainDesignators(*this);
    KsAirstrikeLogic::tickJamPulse(*this);
    KsAirstrikeLogic::tickNapalm(*this);
    KsAirstrikeLogic::tickA10Strafe(*this);
}

float Game::ksJamPulseHitFactor(std::size_t enemy) const {
    if (KsAirstrikeLogic::debuffRem(*this, enemy) <= 0.0f) return 1.0f;
    return std::clamp(values_->killstreaks.jammerPulse.accuracyFactor, 0.0f, 1.0f);
}

float Game::ksJamPulseSpeedFactor(std::size_t enemy) const {
    if (KsAirstrikeLogic::debuffRem(*this, enemy) <= 0.0f) return 1.0f;
    return std::clamp(values_->killstreaks.jammerPulse.speedFactor, 0.1f, 1.0f);
}

void Game::ksAirstrikeClientPrediction(const Input& e) {
    if (!map_.waves) return;
    PlayerState& s = s_.player;
    KsAirstrikePlayer& k = s.ksAirstrike;
    if (s.dead || s.downed || s.bledOut || s.empRemaining > 0.0f) {
        if (k.tabletOpen()) KsAirstrikeLogic::endAiming(*this, 0.0f);
        return;
    }
    if (k.tabletOpen()) {
        const bool isA10 = k.a10Aiming;
        const int slot = isA10 ? KsAirstrikeLogic::a10Slot(*this) : KsAirstrikeLogic::napalmSlot(*this);
        if (slot < 0 || KsAirstrikeLogic::busy(*this, true)) {
            KsAirstrikeLogic::endAiming(*this, 0.0f);
            return;
        }
        if (!s.ksJuggernaut.suitActive && newlyPressed(e.buttons, p_.prevButtons, BTN_FIELD_UPGRADE) &&
            s.fieldCharge >= 0.999f) {
            KsAirstrikeLogic::endAiming(*this, 0.0f);
            return;
        }
        KsAirstrikeLogic::updateTarget(*this);
        p_.equipmentCooldown = std::max(p_.equipmentCooldown, 2.0f * DT);
        const bool cancel = newlyPressed(e.buttons, p_.prevButtons, BTN_AIM) ||
                            newlyPressed(e.buttons, p_.prevButtons, STREAK_KEYS[static_cast<std::size_t>(slot)]) ||
                            newlyPressed(e.buttons, p_.prevButtons, BTN_WEAPON_1) ||
                            newlyPressed(e.buttons, p_.prevButtons, BTN_WEAPON_2) ||
                            newlyPressed(e.buttons, p_.prevButtons, BTN_WEAPON_3) ||
                            newlyPressed(e.buttons, p_.prevButtons, BTN_WEAPON_SWAP) ||
                            newlyPressed(e.buttons, p_.prevButtons, BTN_EQUIP_KNIFE);
        if (cancel) {
            KsAirstrikeLogic::endAiming(*this, 0.18f);
            emit(EventKind::WeaponDraw, eye());
            return;
        }
        if (e.hasNapalmOrder) {
            KsAirstrikeLogic::endAiming(*this, 0.25f);
        }
        return;
    }
    if (s.mortarAiming || KsAirstrikeLogic::busy(*this, true)) return;
    const int nSlot = KsAirstrikeLogic::napalmSlot(*this);
    if (nSlot >= 0 && newlyPressed(e.buttons, p_.prevButtons, STREAK_KEYS[static_cast<std::size_t>(nSlot)])) {
        KsAirstrikeLogic::drawDesignator(*this, nSlot, false);
        emit(EventKind::WeaponDraw, eye());
        return;
    }
    const int aSlot = KsAirstrikeLogic::a10Slot(*this);
    if (aSlot >= 0 && newlyPressed(e.buttons, p_.prevButtons, STREAK_KEYS[static_cast<std::size_t>(aSlot)])) {
        KsAirstrikeLogic::drawDesignator(*this, aSlot, true);
        emit(EventKind::WeaponDraw, eye());
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Network (Protocol v14+ / v27 A-10 Strafe)
// ---------------------------------------------------------------------------------------------------------------------

std::uint8_t ksAirstrikeTeammateBits(const KsAirstrikePlayer& s) {
    return static_cast<std::uint8_t>(s.tabletOpen() ? 1u : 0u);
}

bool hasKsAirstrikePlayer(const KsAirstrikePlayer& s) {
    return s.tabletOpen();
}

void writeKsAirstrikePlayer(Writer& w, const KsAirstrikePlayer& s) {
    w.u8(static_cast<std::uint8_t>((s.napalmAiming ? 1u : 0u) | (s.napalmTargetValid ? 2u : 0u) |
                                   (s.napalmRoofBlocked ? 4u : 0u) | (s.a10Aiming ? 8u : 0u)));
    w.pos16(s.napalmTargetPos);
    w.i16(packAngle16(s.napalmDir));
}

bool readKsAirstrikePlayer(Reader& r, KsAirstrikePlayer& s) {
    s = KsAirstrikePlayer{};
    std::uint8_t f = 0;
    std::int16_t g = 0;
    if (!r.u8(f) || !r.pos16(s.napalmTargetPos) || !r.i16(g)) return false;
    s.napalmAiming = (f & 1u) != 0u;
    s.napalmTargetValid = (f & 2u) != 0u;
    s.napalmRoofBlocked = (f & 4u) != 0u;
    s.a10Aiming = (f & 8u) != 0u;
    s.napalmDir = unpackAngle16(g);
    return true;
}

bool hasKsAirstrikeWorld(const KsAirstrikeWorld& w) {
    return w.jammerIncoming > 0.0f || w.jammerRemaining > 0.0f || !w.jammerMask.empty() || !w.napalm.empty() ||
           !w.a10Runs.empty();
}

void writeKsAirstrikeWorld(Writer& w, const KsAirstrikeWorld& world) {
    const bool jam = world.jammerIncoming > 0.0f || world.jammerRemaining > 0.0f;
    const std::size_t maskN = std::min(world.jammerMask.size(), MAX_JAMMER_MASK_BYTES);
    const std::size_t a10N = std::min(world.a10Runs.size(), MAX_A10_RUNS);
    w.u8(static_cast<std::uint8_t>((jam ? 1u : 0u) | (maskN > 0 ? 2u : 0u) | (a10N > 0 ? 4u : 0u)));
    if (jam) {
        w.u16(packHundredths16(world.jammerIncoming));
        w.u16(packHundredths16(world.jammerRemaining));
        w.i8(world.jammerOwner);
    }
    if (maskN > 0) {
        w.u8(static_cast<std::uint8_t>(maskN));
        for (std::size_t i = 0; i < maskN; ++i) w.u8(world.jammerMask[i]);
    }
    const std::size_t n = std::min(world.napalm.size(), MAX_NAPALM_ZONES);
    w.u8(static_cast<std::uint8_t>(n));
    for (std::size_t i = 0; i < n; ++i) {
        const NapalmZone& z = world.napalm[i];
        w.i8(z.owner);
        w.pos16(z.center);
        w.i16(packAngle16(z.dir));
        w.u8(static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(z.length, 0.0f, 63.75f) * 4.0f), 0l, 255l)));
        w.u8(static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(z.width, 0.0f, 63.75f) * 4.0f), 0l, 255l)));
        w.u16(packHundredths16(z.warning));
        w.u16(packHundredths16(z.age));
        w.u16(static_cast<std::uint16_t>(std::clamp(std::lround(std::clamp(z.duration, 0.0f, 6500.0f) * 10.0f), 0l, 65000l)));
    }
    if (a10N > 0) {
        w.u8(static_cast<std::uint8_t>(a10N));
        for (std::size_t i = 0; i < a10N; ++i) {
            const A10StrafeRun& r = world.a10Runs[i];
            w.i8(r.owner);
            w.pos16(r.center);
            w.i16(packAngle16(r.dir));
            w.u8(static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(r.length, 0.0f, 63.75f) * 4.0f), 0l, 255l)));
            w.u8(static_cast<std::uint8_t>(std::clamp(std::lround(std::clamp(r.width, 0.0f, 63.75f) * 4.0f), 0l, 255l)));
            w.u16(packHundredths16(r.warning));
            w.u16(packHundredths16(r.age));
            w.u16(packHundredths16(r.duration));
        }
    }
}

bool readKsAirstrikeWorld(Reader& r, KsAirstrikeWorld& world) {
    world = KsAirstrikeWorld{};
    std::uint8_t f = 0;
    if (!r.u8(f)) return false;
    if ((f & 1u) != 0u) {
        std::uint16_t app = 0, rem = 0;
        if (!r.u16(app) || !r.u16(rem) || !r.i8(world.jammerOwner)) return false;
        world.jammerIncoming = unpackHundredths16(app);
        world.jammerRemaining = unpackHundredths16(rem);
    }
    if ((f & 2u) != 0u) {
        std::uint8_t m = 0;
        if (!r.u8(m) || m > MAX_JAMMER_MASK_BYTES) return false;
        world.jammerMask.resize(m);
        for (std::uint8_t& b : world.jammerMask) {
            if (!r.u8(b)) return false;
        }
    }
    std::uint8_t n = 0;
    if (!r.u8(n) || n > MAX_NAPALM_ZONES) return false;
    world.napalm.resize(n);
    for (NapalmZone& z : world.napalm) {
        std::int16_t g = 0;
        std::uint8_t l4 = 0, w4 = 0;
        std::uint16_t warn = 0, age = 0, dur = 0;
        if (!r.i8(z.owner) || !r.pos16(z.center) || !r.i16(g) || !r.u8(l4) || !r.u8(w4) || !r.u16(warn) ||
            !r.u16(age) || !r.u16(dur)) {
            return false;
        }
        z.dir = unpackAngle16(g);
        z.length = static_cast<float>(l4) * 0.25f;
        z.width = static_cast<float>(w4) * 0.25f;
        z.warning = unpackHundredths16(warn);
        z.age = unpackHundredths16(age);
        z.duration = static_cast<float>(dur) * 0.1f;
    }
    if ((f & 4u) != 0u) {
        std::uint8_t na = 0;
        if (!r.u8(na) || na > MAX_A10_RUNS) return false;
        world.a10Runs.resize(na);
        for (A10StrafeRun& ar : world.a10Runs) {
            std::int16_t g = 0;
            std::uint8_t l4 = 0, w4 = 0;
            std::uint16_t warn = 0, age = 0, dur = 0;
            if (!r.i8(ar.owner) || !r.pos16(ar.center) || !r.i16(g) || !r.u8(l4) || !r.u8(w4) || !r.u16(warn) ||
                !r.u16(age) || !r.u16(dur)) {
                return false;
            }
            ar.dir = unpackAngle16(g);
            ar.length = static_cast<float>(l4) * 0.25f;
            ar.width = static_cast<float>(w4) * 0.25f;
            ar.warning = unpackHundredths16(warn);
            ar.age = unpackHundredths16(age);
            ar.duration = unpackHundredths16(dur);
        }
    }
    return true;
}

} // namespace milly
