// Scene frame: the weapon in hand (1st person) with reload and hand motion, mortar designator, and
// knife view, plus weaponPoint (ejection, magazine, muzzle) for the point queries in scene_frame.cpp.
#include "client/scene_frame.h"
#include "client/arm_colors.h"
#include "client/color.h"

#include "client/industrial_world.h"
#include "client/scene_extras.h"
#include "client/scene_frame_internal.h"
#include "client/weapon_model.h"
#include "core/figures.h"
#include "core/net.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <string>

namespace milly {

using namespace scene_internal;

namespace {

// A box from a to b (length along a-b, square cross-section), e.g. a forearm (M5a).
Mat4 boxBetween(Vec3 a, Vec3 b, float thickness) {
    const Vec3 d = b - a;
    const float l = length(d);
    const Vec3 z = l > 1.0e-5f ? d * (1.0f / l) : Vec3{0.0f, 0.0f, 1.0f};
    Vec3 x = cross(Vec3{0.0f, 1.0f, 0.0f}, z);
    x = length(x) > 1.0e-3f ? normalized(x) : Vec3{1.0f, 0.0f, 0.0f};
    const Vec3 y = cross(z, x);
    const Vec3 m = (a + b) * 0.5f;
    Mat4 r;
    r.m[0] = x.x * thickness, r.m[1] = x.y * thickness, r.m[2] = x.z * thickness;
    r.m[4] = y.x * thickness, r.m[5] = y.y * thickness, r.m[6] = y.z * thickness;
    r.m[8] = z.x * l, r.m[9] = z.y * l, r.m[10] = z.z * l;
    r.m[12] = m.x, r.m[13] = m.y, r.m[14] = m.z;
    return r;
}

// --- The weapon in hand ---------------------------------------------------

// Reloading: weapon tilts away, magazine is swapped (only on main weapon).
// Shotgun (M4): weapon tilts only slightly, hand pushes shell by shell.
// M5a: old magazine drops out (`magOut`, effects then let it fall to the ground), pistol
// has its own sequence, and on shotgun the shell is visible in the hand.
struct ReloadPose {
    float tilt = 0.0f;
    float magDrop = 0.0f;
    bool magOut = false;
    float handDrop = -1.0f;    // Pistol: left hand (-1 = same as magazine)
    float slide = -1.0f;       // Pistol: slide (-1 = not driven by reload)
    float shell = -1.0f;       // Shotgun: shell progress (-1 = not loading)
    float shotgunLoad = 0.0f;  // Shotgun: how far rotated for loading (0..1)
    float chargingHandle = 0.0f; // Chambering: charging handle / slide pulled back by hand
    float handCharge = 0.0f;   // Chambering: left hand on charging handle / slide
    float pump = -1.0f;        // Shotgun, chambering: pump (-1 = as in core)
};

// Chambering (M5a): At the end of an empty reload, the left hand pulls the charging handle / slide back
// and releases it forward. c runs from 0 to 1.
void chamberingMotion(float c, ReloadPose& n) {
    n.handCharge = smoothstep(c / 0.22f) * (1.0f - smoothstep((c - 0.62f) / 0.30f));
    n.chargingHandle = c < 0.55f ? smoothstep((c - 0.22f) / 0.28f) : 1.0f - smoothstep((c - 0.55f) / 0.06f);
    n.slide = c < 0.55f ? 1.0f : 1.0f - smoothstep((c - 0.55f) / 0.06f);
}

ReloadPose reloadMotion(const WeaponState& w, bool shells, bool pistol, bool openBolt = false,
                        bool rpg = false) {
    ReloadPose n;
    if (!w.reloading) return n;
    const float t = std::clamp(w.reloadRatio, 0.0f, 1.0f);
    // Chambering (M5a): the end fraction belongs to chambering; before that the usual sequence runs (tb 0..1).
    const float a = w.underbarrelActive ? 0.0f : std::clamp(w.chamberRatio, 0.0f, 0.9f);
    const float tb = a > 0.0f ? std::min(t / (1.0f - a), 1.0f) : t;
    const float c = a > 0.0f ? std::clamp((t - (1.0f - a)) / a, 0.0f, 1.0f) : 0.0f;
    // The weapon only returns to base stance after chambering.
    const float outFrom = a > 0.0f ? 1.0f - 0.30f * a : 0.85f, outLen = 1.0f - outFrom;
    const float out = 1.0f - smoothstep((t - outFrom) / outLen);
    if (rpg && !w.underbarrelActive) {
        // RPG-7: tube is empty after firing; left hand fetches a fresh PG-7V rocket from bottom left,
        // aligns it in front of the muzzle, pushes the booster straight into the tube and locks the warhead.
        n.tilt = smoothstep(t / 0.14f) * (1.0f - smoothstep((t - 0.84f) / 0.16f));
        if (t < 0.22f) {
            n.magOut = true;
            n.magDrop = 1.0f;
            n.shell = 1.0f;
            n.handDrop = smoothstep(t / 0.20f);
        } else if (t < 0.40f) {
            n.magOut = false;
            n.magDrop = 1.0f;
            n.shell = 1.0f - smoothstep((t - 0.22f) / 0.18f);
            n.handDrop = 1.0f;
        } else if (t < 0.74f) {
            n.magOut = false;
            n.shell = 0.0f;
            const float push = smoothstep((t - 0.40f) / 0.26f);
            const float lock = smoothstep((t - 0.67f) / 0.07f);
            n.magDrop = (1.0f - push) * 0.92f + (1.0f - lock) * 0.08f;
            n.handDrop = 1.0f;
        } else {
            n.magOut = false;
            n.shell = 0.0f;
            n.magDrop = 0.0f;
            n.handDrop = 1.0f - smoothstep((t - 0.78f) / 0.18f);
        }
    } else if (shells && !w.underbarrelActive) {
        const bool last = w.ammo + 1 >= w.magazine + (openBolt ? 0 : 1) || w.reserve == 1;
        n.shotgunLoad = smoothstep(w.reloadTime / 0.25f) * (last ? 1.0f - smoothstep((t - 0.70f) / 0.30f) : 1.0f);
        n.shell = tb;
        if (a > 0.0f) n.pump = std::sin(PI * c);
    } else if (pistol && !w.underbarrelActive) {
        n.tilt = 0.75f * smoothstep(tb / 0.12f) * (a > 0.0f ? out : 1.0f - smoothstep((t - 0.80f) / 0.15f));
        if (tb < MAG_DROP_PISTOL) {
            n.magDrop = smoothstep((tb - 0.06f) / 0.12f);
            n.handDrop = 1.3f * smoothstep((tb - 0.08f) / 0.14f);
        } else if (tb < 0.42f) {
            n.magOut = true;
            n.handDrop = 1.3f * smoothstep((tb - 0.08f) / 0.14f);
        } else {
            n.magDrop = 1.2f * (1.0f - smoothstep((tb - 0.42f) / 0.18f));
            n.handDrop = n.magDrop;
        }
        if (a > 0.0f) chamberingMotion(c, n);
        else if (w.ammo == 0) n.slide = t < 0.72f ? 1.0f : 1.0f - smoothstep((t - 0.72f) / 0.05f);
    } else {
        n.tilt = smoothstep(tb / 0.15f) * out;
        if (!w.underbarrelActive) {
            n.magDrop = smoothstep((tb - 0.20f) / 0.15f) * (1.0f - smoothstep((tb - 0.50f) / 0.18f));
            n.magOut = tb >= MAG_DROP_LONG_GUN && tb < 0.50f;
            if (a > 0.0f) chamberingMotion(c, n);
            else if (w.ammo == 0) n.slide = t < 0.74f ? 1.0f : 1.0f - smoothstep((t - 0.74f) / 0.05f);
        }
    }
    return n;
}

// Where the weapon sits in hand, in camera space (x right, y up, z forward).
struct HandTransform {
    Vec3 pos;
    float pitch = 0.0f; // positive = muzzle down
    float yaw = 0.0f;   // positive = muzzle right
    float roll = 0.0f;
    Mat4 transform() const { return translation(pos) * rotationY(yaw) * rotationX(pitch) * rotationZ(roll); }
};

HandTransform weaponHandTransform(const GameState& s, bool pistol, float tilt, float sightHeight, float shotgunLoad = 0.0f,
                                  bool sniper = false, bool rpg = false) {
    const PlayerState& p = s.player;
    const ViewState& v = s.view;
    const WeaponState& w = s.weapon;
    const float aim = smoothstep(p.adsRatio);
    const float sprint = smoothstep(p.sprintRatio);

    const Vec3 hip = pistol ? Vec3{0.120f, -0.100f, 0.55f}
                     : sniper ? Vec3{0.135f, -0.140f, 0.58f}
                              : Vec3{0.130f, -0.125f, 0.50f};
    HandTransform h;
    Vec3& pos = h.pos;
    float& pitch = h.pitch;
    float& yaw = h.yaw;
    float& roll = h.roll;
    pos = lerp(hip, Vec3{0.0f, -sightHeight, pistol ? 0.32f : 0.40f}, aim);

    // Walk bob (much weaker when aiming).
    const float bob = v.bobStrength * (1.0f - 0.85f * aim);
    pos.x += 0.010f * std::sin(v.bobPhase) * bob;
    pos.y += (0.006f * std::cos(2.0f * v.bobPhase) - 0.004f) * bob;

    // Sprint: weapon lowered and angled across body.
    pos = pos + Vec3{-0.020f, -0.105f, -0.06f} * sprint;
    pitch -= 0.10f * sprint;
    yaw -= 0.50f * sprint;
    roll += 0.22f * sprint;

    // Look sway (heavily damped in full ADS so optic rim doesn't clip).
    yaw += 1.2f * v.swayYaw * (1.0f - 0.85f * aim);
    pitch += 1.2f * v.swayPitch * (1.0f - 0.85f * aim);
    pos.x += 0.25f * v.swayYaw * (1.0f - aim);

    // Recoil: weapon kicks back; in full ADS (aim > 0.8) sight line stays locked on target.
    pos.z -= 0.030f * v.weaponKick * (1.0f - 0.45f * aim);
    const float aimPitchDamp = 1.0f - smoothstep(std::clamp(aim / 0.80f, 0.0f, 1.0f));
    pitch -= 0.030f * v.weaponKick * aimPitchDamp;

    if (shotgunLoad > 0.0f) {
        pos = pos + Vec3{-0.035f, 0.040f, -0.010f} * shotgunLoad;
        yaw -= 0.10f * shotgunLoad;
        pitch -= 0.10f * shotgunLoad;
        roll -= 0.62f * shotgunLoad;
    }
    if (pistol) {
        pos = pos + Vec3{-0.070f, 0.050f, -0.030f} * tilt;
        yaw -= 0.60f * tilt;
        pitch -= 0.22f * tilt;
        roll += 0.35f * tilt;
    } else if (w.underbarrelActive) {
        pos = pos + Vec3{-0.015f, -0.07f, 0.0f} * tilt;
        pitch -= 0.38f * tilt;
        roll += 0.50f * tilt;
    } else if (rpg) {
        pos = pos + Vec3{-0.030f, -0.025f, -0.140f} * tilt;
        yaw -= 0.46f * tilt;
        pitch -= 0.16f * tilt;
        roll -= 0.16f * tilt;
    } else {
        pos = pos + Vec3{-0.060f, 0.050f, 0.045f} * tilt;
        yaw += 0.34f * tilt;
        pitch -= 0.18f * tilt;
        roll += 0.30f * tilt;
    }

    if (w.underbarrelActive) {
        pos.y += 0.018f * (1.0f - aim);
        roll -= 0.10f * (1.0f - aim);
    }

    // Weapon inspect (M5a, key I): first right side (ejection port), then left (charm), then back.
    if (p.inspect > 0.0f || p.inspectReturn > 0.0f) {
        const bool returning = p.inspect <= 0.0f;
        const float u = returning ? p.inspectCancel : p.inspect;
        float in = smoothstep(u / 0.40f) * (1.0f - smoothstep((u - (INSPECT_DURATION - 0.55f)) / 0.55f));
        if (returning) {
            const float rem = std::clamp(p.inspectReturn / INSPECT_RETURN, 0.0f, 1.0f);
            in *= rem * rem;
        }
        const float second = smoothstep((u - 1.40f) / 0.45f);
        Vec3 showPos = pistol ? lerp(Vec3{0.02f, -0.055f, 0.38f}, Vec3{0.05f, -0.060f, 0.36f}, second)
                              : lerp(Vec3{0.02f, -0.070f, 0.47f}, Vec3{0.07f, -0.080f, 0.45f}, second);
        if (sniper) showPos = showPos + Vec3{-0.02f, -0.010f, 0.16f};
        pos = lerp(pos, showPos, in);
        yaw = lerp(yaw, lerp(1.00f, -0.95f, second), in);
        pitch = lerp(pitch, lerp(-0.18f, 0.10f, second), in);
        roll = lerp(roll, lerp(0.30f, -0.42f, second), in);
    }

    pos.y -= 0.035f * v.landing;
    if (p.mantling) {
        const float k = smoothstep(p.mantleRatio / 0.18f) * (1.0f - smoothstep((p.mantleRatio - 0.82f) / 0.18f));
        pos.y -= 0.52f * k;
        pitch += 0.9f * k;
    }
    const float knife = p.knifeRatio > 0.0f ? smoothstep(p.knifeRatio / 0.12f) * (1.0f - smoothstep((p.knifeRatio - 0.8f) / 0.2f)) : 0.0f;
    const float stim = p.stimRatio > 0.01f ? std::sin(std::clamp(1.0f - p.stimRatio, 0.0f, 1.0f) * PI) : 0.0f;
    const float swap = smoothstep(p.swapRatio);
    const float busy = std::max(
        {knife, stim, p.grenadeInHand != 0 ? 1.0f : 0.0f, p.plateRatio > 0.0f ? 1.0f : 0.0f, p.throwRatio, swap});
    pos.y -= 0.55f * busy;
    pos.z -= 0.15f * busy;
    pos.x += 0.06f * busy;
    pitch += 1.1f * busy;
    if (p.sliding) {
        roll += 0.20f;
        pos.x -= 0.02f;
    }
    return h;
}

} // namespace

namespace scene_internal {

bool buildWeaponView(const Values* values, const WeaponValues* weaponValues, const Build* weaponBuild, const GameState& s,
                 const CameraData& camera, std::vector<Instance>& nearInstances, Vec3* laserSource, Vec3* laserDir,
                 FrameEffects& effects) {
    const PlayerState& p = s.player;
    const ViewState& v = s.view;
    const WeaponState& w = s.weapon;
    const float aim = smoothstep(p.adsRatio);

    const WeaponClass weaponClass = weaponValues ? weaponValues->weaponClass : WeaponClass::AssaultRifle;
    const bool pistol = isPistol(weaponClass);
    const bool sniper = weaponClass == WeaponClass::Sniper;
    const bool rpg = weaponClass == WeaponClass::Rpg;
    const bool shells = weaponValues && weaponValues->singleReload;
    const bool openBolt = weaponValues && weaponValues->openBolt;
    const OverdriveTempWeapon tempWep = s.player.overdrive.tempWeapon;
    const bool isPeaShooter = (tempWep == OverdriveTempWeapon::PeaShooter && weaponClass == WeaponClass::Pistol);
    const bool isQuadRpg = (tempWep == OverdriveTempWeapon::ForbiddenRpg && weaponClass == WeaponClass::Rpg);

    const ReloadPose reload = reloadMotion(w, shells, pistol, openBolt, rpg);
    const float tilt = reload.tilt;

    WeaponPose pose;
    pose.magDrop = reload.magDrop;
    pose.magRemoved = reload.magOut || (rpg && !w.reloading && w.ammo <= 0);
    pose.handDrop = reload.handDrop;
    pose.shell = reload.shell;
    pose.chargingHandle = reload.chargingHandle;
    pose.handCharging = reload.handCharge;
    const bool boltAction = sniper && weaponValues && weaponValues->pumpAction;
    if (weaponClass != WeaponClass::Shotgun && weaponClass != WeaponClass::GrenadeLauncher &&
        weaponClass != WeaponClass::Revolver && weaponClass != WeaponClass::Crossbow &&
        weaponClass != WeaponClass::Rpg && weaponClass != WeaponClass::Flamethrower && !boltAction && !w.underbarrelActive) {
        pose.bolt = std::sqrt(std::clamp(w.muzzleFlash, 0.0f, 1.0f));
        if (reload.slide >= 0.0f) pose.bolt = reload.slide;
        else if (w.ammo == 0 && !w.reloading) pose.bolt = 1.0f;
    }
    pose.bipodRatio = w.bipodRatio;
    pose.stockVisible = true;
    pose.underbarrelActive = w.underbarrelActive;
    pose.pumpRatio = reload.pump >= 0.0f ? reload.pump : w.pumpRatio;
    pose.charmSwing = 0.0f;
    pose.charmTilt = 0.0f;

    static WeaponModel model;
    static Build cachedBuild;
    static WeaponClass cachedClass = WeaponClass::AssaultRifle;
    static std::uint64_t cachedValues = 0;
    static WeaponPose cachedPose;
    static bool cached = false;
    static bool cachedQuadRpg = false;

    const std::uint64_t valuesSum = values ? values->checksum : 0;
    if (!cached || !(pose == cachedPose) || valuesSum != cachedValues || weaponClass != cachedClass ||
        isQuadRpg != cachedQuadRpg || (!isQuadRpg && (!weaponBuild || !(*weaponBuild == cachedBuild)))) {
        if (isQuadRpg) {
            buildForbiddenQuadRpg(pose, model);
            cached = true;
        } else {
            std::vector<const AttachmentValues*> parts;
            if (values && weaponBuild) parts = partsOf(*values, *weaponBuild, weaponClass);
            buildWeaponModel(parts, pose, model, weaponClass);
            cached = weaponBuild != nullptr;
        }
        if (weaponBuild) cachedBuild = *weaponBuild;
        cachedClass = weaponClass;
        cachedValues = valuesSum;
        cachedPose = pose;
        cachedQuadRpg = isQuadRpg;
    }

    HandTransform hand = weaponHandTransform(s, pistol, tilt, model.sightHeight, reload.shotgunLoad, sniper, rpg);
    if (isQuadRpg) {
        hand.pos = hand.pos + Vec3{0.026f, -0.016f, -0.025f} * (1.0f - aim);
    }
    const Mat4 handMat = hand.transform();
    const Mat4 weapon = cameraTransform(camera) * handMat;
    if (invert(weapon, &effects.weaponInvView)) effects.weaponPatternView = true;

    // --- Real hanging pendulum physics for weapon charms (strictly client-side visual) ---
    Mat4 charmDelta{};
    const bool hasCharm = model.hasCharm && model.charmPartEnd > model.charmPartBegin;
    if (hasCharm) {
        using Clock = std::chrono::steady_clock;
        static CharmPendulum fpPendulum;
        static Clock::time_point lastClock{};
        static bool hasClock = false;
        static WeaponClass lastCharmClass = WeaponClass::AssaultRifle;
        static std::string lastCharmId;
        static Vec3 filteredPlayerVel{};
        static int prevShotNumber = -1;
        static bool prevSliding = false;
        static float prevLanding = 0.0f;

        // Eye-centered weapon world transform (full camera yaw/pitch + hand motion, no eye-teleport spikes).
        CameraData camRotOnly = camera;
        camRotOnly.eye = {0.0f, 0.0f, 0.0f};
        const Mat4 weaponRel = cameraTransform(camRotOnly) * handMat;

        const std::string charmId = weaponBuild ? weaponBuild->in(Slot::Charm) : std::string();
        const Clock::time_point now = Clock::now();
        float dt = 0.0f;
        if (hasClock) {
            dt = std::chrono::duration<float>(now - lastClock).count();
        }
        lastClock = now;
        const bool resetNeeded = !hasClock || !fpPendulum.initialized || dt <= 0.0f || dt > 0.25f ||
                                 lastCharmClass != weaponClass || lastCharmId != charmId;
        hasClock = true;
        lastCharmClass = weaponClass;
        lastCharmId = charmId;

        if (resetNeeded) {
            fpPendulum.settle(weaponRel, model.charmPivot, model.charmOutward);
            filteredPlayerVel = p.moving;
            prevShotNumber = w.shotNumber;
            prevSliding = p.sliding;
            prevLanding = v.landing;
        } else {
            const float clampedDt = std::clamp(dt, 1.0e-4f, 0.05f);
            // Smooth high-pass acceleration from player velocity (jump, landing, strafe, sprint, slide)
            // without 60 Hz tick-boundary stair-stepping at 165+ FPS.
            const float velAlpha = 1.0f - std::exp(-18.0f * clampedDt);
            filteredPlayerVel = lerp(filteredPlayerVel, p.moving, velAlpha);
            Vec3 playerAccel = (p.moving - filteredPlayerVel) * 14.0f;
            const float pAccLen = length(playerAccel);
            if (pAccLen > 16.0f) playerAccel = playerAccel * (16.0f / pAccLen);

            // Gentle aerodynamic drag opposite to player movement (trails back cleanly when sprinting/sliding).
            Vec3 windAccel = p.moving * -0.45f;
            const float windLen = length(windAccel);
            if (windLen > 5.5f) windAccel = windAccel * (5.5f / windLen);

            const Vec3 weaponFwd = normalized({weaponRel.m[8], weaponRel.m[9], weaponRel.m[10]});
            const Vec3 weaponOut = normalized(transformDirection(weaponRel, model.charmOutward));

            // Discrete recoil impulse per shot so single-tap and full-auto visibly jolt the charm.
            if (w.shotNumber != prevShotNumber) {
                const float sideScale = (w.shotNumber & 1) ? 1.8f : 0.9f;
                fpPendulum.addImpulse(weaponFwd * -4.8f + weaponOut * sideScale);
                prevShotNumber = w.shotNumber;
            }
            // Slide initiation impulse.
            if (p.sliding && !prevSliding) {
                fpPendulum.addImpulse(weaponFwd * -4.2f + weaponOut * 2.2f);
            }
            prevSliding = p.sliding;
            // Landing jolt impulse.
            const float landRise = v.landing - prevLanding;
            if (landRise > 0.08f) {
                fpPendulum.addImpulse(Vec3{0.0f, -2.5f * landRise, 0.0f} + weaponOut * (3.0f * landRise));
            }
            prevLanding = v.landing;

            fpPendulum.step(weaponRel, model.charmPivot, model.charmOutward, clampedDt,
                            playerAccel * -0.85f + windAccel, 0.072f, 4.0f);
        }
        charmDelta = fpPendulum.localTransform(weaponRel, model.charmPivot);
    }

    auto isArmPart = [](unsigned int rawColor) {
        return rawColor == ARM_DEFAULT.sleeve || rawColor == ARM_DEFAULT.cuff || rawColor == ARM_DEFAULT.glove ||
               rawColor == ARM_DEFAULT.knuckle;
    };

    for (std::size_t qi = 0; qi < model.parts.size(); ++qi) {
        const WeaponPart& q = model.parts[qi];
        const bool armPart = isArmPart(q.color);
        if (hasCharm && qi >= model.charmPartBegin && qi < model.charmPartEnd) {
            nearInstances.push_back(makeInstance(weapon * charmDelta * q.transform, armColor(q.color), q.kind, q.shape));
        } else if (isPeaShooter && !armPart) {
            const Mat4 tiny = translation({0.0f, -0.012f, 0.022f}) * scaling({0.55f, 0.55f, 0.55f}) *
                              translation({0.0f, 0.012f, -0.022f}) * q.transform;
            const unsigned int peaCol = (q.kind == InstanceKind::Emissive) ? q.color
                                        : ((q.color & 0xFFu) > 0x28u ? 0x62D832u : 0xFFD428u);
            nearInstances.push_back(makeInstance(weapon * tiny, peaCol, q.kind, q.shape));
        } else {
            nearInstances.push_back(makeInstance(weapon * q.transform, armColor(q.color), q.kind, q.shape));
        }
    }

    // --- Knife, grenade, plate, and mantling in hand (M3/M5a/M5b) ---
    const Mat4 camera0 = cameraTransform(camera);
    const unsigned int SLEEVE = armColors().sleeve, CUFF = armColors().cuff,
                       GLOVE = armColors().glove, KNUCKLE = armColors().knuckle;
    const Vec3 shoulderRight{0.20f, -0.32f, -0.08f}, shoulderLeft{-0.20f, -0.32f, -0.08f};
    auto arm = [&](Vec3 shoulder, Vec3 handPos, const Mat4& handRot, bool left) {
        const Vec3 elbow = (shoulder + handPos) * 0.5f + Vec3{shoulder.x > 0.0f ? 0.06f : -0.06f, -0.10f, 0.02f};
        nearInstances.push_back(makeInstance(camera0 * boxBetween(shoulder, elbow, 0.066f), SLEEVE, InstanceKind::Normal, Shape::Bevel));
        nearInstances.push_back(makeInstance(camera0 * boxBetween(elbow, handPos, 0.060f), SLEEVE, InstanceKind::Normal, Shape::Bevel));
        const Vec3 dir = normalized(handPos - elbow);
        const Vec3 cuff = handPos - dir * 0.030f;
        nearInstances.push_back(makeInstance(camera0 * boxBetween(cuff - dir * 0.020f, cuff + dir * 0.020f, 0.064f),
                                             CUFF, InstanceKind::Normal, Shape::Bevel));
        if (left) {
            const Vec3 watch = handPos - dir * 0.046f;
            nearInstances.push_back(makeInstance(camera0 * boxBetween(watch - dir * 0.009f, watch + dir * 0.009f, 0.067f),
                                                 0x1A1B1D, InstanceKind::Normal, Shape::Bevel));
        }
        const Mat4 handM = camera0 * translation(handPos) * handRot;
        nearInstances.push_back(makeInstance(handM * scaling({0.052f, 0.064f, 0.062f}), GLOVE, InstanceKind::Normal, Shape::Bevel));
        nearInstances.push_back(makeInstance(handM * translation({0.0f, 0.024f, 0.012f}) * scaling({0.044f, 0.018f, 0.032f}),
                                             KNUCKLE, InstanceKind::Normal, Shape::Bevel));
    };
    if (p.mantling && p.knifeRatio <= 0.0f && p.grenadeInHand == 0 && p.plateRatio <= 0.0f && p.throwRatio <= 0.0f) {
        const float u = std::clamp(p.mantleRatio, 0.0f, 1.0f);
        auto climbHand = [&](float side, float delay) {
            const float t = std::clamp((u - delay) / (1.0f - delay), 0.0f, 1.0f);
            const Vec3 bottom{side * 0.22f, -0.34f, 0.24f};
            const Vec3 grab{side * 0.18f, 0.06f, 0.50f};
            const Vec3 pull{side * 0.19f, -0.22f, 0.34f};
            const Vec3 away{side * 0.22f, -0.44f, 0.22f};
            Vec3 hp;
            if (t < 0.28f) hp = lerp(bottom, grab, smoothstep(t / 0.28f));
            else if (t < 0.80f) hp = lerp(grab, pull, smoothstep((t - 0.28f) / 0.52f));
            else hp = lerp(pull, away, smoothstep((t - 0.80f) / 0.20f));
            const Mat4 rot = rotationX(0.35f - 0.65f * smoothstep((t - 0.28f) / 0.52f)) * rotationZ(side * -0.18f);
            arm(side > 0.0f ? shoulderRight : shoulderLeft, hp, rot, side < 0.0f);
        };
        climbHand(-1.0f, 0.0f);
        climbHand(+1.0f, 0.08f);
    }
    if (p.knifeRatio > 0.0f) {
        const float t = p.knifeRatio;
        const float fwd = smoothstep((t - 0.05f) / 0.25f) * (1.0f - smoothstep((t - 0.6f) / 0.4f));
        const float windup = smoothstep(t / 0.06f) * (1.0f - smoothstep((t - 0.06f) / 0.10f));
        Vec3 hp = lerp(Vec3{0.22f, -0.20f, 0.30f}, Vec3{0.03f, -0.06f, 0.58f}, fwd) + Vec3{0.02f, -0.02f, -0.06f} * windup;
        hp.y -= 0.30f * (1.0f - smoothstep(t / 0.06f)) + 0.30f * smoothstep((t - 0.82f) / 0.18f);
        const Mat4 rot = rotationY(-0.9f + 0.8f * fwd) * rotationX(-0.25f);
        const Mat4 handM = camera0 * translation(hp) * rot;
        addCombatKnife(nearInstances, handM);
        arm(shoulderRight, hp + Vec3{0.0f, -0.01f, -0.03f}, rot, false);
    }
    if (p.grenadeInHand != 0) {
        const float k = p.grenadeCook;
        const float jitter = 0.004f * std::sin(40.0f * k);
        const float up = smoothstep(k / 0.25f);
        const Vec3 gp = lerp(Vec3{0.17f, -0.30f, 0.36f}, Vec3{0.165f + jitter, -0.085f, 0.31f}, up);
        const Mat4 rot = rotationX(-0.3f - 0.5f * up);
        const Mat4 gm = camera0 * translation(gp + Vec3{0.0f, 0.045f, 0.012f}) * rot;
        const bool isCyl = p.grenadeInHand == GRENADE_SMOKE || p.grenadeInHand == GRENADE_FLASH ||
                           p.grenadeInHand == GRENADE_EMP || p.grenadeInHand == GRENADE_CRYO;
        const Shape gShape = isCyl ? Shape::Cylinder : Shape::Bevel;
        const float gHeight = p.grenadeInHand == GRENADE_SMOKE
                                  ? 0.115f
                                  : (p.grenadeInHand == GRENADE_FLASH || p.grenadeInHand == GRENADE_EMP ||
                                             p.grenadeInHand == GRENADE_CRYO
                                         ? 0.105f
                                         : 0.082f);
        nearInstances.push_back(makeInstance(gm * scaling({0.062f, gHeight, 0.062f}), grenadeColor(p.grenadeInHand), InstanceKind::Normal, gShape));
        if (p.grenadeInHand == GRENADE_EMP || p.grenadeInHand == GRENADE_CRYO) {
            const unsigned int glowCol = p.grenadeInHand == GRENADE_EMP ? 0x38D8FF : 0x90F4FF;
            nearInstances.push_back(makeInstance(gm * scaling({0.068f, 0.028f, 0.068f}), glowCol, InstanceKind::Emissive,
                                                 Shape::Cylinder));
        }
        nearInstances.push_back(makeInstance(gm * translation({0.0f, 0.5f * gHeight + 0.012f, 0.0f}) * scaling({0.026f, 0.024f, 0.026f}),
                                             0x8C9298, InstanceKind::Normal, Shape::Cylinder));
        nearInstances.push_back(makeInstance(gm * translation({0.034f, 0.010f, 0.0f}) * rotationZ(-0.12f) * scaling({0.008f, 0.068f, 0.018f}),
                                             0x5A6066, InstanceKind::Normal, Shape::Bevel));
        arm(shoulderRight, gp, rot, false);
        if (k < 0.40f) {
            const Vec3 left = lerp(gp + Vec3{-0.06f, 0.03f, 0.03f}, Vec3{-0.18f, -0.24f, 0.30f}, smoothstep((k - 0.10f) / 0.25f));
            nearInstances.push_back(makeInstance(camera0 * translation(left + Vec3{0.025f, 0.035f, 0.0f}) * rotationX(0.5f * PI) *
                                                     scaling({0.026f, 0.005f, 0.026f}),
                                                 0xC0C4C8, InstanceKind::Normal, Shape::Cylinder));
            arm(shoulderLeft, left, Mat4{}, true);
        }
    }
    if (p.plateRatio > 0.0f) {
        const float u = p.plateRatio;
        Vec3 pp;
        const Vec3 top{0.0f, -0.17f, 0.40f}, inside{0.0f, -0.31f, 0.18f};
        if (u < 0.30f) pp = lerp(Vec3{0.06f, -0.42f, 0.34f}, top, smoothstep(u / 0.30f));
        else if (u < 0.85f) pp = lerp(top, inside, smoothstep((u - 0.30f) / 0.55f));
        else pp = lerp(inside, Vec3{0.0f, -0.50f, 0.12f}, smoothstep((u - 0.85f) / 0.15f));
        const Mat4 slope = rotationX(0.5f + 0.4f * smoothstep((u - 0.30f) / 0.55f));
        const Mat4 plate = translation(pp) * slope;
        nearInstances.push_back(makeInstance(camera0 * plate * scaling({0.25f, 0.30f, 0.026f}), 0x2B333E, InstanceKind::Normal, Shape::Bevel));
        nearInstances.push_back(makeInstance(camera0 * plate * translation({0.0f, 0.0f, 0.015f}) * scaling({0.19f, 0.22f, 0.008f}),
                                             0x3A4554, InstanceKind::Normal, Shape::Bevel));
        nearInstances.push_back(makeInstance(camera0 * plate * translation({0.0f, 0.12f, 0.014f}) * scaling({0.14f, 0.024f, 0.010f}),
                                             0x4B8BB8, InstanceKind::Normal, Shape::Bevel));
        if (u < 0.90f) {
            arm(shoulderRight, transformPoint(plate, {0.14f, 0.05f, -0.015f}), slope * rotationZ(0.3f), false);
            arm(shoulderLeft, transformPoint(plate, {-0.14f, 0.05f, -0.015f}), slope * rotationZ(-0.3f), true);
        }
    }
    if (p.throwRatio > 0.0f) {
        const float t = 1.0f - p.throwRatio;
        const Vec3 back{0.165f, -0.085f, 0.31f}, fwd{0.10f, 0.06f, 0.62f}, down{0.22f, -0.45f, 0.36f};
        const Vec3 tp = t < 0.22f ? lerp(back, fwd, smoothstep(t / 0.22f)) : lerp(fwd, down, smoothstep((t - 0.22f) / 0.78f));
        arm(shoulderRight, tp, rotationX(0.4f * smoothstep(t / 0.22f)), false);
    }

    bool hasLaser = false;
    if (w.laserOn && model.hasSideRail) {
        const Mat4 handMat = hand.transform();
        *laserSource = transformPoint(handMat, model.sideRail);
        if (laserDir) *laserDir = normalized(transformDirection(handMat, {0.0f, 0.0f, 1.0f}));
        hasLaser = true;
    }

    const float fire = w.muzzleFlash * std::clamp(w.muzzleFlashStrength, 0.0f, 1.5f);
    if (fire > 0.01f && weaponClass == WeaponClass::Flamethrower) {
        const float f = std::clamp(fire * (1.0f - 0.35f * aim), 0.15f, 1.0f);
        const float flicker = 0.85f + 0.25f * hashFloat(static_cast<std::uint32_t>(w.shotNumber) * 19u + 3u);
        const Vec3 muzzle = model.muzzle + Vec3{0.0f, 0.0f, 0.02f};
        nearInstances.push_back(makeInstance(weapon * translation(muzzle + Vec3{0.0f, 0.0f, 0.22f * f}) * rotationX(0.5f * PI) *
                                                 scaling({0.13f * f * flicker, 0.44f * f * flicker, 0.13f * f * flicker}),
                                             0xFF6E14, InstanceKind::Emissive, Shape::Cone));
        nearInstances.push_back(makeInstance(weapon * translation(muzzle + Vec3{0.0f, 0.0f, 0.12f * f}) * rotationX(0.5f * PI) *
                                                 scaling({0.072f * f * flicker, 0.24f * f * flicker, 0.072f * f * flicker}),
                                             0xFFDE70, InstanceKind::Emissive, Shape::Cone));
        nearInstances.push_back(makeInstance(weapon * translation(muzzle + Vec3{0.0f, 0.0f, 0.04f}) *
                                                 scaling({0.050f * f, 0.050f * f, 0.09f * f}),
                                             0xFFF6C8, InstanceKind::Emissive, Shape::Bevel));
    } else if (fire > 0.01f && isQuadRpg) {
        const float f = fire * (1.0f - 0.45f * aim);
        const float rot = 1.3f * static_cast<float>(w.shotNumber);
        for (float sx : {-1.0f, 1.0f}) {
            for (float sy : {-1.0f, 1.0f}) {
                const Vec3 muzzle = model.muzzle + Vec3{sx * 0.027f, sy * 0.027f, 0.01f};
                nearInstances.push_back(makeInstance(weapon * translation(muzzle) * rotationZ(rot) *
                                                         scaling({0.075f * f, 0.016f * f, 0.10f * f}),
                                                     0xFFD452, InstanceKind::Emissive));
                nearInstances.push_back(makeInstance(weapon * translation(muzzle) * rotationZ(rot + 0.5f * PI) *
                                                         scaling({0.075f * f, 0.016f * f, 0.10f * f}),
                                                     0xFFF0B0, InstanceKind::Emissive));
                nearInstances.push_back(makeInstance(weapon * translation(muzzle) *
                                                         scaling({0.036f * f, 0.036f * f, 0.075f * f}),
                                                     0xFFFFFF, InstanceKind::Emissive));
            }
        }
    } else if (fire > 0.01f) {
        const float f = fire * (1.0f - 0.45f * aim);
        const std::uint32_t shot = static_cast<std::uint32_t>(w.shotNumber);
        const float rot = 1.3f * static_cast<float>(w.shotNumber);
        const Vec3 muzzle = model.muzzle + Vec3{0.0f, 0.0f, 0.02f};
        const int spikes = 3 + static_cast<int>(hashFloat(shot * 7u + 1u) * 2.999f);
        for (int k = 0; k < spikes; ++k) {
            const float len = 0.70f + 0.65f * hashFloat(shot * 13u + static_cast<std::uint32_t>(k));
            const Mat4 mTransform = weapon * translation(muzzle + Vec3{0.0f, 0.0f, 0.03f * f}) *
                                    rotationZ(rot + static_cast<float>(k) * PI / static_cast<float>(spikes)) *
                                    scaling({0.19f * f * len, 0.022f * f, 0.15f * f});
            nearInstances.push_back(makeInstance(mTransform, k % 2 ? 0xFFC060 : 0xFFD27A, InstanceKind::Emissive));
        }
        const float tongue = hashFloat(shot * 31u + 5u);
        if (tongue > 0.35f) {
            const float l = 0.10f + 0.16f * tongue;
            nearInstances.push_back(makeInstance(weapon * translation(muzzle + Vec3{0.0f, 0.0f, 0.5f * l * f}) *
                                                     rotationZ(rot) * scaling({0.040f * f, 0.040f * f, l * f}),
                                                 0xFFE6A8, InstanceKind::Emissive));
        }
        nearInstances.push_back(makeInstance(weapon * translation(muzzle) * scaling({0.055f * f, 0.055f * f, 0.11f * f}),
                                             0xFFFFFF, InstanceKind::Emissive));
    }
    return hasLaser;
}

void buildMortarTargeter(const GameState& s, const CameraData& camera, double gameTime, bool roofBlocked,
                           bool targetValid, std::vector<Instance>& nearInstances, Vec3* laserSource, Vec3* laserDir) {
    const ViewState& v = s.view;
    const Mat4 camera0 = cameraTransform(camera);

    const unsigned int SLEEVE = armColors().sleeve, CUFF = armColors().cuff,
                       GLOVE = armColors().glove, KNUCKLE = armColors().knuckle;
    const Vec3 shoulderRight{0.20f, -0.32f, -0.08f};
    auto arm = [&](Vec3 shoulder, Vec3 handPos, const Mat4& handRot) {
        const Vec3 elbow = (shoulder + handPos) * 0.5f + Vec3{0.06f, -0.10f, 0.02f};
        nearInstances.push_back(makeInstance(camera0 * boxBetween(shoulder, elbow, 0.066f), SLEEVE, InstanceKind::Normal, Shape::Bevel));
        nearInstances.push_back(makeInstance(camera0 * boxBetween(elbow, handPos, 0.060f), SLEEVE, InstanceKind::Normal, Shape::Bevel));
        const Vec3 dir = normalized(handPos - elbow);
        const Vec3 cuff = handPos - dir * 0.030f;
        nearInstances.push_back(makeInstance(camera0 * boxBetween(cuff - dir * 0.020f, cuff + dir * 0.020f, 0.064f),
                                             CUFF, InstanceKind::Normal, Shape::Bevel));
        const Mat4 handM = camera0 * translation(handPos) * handRot;
        nearInstances.push_back(makeInstance(handM * scaling({0.052f, 0.064f, 0.062f}), GLOVE, InstanceKind::Normal, Shape::Bevel));
        nearInstances.push_back(makeInstance(handM * translation({0.0f, 0.024f, 0.012f}) * scaling({0.044f, 0.018f, 0.032f}),
                                             KNUCKLE, InstanceKind::Normal, Shape::Bevel));
    };

    const float zoom = smoothstep(std::clamp(s.player.adsRatio, 0.0f, 1.0f));
    const float swayScale = lerp(1.0f, 0.45f, zoom);
    Vec3 p{lerp(0.155f, 0.095f, zoom), lerp(-0.140f, -0.105f, zoom), lerp(0.345f, 0.305f, zoom)};
    p.x += (0.010f * std::sin(v.bobPhase) * v.bobStrength + 0.18f * v.swayYaw) * swayScale;
    p.y += ((0.008f * std::cos(2.0f * v.bobPhase) - 0.003f) * v.bobStrength - 0.028f * v.landing) * swayScale;
    const float yaw = lerp(-0.09f, -0.04f, zoom) + 1.15f * swayScale * v.swayYaw;
    const float pitch = lerp(0.02f, 0.01f, zoom) + 1.05f * swayScale * v.swayPitch;
    const float roll = lerp(0.05f, 0.015f, zoom);
    const Mat4 devLocal = translation(p) * rotationY(yaw) * rotationX(pitch) * rotationZ(roll);
    const Mat4 devWorld = camera0 * devLocal;

    nearInstances.push_back(makeInstance(devWorld * scaling({0.068f, 0.056f, 0.135f}), 0x252B31, InstanceKind::Normal, Shape::Bevel));
    nearInstances.push_back(makeInstance(devWorld * translation({0.0f, -0.002f, -0.006f}) * scaling({0.074f, 0.036f, 0.088f}),
                                         0x181B1F, InstanceKind::Normal, Shape::Bevel));
    nearInstances.push_back(makeInstance(devWorld * translation({0.0f, -0.050f, -0.015f}) * rotationX(0.22f) *
                                             scaling({0.034f, 0.072f, 0.042f}),
                                         0x1B1F23, InstanceKind::Normal, Shape::Bevel));

    const Mat4 tubeAxis = rotationX(0.5f * PI);
    nearInstances.push_back(makeInstance(devWorld * translation({0.0f, 0.004f, 0.078f}) * tubeAxis *
                                             scaling({0.042f, 0.048f, 0.042f}),
                                         0x1C2024, InstanceKind::Normal, Shape::Cylinder));
    nearInstances.push_back(makeInstance(devWorld * translation({0.0f, 0.004f, 0.098f}) * tubeAxis *
                                             scaling({0.048f, 0.014f, 0.048f}),
                                         0x2E353D, InstanceKind::Normal, Shape::Cylinder));
    const unsigned int lensColor = roofBlocked ? 0xFFA820 : (targetValid ? 0x36FF74 : 0x24A84E);
    nearInstances.push_back(makeInstance(devWorld * translation({0.0f, 0.004f, 0.104f}) * tubeAxis *
                                             scaling({0.028f, 0.006f, 0.028f}),
                                         lensColor, InstanceKind::Emissive, Shape::Cylinder));

    nearInstances.push_back(makeInstance(devWorld * translation({0.0f, 0.034f, -0.005f}) * scaling({0.042f, 0.020f, 0.086f}),
                                         0x2C333B, InstanceKind::Normal, Shape::Bevel));
    nearInstances.push_back(makeInstance(devWorld * translation({0.0f, 0.004f, -0.066f}) * scaling({0.052f, 0.036f, 0.010f}),
                                         0x14171A, InstanceKind::Normal, Shape::Bevel));
    const float ledPulse = roofBlocked ? (0.55f + 0.45f * std::sin(static_cast<float>(gameTime) * 10.0f)) : 1.0f;
    const unsigned int ledBase = roofBlocked ? 0xFFA01E : (targetValid ? 0x28FF6E : 0xFF3E30);
    const unsigned int ledColor = scaleRgbRounded(ledBase, ledPulse);
    nearInstances.push_back(makeInstance(devWorld * translation({0.0f, 0.006f, -0.071f}) * scaling({0.036f, 0.012f, 0.004f}),
                                         ledColor, InstanceKind::Emissive, Shape::Box));

    const Vec3 gripHand = transformPoint(devLocal, {0.010f, -0.052f, -0.018f});
    arm(shoulderRight, gripHand, rotationY(yaw) * rotationX(pitch));

    if (laserSource) *laserSource = transformPoint(devLocal, {0.0f, 0.004f, 0.107f});
    if (laserDir) *laserDir = normalized(transformDirection(devLocal, {0.0f, 0.0f, 1.0f}));
}

void buildKnifeView(const GameState& s, const CameraData& camera, std::vector<Instance>& nearInstances,
                    bool isSpectator, float spectatorPhase, float spectatorSprint) {
    const PlayerState& p = s.player;
    const ViewState& v = s.view;
    const Mat4 camera0 = cameraTransform(camera);

    const unsigned int SLEEVE = armColors().sleeve, CUFF = armColors().cuff,
                       GLOVE = armColors().glove, KNUCKLE = armColors().knuckle;
    const Vec3 shoulderRight{0.20f, -0.32f, -0.08f}, shoulderLeft{-0.20f, -0.32f, -0.08f};
    auto arm = [&](Vec3 shoulder, Vec3 handPos, const Mat4& handRot, bool left) {
        const Vec3 elbow = (shoulder + handPos) * 0.5f + Vec3{shoulder.x > 0.0f ? 0.06f : -0.06f, -0.10f, 0.02f};
        nearInstances.push_back(makeInstance(camera0 * boxBetween(shoulder, elbow, 0.066f), SLEEVE, InstanceKind::Normal, Shape::Bevel));
        nearInstances.push_back(makeInstance(camera0 * boxBetween(elbow, handPos, 0.060f), SLEEVE, InstanceKind::Normal, Shape::Bevel));
        const Vec3 dir = normalized(handPos - elbow);
        const Vec3 cuff = handPos - dir * 0.030f;
        nearInstances.push_back(makeInstance(camera0 * boxBetween(cuff - dir * 0.020f, cuff + dir * 0.020f, 0.064f),
                                             CUFF, InstanceKind::Normal, Shape::Bevel));
        if (left) {
            const Vec3 watch = handPos - dir * 0.046f;
            nearInstances.push_back(makeInstance(camera0 * boxBetween(watch - dir * 0.009f, watch + dir * 0.009f, 0.067f),
                                                 0x1A1B1D, InstanceKind::Normal, Shape::Bevel));
        }
        const Mat4 handM = camera0 * translation(handPos) * handRot;
        nearInstances.push_back(makeInstance(handM * scaling({0.052f, 0.064f, 0.062f}), GLOVE, InstanceKind::Normal, Shape::Bevel));
        nearInstances.push_back(makeInstance(handM * translation({0.0f, 0.024f, 0.012f}) * scaling({0.044f, 0.018f, 0.032f}),
                                             KNUCKLE, InstanceKind::Normal, Shape::Bevel));
    };

    const float sprint = smoothstep(isSpectator ? spectatorSprint : p.sprintRatio);
    const float bobPhase = isSpectator ? spectatorPhase : v.bobPhase;
    const float bobStrength = isSpectator ? (spectatorSprint > 0.1f ? 1.0f : 0.45f) : v.bobStrength;

    Vec3 hp{0.175f, -0.155f, 0.355f};
    float yaw = -0.42f;
    float pitch = -0.30f;
    float roll = 0.28f;

    hp.x += 0.014f * std::sin(bobPhase) * bobStrength;
    hp.y += (0.010f * std::cos(2.0f * bobPhase) - 0.004f) * bobStrength;
    if (!isSpectator) {
        yaw += 1.35f * v.swayYaw;
        pitch += 1.25f * v.swayPitch;
        hp.x += 0.22f * v.swayYaw;
        hp.y -= 0.032f * v.landing;
    }

    if (sprint > 0.001f) {
        const float swing = std::sin(bobPhase) * sprint;
        hp = hp + Vec3{-0.040f + 0.024f * swing, -0.055f + 0.014f * std::cos(2.0f * bobPhase), -0.035f} * sprint;
        yaw += (-0.52f + 0.16f * swing) * sprint;
        pitch += 0.38f * sprint;
        roll += 0.46f * sprint;
    }

    const float swap = isSpectator ? 0.0f : smoothstep(p.swapRatio);
    if (swap > 0.001f) {
        hp.y -= 0.36f * swap;
        hp.z -= 0.10f * swap;
        pitch += 0.95f * swap;
        roll -= 1.35f * swap;
    }

    if (!isSpectator && (p.inspect > 0.0f || p.inspectReturn > 0.0f)) {
        const bool returning = p.inspect <= 0.0f;
        const float u = returning ? p.inspectCancel : p.inspect;
        float in = smoothstep(u / 0.32f) * (1.0f - smoothstep((u - (INSPECT_DURATION - 0.48f)) / 0.48f));
        if (returning) {
            const float rem = std::clamp(p.inspectReturn / INSPECT_RETURN, 0.0f, 1.0f);
            in *= rem * rem;
        }
        const float spinPhase = smoothstep((u - 0.45f) / 0.85f);
        const float showSide = smoothstep((u - 1.35f) / 0.45f) * (1.0f - smoothstep((u - 2.30f) / 0.40f));
        const Vec3 showPos{0.035f, -0.055f + 0.035f * std::sin(spinPhase * PI), 0.34f};
        hp = lerp(hp, showPos, in);
        yaw = lerp(yaw, -0.78f + 0.45f * showSide, in);
        pitch = lerp(pitch, -0.18f + 2.0f * PI * spinPhase + 0.25f * showSide, in);
        roll = lerp(roll, 0.35f - 1.15f * showSide, in);
    }

    float leftGuard = 1.0f;
    if (!isSpectator && p.knifeRatio > 0.0f) {
        const float t = std::clamp(p.knifeRatio, 0.0f, 1.0f);
        const std::uint8_t kind = p.knifeStabKind;
        if (kind == 1) {
            const float up = smoothstep(t / 0.16f);
            const float slash = smoothstep((t - 0.14f) / 0.26f);
            const float back = smoothstep((t - 0.52f) / 0.48f);
            const float active = up * (1.0f - back);
            const Vec3 startP{0.28f, -0.03f, 0.32f};
            const Vec3 endP{-0.22f, -0.22f, 0.46f};
            hp = lerp(hp, lerp(startP, endP, slash), active);
            yaw = lerp(yaw, lerp(0.45f, -1.45f, slash), active);
            pitch = lerp(pitch, lerp(-0.55f, 0.38f, slash), active);
            roll = lerp(roll, lerp(0.95f, -0.85f, slash), active);
            leftGuard = 1.0f - 0.7f * active;
        } else if (kind == 2) {
            const float up = smoothstep(t / 0.16f);
            const float slash = smoothstep((t - 0.14f) / 0.26f);
            const float back = smoothstep((t - 0.52f) / 0.48f);
            const float active = up * (1.0f - back);
            const Vec3 startP{-0.18f, -0.22f, 0.32f};
            const Vec3 endP{0.30f, -0.02f, 0.46f};
            hp = lerp(hp, lerp(startP, endP, slash), active);
            yaw = lerp(yaw, lerp(-1.35f, 0.65f, slash), active);
            pitch = lerp(pitch, lerp(0.30f, -0.52f, slash), active);
            roll = lerp(roll, lerp(-1.05f, 0.85f, slash), active);
            leftGuard = 1.0f - 0.7f * active;
        } else if (kind == 3) {
            const float windup = smoothstep(t / 0.18f) * (1.0f - smoothstep((t - 0.18f) / 0.14f));
            const float thrust = smoothstep((t - 0.16f) / 0.20f) * (1.0f - smoothstep((t - 0.52f) / 0.48f));
            hp = lerp(hp, Vec3{0.02f, -0.07f, 0.64f}, thrust) + Vec3{0.06f, -0.04f, -0.14f} * windup;
            yaw = lerp(yaw, -0.05f, thrust) + 0.18f * windup;
            pitch = lerp(pitch, -0.05f, thrust) + 0.22f * windup;
            roll = lerp(roll, -1.15f, thrust);
            leftGuard = 1.0f - 0.5f * thrust;
        } else {
            const float fwd = smoothstep((t - 0.05f) / 0.25f) * (1.0f - smoothstep((t - 0.6f) / 0.4f));
            const float windup = smoothstep(t / 0.06f) * (1.0f - smoothstep((t - 0.06f) / 0.10f));
            hp = lerp(hp, Vec3{0.03f, -0.06f, 0.58f}, fwd) + Vec3{0.02f, -0.02f, -0.06f} * windup;
            yaw = lerp(yaw, -0.10f, fwd);
            pitch = lerp(pitch, -0.22f, fwd);
        }
    }

    if (!isSpectator) {
        const float stim = p.stimRatio > 0.01f ? std::sin(std::clamp(1.0f - p.stimRatio, 0.0f, 1.0f) * PI) : 0.0f;
        const float climb = p.mantling
                                ? smoothstep(p.mantleRatio / 0.18f) * (1.0f - smoothstep((p.mantleRatio - 0.82f) / 0.18f))
                                : 0.0f;
        const float away = std::max(
            {stim, climb, p.grenadeInHand != 0 ? 1.0f : 0.0f, p.plateRatio > 0.0f ? 1.0f : 0.0f, p.throwRatio});
        if (away > 0.001f) {
            hp.y -= 0.48f * away;
            hp.z -= 0.14f * away;
            pitch += 0.95f * away;
            leftGuard *= (1.0f - away);
        }
        if (p.sliding) {
            roll += 0.24f;
            hp.x -= 0.025f;
        }
    }

    const Mat4 handRot = rotationY(yaw) * rotationX(pitch) * rotationZ(roll);
    const Mat4 knifeBase = camera0 * translation(hp) * handRot;
    addCombatKnife(nearInstances, knifeBase);
    arm(shoulderRight, hp + Vec3{0.0f, -0.012f, -0.028f}, handRot, false);

    if (leftGuard > 0.05f) {
        const Vec3 leftP = lerp(Vec3{-0.22f, -0.26f, 0.28f}, Vec3{-0.16f, -0.20f, 0.34f}, sprint) +
                           Vec3{-0.010f * std::sin(bobPhase) * bobStrength,
                                0.008f * std::cos(2.0f * bobPhase) * bobStrength - 0.30f * (1.0f - leftGuard), 0.0f};
        arm(shoulderLeft, leftP, rotationY(0.32f) * rotationX(-0.20f) * rotationZ(-0.25f), true);
    }

    if (!isSpectator) {
        if (p.mantling && p.grenadeInHand == 0 && p.plateRatio <= 0.0f && p.throwRatio <= 0.0f) {
            const float u = std::clamp(p.mantleRatio, 0.0f, 1.0f);
            auto climbHand = [&](float side, float delay) {
                const float tk = std::clamp((u - delay) / (1.0f - delay), 0.0f, 1.0f);
                const Vec3 bottom{side * 0.22f, -0.34f, 0.24f};
                const Vec3 grab{side * 0.18f, 0.06f, 0.50f};
                const Vec3 pull{side * 0.19f, -0.22f, 0.34f};
                const Vec3 awayP{side * 0.22f, -0.44f, 0.22f};
                Vec3 kp;
                if (tk < 0.28f) kp = lerp(bottom, grab, smoothstep(tk / 0.28f));
                else if (tk < 0.80f) kp = lerp(grab, pull, smoothstep((tk - 0.28f) / 0.52f));
                else kp = lerp(pull, awayP, smoothstep((tk - 0.80f) / 0.20f));
                const Mat4 rot = rotationX(0.35f - 0.65f * smoothstep((tk - 0.28f) / 0.52f)) * rotationZ(side * -0.18f);
                arm(side > 0.0f ? shoulderRight : shoulderLeft, kp, rot, side < 0.0f);
            };
            climbHand(-1.0f, 0.0f);
            climbHand(+1.0f, 0.08f);
        }
        if (p.grenadeInHand != 0) {
            const float k = p.grenadeCook;
            const float jitter = 0.004f * std::sin(40.0f * k);
            const float up = smoothstep(k / 0.25f);
            const Vec3 gp = lerp(Vec3{0.17f, -0.30f, 0.36f}, Vec3{0.165f + jitter, -0.085f, 0.31f}, up);
            const Mat4 rot = rotationX(-0.3f - 0.5f * up);
            const Mat4 gm = camera0 * translation(gp + Vec3{0.0f, 0.045f, 0.012f}) * rot;
            const bool isCyl = p.grenadeInHand == GRENADE_SMOKE || p.grenadeInHand == GRENADE_FLASH ||
                               p.grenadeInHand == GRENADE_EMP || p.grenadeInHand == GRENADE_CRYO;
            const Shape gShape = isCyl ? Shape::Cylinder : Shape::Bevel;
            const float gHeight = p.grenadeInHand == GRENADE_SMOKE
                                      ? 0.115f
                                      : (p.grenadeInHand == GRENADE_FLASH || p.grenadeInHand == GRENADE_EMP ||
                                                 p.grenadeInHand == GRENADE_CRYO
                                             ? 0.105f
                                             : 0.082f);
            nearInstances.push_back(makeInstance(gm * scaling({0.062f, gHeight, 0.062f}), grenadeColor(p.grenadeInHand), InstanceKind::Normal, gShape));
            if (p.grenadeInHand == GRENADE_EMP || p.grenadeInHand == GRENADE_CRYO) {
                const unsigned int glowCol = p.grenadeInHand == GRENADE_EMP ? 0x38D8FF : 0x90F4FF;
                nearInstances.push_back(makeInstance(gm * scaling({0.068f, 0.028f, 0.068f}), glowCol,
                                                     InstanceKind::Emissive, Shape::Cylinder));
            }
            nearInstances.push_back(makeInstance(gm * translation({0.0f, 0.5f * gHeight + 0.012f, 0.0f}) * scaling({0.026f, 0.024f, 0.026f}),
                                                 0x8C9298, InstanceKind::Normal, Shape::Cylinder));
            arm(shoulderRight, gp, rot, false);
        }
        if (p.plateRatio > 0.0f) {
            const float u = p.plateRatio;
            Vec3 pp;
            const Vec3 top{0.0f, -0.17f, 0.40f}, inside{0.0f, -0.31f, 0.18f};
            if (u < 0.30f) pp = lerp(Vec3{0.06f, -0.42f, 0.34f}, top, smoothstep(u / 0.30f));
            else if (u < 0.85f) pp = lerp(top, inside, smoothstep((u - 0.30f) / 0.55f));
            else pp = lerp(inside, Vec3{0.0f, -0.50f, 0.12f}, smoothstep((u - 0.85f) / 0.15f));
            const Mat4 slope = rotationX(0.5f + 0.4f * smoothstep((u - 0.30f) / 0.55f));
            const Mat4 plate = translation(pp) * slope;
            nearInstances.push_back(makeInstance(camera0 * plate * scaling({0.25f, 0.30f, 0.026f}), 0x2B333E, InstanceKind::Normal, Shape::Bevel));
            nearInstances.push_back(makeInstance(camera0 * plate * translation({0.0f, 0.0f, 0.015f}) * scaling({0.19f, 0.22f, 0.008f}),
                                                 0x3A4554, InstanceKind::Normal, Shape::Bevel));
            nearInstances.push_back(makeInstance(camera0 * plate * translation({0.0f, 0.12f, 0.014f}) * scaling({0.14f, 0.024f, 0.010f}),
                                                 0x4B8BB8, InstanceKind::Normal, Shape::Bevel));
            if (u < 0.90f) {
                arm(shoulderRight, transformPoint(plate, {0.14f, 0.05f, -0.015f}), slope * rotationZ(0.3f), false);
                arm(shoulderLeft, transformPoint(plate, {-0.14f, 0.05f, -0.015f}), slope * rotationZ(-0.3f), true);
            }
        }
        if (p.throwRatio > 0.0f) {
            const float tw = 1.0f - p.throwRatio;
            const Vec3 back{0.165f, -0.085f, 0.31f}, fwd{0.10f, 0.06f, 0.62f}, down{0.22f, -0.45f, 0.36f};
            const Vec3 wp = tw < 0.22f ? lerp(back, fwd, smoothstep(tw / 0.22f)) : lerp(fwd, down, smoothstep((tw - 0.22f) / 0.78f));
            arm(shoulderRight, wp, rotationX(0.4f * smoothstep(tw / 0.22f)), false);
        }
    }
}

bool pointOnWeapon(const World& world, const GameState& s, const Settings& settings, float aspectRatio,
                 WeaponPointKind kind, EjectionPoint* ejection) {
    const bool mag = kind == WeaponPointKind::Magazine;
    if (!world.weapon() || !world.values() || !world.build() || s.player.dead || s.player.knifeEquipped) return false;
    const WeaponClass weaponClass = world.weapon()->weaponClass;
    const bool shells = world.weapon()->singleReload;

    static WeaponModel model;
    static Build cachedBuild;
    static WeaponClass cachedClass = WeaponClass::AssaultRifle;
    static std::uint64_t cachedValues = 0;
    static bool cached = false;
    const std::uint64_t valuesSum = world.values()->checksum;
    if (!cached || weaponClass != cachedClass || valuesSum != cachedValues || !(*world.build() == cachedBuild)) {
        WeaponPose pose;
        pose.hands = false;
        buildWeaponModel(partsOf(*world.values(), *world.build(), weaponClass), pose, model, weaponClass);
        cached = true;
        cachedBuild = *world.build();
        cachedClass = weaponClass;
        cachedValues = valuesSum;
    }

    const CameraData c = gameCameraInternal(world, s, settings, aspectRatio, LiveLook{});
    const bool pistol = isPistol(weaponClass);
    const bool rpg = weaponClass == WeaponClass::Rpg;
    const ReloadPose reload = reloadMotion(s.weapon, shells, pistol, world.weapon()->openBolt, rpg);
    const HandTransform hand = weaponHandTransform(s, pistol, reload.tilt, model.sightHeight,
                                                   reload.shotgunLoad, weaponClass == WeaponClass::Sniper, rpg);
    Vec3 inModel = kind == WeaponPointKind::Muzzle ? model.muzzle : model.ejectionPort;
    if (mag) {
        inModel = pistol                                      ? Vec3{0.0f, -0.235f, -0.051f}
                  : weaponClass == WeaponClass::Smg                ? Vec3{0.0f, -0.315f, 0.120f}
                  : weaponClass == WeaponClass::Sniper             ? Vec3{0.0f, -0.293f, 0.095f}
                  : weaponClass == WeaponClass::Lmg                ? Vec3{0.0f, -0.320f, 0.050f}
                  : weaponClass == WeaponClass::Dmr                ? Vec3{0.0f, -0.300f, 0.060f}
                  : weaponClass == WeaponClass::AssaultRifleSilenced ? Vec3{0.0f, -0.305f, 0.055f}
                  : weaponClass == WeaponClass::Aa12               ? Vec3{0.0f, -0.315f, 0.075f}
                  : weaponClass == WeaponClass::P90                ? Vec3{0.0f, -0.060f, 0.060f}
                  : weaponClass == WeaponClass::Vector             ? Vec3{0.0f, -0.315f, 0.115f}
                  : weaponClass == WeaponClass::ScarH              ? Vec3{0.0f, -0.310f, 0.070f}
                                                              : Vec3{0.0f, -0.308f, 0.065f};
    }
    const Vec3 local = transformPoint(hand.transform(), inModel);
    const float stretch = std::tan(degToRad(c.fovDeg) * 0.5f) / std::tan(degToRad(WEAPON_FOV) * 0.5f);
    const Mat4 cam = cameraTransform(c);
    ejection->pos = transformPoint(cam, {local.x * stretch, local.y * stretch, local.z});
    ejection->right = {cam.m[0], cam.m[1], cam.m[2]};
    ejection->up = {cam.m[4], cam.m[5], cam.m[6]};
    ejection->forward = {cam.m[8], cam.m[9], cam.m[10]};
    return true;
}

} // namespace scene_internal

} // namespace milly
