// Co-op & Ping: 3D ping markers, teammate 3rd-person reload animation, and downed pistol (Last Stand).
#include "client/scene_extras.h"

#include "client/weapon_model.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace milly {

namespace {

unsigned int pingColorHex(const GameState& s, const WorldPing& ping) {
    switch (ping.kind) {
    case PingKind::Enemy: {
        EnemyType type = EnemyType::Soldier;
        if (ping.targetIndex >= 0 && ping.targetIndex < static_cast<int>(s.soldiers.size()) &&
            s.soldiers[static_cast<std::size_t>(ping.targetIndex)].alive) {
            type = s.soldiers[static_cast<std::size_t>(ping.targetIndex)].type;
        } else if (ping.detail < static_cast<std::uint8_t>(ENEMY_TYPE_COUNT)) {
            type = static_cast<EnemyType>(ping.detail);
        }
        if (type == EnemyType::Juggernaut) return 0xFFCE48;
        if (type == EnemyType::Pyro) return 0xFF8A34;
        if (type == EnemyType::Phantom) return 0x60F5C8;
        if (type == EnemyType::Technician) return 0x58C6FF;
        if (type == EnemyType::CommanderVex) return 0xFF3A30;
        return 0xFF3630;
    }
    case PingKind::Sentry: return 0xFF6048;
    case PingKind::Barrel: return 0xFF8A22;
    case PingKind::Crate: return 0x3CE078;
    case PingKind::LootDrop: return 0xFFD24A;
    case PingKind::FortressGate:
        return (ping.targetIndex >= 2) ? 0xFF8448 : 0x48E894;
    case PingKind::FortressPad:
        if (ping.targetIndex >= 0 && ping.targetIndex < FORTRESS_PAD_COUNT) {
            const FortressPadState& pad = s.fortress.pads[static_cast<std::size_t>(ping.targetIndex)];
            if (pad.active() && pad.hpMax > 0.1f && pad.hp < pad.hpMax * 0.99f) {
                return (pad.hp < pad.hpMax * 0.45f) ? 0xFF5644 : 0xFFC644;
            }
        }
        return 0x52DAFF;
    case PingKind::Location: return 0x4CE4FF;
    }
    return 0x4CE4FF;
}

Mat4 loadInstanceMat(const Instance& inst) {
    Mat4 m;
    std::memcpy(m.m, inst.transform, sizeof(m.m));
    return m;
}

void storeInstanceMat(Instance& inst, const Mat4& m) {
    std::memcpy(inst.transform, m.m, sizeof(m.m));
}

float smootherstep(float x) {
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * x * (x * (x * 6.0f - 15.0f) + 10.0f);
}

float ramp(float t, float t0, float t1) {
    if (t1 <= t0 + 1.0e-5f) return t >= t1 ? 1.0f : 0.0f;
    return smootherstep((t - t0) / (t1 - t0));
}

float trapezoid(float t, float in0, float in1, float out0, float out1) {
    return ramp(t, in0, in1) * (1.0f - ramp(t, out0, out1));
}

float bell(float t, float t0, float peak, float t1) {
    if (t <= t0 || t >= t1) return 0.0f;
    return t <= peak ? ramp(t, t0, peak) : (1.0f - ramp(t, peak, t1));
}

// Right-handed rotation around unit axis `a` by `angle` radians.
Mat4 rotationAround(Vec3 a, float angle) {
    const float c = std::cos(angle), s = std::sin(angle), t = 1.0f - c;
    Mat4 r;
    r.m[0] = c + a.x * a.x * t;
    r.m[1] = a.y * a.x * t + a.z * s;
    r.m[2] = a.z * a.x * t - a.y * s;
    r.m[4] = a.x * a.y * t - a.z * s;
    r.m[5] = c + a.y * a.y * t;
    r.m[6] = a.z * a.y * t + a.x * s;
    r.m[8] = a.x * a.z * t + a.y * s;
    r.m[9] = a.y * a.z * t - a.x * s;
    r.m[10] = c + a.z * a.z * t;
    return r;
}

// Builds a right-handed limb matrix from topPoint (+Y) to bottomPoint (-Y) matching scene_frame_figures.cpp.
Mat4 limbMatrix(Vec3 topPoint, Vec3 bottomPoint, Vec3 fwdHint, float widthX, float depthZ) {
    const Vec3 d = topPoint - bottomPoint;
    const float l = std::max(length(d), 0.01f);
    const Vec3 y = d * (1.0f / l);
    Vec3 x = cross(y, fwdHint);
    x = length(x) > 1.0e-3f ? normalized(x) : Vec3{1.0f, 0.0f, 0.0f};
    const Vec3 z = cross(x, y);
    const Vec3 m = (topPoint + bottomPoint) * 0.5f;
    Mat4 r;
    r.m[0] = x.x * widthX, r.m[1] = x.y * widthX, r.m[2] = x.z * widthX;
    r.m[4] = y.x * l, r.m[5] = y.y * l, r.m[6] = y.z * l;
    r.m[8] = z.x * depthZ, r.m[9] = z.y * depthZ, r.m[10] = z.z * depthZ;
    r.m[12] = m.x, r.m[13] = m.y, r.m[14] = m.z;
    return r;
}

// 2-joint arm IK (shoulder -> elbow -> hand) matching scene_frame_figures.cpp.
void setArmIK(Mat4& upperArm, Mat4& forearm, Vec3 shoulder, Vec3 handTarget, Vec3 elbowHint, Vec3 fwdHint) {
    constexpr float L1 = 0.30f;
    constexpr float L2 = 0.29f;
    const Vec3 diff = handTarget - shoulder;
    const float rawDist = length(diff);
    const float dist = std::clamp(rawDist, 0.12f, L1 + L2 - 0.008f);
    const Vec3 dir = rawDist > 1.0e-4f ? diff * (1.0f / rawDist) : Vec3{0.0f, -1.0f, 0.0f};
    const Vec3 hand = shoulder + dir * dist;
    Vec3 side = elbowHint - dir * dot(elbowHint, dir);
    side = length(side) > 1.0e-3f ? normalized(side) : Vec3{0.0f, -1.0f, 0.0f};
    const float along = (L1 * L1 - L2 * L2 + dist * dist) / (2.0f * dist);
    const float offset = std::sqrt(std::max(L1 * L1 - along * along, 0.0f));
    const Vec3 elbow = shoulder + dir * along + side * offset;
    upperArm = limbMatrix(shoulder, elbow, fwdHint, 0.11f, 0.12f);
    forearm = limbMatrix(elbow, hand, fwdHint, 0.095f, 0.10f);
}

bool isMagFedWeapon(WeaponClass wc) {
    switch (weaponArchetype(wc)) {
    case WeaponClass::Shotgun:
    case WeaponClass::Browning725:
    case WeaponClass::Kar98k:
    case WeaponClass::Revolver:
    case WeaponClass::GrenadeLauncher:
    case WeaponClass::Crossbow:
    case WeaponClass::Rpg:
    case WeaponClass::Flamethrower:
        return false;
    default:
        return true;
    }
}

} // namespace

void fillTeammateReloadWeaponPose(const TeammateState& m, WeaponPose& pose) {
    pose = WeaponPose{};
    pose.hands = false;
    if (!m.reloading) return;

    const float r = std::clamp(m.reloadRatio, 0.0f, 1.0f);
    const WeaponClass wc = static_cast<WeaponClass>(std::clamp(m.activeWeaponKind, 0, WEAPON_COUNT - 1));

    if (actsLike(wc, WeaponClass::Shotgun)) {
        pose.shell = r;
        return;
    }
    if (actsLike(wc, WeaponClass::Browning725)) {
        pose.breakOpen = trapezoid(r, 0.10f, 0.24f, 0.72f, 0.86f);
        pose.shell = (r >= 0.32f && r <= 0.72f) ? std::clamp((r - 0.32f) / 0.40f, 0.0f, 1.0f) : -1.0f;
        return;
    }
    if (actsLike(wc, WeaponClass::Kar98k)) {
        pose.boltLift = trapezoid(r, 0.08f, 0.18f, 0.80f, 0.90f);
        pose.chargingHandle = trapezoid(r, 0.16f, 0.28f, 0.70f, 0.82f);
        pose.shell = (r >= 0.32f && r <= 0.68f) ? std::clamp((r - 0.32f) / 0.36f, 0.0f, 1.0f) : -1.0f;
        return;
    }
    if (actsLike(wc, WeaponClass::Revolver)) {
        pose.breakOpen = 1.0f; // stays open: the ratio restarts with every single round
        return;
    }
    if (actsLike(wc, WeaponClass::GrenadeLauncher)) {
        pose.shell = r;
        return;
    }
    if (actsLike(wc, WeaponClass::Rpg)) {
        if (r < 0.24f) {
            pose.magRemoved = true;
            pose.magDrop = 1.0f;
            pose.shell = 1.0f;
        } else if (r < 0.42f) {
            pose.magRemoved = false;
            pose.magDrop = 1.0f;
            pose.shell = 1.0f - ramp(r, 0.24f, 0.42f);
        } else if (r < 0.78f) {
            pose.magRemoved = false;
            pose.shell = 0.0f;
            pose.magDrop = 1.0f - ramp(r, 0.42f, 0.78f);
        }
        return;
    }
    if (actsLike(wc, WeaponClass::P90)) {
        constexpr float tDrop = 0.36f, tIns0 = 0.52f, tIns1 = 0.74f, tSlap = 0.82f;
        const bool magOut = r >= tDrop && r < tIns0;
        pose.magRemoved = magOut;
        if (r < tDrop) {
            const float unlatch = ramp(r, 0.12f, 0.24f);
            const float slideOff = ramp(r, 0.18f, tDrop);
            pose.magLift = 0.45f * unlatch + 0.55f * slideOff;
            pose.magTilt = 0.24f * unlatch;
            pose.magDrop = slideOff;
        } else if (magOut) {
            pose.magLift = 1.0f;
            pose.magTilt = 0.22f;
            pose.magDrop = 1.0f;
        } else {
            const float slideIn = 1.0f - ramp(r, tIns0, tIns1);
            const float slapDown = 1.0f - ramp(r, tSlap - 0.03f, tSlap + 0.06f);
            pose.magDrop = slideIn;
            pose.magLift = 0.76f * slideIn + 0.24f * slapDown;
            pose.magTilt = 0.10f * slideIn + 0.13f * slapDown;
        }
        pose.chargingHandle = bell(r, 0.84f, 0.90f, 0.96f);
        pose.bolt = pose.chargingHandle;
        return;
    }
    if (actsLike(wc, WeaponClass::Lmg) || actsLike(wc, WeaponClass::PkpPecheneg) || actsLike(wc, WeaponClass::Mg4)) {
        constexpr float tDrop = 0.38f, tIns0 = 0.52f, tIns1 = 0.68f;
        const bool magOut = r >= tDrop && r < tIns0;
        pose.magRemoved = magOut;
        pose.topCover = trapezoid(r, 0.08f, 0.20f, 0.80f, 0.88f);
        pose.beltFeed = trapezoid(r, 0.20f, 0.30f, 0.68f, 0.78f);
        if (r < 0.24f) {
            pose.magDrop = 0.0f;
        } else if (r < tDrop) {
            pose.magDrop = ramp(r, 0.24f, tDrop);
            pose.magTilt = -0.14f * ramp(r, 0.24f, 0.32f);
        } else if (magOut) {
            pose.magDrop = 1.0f;
            pose.magTilt = -0.13f;
        } else if (r < tIns1) {
            pose.magDrop = 1.0f - ramp(r, tIns0, tIns1);
            pose.magTilt = -0.12f * (1.0f - ramp(r, tIns0 + 0.04f, tIns1));
        }
        pose.chargingHandle = bell(r, 0.86f, 0.92f, 0.98f);
        pose.bolt = pose.chargingHandle;
        return;
    }
    if (actsLike(wc, WeaponClass::Crossbow)) {
        pose.magRemoved = r >= 0.34f && r < 0.52f;
        pose.magDrop = bell(r, 0.10f, 0.44f, 0.82f);
        return;
    }
    if (actsLike(wc, WeaponClass::Flamethrower)) {
        pose.magDrop = trapezoid(r, 0.14f, 0.32f, 0.62f, 0.82f);
        return;
    }
    if (actsLike(wc, WeaponClass::Pistol) || actsLike(wc, WeaponClass::Deagle)) {
        constexpr float tDrop = 0.32f, tIns0 = 0.48f, tIns1 = 0.72f;
        pose.magRemoved = r >= tDrop && r < tIns0;
        pose.magDrop = pose.magRemoved ? 1.0f : (r < tDrop ? ramp(r, 0.10f, tDrop) : (1.0f - ramp(r, tIns0, tIns1)));
        pose.bolt = r < 0.76f ? ramp(r, 0.04f, 0.12f) : (1.0f - ramp(r, 0.76f, 0.86f));
        return;
    }

    // Standard magazine-fed rifles / SMGs / DMR / Sniper / AA-12:
    constexpr float tDrop = 0.36f, tIns0 = 0.54f, tIns1 = 0.76f;
    const bool magOut = r >= tDrop && r < tIns0;
    pose.magRemoved = magOut;
    pose.magDrop = magOut ? 1.0f : (r < tDrop ? ramp(r, 0.14f, tDrop) : (1.0f - ramp(r, tIns0, tIns1)));
    const float rockAngle = (actsLike(wc, WeaponClass::AssaultRifleSilenced) || actsLike(wc, WeaponClass::Dmr)) ? -0.36f
                            : (actsLike(wc, WeaponClass::ScarH) || actsLike(wc, WeaponClass::Aa12))            ? -0.18f
                                                                                               : -0.09f;
    pose.magTilt = magOut ? rockAngle
                          : (r < tDrop ? rockAngle * ramp(r, 0.12f, 0.26f)
                                       : rockAngle * (1.0f - ramp(r, tIns0, tIns1)));
    pose.chargingHandle = bell(r, 0.78f, 0.85f, 0.93f);
    pose.bolt = pose.chargingHandle;
    if (actsLike(wc, WeaponClass::Sniper)) {
        pose.boltLift = trapezoid(r, 0.76f, 0.81f, 0.89f, 0.94f);
    }
}

void applyTeammateReloadPose(FigurePose& pose, const TeammateState& m, std::vector<Instance>* extraParts) {
    if (!m.reloading) return;

    const float r = std::clamp(m.reloadRatio, 0.0f, 1.0f);
    const WeaponClass wc = static_cast<WeaponClass>(std::clamp(m.activeWeaponKind, 0, WEAPON_COUNT - 1));
    const float stance = ramp(r, 0.0f, 0.13f) * (1.0f - ramp(r, 0.86f, 1.0f));
    if (stance <= 0.001f) return;

    auto transformOf = [&](BodyPartKind k) -> Mat4& { return pose[static_cast<std::size_t>(k)].world; };

    // Extract chest frame axes (+X = left, +Y = up, +Z = forward).
    const Mat4& chest = transformOf(BodyPartKind::Chest);
    const Vec3 bx = normalized({chest.m[0], chest.m[1], chest.m[2]});
    const Vec3 by = normalized({chest.m[4], chest.m[5], chest.m[6]});
    const Vec3 bz = normalized({chest.m[8], chest.m[9], chest.m[10]});
    const Vec3 chestCenter = positionOf(chest);

    // 1. Head glance down & slightly toward the weapon while reloading.
    const Vec3 neckPivot = transformPoint(transformOf(BodyPartKind::Head), {0.0f, -0.5f, 0.0f});
    const Mat4 headTilt = translation(neckPivot) * rotationAround(by, -0.11f * stance) *
                          rotationAround(bx, 0.17f * stance) * translation(-neckPivot);
    transformOf(BodyPartKind::Head) = headTilt * transformOf(BodyPartKind::Head);
    transformOf(BodyPartKind::Helmet) = headTilt * transformOf(BodyPartKind::Helmet);

    // 2. Decompose current Weapon transform into orthonormal frame + scale.
    const Mat4 origWep = transformOf(BodyPartKind::Weapon);
    const float sx = std::max(length({origWep.m[0], origWep.m[1], origWep.m[2]}), 1.0e-4f);
    const float sy = std::max(length({origWep.m[4], origWep.m[5], origWep.m[6]}), 1.0e-4f);
    const float sz = std::max(length({origWep.m[8], origWep.m[9], origWep.m[10]}), 1.0e-4f);
    const Mat4 baseWep = origWep * scaling({1.0f / sx, 1.0f / sy, 1.0f / sz});

    // Weapon-specific reload tilt, elevation, and tactile seat/rack bumps in weapon-local space
    // (+X = left, +Y = up, +Z = forward).
    const bool pistol = isPistol(wc);
    const bool shotgun = actsLike(wc, WeaponClass::Shotgun);
    const bool cylinder = actsLike(wc, WeaponClass::Revolver) || actsLike(wc, WeaponClass::GrenadeLauncher);
    const bool rpg = actsLike(wc, WeaponClass::Rpg);
    const bool p90 = actsLike(wc, WeaponClass::P90);
    const bool lmg = actsLike(wc, WeaponClass::Lmg);

    Vec3 deltaPos{0.055f, 0.055f, -0.025f};
    float deltaYaw = 0.46f;    // muzzle swings left across chest
    float deltaPitch = -0.34f; // muzzle tilts upward
    float deltaRoll = 0.42f;   // rolls top right so bottom/magwell faces left hand

    if (pistol) {
        deltaPos = {0.070f, 0.060f, -0.035f};
        deltaYaw = 0.56f;
        deltaPitch = -0.36f;
        deltaRoll = 0.46f;
    } else if (shotgun) {
        deltaPos = {0.050f, 0.065f, -0.020f};
        deltaYaw = 0.34f;
        deltaPitch = -0.32f;
        deltaRoll = -0.58f; // cant left so bottom loading port is clearly accessible
    } else if (cylinder) {
        deltaPos = {0.060f, 0.055f, -0.025f};
        deltaYaw = 0.44f;
        deltaPitch = -0.30f;
        deltaRoll = -0.44f;
    } else if (p90) {
        deltaPos = {0.050f, 0.035f, -0.020f};
        deltaYaw = 0.42f;
        deltaPitch = -0.26f;
        deltaRoll = -0.45f; // present top magazine cleanly
    } else if (rpg) {
        deltaPos = {0.045f, -0.025f, -0.060f};
        deltaYaw = 0.36f;
        deltaPitch = 0.22f; // dip front tube slightly so left hand loads warhead
        deltaRoll = 0.14f;
    } else if (lmg) {
        deltaPos = {0.045f, 0.030f, -0.020f};
        deltaYaw = 0.38f;
        deltaPitch = -0.22f;
        deltaRoll = 0.36f;
    }

    // Crisp seat-in & bolt-rack micro-kicks so the animation reads dynamically at a glance.
    const float seatBump = shotgun ? bell(r, 0.46f, 0.56f, 0.72f)
                           : lmg   ? bell(r, 0.64f, 0.70f, 0.80f) + 0.8f * bell(r, 0.83f, 0.87f, 0.94f)
                                   : bell(r, 0.70f, 0.76f, 0.86f);
    const float rackBump = (!shotgun && !rpg && !cylinder) ? bell(r, 0.79f, 0.85f, 0.93f) : 0.0f;

    const Vec3 posOff = deltaPos * stance + Vec3{0.0f, 0.026f, -0.008f} * seatBump +
                        Vec3{-0.008f, -0.006f, -0.018f} * rackBump;
    const float yawOff = deltaYaw * stance;
    const float pitchOff = deltaPitch * stance - 0.09f * seatBump + 0.05f * rackBump;
    const float rollOff = deltaRoll * stance + (shotgun ? -0.10f : 0.11f) * seatBump - 0.08f * rackBump;

    const Mat4 wepFrame =
        baseWep * translation(posOff) * rotationY(yawOff) * rotationX(pitchOff) * rotationZ(rollOff);
    transformOf(BodyPartKind::Weapon) = wepFrame * scaling({sx, sy, sz});

    // 3. Recompute 2-joint Arm IK onto the animated weapon & magazine/pouch path.
    const Vec3 shoulderR = chestCenter + bx * -0.24f + by * 0.18f;
    const Vec3 shoulderL = chestCenter + bx * 0.24f + by * 0.18f;
    const Vec3 right = bx * -1.0f;
    const Vec3 elbowR = right * 0.55f - by * 0.80f - bz * 0.20f;
    const Vec3 elbowL = bx * 0.45f - by * 0.82f - bz * 0.14f;

    const Vec3 gripLocal = pistol ? Vec3{0.0f, -0.055f, -0.06f} : Vec3{0.0f, -0.065f, -0.13f};
    const Vec3 forendLocal = pistol ? Vec3{0.01f, -0.050f, -0.02f} : Vec3{0.01f, -0.030f, 0.12f};

    const Vec3 wepUp = normalized({wepFrame.m[4], wepFrame.m[5], wepFrame.m[6]});
    const Vec3 wepFwd = normalized({wepFrame.m[8], wepFrame.m[9], wepFrame.m[10]});
    const Vec3 targetRight = transformPoint(wepFrame, gripLocal);
    const Vec3 forendWorld = transformPoint(wepFrame, forendLocal);
    const Vec3 pouchWorld = chestCenter + bx * 0.18f - by * 0.24f + bz * 0.20f;

    Vec3 targetLeft = forendWorld;
    bool drawHeldMag = false;
    bool drawHeldShell = false;

    if (shotgun || cylinder) {
        const Vec3 portWorld = transformPoint(wepFrame, shotgun ? Vec3{0.02f, -0.055f, 0.02f}
                                                                : Vec3{0.05f, -0.015f, 0.03f});
        if (r < 0.26f) {
            targetLeft = lerp(forendWorld, pouchWorld, ramp(r, 0.0f, 0.26f));
        } else if (r < 0.56f) {
            targetLeft = lerp(pouchWorld, portWorld, ramp(r, 0.26f, 0.56f));
            drawHeldShell = shotgun && r > 0.30f && r < 0.54f;
        } else if (r < 0.74f) {
            targetLeft = portWorld + wepUp * (0.025f * bell(r, 0.56f, 0.64f, 0.74f));
        } else {
            targetLeft = lerp(portWorld, forendWorld, ramp(r, 0.74f, 1.0f));
        }
    } else if (rpg) {
        const Vec3 muzzleOut = transformPoint(wepFrame, {0.0f, 0.01f, 0.52f});
        const Vec3 muzzleIn = transformPoint(wepFrame, {0.0f, 0.01f, 0.28f});
        if (r < 0.24f) {
            targetLeft = lerp(forendWorld, pouchWorld, ramp(r, 0.0f, 0.24f));
        } else if (r < 0.42f) {
            targetLeft = lerp(pouchWorld, muzzleOut, ramp(r, 0.24f, 0.42f));
        } else if (r < 0.76f) {
            targetLeft = lerp(muzzleOut, muzzleIn, ramp(r, 0.42f, 0.76f));
        } else {
            targetLeft = lerp(muzzleIn, forendWorld, ramp(r, 0.76f, 1.0f));
        }
    } else if (p90) {
        const Vec3 topMagWorld = transformPoint(wepFrame, {0.0f, 0.085f, 0.05f});
        const Vec3 topLiftWorld = topMagWorld + wepUp * 0.14f;
        if (r < 0.14f) {
            targetLeft = lerp(forendWorld, topMagWorld, ramp(r, 0.0f, 0.14f));
        } else if (r < 0.36f) {
            targetLeft = lerp(topMagWorld, topLiftWorld, ramp(r, 0.14f, 0.36f));
        } else if (r < 0.45f) {
            targetLeft = lerp(topLiftWorld, pouchWorld, ramp(r, 0.36f, 0.45f));
        } else if (r < 0.56f) {
            targetLeft = lerp(pouchWorld, topLiftWorld, ramp(r, 0.45f, 0.56f));
            drawHeldMag = true;
        } else if (r < 0.76f) {
            targetLeft = lerp(topLiftWorld, topMagWorld, ramp(r, 0.56f, 0.76f));
        } else if (r < 0.88f) {
            targetLeft = topMagWorld + wepUp * (0.09f * bell(r, 0.76f, 0.81f, 0.86f));
        } else {
            targetLeft = lerp(topMagWorld, forendWorld, ramp(r, 0.88f, 1.0f));
        }
    } else if (lmg) {
        const Vec3 coverWorld = transformPoint(wepFrame, {0.02f, 0.09f, -0.02f});
        const Vec3 boxWorld = transformPoint(wepFrame, {0.0f, -0.10f, 0.02f});
        const Vec3 boxPullWorld = boxWorld - wepUp * 0.18f;
        if (r < 0.14f) {
            targetLeft = lerp(forendWorld, coverWorld, ramp(r, 0.0f, 0.14f));
        } else if (r < 0.24f) {
            targetLeft = lerp(coverWorld, boxWorld, ramp(r, 0.14f, 0.24f));
        } else if (r < 0.38f) {
            targetLeft = lerp(boxWorld, boxPullWorld, ramp(r, 0.24f, 0.38f));
        } else if (r < 0.46f) {
            targetLeft = lerp(boxPullWorld, pouchWorld, ramp(r, 0.38f, 0.46f));
        } else if (r < 0.54f) {
            targetLeft = lerp(pouchWorld, boxPullWorld, ramp(r, 0.46f, 0.54f));
            drawHeldMag = true;
        } else if (r < 0.68f) {
            targetLeft = lerp(boxPullWorld, boxWorld, ramp(r, 0.54f, 0.68f));
        } else if (r < 0.86f) {
            targetLeft = lerp(boxWorld, coverWorld + wepUp * (0.07f * bell(r, 0.76f, 0.82f, 0.86f)),
                              ramp(r, 0.68f, 0.78f));
        } else {
            targetLeft = lerp(coverWorld, forendWorld, ramp(r, 0.86f, 1.0f));
        }
    } else {
        // Rifles, SMGs, Pistols, DMR, Sniper, AA-12, Crossbow, Flamethrower:
        const Vec3 magWellLocal = pistol ? Vec3{0.0f, -0.085f, -0.05f} : Vec3{0.0f, -0.095f, 0.02f};
        const Vec3 magWellWorld = transformPoint(wepFrame, magWellLocal);
        const Vec3 magPullWorld = magWellWorld - wepUp * (pistol ? 0.15f : 0.18f);
        const Vec3 chargeWorld = transformPoint(wepFrame, pistol ? Vec3{0.02f, 0.025f, 0.01f}
                                                                 : Vec3{0.04f, 0.025f, -0.04f});
        const float tDrop = pistol ? 0.32f : 0.36f;
        const float tPouch = pistol ? 0.40f : 0.45f;
        const float tIns0 = pistol ? 0.48f : 0.54f;
        const float tIns1 = pistol ? 0.72f : 0.76f;

        if (r < 0.14f) {
            targetLeft = lerp(forendWorld, magWellWorld, ramp(r, 0.0f, 0.14f));
        } else if (r < tDrop) {
            targetLeft = lerp(magWellWorld, magPullWorld, ramp(r, 0.14f, tDrop));
        } else if (r < tPouch) {
            targetLeft = lerp(magPullWorld, pouchWorld, ramp(r, tDrop, tPouch));
        } else if (r < tIns0) {
            targetLeft = lerp(pouchWorld, magPullWorld, ramp(r, tPouch, tIns0));
            drawHeldMag = isMagFedWeapon(wc);
        } else if (r < tIns1) {
            targetLeft = lerp(magPullWorld, magWellWorld, ramp(r, tIns0, tIns1));
        } else if (r < 0.89f) {
            const float rackPull = bell(r, 0.78f, 0.84f, 0.89f);
            targetLeft = lerp(magWellWorld, chargeWorld - wepFwd * (0.06f * rackPull), ramp(r, tIns1, 0.82f));
        } else {
            targetLeft = lerp(chargeWorld, forendWorld, ramp(r, 0.89f, 1.0f));
        }
    }

    setArmIK(transformOf(BodyPartKind::UpperArmRight), transformOf(BodyPartKind::LowerArmRight),
             shoulderR, targetRight, elbowR, bz);
    setArmIK(transformOf(BodyPartKind::UpperArmLeft), transformOf(BodyPartKind::LowerArmLeft),
             shoulderL, targetLeft, elbowL, bz);

    // 4. Optional visible spare magazine / shell in the left hand during the pouch -> weapon fetch phase.
    if (extraParts && (drawHeldMag || drawHeldShell)) {
        const Mat4 handFrame =
            translation(targetLeft) *
            rotationY(m.yaw + 0.35f) *
            rotationX(0.28f);
        if (drawHeldMag) {
            const Vec3 magSize = lmg      ? Vec3{0.095f, 0.14f, 0.11f}
                                 : pistol ? Vec3{0.028f, 0.11f, 0.042f}
                                 : p90    ? Vec3{0.048f, 0.036f, 0.22f}
                                          : Vec3{0.036f, 0.16f, 0.072f};
            const unsigned int magCol = lmg ? 0x3D4933u : (p90 ? 0x5A4C38u : 0x202328u);
            extraParts->push_back(makeInstance(handFrame * scaling(magSize), magCol, InstanceKind::WeaponPolymer,
                                               Shape::Bevel));
        } else if (drawHeldShell) {
            extraParts->push_back(makeInstance(handFrame * rotationX(0.5f * PI) * scaling({0.022f, 0.065f, 0.022f}),
                                               0xC62B22u, InstanceKind::Normal, Shape::Cylinder));
        }
    }
}

void appendSceneCoop(const World& world, const GameState& s, const CameraData& camera, double gameTime,
                        SceneFrame& frame, std::vector<Instance>& shadowless, int hiddenTeammateSlot) {
    const float t = static_cast<float>(gameTime);

    // 1. 3D ping markers (glowing pin + pulsing base ring + rotating diamond, shadowless).
    for (const WorldPing& ping : s.pings) {
        const unsigned int color = pingColorHex(s, ping);
        const float fadeIn = smoothstep(ping.age / 0.14f);
        const float fadeOut = smoothstep((ping.duration - ping.age) / 0.55f);
        const float dist = length(ping.pos - camera.eye);
        const float sc = std::clamp(0.75f + dist * 0.018f, 0.75f, 2.25f) * fadeIn * fadeOut;
        if (sc <= 0.02f) continue;

        const float pulse = 0.88f + 0.16f * std::sin(t * 7.0f + static_cast<float>(ping.player) * 1.1f);
        const float bob = 0.10f * std::sin(t * 4.4f);

        // Slender vertical light pin
        const float pinHeight = ((ping.kind == PingKind::Enemy || ping.kind == PingKind::Sentry) ? 0.95f : 1.35f) * sc;
        shadowless.push_back(makeInstance(
            translation(ping.pos + Vec3{0.0f, 0.5f * pinHeight, 0.0f}) * scaling({0.032f * sc, pinHeight, 0.032f * sc}),
            color, InstanceKind::Emissive, Shape::Cylinder));

        // Floating, rotating diamond above the pin
        const float diamondSize = 0.21f * sc * pulse;
        shadowless.push_back(makeInstance(
            translation(ping.pos + Vec3{0.0f, pinHeight + (0.24f + bob) * sc, 0.0f}) * rotationY(t * 2.5f) *
                rotationZ(0.7854f) * rotationX(0.6155f) * scaling({diamondSize, diamondSize, diamondSize}),
            color, InstanceKind::Emissive, Shape::Bevel));

        // Tactical base ring (center disc + 4 pulsing ring segments)
        const float ringRadius = (0.26f + 0.15f * (0.5f + 0.5f * std::sin(t * 5.2f))) * sc;
        shadowless.push_back(makeInstance(
            translation(ping.pos + Vec3{0.0f, 0.035f, 0.0f}) * scaling({0.20f * sc, 0.030f, 0.20f * sc}),
            color, InstanceKind::Emissive, Shape::Cylinder));
        for (int seg = 0; seg < 4; ++seg) {
            const float w = t * 1.6f + static_cast<float>(seg) * (0.5f * PI);
            const Vec3 pos = ping.pos + Vec3{std::sin(w) * ringRadius, 0.055f, std::cos(w) * ringRadius};
            shadowless.push_back(makeInstance(
                translation(pos) * rotationY(w) * scaling({0.22f * sc, 0.032f, 0.042f * sc}),
                color, InstanceKind::Emissive, Shape::Bevel));
        }
    }

    // 2. Third-person pistol for downed co-op teammates (cached per weapon class + reload pose).
    const Values* values = world.values();
    if (!values) return;
    struct PistolCache {
        bool built = false;
        std::uint64_t valuesChecksum = 0;
        WeaponPose pose;
        WeaponModel model;
    };
    static PistolCache pistolCache[WEAPON_COUNT];
    const std::uint64_t valuesChecksum = values->checksum;
    for (const TeammateState& m : s.teammates) {
        if (!m.active || m.bledOut || m.dead || !m.downed) continue;
        if (m.slot == hiddenTeammateSlot) continue;
        const WeaponClass wClass = static_cast<WeaponClass>(m.activeWeaponKind);
        if (!isPistol(wClass)) continue;

        WeaponPose pose;
        fillTeammateReloadWeaponPose(m, pose);

        const int idx = std::clamp(static_cast<int>(wClass), 0, WEAPON_COUNT - 1);
        PistolCache& entry = pistolCache[idx];
        if (!entry.built || entry.valuesChecksum != valuesChecksum || !(entry.pose == pose)) {
            buildWeaponModel(partsOf(*values, Build{}, wClass), pose, entry.model, wClass);
            entry.built = true;
            entry.valuesChecksum = valuesChecksum;
            entry.pose = pose;
        }
        const WeaponModel& model = entry.model;

        const float relStance = m.reloading
                                    ? (ramp(m.reloadRatio, 0.0f, 0.14f) * (1.0f - ramp(m.reloadRatio, 0.85f, 1.0f)))
                                    : 0.0f;

        // Tilted Last Stand pose right in front of the downed teammate's chest/hand (canting further while reloading).
        const Mat4 frameM = translation(m.pos + Vec3{0.0f, 0.64f, 0.0f}) * rotationY(m.yaw) * rotationX(-m.pitch) *
                            translation({-0.14f + 0.05f * relStance, -0.02f + 0.05f * relStance, 0.38f - 0.03f * relStance}) *
                            rotationY(0.32f * relStance) * rotationX(-0.24f * relStance) *
                            rotationZ(0.20f + 0.38f * relStance) * scaling({1.15f, 1.15f, 1.15f});
        for (const WeaponPart& q : model.parts) {
            frame.world.push_back(makeInstance(frameM * q.transform, q.color, q.kind, q.shape));
        }
        if (m.muzzleFlash > 0.05f) {
            const float f = std::clamp(m.muzzleFlash, 0.0f, 1.0f);
            shadowless.push_back(makeInstance(
                frameM * translation(model.muzzle + Vec3{0.0f, 0.0f, 0.06f}) *
                    scaling({0.11f * f, 0.11f * f, 0.18f * f}),
                0xFFD884, InstanceKind::Emissive));
        }
    }
}

void adjustWeaponWhileDowned(const GameState& s, const CameraData& camera, SceneFrame& frame) {
    if (frame.nearView.empty()) return;
    const Mat4 cam = cameraTransform(camera);
    Mat4 invCam;
    if (!invert(cam, &invCam)) return;

    // Dramatic Last Stand tilt angle (matches tilted downed camera with roll += 0.18),
    // smoothly straightened when aiming down sights (ADS).
    const float ads = smoothstep(s.player.adsRatio);
    const float tilt = lerp(0.24f, 0.05f, ads);
    const float pitch = lerp(0.05f, 0.0f, ads);
    const Vec3 offset{lerp(-0.035f, 0.0f, ads), lerp(-0.032f, 0.0f, ads), lerp(-0.022f, 0.0f, ads)};

    const Mat4 deltaLocal = translation(offset) * rotationZ(tilt) * rotationX(pitch);
    const Mat4 deltaWorld = cam * deltaLocal * invCam;

    for (Instance& inst : frame.nearView) {
        storeInstanceMat(inst, deltaWorld * loadInstanceMat(inst));
    }

    Mat4 invDeltaWorld;
    if (frame.effects.weaponPatternView && invert(deltaWorld, &invDeltaWorld)) {
        frame.effects.weaponInvView = frame.effects.weaponInvView * invDeltaWorld;
    }
}

} // namespace milly
