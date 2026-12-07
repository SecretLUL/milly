// Scene frame, core: buildSceneFrame/buildGame (everything needed for a scene frame), camera, laser, projection,
// and point queries on the weapon in hand (ejectionPoint, magazinePoint, muzzlePoint).
// Other parts: scene_frame_figures.cpp (enemies, teammates, their weapons, lobby figure), scene_frame_weapon.cpp
// (weapon in hand), scene_frame_workbench.cpp (workbench, table loadout, test image); shared: scene_frame_internal.h.
#include "client/scene_frame.h"
#include "client/color.h"
#include "client/effects.h"

#include "client/industrial_world.h"
#include "client/killhouse_world.h"
#include "client/scene_extras.h"
#include "client/scene_frame_internal.h"
#include "client/weapon_model.h"
#include "core/figures.h"
#include "core/progress.h"
#include "core/net.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <string>

namespace milly {

using namespace scene_internal;

namespace {

constexpr unsigned int COLOR_CUBE = 0xE67E22;

// Figures of the stress test (M0.5).
unsigned int stressColor(BodyPartKind kind) {
    switch (kind) {
    case BodyPartKind::Head: return 0xD2A27C;
    case BodyPartKind::Helmet: return 0x2F3A2B;
    case BodyPartKind::Chest: return 0x55683F;
    case BodyPartKind::Hips: return 0x3A4630;
    case BodyPartKind::UpperArmLeft:
    case BodyPartKind::UpperArmRight: return 0x4C5E3A;
    case BodyPartKind::LowerArmLeft:
    case BodyPartKind::LowerArmRight: return 0x5E7046;
    case BodyPartKind::ThighLeft:
    case BodyPartKind::ThighRight: return 0x424E36;
    case BodyPartKind::ShinLeft:
    case BodyPartKind::ShinRight: return 0x394430;
    case BodyPartKind::FootLeft:
    case BodyPartKind::FootRight: return 0x1D1D1B;
    case BodyPartKind::Weapon: return 0x141414;
    }
    return 0xFF00FF;
}

constexpr BodyPartKind PART_ORDER[PARTS_PER_FIGURE] = {
    BodyPartKind::Head,        BodyPartKind::Helmet,       BodyPartKind::Chest,        BodyPartKind::Hips,
    BodyPartKind::UpperArmLeft, BodyPartKind::LowerArmLeft, BodyPartKind::UpperArmRight, BodyPartKind::LowerArmRight,
    BodyPartKind::ThighLeft,   BodyPartKind::ShinLeft,     BodyPartKind::FootLeft,     BodyPartKind::ThighRight,
    BodyPartKind::ShinRight,   BodyPartKind::FootRight,    BodyPartKind::Weapon};

// The loadout (as text from the lobby) of the teammate in this slot, or nullptr (unknown).
const std::string* teammateLoadout(const LiveLook& live, int slot) {
    if (!live.coopLobby || slot < 0 || slot >= MAX_COOP_PLAYERS) return nullptr;
    const LobbyPlayerInfo& info = live.coopLobby->players[static_cast<std::size_t>(slot)];
    return info.occupied ? &info.loadoutText : nullptr;
}

// Player profile: skin and accessories of the teammate in this slot (from lobby; unknown = default).
Appearance teammateAppearance(const Values& values, const LiveLook& live, int slot) {
    if (!live.coopLobby || slot < 0 || slot >= MAX_COOP_PLAYERS) return {};
    const LobbyPlayerInfo& info = live.coopLobby->players[static_cast<std::size_t>(slot)];
    return info.occupied ? appearanceFromNet(values, info.appearance) : Appearance{};
}

Build computeTeammateBuild(const Values& values, int slot, int activeClass, bool isLoaner, std::uint32_t loanerSeed,
                           const PacketLobbyState* lobby) {
    const WeaponClass weaponClass = static_cast<WeaponClass>(std::clamp(activeClass, 0, WEAPON_COUNT - 1));
    if (isLoaner && loanerSeed != 0u) {
        return generateRentalWeaponBuild(values, weaponClass, loanerSeed);
    }
    if (lobby && slot >= 0 && slot < MAX_COOP_PLAYERS) {
        const LobbyPlayerInfo& info = lobby->players[static_cast<std::size_t>(slot)];
        if (info.occupied && !info.loadoutText.empty()) {
            const Loadout loadout = loadoutFromText(info.loadoutText);
            return loadout.buildOf(weaponClass);
        }
    }
    return Build{};
}

bool spectatorActiveIsDownedBackup(const Values& values, const SpectatorState& sp, const PacketLobbyState* lobby) {
    if (!sp.player.downed || sp.activeWeapon != 1 ||
        sp.weapon.weaponClass != static_cast<int>(WeaponClass::Pistol)) {
        return false;
    }
    const bool looksStockGlock = (sp.weapon.magazine == values.pistol.magazine &&
                                  sp.weapon.underbarrelKind == 0 && sp.weapon.fireMode == FIRE_MODE_SEMI);
    if (sp.player.hasRentalWeapon && sp.player.rentalWeaponSeed != 0u && sp.player.rentalWeaponSlot == 1) {
        return looksStockGlock;
    }
    if (lobby && sp.slot >= 0 && sp.slot < MAX_COOP_PLAYERS) {
        const LobbyPlayerInfo& info = lobby->players[static_cast<std::size_t>(sp.slot)];
        if (info.occupied && !info.loadoutText.empty()) {
            return !isPistol(loadoutFromText(info.loadoutText).secondary);
        }
    }
    return false;
}

// A thin, glowing box from a to b.
void beam(std::vector<Instance>& instances, Vec3 a, Vec3 b, float thickness, unsigned int color) {
    const Vec3 d = b - a;
    const float l = length(d);
    if (l < 0.05f) return;
    const Vec3 z = d * (1.0f / l);
    Vec3 x = cross(Vec3{0.0f, 1.0f, 0.0f}, z);
    x = length(x) < 0.01f ? Vec3{1.0f, 0.0f, 0.0f} : normalized(x);
    const Vec3 y = cross(z, x);
    const Vec3 mid = (a + b) * 0.5f;
    Mat4 m;
    m.m[0] = x.x * thickness, m.m[1] = x.y * thickness, m.m[2] = x.z * thickness;
    m.m[4] = y.x * thickness, m.m[5] = y.y * thickness, m.m[6] = y.z * thickness;
    m.m[8] = z.x * l, m.m[9] = z.y * l, m.m[10] = z.z * l;
    m.m[12] = mid.x, m.m[13] = mid.y, m.m[14] = mid.z;
    instances.push_back(makeInstance(m, color, InstanceKind::Emissive));
}

// Scope Glint (24.11.2026): When a sniper aims at the camera, their scope glints. This is the warning before
// the shot. The game core only raises the rifle fully into aim when aiming (during cycling and running it
// lowers it); the renderer detects this, even in co-op, because aim pose is in the snapshot.
// The glint grows with distance so it remains visible even at 80 m.
void drawScopeGlint(std::vector<Instance>& instances, const SoldierState& soldier, const Mat4& weapon,
                    const CameraData& camera, float time) {
    if (soldier.figure.aim < 0.8f || soldier.blinded > 0.3f) return;
    const Vec3 fwd = normalized(Vec3{weapon.m[8], weapon.m[9], weapon.m[10]});
    const Vec3 lens = transformPoint(weapon, {0.0f, 0.95f, 0.12f});
    const Vec3 toCam = camera.eye - lens;
    const float dist = length(toCam);
    if (dist < 1.5f) return;
    const Vec3 toDir = toCam * (1.0f / dist);
    const float facing = dot(fwd, toDir);
    if (facing < 0.93f) return; // only when the rifle points roughly at the camera (~20 degrees)
    const float strength = smoothstep((soldier.figure.aim - 0.8f) / 0.15f) * smoothstep((facing - 0.93f) / 0.04f);
    const float flicker = 0.82f + 0.18f * std::sin(time * 23.0f + 2.1f * lens.x);
    // Half-width of the star: grows with distance so it stays roughly the same size on screen
    // (about 3% of distance, impossible to miss even at 80 m).
    const float size = std::clamp(0.03f * dist, 0.10f, 2.6f) * strength * flicker;
    if (size < 0.03f) return;
    Vec3 right = cross(Vec3{0.0f, 1.0f, 0.0f}, toDir);
    right = length(right) > 1.0e-3f ? normalized(right) : Vec3{1.0f, 0.0f, 0.0f};
    const Vec3 up = normalized(cross(toDir, right));
    const Vec3 center = lens + toDir * 0.06f; // just in front of the lens
    // A star of four rays: long horizontal, shorter vertical, plus two short diagonals and a bright core.
    const float thickness = 0.10f * size;
    beam(instances, center - right * size, center + right * size, thickness, 0xFFF6D8);
    beam(instances, center - up * (0.7f * size), center + up * (0.7f * size), thickness, 0xFFF6D8);
    const Vec3 diagA = (right + up) * (0.32f * size), diagB = (right - up) * (0.32f * size);
    beam(instances, center - diagA, center + diagA, 0.7f * thickness, 0xFFF6D8);
    beam(instances, center - diagB, center + diagB, 0.7f * thickness, 0xFFF6D8);
    instances.push_back(makeInstance(translation(center) * scaling({0.3f * size, 0.3f * size, 0.3f * size}),
                                     0xFFFFFF, InstanceKind::Emissive));
}

// How far does the laser reach? Ray from the eye in view direction (screen center, i.e. at the
// crosshair) against what is visible: map blocks, standing barrels, and living
// figures. Because this is recomputed every frame, the dot always sits on the crosshair,
// even when the mouse moves faster than the simulation tick.
float laserRange(const World& world, const GameState& s, Vec3 start, Vec3 dir, float farthest) {
    float nearest = farthest;
    auto check = [&](const Mat4& transform) {
        const float d = rayHitsBox(start, dir, transform);
        if (d >= 0.0f && d < nearest) nearest = d;
    };
    for (const Block& block : world.blocks()) check(block.modelMatrix());
    for (const Barrel& barrel : s.barrels) {
        if (!barrel.standing) continue;
        const Mat4 center = translation(barrel.pos + Vec3{0.0f, 0.5f * BARREL_HEIGHT, 0.0f});
        const float w = 2.0f * BARREL_RADIUS * 0.84f; // as drawn in buildGame
        check(center * scaling({w, BARREL_HEIGHT, w}));
        check(center * rotationY(0.7854f) * scaling({w, BARREL_HEIGHT, w}));
    }
    for (const SoldierState& soldier : s.soldiers) {
        if (!soldier.alive) continue;
        const bool isVex = soldier.type == EnemyType::CommanderVex;
        const float vScale = isVex ? std::clamp(std::max(1.0f, soldier.figure.bulk), 1.0f, VEX_SCALE_MAX) : 1.0f;
        const Vec3 center = soldier.figure.pos + Vec3{0.0f, isVex ? (1.05f * vScale) : 0.9f, 0.0f};
        const float broadRadius = isVex ? (2.6f * vScale) : 2.0f;
        const float along = dot(center - start, dir);
        if (along < -broadRadius || along > nearest + broadRadius ||
            length(center - (start + dir * along)) > broadRadius) {
            continue;
        }
        const bool noHelmet = isHeavyArmored(soldier.type) && !soldier.helmet;
        for (const FigurePart& part : computePose(soldier.figure)) {
            if (part.kind == BodyPartKind::Weapon || (noHelmet && part.kind == BodyPartKind::Helmet)) continue;
            check(part.world);
        }
        if (soldier.type == EnemyType::Shieldbearer) {
            const ShieldGeometry sg = computeShield(soldier.figure, soldier.shieldOpen);
            check(sg.plateBottom);
            check(sg.plateTop);
            check(sg.plateLeft);
            check(sg.plateRight);
            if (soldier.shieldWindow) check(sg.window);
        } else if (soldier.type == EnemyType::Pyro && soldier.tankIntact) {
            check(computePyroTank(soldier.figure).box);
        } else if (soldier.type == EnemyType::Technician && soldier.droneActive) {
            check(computeTechnicianDrone(soldier.figure).box);
        } else if (isVex) {
            const std::uint8_t mask = s.vex.active ? s.vex.moduleMask : 0x0Fu;
            if (mask & 0x01u) check(computeVexRocketPod(soldier.figure).box);
            if (mask & 0x02u) check(computeVexEnergyModule(soldier.figure, true).box);
            if (mask & 0x04u) check(computeVexEnergyModule(soldier.figure, false).box);
            if (mask & 0x08u) check(computeVexArmor(soldier.figure).box);
        }
    }
    for (const SentryState& sg : s.sentries) {
        const float w = 2.0f * SENTRY_RADIUS;
        check(translation(sg.pos + Vec3{0.0f, 0.5f * SENTRY_HEIGHT, 0.0f}) * scaling({w, SENTRY_HEIGHT, w}));
    }
    return nearest;
}

// Fine, sharp tactical laser dot: noticeably thinner and cleaner than a thick cube --
// flat beveled disc facing the camera/ray direction with a tiny bright core.
void addLocalLaserDot(std::vector<Instance>& dst, Vec3 hitPoint, Vec3 rayDir, float cameraDist,
                      unsigned int outerColor = 0xFF281C, unsigned int coreColor = 0xFFD8CC) {
    const float g = std::clamp(0.0020f * cameraDist, 0.0065f, 0.12f);
    const Vec3 z = normalized(rayDir * -1.0f);
    Vec3 x = cross(std::fabs(z.y) > 0.9f ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 1.0f, 0.0f}, z);
    x = length(x) > 1.0e-4f ? normalized(x) : Vec3{1.0f, 0.0f, 0.0f};
    const Vec3 y = cross(z, x);
    auto disc = [&](Vec3 pos, float diameter, float thickness) {
        Mat4 m;
        m.m[0] = x.x * diameter, m.m[1] = x.y * diameter, m.m[2] = x.z * diameter;
        m.m[4] = y.x * diameter, m.m[5] = y.y * diameter, m.m[6] = y.z * diameter;
        m.m[8] = z.x * thickness, m.m[9] = z.y * thickness, m.m[10] = z.z * thickness;
        m.m[12] = pos.x, m.m[13] = pos.y, m.m[14] = pos.z;
        return m;
    };
    const float thickness = std::max(0.32f * g, 0.0025f);
    const Vec3 point = hitPoint + z * std::max(0.30f * g, 0.004f);
    dst.push_back(makeInstance(disc(point, g, thickness), outerColor, InstanceKind::Emissive, Shape::Bevel));
    dst.push_back(makeInstance(disc(point + z * (0.55f * thickness), 0.48f * g, 0.55f * thickness), coreColor,
                               InstanceKind::Emissive, Shape::Bevel));
}

// Laser of a co-op teammate (25.11.2026): the dot where their view hits (like our own laser), and,
// if known, the beam from their side rail to it. Appended without shadows at the end of the world list.
void addTeammateLaser(std::vector<Instance>& dst, const World& world, const GameState& s, const CameraData& c,
                      const TeammateState& m, const Vec3* source) {
    const Values* values = world.values();
    const float standing = values ? values->player.standEyeHeight : 1.65f;
    const float crouched = values ? values->player.crouchEyeHeight : 0.95f;
    const Vec3 eye = m.pos + Vec3{0.0f, lerp(standing, crouched, smoothstep(m.crouchRatio)), 0.0f};
    const Vec3 dir = lookDirection(m.yaw, m.pitch);
    const float dist = laserRange(world, s, eye, dir, 150.0f);
    if (dist < 0.3f) return;
    const Vec3 hit = eye + dir * dist;
    const float cameraDist = length(hit - c.eye);
    addLocalLaserDot(dst, hit, dir, cameraDist);
    if (source && length(hit - *source) > 0.1f) beam(dst, *source, hit, 0.0016f, 0xFF2A1E);
}

// Practice dummies: orange like shooting range targets; the armored one wears dark-blue plates.
unsigned int dummyColor(BodyPartKind kind, bool armored) {
    switch (kind) {
    case BodyPartKind::Head: return armored ? 0x8E9AA8 : 0xE0B38A;
    case BodyPartKind::Helmet: return armored ? 0x1F3048 : 0xD8742A;
    case BodyPartKind::Chest: return armored ? 0x2B466B : 0xE08A2E;
    case BodyPartKind::Hips: return armored ? 0x243B5A : 0xC9762A;
    case BodyPartKind::UpperArmLeft:
    case BodyPartKind::UpperArmRight:
    case BodyPartKind::ThighLeft:
    case BodyPartKind::ThighRight: return 0xD9A066;
    case BodyPartKind::LowerArmLeft:
    case BodyPartKind::LowerArmRight:
    case BodyPartKind::ShinLeft:
    case BodyPartKind::ShinRight: return 0xCE9457;
    case BodyPartKind::FootLeft:
    case BodyPartKind::FootRight: return 0x5A4634;
    case BodyPartKind::Weapon: return 0x101011;
    }
    return 0xFF00FF;
}

// Flat box on a surface (for bullet marks): lies in the plane with the given normal.
Mat4 onSurface(Vec3 pos, Vec3 normal, float size, float thickness) {
    const Vec3 z = normalized(normal);
    Vec3 x = cross(std::fabs(z.y) > 0.9f ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 1.0f, 0.0f}, z);
    x = normalized(x);
    const Vec3 y = cross(z, x);
    Mat4 m;
    m.m[0] = x.x * size, m.m[1] = x.y * size, m.m[2] = x.z * size;
    m.m[4] = y.x * size, m.m[5] = y.y * size, m.m[6] = y.z * size;
    m.m[8] = z.x * thickness, m.m[9] = z.y * thickness, m.m[10] = z.z * thickness;
    m.m[12] = pos.x, m.m[13] = pos.y, m.m[14] = pos.z;
    return m;
}

// Fast cone clipping against nearby world blocks for volumetric flashlight cones.
float coneLengthAgainstWorld(const World& world, Vec3 start, Vec3 dir, float maxLen) {
    float best = maxLen;
    for (const Block& b : world.blocks()) {
        const Vec3 diff = b.center - start;
        const float r = 0.5f * length(b.size) + best;
        if (dot(diff, diff) > r * r) continue;
        const float d = rayHitsBox(start, dir, b.modelMatrix());
        if (d >= 0.15f && d < best) best = d;
    }
    return best;
}

// --- Camera: view plus recoil plus small kick ----------------------
const TeammateState* findSpectatorTarget(const GameState& s, int index) {
    std::vector<const TeammateState*> alive;
    for (const TeammateState& m : s.teammates) {
        if (m.active && !m.bledOut && !m.dead) alive.push_back(&m);
    }
    if (alive.empty()) return nullptr;
    const int n = static_cast<int>(alive.size());
    const int i = ((index % n) + n) % n;
    return alive[static_cast<std::size_t>(i)];
}

} // namespace

namespace scene_internal {

CameraData gameCameraInternal(const World& world, const GameState& s, const Settings& settings,
                              float aspectRatio, const LiveLook& live) {
    constexpr float MORTAR_ZOOM_FOV = 0.78f;
    constexpr float MINIGUN_ZOOM_FOV = 0.84f;
    const PlayerState& p = s.player;
    const ViewState& v = s.view;
    const Values* values = world.values();
    const WeaponValues* weapon = world.weapon();
    const bool ownMinigun = p.ksJuggernaut.suitActive || p.overdrive.tempWeapon == OverdriveTempWeapon::ForbiddenMinigun;
    const float adsFov = p.mortarAiming ? MORTAR_ZOOM_FOV
                                        : (ownMinigun ? MINIGUN_ZOOM_FOV : (weapon ? weapon->adsFov : 0.8f));
    const float respawnDelay = values ? values->player.restartAfterDeath : 3.0f;

    CameraData c;
    c.yaw = (live.active ? live.yaw : p.yaw) + p.recoilYaw;
    // Screen center / crosshair stays 100% locked to p.pitch + p.recoilPitch (no pitch offset from cameraKick!).
    c.pitch = std::clamp((live.active ? live.pitch : p.pitch) + p.recoilPitch, -1.55f, 1.55f);
    const float kickClamped = std::clamp(v.cameraKick, 0.0f, 3.0f);
    const float rollSign = v.cameraRoll < 0.0f ? -1.0f : 1.0f;
    c.roll = 0.0035f * v.cameraRoll + 0.0014f * kickClamped * rollSign;
    // Sniper / Kar98k bolt-action: tactile asymmetric 2-stage camera motion when cycling (lift -> pull back -> lock).
    if (weapon && (weapon->weaponClass == WeaponClass::Sniper || weapon->weaponClass == WeaponClass::Kar98k) &&
        s.weapon.pumpRatio > 0.0f && !p.knifeEquipped && !p.mortarAiming && !ownMinigun) {
        const float pr = std::clamp(s.weapon.pumpRatio, 0.0f, 1.0f);
        const float ads = smoothstep(p.adsRatio);
        const float lift = std::pow(pr, 0.72f);
        const float step = std::sin(pr * PI);
        const float afterKick = std::clamp(v.weaponKick * 0.5f, 0.0f, 1.0f);
        c.pitch -= (0.0052f * lift + 0.0020f * step * (0.4f + 0.6f * afterKick)) * ads;
        c.yaw += (0.0032f * lift - 0.0014f * step * (1.0f - afterKick)) * ads;
        c.roll += (0.017f * lift + 0.006f * step) * ads;
    }
    const float ownSlide = std::clamp(v.slideRatio, 0.0f, 1.0f);
    c.roll -= 0.042f * ownSlide * (1.0f - 0.65f * smoothstep(p.adsRatio));
    c.eye = p.pos + Vec3{0.0f, p.eyeHeight - 0.10f * v.landing - 0.11f * ownSlide, 0.0f};
    float spectatorZoom = 1.0f;
    float activeSprintRatio = p.sprintRatio;
    float activeAimRatio = p.adsRatio;
    float activeKick = kickClamped;
    float activeSlideRatio = ownSlide;
    float activeFlatSpeed = std::hypot(p.moving.x, p.moving.z);
    // Co-op spectator (bled out): true 1:1 first-person POV, toggleable to 3rd-person (shoulder).
    if (p.bledOut) {
        if (const TeammateState* m = findSpectatorTarget(s, live.spectatorIndex)) {
            const bool hasFull = s.spectator.active && s.spectator.slot == m->slot;
            if (live.spectatorFirstPerson) {
                if (hasFull) {
                    const PlayerState& sp = s.spectator.player;
                    const ViewState& sv = s.spectator.view;
                    const WeaponState& sw = s.spectator.weapon;
                    c.yaw = sp.yaw + sp.recoilYaw;
                    c.pitch = std::clamp(sp.pitch + sp.recoilPitch, -1.55f, 1.55f);
                    const float zKick = std::clamp(sv.cameraKick, 0.0f, 3.0f);
                    const float zRollS = sv.cameraRoll < 0.0f ? -1.0f : 1.0f;
                    const float specSlide = sp.sliding ? smoothstep(sp.crouchRatio) : 0.0f;
                    c.roll = 0.0035f * sv.cameraRoll + 0.0014f * zKick * zRollS -
                             0.042f * specSlide * (1.0f - 0.65f * smoothstep(sp.adsRatio));
                    const bool specMinigun =
                        sp.ksJuggernaut.suitActive || sp.overdrive.tempWeapon == OverdriveTempWeapon::ForbiddenMinigun;
                    const WeaponClass zCl = static_cast<WeaponClass>(std::clamp(sw.weaponClass, 0, WEAPON_COUNT - 1));
                    if ((zCl == WeaponClass::Sniper || zCl == WeaponClass::Kar98k) && sw.pumpRatio > 0.0f &&
                        !sp.knifeEquipped && !sp.mortarAiming && !specMinigun) {
                        const float pr = std::clamp(sw.pumpRatio, 0.0f, 1.0f);
                        const float ads = smoothstep(sp.adsRatio);
                        const float lift = std::pow(pr, 0.72f);
                        const float step = std::sin(pr * PI);
                        const float afterKick = std::clamp(sv.weaponKick * 0.5f, 0.0f, 1.0f);
                        c.pitch -= (0.0052f * lift + 0.0020f * step * (0.4f + 0.6f * afterKick)) * ads;
                        c.yaw += (0.0032f * lift - 0.0014f * step * (1.0f - afterKick)) * ads;
                        c.roll += (0.017f * lift + 0.006f * step) * ads;
                    }
                    if (sp.downed) {
                        c.eye = sp.pos + Vec3{0.0f, 0.65f, 0.0f};
                        c.roll += 0.18f;
                    } else {
                        c.eye = sp.pos + Vec3{0.0f, sp.eyeHeight - 0.10f * sv.landing - 0.11f * specSlide, 0.0f};
                    }
                    float spectatorAimFov = 0.78f;
                    if (sp.mortarAiming) {
                        spectatorAimFov = MORTAR_ZOOM_FOV;
                    } else if (specMinigun) {
                        spectatorAimFov = MINIGUN_ZOOM_FOV;
                    } else if (values && !sp.knifeEquipped) {
                        const WeaponValues swW = computeSpectatorWeapon(*values, s.spectator, live.coopLobby);
                        spectatorAimFov = swW.adsFov;
                    }
                    spectatorZoom = (sp.knifeEquipped || sp.ksAirstrike.napalmAiming)
                                        ? 1.0f
                                        : std::pow(std::clamp(spectatorAimFov, 0.05f, 1.0f), smoothstep(sp.adsRatio));
                    activeSprintRatio = sp.sprintRatio;
                    activeAimRatio = sp.adsRatio;
                    activeKick = zKick;
                    activeSlideRatio = specSlide;
                    activeFlatSpeed = std::hypot(sp.moving.x, sp.moving.z);
                } else {
                    const float eyeY = m->downed ? 0.65f : lerp(1.65f, 1.10f, smoothstep(m->crouchRatio));
                    c.eye = m->pos + Vec3{0.0f, eyeY, 0.0f};
                    c.yaw = m->yaw;
                    c.pitch = std::clamp(m->pitch, -1.52f, 1.52f);
                    c.roll = m->downed ? 0.18f : 0.0f;
                    float spectatorAimFov = 0.78f;
                    const bool mateMinigun = (m->ksJuggernautBits & 1u) != 0u;
                    if (mateMinigun) {
                        spectatorAimFov = MINIGUN_ZOOM_FOV;
                    } else if (values && !m->knifeEquipped && !m->downed) {
                        const WeaponValues sw = computeTeammateWeapon(*values, *m, live.coopLobby);
                        spectatorAimFov = sw.adsFov;
                    }
                    spectatorZoom = std::pow(std::clamp(spectatorAimFov, 0.05f, 1.0f), smoothstep(m->adsRatio));
                    activeSprintRatio = m->sprintRatio;
                    activeAimRatio = m->adsRatio;
                    activeKick = 0.0f;
                    activeSlideRatio = m->sliding ? smoothstep(m->crouchRatio) : 0.0f;
                    activeFlatSpeed = std::hypot(m->vel.x, m->vel.z);
                }
            } else {
                const float yaw3 = hasFull ? (s.spectator.player.yaw + s.spectator.player.recoilYaw) : m->yaw;
                const float pitch3 = hasFull ? (s.spectator.player.pitch + s.spectator.player.recoilPitch) : m->pitch;
                const Vec3 fwd{std::sin(yaw3), 0.0f, std::cos(yaw3)};
                c.eye = m->pos + Vec3{0.0f, 2.05f, 0.0f} - fwd * 2.5f;
                c.yaw = yaw3;
                c.pitch = std::clamp(pitch3 - 0.12f, -1.2f, 1.2f);
                c.roll = 0.0f;
                activeSprintRatio = 0.0f;
                activeAimRatio = 0.0f;
                activeKick = 0.0f;
                activeSlideRatio = 0.0f;
                activeFlatSpeed = 0.0f;
            }
        }
    } else if (p.downed) {
        c.eye = p.pos + Vec3{0.0f, 0.65f, 0.0f};
        c.roll += 0.18f;
        activeSlideRatio = 0.0f;
        activeFlatSpeed = 0.0f;
    } else if (p.dead) {
        // The player collapses.
        const float fallen = smoothstep((respawnDelay - p.restartRemaining) / 0.7f);
        c.eye.y = p.pos.y + lerp(p.eyeHeight, 0.30f, fallen);
        c.roll += 0.45f * fallen;
        activeSlideRatio = 0.0f;
        activeFlatSpeed = 0.0f;
    }
    // Smooth exponential optical zoom: consistent magnification feel even on 4x/8x scopes!
    const float ownZoom = (p.knifeEquipped || p.ksAirstrike.napalmAiming)
                              ? 1.0f
                              : std::pow(std::clamp(adsFov, 0.05f, 1.0f), smoothstep(p.adsRatio));
    const float zoom = p.bledOut ? spectatorZoom : ownZoom;
    // Subtle FOV micro-pulse from cameraKick (noticeable shot kick without shifting the crosshair vertically).
    const float kickFov = (p.bledOut && !live.spectatorFirstPerson)
                              ? 1.0f
                              : (1.0f + 0.0045f * activeKick * (1.0f - 0.65f * smoothstep(activeAimRatio)));
    const float walkSpd = values ? values->player.walkSpeed : 5.0f;
    const float slidePeakRef = values ? std::max(values->player.slideStartSpeed, walkSpd + 1.0f) : 11.4f;
    const float slideSpeedFrac =
        std::clamp((activeFlatSpeed - walkSpd) / std::max(slidePeakRef - walkSpd, 1.0f), 0.0f, 1.25f);
    const float speedFovBoost =
        std::max(0.035f * smoothstep(activeSprintRatio), 0.068f * activeSlideRatio * smoothstep(slideSpeedFrac));
    const float horizontal = settings.fov * (1.0f + speedFovBoost) * kickFov;
    const float half = std::tan(degToRad(verticalFov(horizontal, aspectRatio)) * 0.5f);
    c.fovDeg = 2.0f * std::atan(half * zoom) * 180.0f / PI;
    return c;
}

} // namespace scene_internal

namespace {

// core/physics.h has its own milly::FigureMotion (physics); buildGame means the one from scene_frame_internal.h.
using scene_internal::FigureMotion;

void buildGame(const World& world, const WorldState& state, const Settings& settings,
               float aspectRatio, const LiveLook& live, SceneFrame& frame) {
    const GameState& s = state.game;
    const PlayerState& p = s.player;
    const Values* values = world.values();
    const WeaponValues* weapon = world.weapon();

    frame.camera = gameCameraInternal(world, s, settings, aspectRatio, live);
    CameraData& c = frame.camera;

    const TeammateState* spectatorTarget = p.bledOut ? findSpectatorTarget(s, live.spectatorIndex) : nullptr;
    const bool hasFullSpectator =
        p.bledOut && live.spectatorFirstPerson && spectatorTarget && s.spectator.active &&
        s.spectator.slot == spectatorTarget->slot;
    frame.shadowCenter = spectatorTarget ? (hasFullSpectator ? s.spectator.player.pos : spectatorTarget->pos) : p.pos;
    frame.shadowRadius = 36.0f;

    // Player profile: sleeves and gloves in first-person use the skin of whoever's eyes we look through
    // (own; when spectating in 1st person, the teammate's). Set every frame, including back to default.
    {
        ArmColors arms; // default
        if (values) {
            if (p.bledOut && live.spectatorFirstPerson && spectatorTarget) {
                arms = armColorsFrom(*values, teammateAppearance(*values, live, spectatorTarget->slot));
            } else if (live.ownAppearance) {
                arms = armColorsFrom(*values, *live.ownAppearance);
            }
        }
        setArmColors(arms);
    }

    // --- Optic and flashlight (incl. 1st-person spectator in co-op) -------------------
    const bool ownNoOptic = p.knifeEquipped || p.mortarAiming || p.ksAirstrike.napalmAiming ||
                            p.ksJuggernaut.suitActive ||
                            p.overdrive.tempWeapon == OverdriveTempWeapon::ForbiddenMinigun;
    const float opticImage = (weapon && !ownNoOptic) ? opticImageRatio(*weapon, p.adsRatio) : 0.0f;
    WeaponValues spectatorWeapon{};
    bool hasSpectatorWeapon = false;
    float spectatorOpticImage = 0.0f;
    if (p.bledOut && live.spectatorFirstPerson && spectatorTarget && values) {
        if (hasFullSpectator) {
            const PlayerState& sp = s.spectator.player;
            const bool spNoOptic = sp.knifeEquipped || sp.mortarAiming || sp.ksAirstrike.napalmAiming ||
                                   sp.ksJuggernaut.suitActive ||
                                   sp.overdrive.tempWeapon == OverdriveTempWeapon::ForbiddenMinigun;
            if (!spNoOptic) {
                spectatorWeapon = computeSpectatorWeapon(*values, s.spectator, live.coopLobby);
                hasSpectatorWeapon = true;
                if (!sp.downed) {
                    spectatorOpticImage = opticImageRatio(spectatorWeapon, sp.adsRatio);
                }
            }
        } else if (!spectatorTarget->knifeEquipped && (spectatorTarget->ksJuggernautBits & 1u) == 0u) {
            spectatorWeapon = computeTeammateWeapon(*values, *spectatorTarget, live.coopLobby);
            hasSpectatorWeapon = true;
            if (!spectatorTarget->downed) {
                spectatorOpticImage = opticImageRatio(spectatorWeapon, spectatorTarget->adsRatio);
            }
        }
    }
    const bool empOut = !p.dead && p.empRemaining > 0.01f;
    frame.effects.thermal =
        (weapon && !ownNoOptic && weapon->optic == OpticKind::Thermal && opticImage > 0.5f && !p.dead && !empOut) ||
        (hasSpectatorWeapon && spectatorWeapon.optic == OpticKind::Thermal && spectatorOpticImage > 0.5f);
    if (weapon && !ownNoOptic && weapon->flashlight && !p.dead && !empOut) {
        frame.effects.flashlight = true;
        frame.effects.flashlightDir = lookDirection(c.yaw, c.pitch);
        frame.effects.flashlightPos = c.eye + frame.effects.flashlightDir * 0.3f;
    } else if (p.bledOut && live.spectatorFirstPerson && spectatorTarget &&
               ((hasSpectatorWeapon && spectatorWeapon.flashlight) || isBlackoutActive(s))) {
        frame.effects.flashlight = true;
        frame.effects.flashlightDir = lookDirection(c.yaw, c.pitch);
        frame.effects.flashlightPos = c.eye + frame.effects.flashlightDir * 0.3f;
        frame.effects.flashlightStrength = (hasSpectatorWeapon && spectatorWeapon.flashlight)
                                                ? (isBlackoutActive(s) ? 4.2f : 2.6f)
                                                : 1.55f;
    }

    // --- Map ----------------------------------------------------------------
    std::vector<Instance> backdropNoShadow;
    if (world.scene() == Scene::Waves) {
        addIndustrialWorld(world.blocks(), frame.world, backdropNoShadow);
        addHallDust(frame.soft, frame.effects.thermal);
    } else if (world.scene() == Scene::Pvp1v1) {
        addKillhouseWorld(world.blocks(), frame.world, backdropNoShadow);
        const bool otActive = s.pvp.active && s.pvp.phase == PvpPhase::Overtime;
        const bool enemyHolding = otActive && s.pvp.captureHolder >= 0 &&
                                  !s.teammates.empty() && s.teammates.front().slot == s.pvp.captureHolder;
        addKillhouseZoneVisual(backdropNoShadow, s.waves.time, otActive, s.pvp.captureProgress,
                               s.pvp.captureContested, enemyHolding);
    } else {
        for (const Block& block : world.blocks()) {
            const bool smooth = block.kind == BlockKind::Marker || block.kind == BlockKind::Target;
            frame.world.push_back(makeInstance(block.modelMatrix(), block.color, smooth ? InstanceKind::Normal : InstanceKind::Grid));
        }
    }

    // --- Bullet marks on targets and target wall ---------------------------
    for (const BulletHole& mark : s.marks) {
        frame.world.push_back(makeInstance(onSurface(mark.pos, mark.normal, 0.075f, 0.004f), 0xF2C94C));
        frame.world.push_back(makeInstance(onSurface(mark.pos, mark.normal, 0.040f, 0.008f), 0x0C0C0C));
    }

    // M5e: Who enemies can look at and aim at (visual only): the player and, in co-op, teammates.
    Vec3 lookTargets[1 + MAX_COOP_PLAYERS];
    int lookTargetCount = 0;
    if (!p.dead && !p.bledOut) lookTargets[lookTargetCount++] = p.pos + Vec3{0.0f, 0.8f * p.eyeHeight, 0.0f};
    for (const TeammateState& m : s.teammates) {
        if (!m.active || m.dead || m.bledOut || lookTargetCount >= 1 + MAX_COOP_PLAYERS) continue;
        lookTargets[lookTargetCount++] = m.pos + Vec3{0.0f, m.downed ? 0.4f : 1.3f, 0.0f};
    }
    // An aiming enemy looks at whoever is most directly in front of them: head turns toward them, and torso,
    // head, and weapon pitch up or down when the target is higher or lower.
    auto enemyMotion = [&](const SoldierState& soldier, std::size_t index) {
        FigureMotion mot;
        mot.move = soldier.move;
        mot.clock = s.waves.time;
        mot.seed = 1.7f * static_cast<float>(index);
        const float combat = smoothstep(std::clamp(soldier.figure.aim, 0.0f, 1.0f));
        if (combat <= 0.01f) return mot;
        const float figScale = soldier.figure.bulk > 1.0f ? std::clamp(soldier.figure.bulk, 1.0f, VEX_SCALE_MAX) : 1.0f;
        const Vec3 chest =
            soldier.figure.pos + Vec3{0.0f, (1.35f - 0.5f * std::clamp(soldier.figure.crouch, 0.0f, 1.0f)) * figScale, 0.0f};
        float closest = 1.0e9f, yaw = 0.0f, pitch = 0.0f;
        for (int i = 0; i < lookTargetCount; ++i) {
            const Vec3 d = lookTargets[i] - chest;
            const float flat = std::hypot(d.x, d.z);
            if (flat < 0.4f || flat > 90.0f) continue;
            const float yDiff = angleDiff(soldier.figure.yaw, std::atan2(d.x, d.z));
            if (std::fabs(yDiff) >= closest) continue;
            closest = std::fabs(yDiff);
            yaw = yDiff;
            pitch = std::atan2(d.y, flat);
        }
        if (closest > 1.0e8f) return mot;
        // If the target is behind them, they don't look; they only pitch when roughly facing the target.
        mot.lookYaw = yaw * combat * (1.0f - smoothstep((closest - 1.75f) / 0.7f));
        mot.pitch = pitch * combat * (1.0f - smoothstep((closest - 0.5f) / 0.6f));
        mot.aim = 1.0f;
        return mot;
    };

    // --- Soldiers and dummies: alive from pose, dead from physics ----------
    std::vector<Instance> juggernautLaser; // menacing red targeting laser of Juggernaut (no shadow)
    std::vector<Instance> vfxNoShadow;     // glowing VFX, flashlight lenses & v9 beams without shadow

    // Blackout (special wave & VEX blackout hack): 3-layer flashlights (housing + HDR lens, cone, spotlights).
    const bool blackoutLights = isBlackoutActive(s) && !frame.effects.thermal;
    const float blackoutT =
        blackoutLights
            ? (s.waves.bossBlackoutRemaining > 0.0f
                   ? smoothstep(std::clamp(s.waves.bossBlackoutRemaining / 0.8f, 0.0f, 1.0f))
                   : smoothstep(std::clamp(s.waves.sinceWaveStart / 1.2f, 0.0f, 1.0f)))
            : 0.0f;
    const Vec3 camFwd = lookDirection(c.yaw, c.pitch);
    struct LightCandidate {
        EnemyLight light;
        float score = 0.0f;
        bool teammate = false;
    };
    std::vector<LightCandidate> lightCandidates;
    if (blackoutLights) lightCandidates.reserve(28);

    auto registerFlashlight = [&](Vec3 pos, Vec3 dir, const float color[3], float range, float spotIntensity,
                                  float edgeCos, float maxConeLen, float maxConeRadius, float coneIntensity,
                                  bool teammate) {
        if (!blackoutLights || blackoutT <= 0.02f) return;
        const Vec3 toLight = pos - c.eye;
        const float dist = length(toLight);
        // Layer 2: volumetric light cone (1 instanced draw call in renderer)
        if (dist <= 48.0f && frame.effects.lightConeCount < MAX_LIGHT_CONES) {
            const float clipLen = coneLengthAgainstWorld(world, pos, dir, maxConeLen);
            if (clipLen > 0.35f) {
                const float rad = maxConeRadius * (clipLen / maxConeLen);
                frame.effects.lightCones[frame.effects.lightConeCount++] =
                    makeLightCone(pos, dir, clipLen, rad, color, coneIntensity * blackoutT);
            }
        }
        // Layer 3: dynamic spotlight candidate (the 6 closest/most visible <= 38 m illuminate the world!)
        if (dist <= 38.0f) {
            const float inView = dist > 0.1f ? dot(toLight * (1.0f / dist), camFwd) : 1.0f;
            const float viewBonus = inView > 0.15f ? (inView * 8.0f) : -6.0f;
            LightCandidate cand;
            cand.light.pos = pos;
            cand.light.dir = dir;
            cand.light.range = range;
            cand.light.strength = spotIntensity * blackoutT;
            cand.light.color[0] = color[0];
            cand.light.color[1] = color[1];
            cand.light.color[2] = color[2];
            cand.light.outerCos = edgeCos;
            cand.score = dist - viewBonus - (teammate ? 6.0f : 0.0f);
            cand.teammate = teammate;
            lightCandidates.push_back(cand);
        }
    };

    const double sceneGameTime =
        live.visualTime >= 0.0 ? live.visualTime : static_cast<double>(state.tick) / 60.0;
    const float sceneGameTimeF = static_cast<float>(sceneGameTime);
    const bool toxicGasMasks = hasChaosMutator(s.overdrive, ChaosMutator::ToxicFog);

    for (const SoldierState& soldier : s.soldiers) {
        auto color = [&](BodyPartKind kind) {
            if (soldier.dummy) return dummyColor(kind, soldier.armored);
            return enemyColor(soldier.type, kind);
        };
        // Heavy armored without helmet: helmet was shot off.
        const bool noHelmet = (isHeavyArmored(soldier.type) && !soldier.helmet) || soldier.type == EnemyType::K9;
        if (soldier.alive) {
            if (soldier.type == EnemyType::K9) {
                drawK9Dog(frame.world, vfxNoShadow, soldier.figure.pos, soldier.figure.yaw, soldier.figure.walkPhase,
                          soldier.figure.stride, soldier.figure.aim, soldier.throwRatio, soldier.hitFlash,
                          soldier.burning, soldier.blinded, soldier.figure.scale, false /* enemy */, 1.0f,
                          sceneGameTimeF, soldier.cryoSlow);
                continue;
            }
            FigurePose pose = computePose(soldier.figure);
            // M5b: walking with weight, aiming, blinding, grenade throw; M5e: movement dir, look, pitch, breathing.
            if (!soldier.dummy) {
                refineEnemyPose(pose, soldier, enemyMotion(soldier, static_cast<std::size_t>(&soldier - s.soldiers.data())));
            }
            reactToHit(pose, soldier); // M5a: visual only, hitboxes remain unchanged
            const bool phantomKatanaActive = soldier.type == EnemyType::Phantom && soldier.katanaFraction > 0.05f;
            for (const FigurePart& part : pose) {
                if (part.kind == BodyPartKind::Weapon) {
                    // Dummies carry no weapon; enemies carry a real weapon model (M5a/M5b).
                    // For Phantom during katana ambush, the katana is drawn in addPhantomExtras.
                    if (!soldier.dummy && !phantomKatanaActive) {
                        const Vec3 sx{part.world.m[0], part.world.m[1], part.world.m[2]};
                        const Vec3 sy{part.world.m[4], part.world.m[5], part.world.m[6]};
                        const Vec3 sz{part.world.m[8], part.world.m[9], part.world.m[10]};
                        const Mat4 frameM = part.world * scaling({1.0f / std::max(length(sx), 1.0e-4f),
                                                                  1.0f / std::max(length(sy), 1.0e-4f),
                                                                  1.0f / std::max(length(sz), 1.0e-4f)});
                        float spin = 0.0f, heat = 0.0f;
                        if (soldier.type == EnemyType::Juggernaut) {
                            const float a = std::clamp(soldier.figure.aim, 0.0f, 1.0f);
                            const float spinFactor = a >= 0.92f ? 28.0f : (a >= 0.58f ? 14.0f * (a - 0.50f) / 0.42f : 0.0f);
                            spin = s.waves.time * spinFactor + 1.3f * static_cast<float>(&soldier - s.soldiers.data());
                            heat = a >= 0.92f ? 1.0f : (a >= 0.58f ? 0.25f + 0.50f * (a - 0.58f) / 0.34f : 0.0f);
                            // Menacing red targeting laser from the Minigun's underbarrel module!
                            if (soldier.blinded <= 0.3f && a > 0.42f) {
                                const Vec3 lStart = transformPoint(frameM, {0.0f, -0.095f, 0.14f});
                                const Vec3 lDir = normalized(transformDirection(frameM, {0.0f, 0.0f, 1.0f}));
                                float lDist = 42.0f;
                                for (const Block& block : world.blocks()) {
                                    const float d = rayHitsBox(lStart, lDir, block.modelMatrix());
                                    if (d >= 0.05f && d < lDist) lDist = d;
                                }
                                if (lDist > 0.2f) {
                                    const Vec3 lEnd = lStart + lDir * lDist;
                                    beam(juggernautLaser, lStart, lEnd, a >= 0.58f ? 0.0042f : 0.0026f, 0xFF1A10);
                                    addLocalLaserDot(juggernautLaser, lEnd, lDir, length(lEnd - c.eye), 0xFF1A10, 0xFF9870);
                                }
                            }
                        }
                        const bool vexHot = s.vex.active && (s.vex.overheated || s.vex.phase >= 3);
                        const bool vexLaser = s.vex.active && s.vex.warnLaserActive;
                        drawEnemyWeapon(frame.world, world.values(), soldier.type, part.world, 0.0f, spin, heat,
                                        soldier.tankIntact, soldier.flameActive, sceneGameTime, &vfxNoShadow,
                                        vexHot, vexLaser);

                        // Blackout flashlight on enemy weapon (Layer 1 + 2 + 3; Bomber uses headlamp, Phantom NVG).
                        if (blackoutLights && soldier.type != EnemyType::Bomber && soldier.type != EnemyType::Phantom) {
                            Vec3 localLight{0.038f, -0.020f, 0.24f};
                            float lightLen = 0.11f;
                            float lightDia = 0.032f;
                            if (soldier.type == EnemyType::Juggernaut) {
                                localLight = {0.095f, 0.020f, 0.12f};
                                lightLen = 0.16f;
                                lightDia = 0.052f;
                            } else if (soldier.type == EnemyType::CommanderVex) {
                                const float vSk = std::clamp(std::max(1.0f, soldier.figure.bulk), 1.0f, VEX_SCALE_MAX);
                                localLight = {0.068f * vSk, 0.030f * vSk, 0.24f * vSk};
                                lightLen = 0.15f * vSk;
                                lightDia = 0.044f * vSk;
                            } else if (soldier.type == EnemyType::Shieldbearer ||
                                       (soldier.type == EnemyType::Pyro && !soldier.tankIntact)) {
                                localLight = {0.0f, -0.045f, 0.11f};
                                lightLen = 0.08f;
                                lightDia = 0.026f;
                            } else if (soldier.type == EnemyType::Pyro) {
                                localLight = {0.042f, 0.022f, 0.22f};
                                lightLen = 0.12f;
                                lightDia = 0.036f;
                            }
                            const Mat4 lightBase = frameM * translation(localLight);
                            frame.world.push_back(makeInstance(lightBase * rotationX(0.5f * PI) *
                                                                   scaling({lightDia, lightLen, lightDia}),
                                                               0x181B20, InstanceKind::WeaponSteel, Shape::Cylinder));
                            const unsigned int lensHex =
                                soldier.type == EnemyType::CommanderVex
                                    ? 0xFF8860u
                                    : ((soldier.type == EnemyType::Sniper || soldier.type == EnemyType::Infiltrator ||
                                        soldier.type == EnemyType::Phantom || soldier.type == EnemyType::Technician)
                                           ? 0xDFF0FFu
                                           : 0xFFF4D6u);
                            vfxNoShadow.push_back(
                                makeInstance(lightBase * translation({0.0f, 0.0f, 0.5f * lightLen + 0.008f}) *
                                                 rotationX(0.5f * PI) * scaling({lightDia * 0.92f, 0.016f, lightDia * 0.92f}),
                                             lensHex, InstanceKind::Emissive, Shape::Cylinder));
                            const Vec3 lPos = transformPoint(lightBase, {0.0f, 0.0f, 0.5f * lightLen + 0.02f});
                            const Vec3 lDir = normalized(transformDirection(frameM, {0.0f, 0.0f, 1.0f}));
                            if (soldier.type == EnemyType::Juggernaut || soldier.type == EnemyType::CommanderVex) {
                                constexpr float fJug[3] = {1.0f, 0.86f, 0.68f};
                                constexpr float fVex[3] = {1.0f, 0.42f, 0.24f};
                                registerFlashlight(lPos, lDir, soldier.type == EnemyType::CommanderVex ? fVex : fJug,
                                                   32.0f, 3.8f, 0.78f, 14.0f, 2.8f, 0.15f, false);
                            } else if (soldier.type == EnemyType::Sniper || soldier.type == EnemyType::Infiltrator ||
                                       soldier.type == EnemyType::Phantom || soldier.type == EnemyType::Technician) {
                                constexpr float fLed[3] = {0.80f, 0.92f, 1.0f};
                                registerFlashlight(lPos, lDir, fLed, 28.0f, 2.7f, 0.90f, 12.5f, 1.55f, 0.115f, false);
                            } else {
                                constexpr float fHalo[3] = {1.0f, 0.92f, 0.76f};
                                registerFlashlight(lPos, lDir, fHalo, 24.0f, 2.5f, 0.86f, 11.0f, 1.85f, 0.115f, false);
                            }
                        }
                    }
                    if (!soldier.dummy && soldier.type == EnemyType::Sniper) {
                        drawScopeGlint(vfxNoShadow, soldier, part.world, c, s.waves.time);
                    }
                    continue;
                }
                if (noHelmet && part.kind == BodyPartKind::Helmet) continue;
                unsigned int col = color(part.kind);
                if (soldier.burning > 0.0f) col = blendColor(col, 0xFF6A14, 0.45f);
                // Cryo slow: crisp icy frost coating on the enemy model.
                const float frostAmt = soldier.cryoSlow > 0.01f ? std::clamp(soldier.cryoSlow / 1.0f, 0.35f, 0.65f) : 0.0f;
                if (frostAmt > 0.0f) col = blendColor(col, 0x8CE8FF, frostAmt);
                // EMP disrupted: electric cyan highlight (especially revealing Infiltrators & Phantoms).
                if (soldier.empDisrupted > 0.01f) {
                    const float pulse = 0.25f + 0.25f * std::sin(sceneGameTimeF * 22.0f);
                    col = blendColor(col, 0x3CE4FF, pulse);
                }
                // Blinded: briefly brighter (flashbang) -- clearly shows who cannot see.
                if (soldier.blinded > 0.5f) col = blendColor(col, 0xE8E8C8, 0.25f);
                addEnemyPart(frame.world, part.world, part.kind, soldier.type, soldier.dummy, soldier.armored, soldier.helmet, col,
                             soldier.hitFlash, true, 0.0f, sceneGameTimeF, toxicGasMasks, frostAmt);
                // Bomber has no firearm -> bright tactical headlamp on head during blackout!
                if (blackoutLights && !soldier.dummy && soldier.type == EnemyType::Bomber && part.kind == BodyPartKind::Head) {
                    const Vec3 kx{part.world.m[0], part.world.m[1], part.world.m[2]};
                    const Vec3 ky{part.world.m[4], part.world.m[5], part.world.m[6]};
                    const Vec3 kz{part.world.m[8], part.world.m[9], part.world.m[10]};
                    const Mat4 headFrame = part.world * scaling({1.0f / std::max(length(kx), 1.0e-4f),
                                                                 1.0f / std::max(length(ky), 1.0e-4f),
                                                                 1.0f / std::max(length(kz), 1.0e-4f)});
                    const Mat4 brow = headFrame * translation({0.0f, 0.085f, 0.115f});
                    frame.world.push_back(makeInstance(brow * scaling({0.056f, 0.032f, 0.034f}), 0x181B20,
                                                       InstanceKind::WeaponSteel, Shape::Bevel));
                    vfxNoShadow.push_back(makeInstance(brow * translation({0.0f, 0.0f, 0.020f}) * rotationX(0.5f * PI) *
                                                           scaling({0.026f, 0.012f, 0.026f}),
                                                       0xFFF4D6, InstanceKind::Emissive, Shape::Cylinder));
                    const Vec3 lPos = transformPoint(brow, {0.0f, 0.0f, 0.03f});
                    const Vec3 lDir = normalized(transformDirection(headFrame, {0.0f, -0.10f, 1.0f}));
                    constexpr float fBomber[3] = {1.0f, 0.90f, 0.72f};
                    registerFlashlight(lPos, lDir, fBomber, 22.0f, 2.3f, 0.85f, 10.5f, 1.80f, 0.115f, false);
                } else if (blackoutLights && !soldier.dummy && soldier.type == EnemyType::Phantom && part.kind == BodyPartKind::Head) {
                    const Vec3 kx{part.world.m[0], part.world.m[1], part.world.m[2]};
                    const Vec3 ky{part.world.m[4], part.world.m[5], part.world.m[6]};
                    const Vec3 kz{part.world.m[8], part.world.m[9], part.world.m[10]};
                    const Mat4 headFrame = part.world * scaling({1.0f / std::max(length(kx), 1.0e-4f),
                                                                 1.0f / std::max(length(ky), 1.0e-4f),
                                                                 1.0f / std::max(length(kz), 1.0e-4f)});
                    const Vec3 lPos = transformPoint(headFrame, {0.0f, 0.04f, 0.18f});
                    const Vec3 lDir = normalized(transformDirection(headFrame, {0.0f, -0.08f, 1.0f}));
                    constexpr float fNvg[3] = {0.42f, 1.0f, 0.85f};
                    registerFlashlight(lPos, lDir, fNvg, 18.0f, 1.6f, 0.88f, 8.5f, 1.40f, 0.115f, false);
                }
            }
            if (soldier.type == EnemyType::Shieldbearer) addShield(frame.world, soldier);
            else if (soldier.type == EnemyType::Pyro) addPyroTank(frame.world, vfxNoShadow, soldier, pose, sceneGameTime);
            else if (soldier.type == EnemyType::Phantom) {
                addPhantomExtras(frame.world, vfxNoShadow, frame.soft, soldier, pose, sceneGameTime,
                                 frame.effects.thermal);
            } else if (soldier.type == EnemyType::Technician) {
                addTechnicianDrone(frame.world, vfxNoShadow, soldier, sceneGameTime);
            } else if (soldier.type == EnemyType::CommanderVex) {
                addVexExoExtras(frame.world, vfxNoShadow, frame.soft, soldier, s.vex, pose, sceneGameTime,
                                frame.effects.thermal);
            }
            // Incendiary ammo: flames and smoke on the body come from Effects since M5a Step 5.
        } else if (soldier.corpse) {
            const float fade = corpseFade(soldier.corpseAge);
            if (fade >= 1.0f) continue;
            for (int t = 0; t < PARTS_PER_FIGURE; ++t) {
                const BodyPartKind kind = PART_ORDER[t];
                if (kind == BodyPartKind::Weapon) {
                    if (!soldier.dummy) {
                        drawEnemyWeapon(frame.world, world.values(), soldier.type, soldier.parts[static_cast<std::size_t>(t)], fade,
                                        0.0f, 0.0f, soldier.tankIntact, false, sceneGameTime, nullptr);
                    }
                    continue;
                }
                if (noHelmet && kind == BodyPartKind::Helmet) continue;
                if (soldier.type == EnemyType::K9) {
                    const unsigned int c9 = blendColor(color(kind), 0x101215, fade * 0.65f);
                    frame.world.push_back(makeInstance(soldier.parts[static_cast<std::size_t>(t)], c9,
                                                       InstanceKind::Normal, Shape::Bevel));
                    continue;
                }
                addEnemyPart(frame.world, soldier.parts[static_cast<std::size_t>(t)], kind, soldier.type, soldier.dummy,
                             soldier.armored, soldier.helmet, color(kind), 0.0f, false, fade, sceneGameTimeF);
            }
        }
    }
    // Corpses whose enemy slot was already freed (M5a): lie for up to 30 s after death and then fade out smoothly.
    for (const Corpse& b : s.corpses) {
        const float fade = corpseFade(b.age);
        if (fade >= 1.0f) continue;
        for (int t = 0; t < PARTS_PER_FIGURE; ++t) {
            const BodyPartKind kind = PART_ORDER[t];
            if (kind == BodyPartKind::Weapon) {
                if (b.type != EnemyType::K9) {
                    drawEnemyWeapon(frame.world, world.values(), b.type, b.parts[static_cast<std::size_t>(t)], fade,
                                    sceneGameTimeF);
                }
                continue;
            }
            if (kind == BodyPartKind::Helmet && ((isHeavyArmored(b.type) && !b.helmet) || b.type == EnemyType::K9)) {
                continue;
            }
            const unsigned int col = enemyColor(b.type, kind);
            if (b.type == EnemyType::K9) {
                const unsigned int c9 = blendColor(col, 0x101215, fade * 0.65f);
                frame.world.push_back(makeInstance(b.parts[static_cast<std::size_t>(t)], c9,
                                                   InstanceKind::Normal, Shape::Bevel));
                continue;
            }
            addEnemyPart(frame.world, b.parts[static_cast<std::size_t>(t)], kind, b.type, false, false, b.helmet, col, 0.0f, false,
                         fade, sceneGameTimeF);
        }
    }

    // --- Co-op teammates (M6 insertion): modern spec-ops in blue/slate gray ---
    std::vector<Instance> teammateLasers; // Beam and dot of teammate lasers (appended at end without shadows)
    for (const TeammateState& m : s.teammates) {
        if (!m.active || m.bledOut || m.dead) continue;
        // In 1st-person spectator mode, hide the observed teammate's own body (their laser dot remains on fallback)!
        if (spectatorTarget && live.spectatorFirstPerson && m.slot == spectatorTarget->slot) {
            if (!hasFullSpectator && m.laserOn && !m.downed) {
                addTeammateLaser(teammateLasers, world, s, c, m, nullptr);
            }
            continue;
        }
        SoldierState pseudo;
        pseudo.alive = true;
        pseudo.type = EnemyType::Soldier;
        pseudo.helmet = true;
        pseudo.figure.pos = m.pos;
        pseudo.figure.yaw = m.yaw;
        pseudo.figure.walkPhase = m.stepPhase;
        const float speed = std::hypot(m.vel.x, m.vel.z);
        // When downed: leg movement scales with actual crawl speed (still when stationary).
        pseudo.figure.stride = m.downed ? std::clamp(speed / 1.5f, 0.0f, 0.45f) : std::clamp(speed / 5.0f, 0.0f, 1.2f);
        pseudo.figure.aim = m.downed ? 0.0f : std::max(0.45f, m.adsRatio);
        pseudo.figure.crouch = m.downed ? 1.0f : m.crouchRatio;
        if (m.downed) pseudo.figure.pos.y -= 0.25f;
        const bool juggernautSuit = configureTeammateJuggernautPose(m, pseudo);

        // M5e: Teammates visibly strafe and backpedal and look up and down. Velocity, look direction,
        // and pitch are already in the snapshot.
        FigureMotion mot;
        if (!m.downed) {
            mot.move = m.vel;
            mot.pitch = m.pitch;
            mot.aim = 1.0f;
            mot.clock = s.waves.time;
            mot.seed = 3.1f * static_cast<float>(m.slot + 1);
            mot.sprint = m.sprintRatio;
        }

        FigurePose pose = computePose(pseudo.figure);
        refineEnemyPose(pose, pseudo, mot);
        PlayerVisuals look; // without values: default look
        if (const Values* w = world.values()) look = playerVisualsFrom(*w, teammateAppearance(*w, live, m.slot));
        if (s.pvp.active) {
            // PvP enemy visibility: override friendly cyan band with bright tactical red glow!
            look.band = 0xFF2E26;
        }
        OverdriveTeammateVisual odVis;
        for (const OverdriveTeammateVisual& tv : s.overdrive.teammateVisuals) {
            if (tv.slot == m.slot) {
                odVis = tv;
                break;
            }
        }
        const bool akimboTeammate = m.akimbo && !m.downed && !m.knifeEquipped && !juggernautSuit && !m.mantling &&
                                    odVis.tempWeapon == OverdriveTempWeapon::None;
        const bool reloadingWeapon = m.reloading && !m.downed && !m.knifeEquipped && !juggernautSuit &&
                                     odVis.tempWeapon != OverdriveTempWeapon::ForbiddenMinigun &&
                                     odVis.tempWeapon != OverdriveTempWeapon::VexCannon;
        AkimboFigureFrames akimboFrames{};
        if (akimboTeammate) {
            const WeaponClass wc = static_cast<WeaponClass>(std::clamp(m.activeWeaponKind, 0, WEAPON_COUNT - 1));
            akimboFrames = applyAkimboFigurePose(pose, pseudo, mot, wc, reloadingWeapon ? m.reloadRatio : 0.0f);
        } else if (reloadingWeapon) {
            applyTeammateReloadPose(pose, m, &frame.world);
        }
        Vec3 laserSource, laserSourceLeft;
        bool laserOnRail = false, laserOnRailLeft = false;
        for (const FigurePart& part : pose) {
            if (part.kind == BodyPartKind::Weapon) {
                if (!m.downed) {
                    const Vec3 sx{part.world.m[0], part.world.m[1], part.world.m[2]};
                    const Vec3 sy{part.world.m[4], part.world.m[5], part.world.m[6]};
                    const Vec3 sz{part.world.m[8], part.world.m[9], part.world.m[10]};
                    const Mat4 frameM = part.world * scaling({1.0f / std::max(length(sx), 1.0e-4f),
                                                              1.0f / std::max(length(sy), 1.0e-4f),
                                                              1.0f / std::max(length(sz), 1.0e-4f)});
                    if (m.knifeEquipped && !juggernautSuit) {
                        // 3rd-person combat knife in teammate's right hand!
                        const Mat4 knifeFrame = frameM * translation({0.0f, -0.02f, -0.05f}) * rotationY(0.18f) *
                                                rotationX(-0.15f) * scaling({1.20f, 1.20f, 1.20f});
                        addCombatKnife(frame.world, knifeFrame);
                    } else if (akimboTeammate) {
                        const std::string* mateLoadout = teammateLoadout(live, m.slot);
                        laserOnRail = drawTeammateWeapon(frame.world, world.values(), m, mateLoadout,
                                                         akimboFrames.rightWeapon, &laserSource, odVis.tempWeapon,
                                                         m.muzzleFlash);
                        laserOnRailLeft = drawTeammateWeapon(frame.world, world.values(), m, mateLoadout,
                                                             akimboFrames.leftWeapon, &laserSourceLeft, odVis.tempWeapon,
                                                             m.muzzleFlashLeft);
                    } else {
                        laserOnRail = drawTeammateWeapon(frame.world, world.values(), m, teammateLoadout(live, m.slot),
                                                         part.world, &laserSource, odVis.tempWeapon);
                    }
                    // Blackout: teammate flashlight (cone + dynamic spotlight with priority!)
                    if (blackoutLights) {
                        const bool bodyMountedLight = m.knifeEquipped || juggernautSuit;
                        const Vec3 lPos = bodyMountedLight
                                              ? (m.pos + Vec3{0.0f, lerp(1.62f, 1.08f, smoothstep(m.crouchRatio)), 0.0f} +
                                                 lookDirection(m.yaw, m.pitch) * 0.20f)
                                              : transformPoint(frameM, {0.038f, -0.020f, 0.24f});
                        const Vec3 lDir = lookDirection(m.yaw, m.pitch);
                        if (!bodyMountedLight) {
                            vfxNoShadow.push_back(makeInstance(frameM * translation({0.038f, -0.020f, 0.28f}) *
                                                                   rotationX(0.5f * PI) * scaling({0.028f, 0.016f, 0.028f}),
                                                               0xEBF6FF, InstanceKind::Emissive, Shape::Cylinder));
                        }
                        constexpr float fTeam[3] = {0.90f, 0.96f, 1.0f};
                        registerFlashlight(lPos, lDir, fTeam, 26.0f, 2.8f, 0.87f, 11.5f, 1.85f, 0.11f, true);
                    }
                }
                continue;
            }
            if (juggernautSuit) {
                addFriendlyJuggernautPart(frame.world, vfxNoShadow, part.world, part.kind, m, s.pvp.active, sceneGameTimeF);
                continue;
            }
            // Player profile: skin and accessories of this teammate (tinted red when downed; the bright friendly band
            // remains on every skin and hat).
            addPlayerPart(frame.world, vfxNoShadow, part.world, part.kind, look, m.downed, s.waves.time);
            // PvP opponent glow strips: crisp red tactical lights on chest & shoulders for instant readability.
            if (s.pvp.active && part.kind == BodyPartKind::Chest) {
                vfxNoShadow.push_back(makeInstance(
                    part.world * translation({0.0f, 0.24f, 0.53f}) * scaling({0.72f, 0.10f, 0.08f}),
                    0xFF332A, InstanceKind::Emissive));
                vfxNoShadow.push_back(makeInstance(
                    part.world * translation({0.0f, 0.24f, -0.53f}) * scaling({0.72f, 0.10f, 0.08f}),
                    0xFF332A, InstanceKind::Emissive));
            } else if (s.pvp.active && (part.kind == BodyPartKind::UpperArmLeft || part.kind == BodyPartKind::UpperArmRight)) {
                vfxNoShadow.push_back(makeInstance(
                    part.world * translation({0.0f, 0.28f, 0.0f}) * scaling({1.14f, 0.16f, 1.14f}),
                    0xFF332A, InstanceKind::Emissive));
            }
        }
        if (m.laserOn && !m.downed && !m.knifeEquipped && !juggernautSuit && !reloadingWeapon &&
            odVis.tempWeapon != OverdriveTempWeapon::ForbiddenMinigun) {
            addTeammateLaser(teammateLasers, world, s, c, m, laserOnRail ? &laserSource : nullptr);
            if (akimboTeammate && laserOnRailLeft) {
                addTeammateLaser(teammateLasers, world, s, c, m, &laserSourceLeft);
            }
        }
        if (odVis.crownStacks > 0) {
            // M6 The Crown: ornate rotating floating golden 3D crown above crowned teammate.
            const float bob = 0.045f * std::sin(sceneGameTimeF * 3.4f + static_cast<float>(m.slot));
            const Vec3 cPos = m.pos + Vec3{0.0f, 2.10f + bob, 0.0f};
            const Mat4 cRot = translation(cPos) * rotationY(sceneGameTimeF * 1.45f);
            const unsigned int goldBand = odVis.crownStacks >= 2 ? 0xFFE36E : 0xF2BF38;
            const unsigned int jewelCol = odVis.crownStacks >= 2 ? 0x38F2FF : 0xFF2E48;

            // Crimson velvet inner liner
            frame.world.push_back(makeInstance(cRot * translation({0.0f, 0.015f, 0.0f}) * scaling({0.32f, 0.10f, 0.32f}),
                                               0x74101C, InstanceKind::Normal, Shape::Cylinder));
            // 8-segment beveled golden lower circlet + upper bevel rim
            for (int seg = 0; seg < 8; ++seg) {
                const float a = static_cast<float>(seg) * (2.0f * PI / 8.0f);
                const Mat4 segBase = cRot * rotationY(a) * translation({0.0f, 0.0f, 0.175f});
                frame.world.push_back(makeInstance(segBase * scaling({0.155f, 0.092f, 0.042f}), goldBand,
                                                   InstanceKind::Gold, Shape::Bevel));
                frame.world.push_back(makeInstance(segBase * translation({0.0f, 0.044f, 0.0f}) * scaling({0.160f, 0.024f, 0.048f}),
                                                   0xFFF0A2, InstanceKind::Gold, Shape::Box));
            }
            // 5 regal crown spires with finials and glowing gemstones
            for (int sp = 0; sp < 5; ++sp) {
                const float a = static_cast<float>(sp) * (2.0f * PI / 5.0f);
                const Mat4 spBase = cRot * rotationY(a) * translation({0.0f, 0.095f, 0.172f});
                frame.world.push_back(makeInstance(spBase * rotationX(0.10f) * scaling({0.088f, 0.145f, 0.036f}),
                                                   goldBand, InstanceKind::Gold, Shape::Wedge));
                frame.world.push_back(makeInstance(spBase * translation({0.0f, 0.082f, 0.008f}) * scaling({0.044f, 0.044f, 0.044f}),
                                                   0xFFF2AA, InstanceKind::Gold, Shape::Bevel));
                vfxNoShadow.push_back(makeInstance(spBase * translation({0.0f, -0.045f, 0.022f}) * scaling({0.042f, 0.052f, 0.026f}),
                                                   jewelCol, InstanceKind::Emissive, Shape::Bevel));
            }
            // Subtle radiant top halo shimmer when holding stacked crowns (2+)
            if (odVis.crownStacks >= 2) {
                vfxNoShadow.push_back(makeInstance(cRot * translation({0.0f, 0.21f, 0.0f}) * scaling({0.11f, 0.018f, 0.11f}),
                                                   0xFFE47A, InstanceKind::Emissive, Shape::Cylinder));
            }
        }
        if (odVis.aggroMagnet) {
            // M5 Aggro Magnet: floating spinning 3D red-and-white bullseye target above teammate head.
            const float extraCrownH = (odVis.crownStacks > 0) ? 0.36f : 0.0f;
            const Vec3 bPos = m.pos + Vec3{0.0f, 2.48f + extraCrownH + 0.06f * std::sin(sceneGameTimeF * 4.5f), 0.0f};
            const Mat4 bSpin = translation(bPos) * rotationY(sceneGameTimeF * 2.2f);
            vfxNoShadow.push_back(makeInstance(bSpin * scaling({0.46f, 0.46f, 0.045f}), 0xFF2020,
                                               InstanceKind::Emissive, Shape::Bevel));
            vfxNoShadow.push_back(makeInstance(bSpin * scaling({0.30f, 0.30f, 0.055f}), 0xFFFFFF,
                                               InstanceKind::Emissive, Shape::Bevel));
            vfxNoShadow.push_back(makeInstance(bSpin * scaling({0.14f, 0.14f, 0.065f}), 0xFF2020,
                                               InstanceKind::Emissive, Shape::Bevel));
        }
        if (odVis.godMode) {
            // M5 God-Mode Stim: radiant gold aura ring around teammate.
            const Vec3 gPos = m.pos + Vec3{0.0f, 0.12f, 0.0f};
            for (int seg = 0; seg < 10; ++seg) {
                const float w = sceneGameTimeF * 2.4f + static_cast<float>(seg) * (2.0f * PI / 10.0f);
                const Vec3 sp = gPos + Vec3{std::cos(w) * 0.62f, 0.0f, std::sin(w) * 0.62f};
                vfxNoShadow.push_back(makeInstance(translation(sp) * rotationY(-w) * scaling({0.06f, 0.05f, 0.30f}),
                                                   0xFFD438, InstanceKind::Emissive, Shape::Box));
            }
        }
    }

    // Blackout Layer 3: upload the 6 closest / most visible enemy & teammate spotlights into the shader.
    if (!lightCandidates.empty()) {
        std::sort(lightCandidates.begin(), lightCandidates.end(), [](const LightCandidate& a, const LightCandidate& b) {
            return a.score < b.score;
        });
        const int n = std::min(static_cast<int>(lightCandidates.size()), MAX_ENEMY_LIGHTS);
        frame.effects.enemyLightCount = n;
        for (int i = 0; i < n; ++i) {
            frame.effects.enemyLights[i] = lightCandidates[static_cast<std::size_t>(i)].light;
        }
    }

    // --- Tracers: a short, bright segment flying along the shot path ---
    for (const Tracer& tr : s.tracers) {
        const Vec3 d = tr.to - tr.from;
        const float l = length(d);
        if (l < 1.0f) continue;
        const Vec3 dir = d * (1.0f / l);
        const float start = std::clamp(tr.age * 520.0f + (tr.fromPlayer ? 2.5f : 0.0f), 0.0f, l);
        const float end = std::clamp(start + 34.0f, 0.0f, l);
        if (end - start < 0.4f) continue;
        beam(frame.world, tr.from + dir * start, tr.from + dir * end, tr.fromPlayer ? 0.018f : 0.035f,
             tr.fromPlayer ? 0xFFE7A8 : 0xFF8A4A);
    }

    // --- Grenades and crossbow bolts in flight -------------------------------------
    for (const Grenade& grenade : s.grenades) {
        if (grenade.kind == GRENADE_BOLT) {
            // Distance check instead of grenade.age < 0.02f (grenade.age is not replicated in co-op snapshots).
            if (!grenade.resting && length(grenade.pos - c.eye) < 0.45f) continue;
            const Vec3 dir = length(grenade.vel) > 0.1f ? normalized(grenade.vel) : Vec3{0.0f, 0.0f, 1.0f};
            const float yawB = std::atan2(dir.x, dir.z);
            const float pitchB = -std::asin(std::clamp(dir.y, -1.0f, 1.0f));
            const Mat4 bm = translation(grenade.pos) * rotationY(yawB) * rotationX(pitchB);
            // Dark carbon shaft + green fletching + colored bolt tip
            frame.world.push_back(makeInstance(bm * rotationX(0.5f * PI) * scaling({0.014f, 0.44f, 0.014f}), 0x1E2024,
                                               InstanceKind::Normal, Shape::Cylinder));
            frame.world.push_back(makeInstance(bm * translation({0.0f, 0.0f, -0.17f}) * scaling({0.044f, 0.005f, 0.08f}),
                                               0x4CD45A, InstanceKind::Normal, Shape::Bevel));
            frame.world.push_back(makeInstance(bm * translation({0.0f, 0.0f, -0.17f}) * scaling({0.005f, 0.044f, 0.08f}),
                                               0x4CD45A, InstanceKind::Normal, Shape::Bevel));
            const CrossbowBoltPalette pal = crossbowBoltPalette(grenade.boltEffect, grenade.helmetPenetration);
            const InstanceKind headKind = pal.emissiveTip ? InstanceKind::Emissive : InstanceKind::Normal;
            frame.world.push_back(makeInstance(bm * translation({0.0f, 0.0f, 0.22f}) * scaling({0.028f, 0.028f, 0.065f}),
                                               pal.tipHex, headKind, Shape::Bevel));
            if (!grenade.resting) {
                const float distEye = length(grenade.pos - c.eye);
                const float tailLen = std::min(2.2f, std::max(0.35f, distEye - 0.35f));
                beam(frame.world, grenade.pos - dir * 0.16f, grenade.pos - dir * tailLen, 0.016f, pal.trailHex);
            }
            continue;
        }
        if (grenade.kind == GRENADE_ROCKET || grenade.kind == GRENADE_MOLOTOV || grenade.kind == GRENADE_C4 ||
            grenade.kind == GRENADE_EMP || grenade.kind == GRENADE_SHURIKEN || grenade.kind == GRENADE_CRYO ||
            grenade.kind == GRENADE_THROWING_KNIFE) {
            continue;
        }
        if (grenade.kind != GRENADE_LAUNCHER) {
            // Hand grenade (M5b): smoke/flash as round canisters, frag beveled with fuze head and lever.
            const float tall = grenade.kind == GRENADE_SMOKE ? 0.13f : (grenade.kind == GRENADE_FLASH ? 0.11f : 0.09f);
            const Shape shape = (grenade.kind == GRENADE_SMOKE || grenade.kind == GRENADE_FLASH) ? Shape::Cylinder : Shape::Bevel;
            const Mat4 gm = translation(grenade.pos + Vec3{0.0f, 0.5f * tall - 0.04f, 0.0f}) * rotationY(grenade.spin) *
                            rotationX(grenade.resting ? 1.5708f : grenade.spin * 1.3f);
            frame.world.push_back(makeInstance(gm * scaling({0.065f, tall, 0.065f}), grenadeColor(grenade.kind),
                                               InstanceKind::Normal, shape));
            frame.world.push_back(makeInstance(gm * translation({0.0f, 0.5f * tall + 0.014f, 0.0f}) *
                                                   scaling({0.026f, 0.026f, 0.026f}),
                                               0x8C9298, InstanceKind::Normal, Shape::Cylinder));
            continue;
        }
        // Still in the tube: distance check instead of grenade.age < 0.03f (grenade.age is not
        // replicated in co-op snapshots, which hid friendly M32/underbarrel grenades online).
        if (!grenade.fromEnemy && length(grenade.pos - c.eye) < 0.55f) continue;
        const float tumble = (grenade.age > 0.0f ? grenade.age : s.waves.time) * 9.0f;
        frame.world.push_back(makeInstance(translation(grenade.pos) * rotationX(tumble) *
                                               scaling({0.068f, 0.12f, 0.068f}),
                                           0x3A422E, InstanceKind::Normal, Shape::Cylinder));
        const Vec3 back = normalized(grenade.vel) * -1.0f;
        if (grenade.fromEnemy) {
            // Grenadier grenade (24.11.2026): longer, thicker smoke trail and a red glowing dot
            // so you can see it coming.
            beam(frame.world, grenade.pos + back * 0.1f, grenade.pos + back * 3.4f, 0.055f, 0xD8D4C8);
            frame.world.push_back(makeInstance(translation(grenade.pos) * scaling({0.11f, 0.11f, 0.11f}), 0xFF5030,
                                               InstanceKind::Emissive));
        } else {
            beam(frame.world, grenade.pos + back * 0.1f, grenade.pos + back * 1.6f, 0.03f, 0xC9C9C0); // smoke trail
        }
    }
    // Explosions: fireball, smoke, and debris come from Effects since M5a Step 5 (Explosion event).

    // --- Red barrels (M3, in M5b as true round cylinders with warning band) ---------------
    for (const Barrel& barrel : s.barrels) {
        if (!barrel.standing) continue;
        const Mat4 center = translation(barrel.pos + Vec3{0.0f, 0.5f * BARREL_HEIGHT, 0.0f});
        const float d = 2.0f * BARREL_RADIUS;
        frame.world.push_back(makeInstance(center * scaling({d, BARREL_HEIGHT, d}), 0xB8322A, InstanceKind::Rust, Shape::Cylinder));
        // Reinforcement ribs top, middle, and bottom
        for (float ring : {-0.46f * BARREL_HEIGHT, -0.18f, 0.18f, 0.46f * BARREL_HEIGHT}) {
            frame.world.push_back(makeInstance(center * translation({0.0f, ring, 0.0f}) *
                                                   scaling({d + 0.032f, 0.042f, d + 0.032f}),
                                               0x681B16, InstanceKind::Rust, Shape::Cylinder));
        }
        // Yellow hazmat warning band in the middle
        frame.world.push_back(makeInstance(center * scaling({d + 0.014f, 0.14f, d + 0.014f}), 0xE2AE28, InstanceKind::Normal,
                                           Shape::Cylinder));
        // Lid bung
        frame.world.push_back(makeInstance(center * translation({0.10f, 0.5f * BARREL_HEIGHT + 0.015f, 0.05f}) *
                                               scaling({0.07f, 0.03f, 0.07f}),
                                           0x3A3D40, InstanceKind::Grate, Shape::Cylinder));
    }

    // --- LootDrop: nicer plates and magazines on the ground, still clearly recognizable (M3/M5b) ---
    // Rare buff & loaner weapon drops are drawn by scene_events.cpp (prevents floating magazine inside gold case!).
    for (const LootDrop& loot : s.loot) {
        if (loot.kind != LOOT_PLATE && loot.kind != LOOT_MAG) continue;
        const float bob = 0.04f * std::sin(loot.age * 3.0f);
        const Mat4 pos = translation(loot.pos + Vec3{0.0f, 0.14f + bob, 0.0f}) * rotationY(loot.age * 1.6f);
        if (loot.kind == LOOT_PLATE) {
            // Ballistic armor plate with beveled edges, ceramic core, and blue carry strap.
            const Mat4 pM = pos * rotationX(0.32f);
            frame.world.push_back(makeInstance(pM * scaling({0.30f, 0.36f, 0.048f}), 0x262E38, InstanceKind::Normal, Shape::Bevel));
            frame.world.push_back(makeInstance(pM * translation({0.0f, 0.0f, 0.018f}) * scaling({0.22f, 0.26f, 0.024f}),
                                               0x3A4758, InstanceKind::Grate, Shape::Bevel));
            frame.world.push_back(makeInstance(pM * translation({0.0f, 0.13f, 0.0f}) * scaling({0.20f, 0.035f, 0.056f}),
                                               0x4B9CD3, InstanceKind::Normal, Shape::Bevel));
        } else if (loot.kind == LOOT_MAG) {
            // Curved magazine with steel baseplate and two visible brass cartridges on top.
            const Mat4 mM = pos * rotationX(0.18f);
            frame.world.push_back(makeInstance(mM * scaling({0.075f, 0.21f, 0.115f}), 0x24272C, InstanceKind::Normal, Shape::Bevel));
            frame.world.push_back(makeInstance(mM * translation({0.0f, -0.105f, 0.0f}) * scaling({0.088f, 0.022f, 0.128f}),
                                               0x444950, InstanceKind::Grate, Shape::Bevel));
            for (float zOff : {-0.022f, 0.022f}) {
                frame.world.push_back(makeInstance(mM * translation({0.0f, 0.112f, zOff}) * rotationX(0.5f * PI) *
                                                       scaling({0.026f, 0.095f, 0.026f}),
                                                   0xD8B048, InstanceKind::Gold, Shape::Cylinder));
            }
        }
        vfxNoShadow.push_back(
            makeInstance(translation(loot.pos + Vec3{0.0f, 0.46f + bob, 0.0f}) * rotationY(loot.age * 3.0f) *
                             rotationZ(0.7854f) * scaling({0.068f, 0.068f, 0.068f}),
                         loot.kind == LOOT_PLATE ? 0x6FD0FF : 0xF2C94C, InstanceKind::Emissive, Shape::Bevel));
    }

    // --- Shot-off helmets (M3/M5b: beveled helmet with visor rim) ------------------
    for (const FlyingHelmet& helmet : s.helmets) {
        const Mat4 hm = translation(helmet.pos) * rotationX(helmet.rot) * rotationY(0.7f * helmet.rot);
        frame.world.push_back(makeInstance(hm * scaling({0.26f, 0.14f, 0.27f}), 0x1A1D22, InstanceKind::Normal, Shape::Bevel));
        frame.world.push_back(makeInstance(hm * translation({0.0f, -0.05f, 0.11f}) * scaling({0.22f, 0.05f, 0.06f}), 0x10151B,
                                           InstanceKind::Glass, Shape::Bevel));
    }

    // --- Smoke clouds (M5a, Step 5): a soft, dense cloud instead of gray spheres ------
    // The core is the exact sphere the game core uses to check whether enemies can see through (SmokeCloud::viewCenter,
    // viewRadius): a sight ray that even grazes it is almost completely occluded. Around it are soft
    // puffs that make the edge billowy. Thermal optics see farther through it (M3).
    if (!frame.effects.thermal && values) {
        for (const SmokeCloud& cloud : s.smoke) {
            const float buildup = values->smoke.buildup;
            const float rs = cloud.sightRadius(buildup);
            if (rs < 0.05f) continue;
            std::uint32_t seed = 0;
            std::memcpy(&seed, &cloud.pos.x, sizeof seed);
            std::uint32_t seed2 = 0;
            std::memcpy(&seed2, &cloud.pos.z, sizeof seed2);
            seed = seed * 31u + seed2;
            const Vec3 center = cloud.sightCenter(buildup);
            // In the last half second the cloud thins out instead of vanishing abruptly.
            const float remain = std::clamp((cloud.duration - cloud.age) / 0.5f, 0.0f, 1.0f);
            const float offset = 0.013f * static_cast<float>(seed & 1023u) + 0.07f * cloud.age;

            // Core: sphere with radius EDGE * viewRadius. Up to viewRadius (the game core's sphere)
            // it is fully dense; in the edge beyond, it fades smoothly.
            constexpr float EDGE = 1.15f;
            constexpr float CORE_NOISE = 0.45f;
            constexpr float K = 1.0f / EDGE;
            const float rk = EDGE * rs;
            const float edgeDist = rk * ((1.0f - K) - (1.0f - K * K * K) / 3.0f) / (1.0f - K * K);
            const float density = 3.3f / (edgeDist * (1.0f - 0.88f * CORE_NOISE)) * remain;
            float gray[3];
            linearFrom(0xB9BDBF, gray);
            frame.soft.push_back(makeSoftParticle(translation(center) * scaling({2.0f * rk, 2.0f * rk, 2.0f * rk}), gray, density,
                                          0.0f, 0.0f, CORE_NOISE, offset, K));

            // Puffs on the edge: rotate slowly, sit mostly higher up (the ground clips the bottom).
            for (int k = 0; k < 22; ++k) {
                const std::uint32_t h = seed + static_cast<std::uint32_t>(k) * 2654435761u;
                const float angle = 6.2832f * hashFloat(h) + 0.04f * cloud.age;
                const float steep = -0.30f + 1.20f * hashFloat(h + 1u);
                const float flat = std::sqrt(std::max(1.0f - std::min(steep * steep, 1.0f), 0.0f));
                const float dist = rs * (0.82f + 0.26f * hashFloat(h + 2u));
                const Vec3 pos = center + Vec3{std::cos(angle) * flat, steep, std::sin(angle) * flat} * dist;
                const float rb = rs * (0.30f + 0.20f * hashFloat(h + 3u)) * (1.0f + 0.05f * std::sin(cloud.age * 0.5f + k));
                float color[3];
                linearFrom((k & 1) ? 0xB1B5B8 : 0xC4C8CA, color);
                frame.soft.push_back(makeSoftParticle(translation(pos) * rotationY(1.7f * static_cast<float>(k)) *
                                                  scaling({2.0f * rb, 1.7f * rb, 2.0f * rb}),
                                              color, 1.7f / ((4.0f / 3.0f) * 0.85f * rb) * remain, 0.0f, 0.0f, 0.9f,
                                              offset + 3.7f * static_cast<float>(k)));
            }
        }
    }

    // --- Mega-Update (v9) + Boss Offensive Phase 1 & 2 (Commander VEX): modular scene extensions ---
    {
        const int hiddenTeammate =
            (p.bledOut && live.spectatorFirstPerson && spectatorTarget) ? spectatorTarget->slot : -1;
        appendSceneEquipment(world, s, c, sceneGameTime, frame, vfxNoShadow, live.spectatorFirstPerson);
        appendSceneBosses(world, s, c, sceneGameTime, frame, vfxNoShadow);
        appendSceneVex(world, s, c, sceneGameTime, frame, vfxNoShadow);
        appendSceneEvents(world, s, c, sceneGameTime, frame, vfxNoShadow);
        appendSceneCoop(world, s, c, sceneGameTime, frame, vfxNoShadow, hiddenTeammate);
        // Foundation 29.11.2026: new field equipment & killstreaks (dispatcher in scene_field_ks.cpp)
        appendSceneFieldKs(world, s, c, sceneGameTime, frame, vfxNoShadow);
    }

    // --- Horizon backdrop (M5b, Step 8): at end of world list, no shadow ---
    if (!backdropNoShadow.empty()) {
        frame.world.insert(frame.world.end(), backdropNoShadow.begin(), backdropNoShadow.end());
        frame.effects.shadowlessCount += static_cast<int>(backdropNoShadow.size());
    }
    // --- Glowing VFX beams, flashlight lenses, pings & mortar rings: no shadow ---
    if (!vfxNoShadow.empty()) {
        frame.world.insert(frame.world.end(), vfxNoShadow.begin(), vfxNoShadow.end());
        frame.effects.shadowlessCount += static_cast<int>(vfxNoShadow.size());
    }
    // --- Lasers of co-op teammates & Juggernaut: also at end without shadow ---
    if (!teammateLasers.empty()) {
        frame.world.insert(frame.world.end(), teammateLasers.begin(), teammateLasers.end());
        frame.effects.shadowlessCount += static_cast<int>(teammateLasers.size());
    }
    if (!juggernautLaser.empty()) {
        frame.world.insert(frame.world.end(), juggernautLaser.begin(), juggernautLaser.end());
        frame.effects.shadowlessCount += static_cast<int>(juggernautLaser.size());
    }

    // --- Weapon / mortar designator / combat knife in hand + laser beam ---
    // Laser dot and beam go at the very end of the world boxes: they cast no shadow.
    const double targetTime = live.visualTime >= 0.0 ? live.visualTime : static_cast<double>(state.tick) / 60.0;
    auto drawFirstPersonView = [&](const GameState& sView, const GameState& sWorld, const WeaponValues* wValues,
                                   const Build* wBuild, float viewOpticImage, float fireModeToggleAge) {
        const PlayerState& ps = sView.player;
        const WeaponState& ws = sView.weapon;
        const WeaponClass wCl = wValues ? wValues->weaponClass : static_cast<WeaponClass>(std::clamp(ws.weaponClass, 0, WEAPON_COUNT - 1));
        const bool groundWeapon = ps.downed && isPistol(wCl);
        const bool laserVisible = ws.laserOn && !ps.knifeEquipped && !ps.mortarAiming && !ps.dead &&
                                  (!ps.downed || groundWeapon);
        if (!ps.dead && !ps.downed && drawFirstPersonFieldKs(world, sView, sWorld, c, targetTime, frame)) {
            // Foundation 29.11.2026: Napalm designator or Minigun in Juggernaut suit (group files)
        } else if (!ps.dead && !ps.downed && ps.mortarAiming) {
            const MortarPreview mp = computeMortarPreview(world, sWorld, c);
            Vec3 source;
            Vec3 localDir{0.0f, 0.0f, 1.0f};
            buildMortarTargeter(sView, c, targetTime, mp.roofBlocked, mp.valid, frame.nearView, &source, &localDir);

            const float stretch =
                std::tan(degToRad(c.fovDeg) * 0.5f) / std::tan(degToRad(WEAPON_FOV) * 0.5f);
            const Mat4 cam = cameraTransform(c);
            const Vec3 local{source.x * stretch, source.y * stretch, source.z};
            const Vec3 dirLocal = normalized({localDir.x * stretch, localDir.y * stretch, localDir.z});
            const Vec3 start = transformPoint(cam, local);
            const Vec3 devDir = normalized(transformDirection(cam, dirLocal));
            const unsigned int beamColor = mp.roofBlocked ? 0xFFA622 : 0x2AFF68;
            const std::size_t before = frame.world.size();
            if (mp.valid) {
                const Vec3 rayDir = normalized(mp.laserHit - start);
                const unsigned int dotOuter = mp.roofBlocked ? 0xFF9418 : 0x22FF60;
                const unsigned int dotCore = mp.roofBlocked ? 0xFFF0C8 : 0xDCFFE6;
                addLocalLaserDot(frame.world, mp.laserHit, rayDir, mp.distance, dotOuter, dotCore);
                if (length(mp.laserHit - start) > 0.08f && dot(mp.laserHit - start, rayDir) > 0.04f) {
                    beam(frame.world, start, mp.laserHit, 0.0022f * stretch, beamColor);
                }
            } else {
                const Vec3 target = c.eye + lookDirection(c.yaw, c.pitch) * 45.0f;
                beam(frame.world, start, target, 0.0016f * stretch, 0x24CC58);
                (void)devDir;
            }
            frame.effects.shadowlessCount += static_cast<int>(frame.world.size() - before);
        } else if (!ps.dead && !ps.downed && ps.knifeEquipped) {
            buildKnifeView(sView, c, frame.nearView);
        } else if (!ps.dead && (!ps.downed || groundWeapon) && viewOpticImage < 0.92f) {
            Vec3 source;
            Vec3 localDir{0.0f, 0.0f, 1.0f};
            bool hasSecondLaser = false;
            Vec3 secondSource;
            Vec3 secondLocalDir{0.0f, 0.0f, 1.0f};
            const bool hasLaser = buildWeaponView(values, wValues, wBuild, sView, c, frame.nearView, &source, &localDir,
                                                  frame.effects, fireModeToggleAge,
                                                  &hasSecondLaser, &secondSource, &secondLocalDir);
            if (groundWeapon) adjustWeaponWhileDowned(sView, c, frame);
            if ((hasLaser || hasSecondLaser) && laserVisible) {
                // The weapon has its own fixed FOV, the world has another. For the beam to start
                // exactly at the side rail and continue parallel to the barrel without a kink,
                // start point and direction are equally transformed into the world FOV.
                const float stretch =
                    std::tan(degToRad(c.fovDeg) * 0.5f) / std::tan(degToRad(WEAPON_FOV) * 0.5f);
                const Mat4 cam = cameraTransform(c);
                auto emitLocalLaser = [&](Vec3 src, Vec3 dirIn) {
                    const Vec3 local{src.x * stretch, src.y * stretch, src.z};
                    const Vec3 dirLocal = normalized({dirIn.x * stretch, dirIn.y * stretch, dirIn.z});
                    const Vec3 start = transformPoint(cam, local);
                    const Vec3 laserDir = normalized(transformDirection(cam, dirLocal));
                    // If the player stands very close to a wall, the short check ray from the eye
                    // prevents the laser from jumping through the wall behind it.
                    const Vec3 toStart = start - c.eye;
                    const float startDist = length(toStart);
                    const Vec3 rayStart =
                        (startDist > 0.02f &&
                         laserRange(world, sWorld, c.eye, toStart * (1.0f / startDist), startDist) < startDist - 0.01f)
                            ? c.eye
                            : start;
                    const float dist = laserRange(world, sWorld, rayStart, laserDir, 150.0f);
                    if (dist > 0.08f) {
                        const Vec3 hit = rayStart + laserDir * dist;
                        const std::size_t before = frame.world.size();
                        addLocalLaserDot(frame.world, hit, laserDir, length(hit - c.eye));
                        if (length(hit - start) > 0.06f && dot(hit - start, laserDir) > 0.04f) {
                            beam(frame.world, start, hit, 0.0014f * stretch, 0xFF2A1E);
                        }
                        frame.effects.shadowlessCount += static_cast<int>(frame.world.size() - before);
                    }
                };
                if (hasLaser) emitLocalLaser(source, localDir);
                if (hasSecondLaser) emitLocalLaser(secondSource, secondLocalDir);
            }
        } else if (laserVisible && !ps.dead && !ps.downed) {
            // Through the scope (weapon hidden): fine laser dot straight ahead on the target.
            const Vec3 fwd = lookDirection(c.yaw, c.pitch);
            const float dist = laserRange(world, sWorld, c.eye, fwd, 150.0f);
            const Vec3 hit = c.eye + fwd * dist;
            const std::size_t before = frame.world.size();
            addLocalLaserDot(frame.world, hit, fwd, dist);
            frame.effects.shadowlessCount += static_cast<int>(frame.world.size() - before);
        }
    };

    if (!p.bledOut) {
        drawFirstPersonView(s, s, weapon, world.build(), opticImage, live.fireModeToggleAge);
    } else if (hasFullSpectator && values) {
        GameState sView;
        sView.player = s.spectator.player;
        sView.player.bledOut = false;
        sView.weapon = s.spectator.weapon;
        sView.view = s.spectator.view;
        const PlayerState& sp = s.spectator.player;
        const bool isDownedBackup = spectatorActiveIsDownedBackup(*values, s.spectator, live.coopLobby);
        const bool activeIsLoaner =
            !isDownedBackup && sp.hasRentalWeapon && sp.rentalWeaponSeed != 0u &&
            static_cast<int>(sp.rentalWeaponSlot) == s.spectator.activeWeapon;
        const Build spectatorBuild =
            isDownedBackup
                ? Build{}
                : computeTeammateBuild(*values, s.spectator.slot, s.spectator.weapon.weaponClass, activeIsLoaner,
                                       sp.rentalWeaponSeed, live.coopLobby);
        const WeaponValues spectatorW = computeSpectatorWeapon(*values, s.spectator, live.coopLobby);
        drawFirstPersonView(sView, s, &spectatorW, &spectatorBuild, spectatorOpticImage, -1.0f);
    } else if (spectatorTarget && live.spectatorFirstPerson) {
        if (spectatorTarget->downed) {
            // Downed teammate: show tilted last-stand pistol in 1st-person view!
            const WeaponClass weaponClass = static_cast<WeaponClass>(
                std::clamp(spectatorTarget->activeWeaponKind, 0, WEAPON_COUNT - 1));
            if (isPistol(weaponClass)) {
                const float ads = smoothstep(spectatorTarget->adsRatio);
                const float kick = spectatorTarget->muzzleFlash * 0.025f;
                const Vec3 pos{lerp(0.14f, 0.0f, ads), lerp(-0.17f, -0.11f, ads), lerp(0.36f, 0.30f, ads) - kick};
                const Mat4 weaponTransform = cameraTransform(c) * translation(pos) * rotationZ(lerp(0.24f, 0.05f, ads)) *
                                             rotationX(lerp(0.05f, 0.0f, ads) - 0.06f * spectatorTarget->muzzleFlash);
                if (invert(weaponTransform, &frame.effects.weaponInvView)) frame.effects.weaponPatternView = true;
                drawTeammateWeapon(frame.nearView, world.values(), *spectatorTarget,
                                   teammateLoadout(live, spectatorTarget->slot), weaponTransform);
            }
        } else if (spectatorTarget->knifeEquipped) {
            buildKnifeView(s, c, frame.nearView, true, spectatorTarget->stepPhase, spectatorTarget->sprintRatio);
        } else if (spectatorOpticImage < 0.92f) {
            // Fallback while no full spectator snapshot is available yet.
            const float ads = spectatorTarget->akimbo ? 0.0f : smoothstep(spectatorTarget->adsRatio);
            const float spr = smoothstep(spectatorTarget->sprintRatio);
            const float bobX = std::sin(spectatorTarget->stepPhase) * 0.008f * (1.0f - 0.75f * ads);
            const float bobY = std::fabs(std::cos(spectatorTarget->stepPhase)) * 0.006f * (1.0f - 0.75f * ads);
            if (spectatorTarget->akimbo) {
                const float kickR = spectatorTarget->muzzleFlash * 0.025f;
                const float kickL = spectatorTarget->muzzleFlashLeft * 0.025f;
                const Vec3 posR{0.19f + bobX, -0.17f - bobY - 0.06f * spr, 0.36f - kickR};
                const Vec3 posL{-0.19f + bobX, -0.17f - bobY - 0.06f * spr, 0.36f - kickL};
                const Mat4 wtR = cameraTransform(c) * translation(posR) * rotationY(-0.06f - 0.20f * spr) *
                                 rotationX(-0.28f * spr - 0.06f * spectatorTarget->muzzleFlash);
                const Mat4 wtL = cameraTransform(c) * translation(posL) * rotationY(0.06f + 0.20f * spr) *
                                 rotationX(-0.28f * spr - 0.06f * spectatorTarget->muzzleFlashLeft);
                if (invert(wtR, &frame.effects.weaponInvView)) frame.effects.weaponPatternView = true;
                drawTeammateWeapon(frame.nearView, world.values(), *spectatorTarget,
                                   teammateLoadout(live, spectatorTarget->slot), wtR, nullptr,
                                   OverdriveTempWeapon::None, spectatorTarget->muzzleFlash);
                drawTeammateWeapon(frame.nearView, world.values(), *spectatorTarget,
                                   teammateLoadout(live, spectatorTarget->slot), wtL, nullptr,
                                   OverdriveTempWeapon::None, spectatorTarget->muzzleFlashLeft);
            } else {
                const float kick = spectatorTarget->muzzleFlash * 0.025f;
                const Vec3 pos = {lerp(0.18f, 0.0f, ads) + bobX,
                                  lerp(-0.18f, -0.125f, ads) - bobY - 0.06f * spr,
                                  lerp(0.36f, 0.28f, ads) - kick};
                const Mat4 weaponTransform = cameraTransform(c) * translation(pos) * rotationY(-0.35f * spr) *
                                             rotationX(0.18f * spr - 0.05f * spectatorTarget->muzzleFlash);
                if (invert(weaponTransform, &frame.effects.weaponInvView)) frame.effects.weaponPatternView = true;
                drawTeammateWeapon(frame.nearView, world.values(), *spectatorTarget,
                                   teammateLoadout(live, spectatorTarget->slot), weaponTransform);
            }
        }
    }
}

} // namespace

void buildSceneFrame(const World& world, const WorldState& state, const Settings& settings,
                     float aspectRatio, const LiveLook& live, SceneFrame& frame) {
    frame.world.clear();
    frame.nearView.clear();
    frame.soft.clear();
    frame.camera = CameraData{};
    frame.effects = FrameEffects{};

    if (hasGameRules(world.scene())) {
        buildGame(world, state, settings, aspectRatio, live, frame);
        return;
    }

    // --- Probe and stress test (M0.5) ------------------------------------
    CameraData& c = frame.camera;
    c.eye = state.player.pos + Vec3{0.0f, EYE_HEIGHT, 0.0f};
    c.yaw = live.active ? live.yaw : state.player.yaw;
    c.pitch = live.active ? live.pitch : state.player.pitch;
    c.fovDeg = 59.0f; // fixed test scene spec: 90 degrees horizontal at 16:9

    const bool stress = world.scene() == Scene::Stress;
    frame.shadowCenter = stress ? Vec3{0.0f, 0.0f, 0.0f} : state.player.pos;
    frame.shadowRadius = stress ? 18.0f : 28.0f;

    for (const Block& block : world.blocks()) {
        const InstanceKind kind = block.kind == BlockKind::Floor ? InstanceKind::Grid : InstanceKind::Normal;
        frame.world.push_back(makeInstance(block.modelMatrix(), block.color, kind));
    }
    if (world.scene() == Scene::Probe) {
        const float edge = World::cubeSize();
        frame.world.push_back(makeInstance(translation(World::cubeCenter()) * rotationY(state.cubeAngle) *
                                               scaling({edge, edge, edge}),
                                           COLOR_CUBE));
    }
    for (const Figure& figure : state.figures) {
        for (const FigurePart& part : computePose(figure)) {
            frame.world.push_back(makeInstance(part.world, stressColor(part.kind)));
        }
    }
}

bool ejectionPoint(const World& world, const GameState& s, const Settings& settings, float aspectRatio,
                   EjectionPoint* ejection, bool leftHand) {
    return pointOnWeapon(world, s, settings, aspectRatio, WeaponPointKind::Ejection, ejection, leftHand);
}

bool magazinePoint(const World& world, const GameState& s, const Settings& settings, float aspectRatio,
                   EjectionPoint* ejection, bool leftHand) {
    return pointOnWeapon(world, s, settings, aspectRatio, WeaponPointKind::Magazine, ejection, leftHand);
}

bool muzzlePoint(const World& world, const GameState& s, const Settings& settings, float aspectRatio,
                 EjectionPoint* ejection, bool leftHand) {
    return pointOnWeapon(world, s, settings, aspectRatio, WeaponPointKind::Muzzle, ejection, leftHand);
}

float opticImageRatio(const WeaponValues& weapon, float adsRatio) {
    if (weapon.optic != OpticKind::Scope && weapon.optic != OpticKind::Thermal) return 0.0f;
    // Smooth transition in [0.68 .. 0.88] (3D weapon hides only at >= 0.92 -> no hard popping!).
    return smoothstep((adsRatio - 0.68f) / 0.20f);
}

WeaponValues computeTeammateWeapon(const Values& values, const TeammateState& m, const PacketLobbyState* lobby) {
    const WeaponClass weaponClass = static_cast<WeaponClass>(std::clamp(m.activeWeaponKind, 0, WEAPON_COUNT - 1));
    const Build build = computeTeammateBuild(values, m.slot, m.activeWeaponKind, m.hasRentalWeapon, m.rentalWeaponSeed, lobby);
    return computeWeapon(values, build, weaponClass);
}

WeaponValues computeSpectatorWeapon(const Values& values, const SpectatorState& sp, const PacketLobbyState* lobby) {
    const WeaponClass weaponClass = static_cast<WeaponClass>(std::clamp(sp.weapon.weaponClass, 0, WEAPON_COUNT - 1));
    const PlayerState& p = sp.player;
    const bool isDownedBackup = spectatorActiveIsDownedBackup(values, sp, lobby);
    const bool isLoaner =
        !isDownedBackup && p.hasRentalWeapon && p.rentalWeaponSeed != 0u &&
        static_cast<int>(p.rentalWeaponSlot) == sp.activeWeapon;
    const Build build = isDownedBackup
                            ? Build{}
                            : computeTeammateBuild(values, sp.slot, sp.weapon.weaponClass, isLoaner, p.rentalWeaponSeed,
                                                   lobby);
    return computeWeapon(values, build, weaponClass);
}

bool projectPoint(const CameraData& camera, float aspectRatio, Vec3 point, float* x, float* y) {
    const Mat4 transform = cameraTransform(camera);
    const Vec3 right{transform.m[0], transform.m[1], transform.m[2]}, up{transform.m[4], transform.m[5], transform.m[6]}, fwd{transform.m[8], transform.m[9], transform.m[10]};
    const Vec3 d = point - camera.eye;
    const float depth = dot(d, fwd);
    if (depth < 0.05f) return false;
    const float half = std::tan(degToRad(camera.fovDeg) * 0.5f);
    *x = 0.5f + 0.5f * dot(d, right) / (depth * half * std::max(aspectRatio, 0.1f));
    *y = 0.5f - 0.5f * dot(d, up) / (depth * half);
    return true;
}

} // namespace milly
