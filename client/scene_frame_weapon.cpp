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
#include <initializer_list>
#include <iterator>
#include <string>
#include <utility>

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

// --- Smooth reload easing & impulse helpers (C2-continuous quintic & damped settle) ---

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

// Crisp tactile mechanical bump (mag seat, bolt release, HK slap, top-cover slam):
// fast C2 attack peaking at 1.0, slight elastic counter-rebound, smooth zero tail.
float dampedBump(float t, float t0, float dur) {
    if (t <= t0 || t >= t0 + dur || dur <= 1.0e-5f) return 0.0f;
    const float u = (t - t0) / dur;
    if (u < 0.20f) return smootherstep(u / 0.20f);
    const float w = (u - 0.20f) / 0.80f;
    const float env = 1.0f - smootherstep((u - 0.72f) / 0.28f);
    return std::exp(-3.4f * w) * std::cos(2.15f * PI * w) * env;
}

bool isPrimaryReloadWeapon(WeaponClass wc) {
    switch (weaponArchetype(wc)) {
    case WeaponClass::AssaultRifle:
    case WeaponClass::ScarH:
    case WeaponClass::AssaultRifleSilenced:
    case WeaponClass::Smg:
    case WeaponClass::P90:
    case WeaponClass::Vector:
    case WeaponClass::Shotgun:
    case WeaponClass::Browning725:
    case WeaponClass::Aa12:
    case WeaponClass::Dmr:
    case WeaponClass::Sniper:
    case WeaponClass::Kar98k:
    case WeaponClass::Lmg:
    case WeaponClass::Mk14Ebr:
    case WeaponClass::FnFal:
    case WeaponClass::BarrettM82:
    case WeaponClass::PkpPecheneg:
    case WeaponClass::Mg4:
        return true;
    default:
        return false;
    }
}

// --- The weapon in hand ---------------------------------------------------

// Reloading: per-weapon multi-phase tactical/empty choreography for all 11 primary weapons,
// plus dedicated sequences for pistols, RPG, and underbarrel reloads.
struct ReloadPose {
    float tilt = 0.0f;
    float magDrop = 0.0f;
    bool magOut = false;
    float handDrop = -1.0f;      // Left hand mag/pouch reach (-1 = legacy follow magDrop; 0 = forend, 1 = mag, >1 = pouch)
    float slide = -1.0f;         // Bolt / slide override (-1 = not driven by reload)
    float shell = -1.0f;         // Shotgun: shell progress (-1 = not loading)
    float shotgunLoad = 0.0f;    // Legacy shotgun tilt (0 for customTransform weapons)
    float chargingHandle = 0.0f; // Chambering: charging handle / bolt pulled back (0..1)
    float handCharge = 0.0f;     // Chambering: acting hand on charging handle / bolt knob (0..1)
    float pump = -1.0f;          // Shotgun chambering: pump (-1 = as in core)
    // Articulated part channels for the 11 primary weapons (all 0 at rest).
    float magTilt = 0.0f;        // Magazine rock pitch in radians (negative = bottom rocks forward)
    float magLift = 0.0f;        // P90 top-magazine vertical lift height (0..1)
    float topCover = 0.0f;       // M249 hinged feed-tray cover open ratio (0..1)
    float beltFeed = 0.0f;       // M249 brass ammo belt unseat ratio (0 = seated, 1 = off tray)
    float boltLift = 0.0f;       // L115A3 bolt-handle rotation lift (0..1)
    float handAux = 0.0f;        // Auxiliary hand/part channel (bolt catch, HK lock, P90 slap, Vector unfold, LMG cover, shotgun loop)
    float handAuxAlt = 0.0f;     // Secondary auxiliary depth/phase (bolt-catch press, HK slap windup, LMG belt hand, shotgun exit)
    float breakOpen = 0.0f;      // Browning 725 break-action hinge / revolver cylinder open ratio (0..1)
    float ejector = 0.0f;        // Revolver: ejector star pushed out (0..1)
    float drumTurn = 0.0f;       // Revolver: cylinder indexing lag in chambers (0..1)
    int drumRounds = -1;         // Revolver: rounds in the open cylinder (-1 = all chambers hold a case)
    float rocketBag = 0.0f;      // RPG-7: rocket bag pulled to the front (0..1)
    int bagRockets = 0;          // RPG-7: rockets staying in the bag
    // Multi-axis first-person weapon transform delta (camera space: x right, y up, z forward).
    Vec3 weaponPos{};
    float weaponPitch = 0.0f;    // positive = muzzle down, negative = muzzle up
    float weaponYaw = 0.0f;      // positive = muzzle right, negative = muzzle left
    float weaponRoll = 0.0f;     // positive = top left, negative = top right
    bool customTransform = false;
};

// Chambering (legacy fallback for pistols / non-primary weapons).
void chamberingMotion(float c, ReloadPose& n) {
    n.handCharge = smoothstep(c / 0.22f) * (1.0f - smoothstep((c - 0.62f) / 0.30f));
    n.chargingHandle = c < 0.55f ? smoothstep((c - 0.22f) / 0.28f) : 1.0f - smoothstep((c - 0.55f) / 0.06f);
    n.slide = c < 0.55f ? 1.0f : 1.0f - smoothstep((c - 0.55f) / 0.06f);
}

// Detailed multi-phase reload choreography for all 11 primary weapons.
// Driven 100% by core WeaponState::reloadRatio / chamberRatio / reloadTime.
void primaryReloadMotion(const WeaponState& w, WeaponClass wc, bool shells, bool openBolt, ReloadPose& n) {
    n.customTransform = true;
    const float t = std::clamp(w.reloadRatio, 0.0f, 1.0f);
    const float a = std::clamp(w.chamberRatio, 0.0f, 0.9f);
    const bool empty = a > 0.0f;
    const float tb = empty ? std::min(t / (1.0f - a), 1.0f) : t;
    const float c = empty ? std::clamp((t - (1.0f - a)) / a, 0.0f, 1.0f) : 0.0f;

    // Align visual mag disappearance with Effects::checkMagazineDrop (MAG_DROP_LONG_GUN = 0.36).
    const float tbDrop = empty ? std::min(MAG_DROP_LONG_GUN / (1.0f - a), 0.48f) : MAG_DROP_LONG_GUN;

    // --- 7. Shotgun (Remington 870): smooth tactical tilt + rhythmic thumb-insertion + crisp pump rack ---
    if (actsLike(wc, WeaponClass::Shotgun) && shells) {
        const bool last = w.ammo + 1 >= w.magazine + (openBolt ? 0 : 1) || w.reserve == 1;
        const bool firstShell = w.reloadTime < 0.34f;
        const float entry = ramp(w.reloadTime, 0.0f, 0.24f);

        if (empty) {
            // Empty first shell: load shell #1 into port (tb 0..1), then level & rack pump (c 0..1).
            const float loadCant = entry * (1.0f - ramp(c, 0.0f, 0.26f)) +
                                   (!last ? ramp(c, 0.72f, 1.0f) : 0.0f);
            const float pumpActive = trapezoid(c, 0.16f, 0.32f, 0.68f, 0.86f);
            const float pumpPull = bell(c, 0.24f, 0.48f, 0.72f);
            const float shellSeat = dampedBump(tb, 0.62f, 0.26f);
            const float pumpBackKick = dampedBump(c, 0.42f, 0.20f);
            const float pumpFwdKick = dampedBump(c, 0.66f, 0.22f);

            n.weaponPos = Vec3{-0.042f, 0.036f, -0.012f} * loadCant +
                          Vec3{-0.016f, 0.012f, -0.008f} * pumpActive +
                          Vec3{0.003f, 0.011f, -0.004f} * shellSeat +
                          Vec3{0.0f, -0.006f, -0.022f} * pumpBackKick +
                          Vec3{0.0f, 0.008f, 0.014f} * pumpFwdKick;
            n.weaponYaw = -0.14f * loadCant - 0.06f * pumpActive;
            n.weaponPitch = -0.16f * loadCant - 0.08f * pumpActive - 0.045f * shellSeat +
                            0.055f * pumpBackKick - 0.042f * pumpFwdKick;
            n.weaponRoll = -0.68f * loadCant - 0.14f * pumpActive - 0.07f * shellSeat + 0.06f * pumpFwdKick;

            n.pump = pumpPull;
            // Hand motion: tb 0..1 loads shell #1; during pump hand is on pump forend;
            // if more shells follow (!last), hand glides smoothly from pump to pouch at c 0.76..1.00.
            if (c <= 0.001f) {
                n.shell = tb;
                n.handAux = 0.0f;    // start from pump on shell #1
                n.handAuxAlt = 1.0f; // return to pump at tb=1 for the pump rack
            } else if (!last && c > 0.76f) {
                n.shell = -2.0f; // special glide back to pouch
                n.handAuxAlt = ramp(c, 0.76f, 1.0f);
            } else {
                n.shell = -1.0f; // firmly on ribbed pump forend
            }
            return;
        }

        // Tactical / continuation shells (a == 0): continuous silky loading rhythm without snapping back to pump!
        const float exitCant = last ? (1.0f - ramp(t, 0.68f, 1.0f)) : 1.0f;
        const float cant = entry * exitCant;
        const float thumbBounce = dampedBump(t, 0.56f, 0.28f);
        const float wristRhythm = std::sin(t * PI) * 0.006f * cant;

        n.weaponPos = Vec3{-0.042f, 0.036f + wristRhythm, -0.012f} * cant +
                      Vec3{0.004f, 0.012f, -0.004f} * thumbBounce;
        n.weaponYaw = -0.14f * cant + 0.025f * thumbBounce;
        n.weaponPitch = -0.16f * cant - 0.048f * thumbBounce;
        n.weaponRoll = -0.68f * cant - 0.075f * thumbBounce;

        n.shell = t;
        n.handAux = firstShell ? 0.0f : 1.0f; // 0 = start from pump, 1 = start smoothly from pouch!
        n.handAuxAlt = last ? 1.0f : 0.0f;    // 1 = return to pump at end, 0 = loop back to pouch!
        return;
    }

    // Common smooth stance envelope (C2 continuous across the entire 0..1 reload).
    const float stanceIn = ramp(t, 0.0f, 0.13f);
    const float stanceOutStart = empty ? (1.0f - 0.36f * a) : 0.83f;
    const float stanceOut = 1.0f - ramp(t, stanceOutStart, 1.0f);
    const float stance = stanceIn * stanceOut;

    switch (weaponArchetype(wc)) {
    // --- 1. M4A1: mag release, smooth drop/pull, crisp mag insertion bump, bolt-catch slap on empty ---
    case WeaponClass::AssaultRifle: {
        const float tbIns0 = 0.53f, tbIns1 = 0.76f;
        const float magOut = tb >= tbDrop && tb < tbIns0;
        const float pullOut = ramp(tb, 0.14f, tbDrop);
        const float pushIn = 1.0f - ramp(tb, tbIns0, tbIns1);
        n.magOut = magOut;
        n.magDrop = magOut ? 1.0f : (tb < tbDrop ? pullOut : pushIn);
        n.magTilt = magOut ? -0.07f : (tb < tbDrop ? -0.08f * ramp(tb, 0.12f, 0.28f)
                                                   : -0.07f * (1.0f - ramp(tb, tbIns0, tbIns1 - 0.03f)));

        // Left hand: forend(0) -> mag(1) -> pouch(1.46) -> mag seat(1) -> (forend if tactical, bolt-catch if empty)
        if (tb < 0.14f) {
            n.handDrop = ramp(tb, 0.0f, 0.14f);
        } else if (tb < tbDrop) {
            n.handDrop = 1.0f + 0.14f * ramp(tb, 0.14f, tbDrop);
        } else if (tb < tbIns0) {
            n.handDrop = 1.14f + 0.34f * bell(tb, tbDrop, 0.5f * (tbDrop + tbIns0), tbIns0) -
                         0.06f * ramp(tb, 0.5f * (tbDrop + tbIns0), tbIns0);
        } else if (tb < tbIns1) {
            n.handDrop = lerp(1.08f, 1.0f, ramp(tb, tbIns0, tbIns1));
        } else {
            n.handDrop = empty ? 1.0f : (1.0f - ramp(tb, 0.80f, 0.98f));
        }

        // Tactile micro-bumps: release click + crisp upward mag-seat bump.
        const float relNudge = dampedBump(tb, 0.14f, 0.12f);
        const float seatBump = dampedBump(tb, tbIns1, 0.18f);

        Vec3 pos = Vec3{-0.048f, 0.034f, 0.030f} * stance +
                   Vec3{0.002f, -0.005f, 0.0f} * relNudge +
                   Vec3{0.003f, 0.016f, 0.004f} * seatBump;
        float yaw = 0.26f * stance;
        float pitch = -0.18f * stance + 0.020f * relNudge - 0.056f * seatBump;
        float roll = 0.24f * stance - 0.035f * relNudge + 0.055f * seatBump;

        if (empty) {
            // Empty: bolt locked back until crisp palm slap on left-side bolt-catch paddle!
            const float toPaddle = ramp(c, 0.0f, 0.30f);
            const float fromPaddle = 1.0f - ramp(c, 0.62f, 0.96f);
            n.handDrop = 1.0f - toPaddle;
            n.handAux = toPaddle * fromPaddle;
            n.handAuxAlt = bell(c, 0.28f, 0.44f, 0.60f); // crisp inward slap press
            n.slide = c < 0.43f ? 1.0f : (1.0f - ramp(c, 0.43f, 0.52f));

            const float slapCant = trapezoid(c, 0.0f, 0.28f, 0.66f, 0.98f);
            const float slapBump = dampedBump(c, 0.43f, 0.32f);
            pos = pos + Vec3{0.010f, 0.006f, 0.006f} * slapCant +
                  Vec3{0.015f, -0.006f, 0.009f} * slapBump;
            yaw += -0.16f * slapCant + 0.05f * slapBump;
            pitch += -0.04f * slapCant + 0.042f * slapBump;
            roll += -0.46f * slapCant + 0.12f * slapBump;
        }
        n.weaponPos = pos;
        n.weaponYaw = yaw;
        n.weaponPitch = pitch;
        n.weaponRoll = roll;
        break;
    }

    // --- 2. FN SCAR-H / FN FAL: heavy 7.62 mag rock/pull, clean insert, left-side charging handle rack on empty ---
    case WeaponClass::ScarH:
    case WeaponClass::FnFal: {
        const float tbIns0 = 0.55f, tbIns1 = 0.78f;
        const float magOut = tb >= tbDrop && tb < tbIns0;
        const float rockOut = ramp(tb, 0.13f, 0.27f);
        const float pullOut = ramp(tb, 0.18f, tbDrop);
        const float pushIn = 1.0f - ramp(tb, tbIns0, tbIns1);
        const float rockIn = 1.0f - ramp(tb, tbIns1 - 0.12f, tbIns1);
        n.magOut = magOut;
        n.magDrop = magOut ? 1.0f : (tb < tbDrop ? pullOut : pushIn);
        n.magTilt = magOut ? -0.16f : (tb < tbDrop ? -0.19f * rockOut : -0.16f * rockIn);

        if (tb < 0.14f) {
            n.handDrop = ramp(tb, 0.0f, 0.14f);
        } else if (tb < tbDrop) {
            n.handDrop = 1.0f + 0.16f * ramp(tb, 0.16f, tbDrop);
        } else if (tb < tbIns0) {
            n.handDrop = 1.16f + 0.34f * bell(tb, tbDrop, 0.5f * (tbDrop + tbIns0), tbIns0) -
                         0.08f * ramp(tb, 0.5f * (tbDrop + tbIns0), tbIns0);
        } else if (tb < tbIns1) {
            n.handDrop = lerp(1.08f, 1.0f, ramp(tb, tbIns0, tbIns1));
        } else {
            n.handDrop = empty ? 1.0f : (1.0f - ramp(tb, 0.82f, 0.99f));
        }

        const float rockNudge = dampedBump(tb, 0.16f, 0.14f);
        const float seatBump = dampedBump(tb, tbIns1, 0.20f);
        const float weightDrop = bell(tb, tbDrop, 0.5f * (tbDrop + tbIns0), tbIns0);

        Vec3 pos = Vec3{-0.052f, 0.036f, 0.026f} * stance +
                   Vec3{0.0f, -0.008f, 0.0f} * weightDrop +
                   Vec3{0.004f, 0.020f, 0.005f} * seatBump;
        float yaw = 0.28f * stance;
        float pitch = -0.20f * stance + 0.025f * rockNudge + 0.030f * weightDrop - 0.070f * seatBump;
        float roll = 0.26f * stance - 0.04f * rockNudge + 0.070f * seatBump;

        if (empty) {
            const float toHandle = ramp(c, 0.0f, 0.24f);
            const float fromHandle = 1.0f - ramp(c, 0.60f, 0.96f);
            n.handDrop = 1.0f - toHandle;
            n.handCharge = toHandle * fromHandle;
            // Bolt locked partially back until left hand racks the left-side charging handle all the way & releases.
            const float pull = ramp(c, 0.22f, 0.46f);
            const float release = ramp(c, 0.48f, 0.57f);
            n.chargingHandle = (0.55f + 0.45f * pull) * (1.0f - release);
            n.slide = n.chargingHandle;

            const float rackCant = trapezoid(c, 0.0f, 0.24f, 0.64f, 0.98f);
            const float pullBack = bell(c, 0.22f, 0.46f, 0.58f);
            const float slamBump = dampedBump(c, 0.52f, 0.34f);
            pos = pos + Vec3{0.014f, 0.004f, -0.004f} * rackCant +
                  Vec3{0.0f, -0.005f, -0.024f} * pullBack +
                  Vec3{0.004f, 0.006f, 0.016f} * slamBump;
            yaw += -0.14f * rackCant;
            pitch += 0.055f * pullBack - 0.048f * slamBump;
            roll += -0.48f * rackCant + 0.08f * slamBump;
        }
        n.weaponPos = pos;
        n.weaponYaw = yaw;
        n.weaponPitch = pitch;
        n.weaponRoll = roll;
        break;
    }

    // --- 3. AS VAL: authentic AK-style rock-out / rock-in mag swap, right-side charging handle rack on empty ---
    case WeaponClass::AssaultRifleSilenced: {
        const float tbIns0 = 0.53f, tbIns1 = 0.79f;
        const float magOut = tb >= tbDrop && tb < tbIns0;
        const float rockOut = ramp(tb, 0.13f, 0.28f);
        const float pullOut = ramp(tb, 0.22f, tbDrop);
        const float insertUp = 1.0f - ramp(tb, tbIns0, 0.70f);
        const float rockLock = 1.0f - ramp(tb, 0.67f, tbIns1);
        n.magOut = magOut;
        n.magDrop = magOut ? 1.0f : (tb < tbDrop ? pullOut : (insertUp * 0.92f + rockLock * 0.08f));
        n.magTilt = magOut ? -0.44f : (tb < tbDrop ? -0.46f * rockOut : -0.44f * rockLock);

        if (tb < 0.14f) {
            n.handDrop = ramp(tb, 0.0f, 0.14f);
        } else if (tb < tbDrop) {
            n.handDrop = 1.0f + 0.14f * ramp(tb, 0.22f, tbDrop);
        } else if (tb < tbIns0) {
            n.handDrop = 1.14f + 0.34f * bell(tb, tbDrop, 0.5f * (tbDrop + tbIns0), tbIns0) -
                         0.08f * ramp(tb, 0.5f * (tbDrop + tbIns0), tbIns0);
        } else if (tb < tbIns1) {
            n.handDrop = lerp(1.06f, 1.0f, ramp(tb, tbIns0, tbIns1));
        } else {
            n.handDrop = empty ? 1.0f : (1.0f - ramp(tb, 0.82f, 0.99f));
        }

        const float rockClick = dampedBump(tb, 0.16f, 0.12f);
        const float lockBump = dampedBump(tb, tbIns1, 0.18f);

        Vec3 pos = Vec3{-0.044f, 0.036f, 0.022f} * stance +
                   Vec3{0.003f, 0.017f, -0.006f} * lockBump;
        float yaw = 0.30f * stance;
        float pitch = -0.22f * stance + 0.028f * rockClick - 0.062f * lockBump;
        float roll = 0.28f * stance - 0.04f * rockClick + 0.065f * lockBump;

        if (empty) {
            // Classic AK action: roll strongly left to present right-side charging handle, crisp pull & snap forward!
            const float toHandle = ramp(c, 0.0f, 0.26f);
            const float fromHandle = 1.0f - ramp(c, 0.58f, 0.96f);
            n.handDrop = 1.0f - toHandle;
            n.handCharge = toHandle * fromHandle;
            const float pull = ramp(c, 0.24f, 0.48f);
            const float release = ramp(c, 0.49f, 0.57f);
            n.chargingHandle = pull * (1.0f - release);
            n.slide = n.chargingHandle;

            const float rackRoll = trapezoid(c, 0.0f, 0.26f, 0.62f, 0.98f);
            const float pullBack = bell(c, 0.24f, 0.48f, 0.58f);
            const float slamBump = dampedBump(c, 0.52f, 0.34f);
            pos = pos + Vec3{-0.012f, 0.014f, 0.008f} * rackRoll +
                  Vec3{0.0f, -0.005f, -0.022f} * pullBack +
                  Vec3{-0.004f, 0.006f, 0.015f} * slamBump;
            yaw += 0.12f * rackRoll;
            pitch += 0.06f * rackRoll + 0.048f * pullBack - 0.044f * slamBump;
            roll += 0.34f * rackRoll - 0.08f * slamBump;
        }
        n.weaponPos = pos;
        n.weaponYaw = yaw;
        n.weaponPitch = pitch;
        n.weaponRoll = roll;
        break;
    }

    // --- 4. MP5 (SMG): classic HK slap on empty (lock handle back -> swap curved mag -> crisp palm slap!) ---
    case WeaponClass::Smg: {
        if (!empty) {
            // Tactical reload: slick fast curved-mag swap (round already in chamber).
            const float tbIns0 = 0.53f, tbIns1 = 0.76f;
            const float magOut = tb >= tbDrop && tb < tbIns0;
            n.magOut = magOut;
            n.magDrop = magOut ? 1.0f : (tb < tbDrop ? ramp(tb, 0.14f, tbDrop) : (1.0f - ramp(tb, tbIns0, tbIns1)));
            n.magTilt = magOut ? -0.15f : (tb < tbDrop ? -0.16f * ramp(tb, 0.12f, 0.26f)
                                                       : -0.15f * (1.0f - ramp(tb, tbIns0, tbIns1)));

            if (tb < 0.14f) n.handDrop = ramp(tb, 0.0f, 0.14f);
            else if (tb < tbDrop) n.handDrop = 1.0f + 0.14f * ramp(tb, 0.14f, tbDrop);
            else if (tb < tbIns0)
                n.handDrop = 1.14f + 0.32f * bell(tb, tbDrop, 0.5f * (tbDrop + tbIns0), tbIns0) -
                             0.06f * ramp(tb, 0.5f * (tbDrop + tbIns0), tbIns0);
            else if (tb < tbIns1) n.handDrop = lerp(1.08f, 1.0f, ramp(tb, tbIns0, tbIns1));
            else n.handDrop = 1.0f - ramp(tb, 0.79f, 0.98f);

            const float seatBump = dampedBump(tb, tbIns1, 0.18f);
            n.weaponPos = Vec3{-0.042f, 0.032f, 0.030f} * stance + Vec3{0.002f, 0.015f, 0.004f} * seatBump;
            n.weaponYaw = 0.22f * stance;
            n.weaponPitch = -0.15f * stance - 0.050f * seatBump;
            n.weaponRoll = 0.22f * stance + 0.050f * seatBump;
            break;
        }

        // Empty MP5 reload: Phase 1 lock charging handle into HK notch (tb 0..0.24),
        // Phase 2 swap curved mag (tb 0.24..0.92), Phase 3 iconic palm HK SLAP (c 0..1)!
        const float lockPull = ramp(tb, 0.06f, 0.18f);
        const float lockHook = ramp(tb, 0.15f, 0.23f);
        const float slapHit = ramp(c, 0.39f, 0.49f);
        const float slapUnhook = ramp(c, 0.36f, 0.43f);

        n.chargingHandle = lockPull * (1.0f - slapHit);
        n.handAux = lockHook * (1.0f - slapUnhook); // 1 = hooked up into HK lock notch!
        n.slide = n.chargingHandle;

        const float tbIns0 = 0.60f, tbIns1 = 0.84f;
        const float magOut = tb >= tbDrop && tb < tbIns0;
        n.magOut = magOut;
        n.magDrop = magOut ? 1.0f : (tb < tbDrop ? ramp(tb, 0.27f, tbDrop) : (1.0f - ramp(tb, tbIns0, tbIns1)));
        n.magTilt = magOut ? -0.15f : (tb < tbDrop ? -0.16f * ramp(tb, 0.25f, 0.36f)
                                                   : -0.15f * (1.0f - ramp(tb, tbIns0, tbIns1)));

        // Left hand smoothly flows: forend -> cocking handle -> curved mag -> pouch -> curved mag -> HK slap windup -> slap -> forend!
        const float hLock = trapezoid(tb, 0.0f, 0.07f, 0.21f, 0.29f);
        const float hSlap = trapezoid(c, 0.0f, 0.24f, 0.58f, 0.96f);
        n.handCharge = std::max(hLock, hSlap);
        // Windup palm high above locked handle (c 0.10..0.34), then snap DOWN through handle (c 0.34..0.46)!
        const float windup = ramp(c, 0.10f, 0.32f) * (1.0f - ramp(c, 0.33f, 0.44f));
        const float followThrough = bell(c, 0.40f, 0.47f, 0.62f);
        n.handAuxAlt = windup - 0.35f * followThrough;

        if (tb < 0.22f) {
            n.handDrop = 0.0f;
        } else if (tb < 0.31f) {
            n.handDrop = ramp(tb, 0.22f, 0.31f);
        } else if (tb < tbDrop) {
            n.handDrop = 1.0f + 0.14f * ramp(tb, 0.31f, tbDrop);
        } else if (tb < tbIns0) {
            n.handDrop = 1.14f + 0.30f * bell(tb, tbDrop, 0.5f * (tbDrop + tbIns0), tbIns0) -
                         0.06f * ramp(tb, 0.5f * (tbDrop + tbIns0), tbIns0);
        } else if (tb < tbIns1) {
            n.handDrop = lerp(1.08f, 1.0f, ramp(tb, tbIns0, tbIns1));
        } else {
            n.handDrop = 1.0f - ramp(c, 0.0f, 0.24f);
        }

        const float lockCant = trapezoid(tb, 0.0f, 0.08f, 0.22f, 0.32f);
        const float magCant = trapezoid(tb, 0.22f, 0.32f, 0.88f, 1.0f) * (1.0f - ramp(c, 0.0f, 0.24f));
        const float slapCant = trapezoid(c, 0.0f, 0.24f, 0.62f, 0.98f);
        const float lockClick = dampedBump(tb, 0.18f, 0.10f);
        const float seatBump = dampedBump(tb, tbIns1, 0.16f);
        const float slapBump = dampedBump(c, 0.41f, 0.38f);

        n.weaponPos = Vec3{-0.032f, 0.028f, 0.024f} * lockCant +
                      Vec3{-0.044f, 0.034f, 0.030f} * magCant +
                      Vec3{-0.032f, 0.026f, 0.014f} * slapCant +
                      Vec3{0.0f, 0.005f, -0.012f} * lockClick +
                      Vec3{0.002f, 0.016f, 0.004f} * seatBump +
                      Vec3{0.014f, -0.022f, 0.014f} * slapBump;
        n.weaponYaw = 0.16f * lockCant + 0.24f * magCant + 0.14f * slapCant + 0.05f * slapBump;
        n.weaponPitch = -0.16f * lockCant - 0.16f * magCant - 0.22f * slapCant - 0.052f * seatBump + 0.075f * slapBump;
        n.weaponRoll = -0.24f * lockCant + 0.22f * magCant - 0.36f * slapCant + 0.05f * seatBump + 0.18f * slapBump;
        break;
    }

    // --- 5. P90: canted left/up, top translucent mag lifted/slid off, fresh mag seated + slap down, side handle on empty ---
    case WeaponClass::P90: {
        const float tbIns0 = 0.52f, tbIns1 = 0.72f, tbSlap = 0.80f;
        const float magOut = tb >= tbDrop && tb < tbIns0;
        n.magOut = magOut;

        if (tb < tbDrop) {
            // Unlatch rear -> lift rear up -> slide horizontally back & off!
            const float unlatch = ramp(tb, 0.13f, 0.24f);
            const float slideOff = ramp(tb, 0.20f, tbDrop);
            n.magLift = 0.45f * unlatch + 0.55f * slideOff;
            n.magTilt = 0.24f * unlatch;
            n.magDrop = slideOff;
        } else if (magOut) {
            n.magLift = 1.0f;
            n.magTilt = 0.22f;
            n.magDrop = 1.0f;
        } else {
            // Slide fresh top mag forward into optic bridge, then SLAP rear flush down!
            const float slideIn = 1.0f - ramp(tb, tbIns0, tbIns1);
            const float slapDown = 1.0f - ramp(tb, tbSlap - 0.02f, tbSlap + 0.06f);
            n.magDrop = slideIn;
            n.magLift = 0.76f * slideIn + 0.24f * slapDown;
            n.magTilt = 0.10f * slideIn + 0.13f * slapDown;
        }

        // Left hand: front grip -> top mag rear -> pouch -> top mag rear -> slap windup & palm slap -> (grip or charging handle)
        if (tb < 0.14f) {
            n.handDrop = ramp(tb, 0.0f, 0.14f);
        } else if (tb < tbDrop) {
            n.handDrop = 1.0f + 0.12f * ramp(tb, 0.18f, tbDrop);
        } else if (tb < tbIns0) {
            n.handDrop = 1.12f + 0.34f * bell(tb, tbDrop, 0.5f * (tbDrop + tbIns0), tbIns0) -
                         0.06f * ramp(tb, 0.5f * (tbDrop + tbIns0), tbIns0);
        } else if (tb < tbIns1) {
            n.handDrop = lerp(1.06f, 1.0f, ramp(tb, tbIns0, tbIns1));
        } else {
            // Transition smoothly from holding mag rear (handDrop) to top slap pose (handAux)!
            n.handDrop = 1.0f - ramp(tb, tbIns1, tbSlap - 0.02f);
        }
        const float slapHandIn = ramp(tb, tbIns1, tbSlap - 0.02f);
        const float slapHandOut = empty ? (1.0f - ramp(c, 0.0f, 0.22f)) : (1.0f - ramp(tb, 0.87f, 0.99f));
        n.handAux = slapHandIn * slapHandOut;
        // Windup palm slightly above top mag before crisp downward slap at tbSlap!
        n.handAuxAlt = bell(tb, tbIns1, tbSlap - 0.03f, tbSlap + 0.02f);

        const float unlatchNudge = dampedBump(tb, 0.15f, 0.12f);
        const float slapBump = dampedBump(tb, tbSlap, 0.18f);

        // Strong left cant (+roll) so top translucent magazine & brass rounds face the camera!
        const float topCant = stance * (empty ? (1.0f - ramp(c, 0.0f, 0.24f)) : 1.0f);
        Vec3 pos = Vec3{-0.044f, 0.024f, 0.028f} * topCant +
                   Vec3{0.0f, 0.005f, 0.0f} * unlatchNudge +
                   Vec3{0.006f, -0.020f, 0.006f} * slapBump;
        float yaw = 0.24f * topCant;
        float pitch = -0.22f * topCant - 0.025f * unlatchNudge + 0.060f * slapBump;
        float roll = 0.54f * topCant - 0.03f * unlatchNudge - 0.11f * slapBump;

        if (empty) {
            // Cycle low left-side charging handle on empty!
            const float toHandle = ramp(c, 0.0f, 0.24f);
            const float fromHandle = 1.0f - ramp(c, 0.60f, 0.96f);
            n.handCharge = toHandle * fromHandle;
            const float pull = ramp(c, 0.24f, 0.48f);
            const float release = ramp(c, 0.49f, 0.58f);
            n.chargingHandle = pull * (1.0f - release);
            n.slide = n.chargingHandle;

            const float rackCant = trapezoid(c, 0.0f, 0.24f, 0.64f, 0.98f);
            const float pullBack = bell(c, 0.24f, 0.48f, 0.58f);
            const float slamBump = dampedBump(c, 0.52f, 0.32f);
            pos = pos + Vec3{-0.034f, 0.024f, 0.022f} * rackCant +
                  Vec3{0.0f, -0.004f, -0.018f} * pullBack +
                  Vec3{0.003f, 0.005f, 0.013f} * slamBump;
            yaw += 0.12f * rackCant;
            pitch += -0.14f * rackCant + 0.040f * pullBack - 0.038f * slamBump;
            roll += -0.26f * rackCant + 0.06f * slamBump;
        }
        n.weaponPos = pos;
        n.weaponYaw = yaw;
        n.weaponPitch = pitch;
        n.weaponRoll = roll;
        break;
    }

    // --- 6. KRISS Vector: fast angled magwell drop/insert, side folding charging handle rack on empty ---
    case WeaponClass::Vector: {
        const float tbIns0 = 0.51f, tbIns1 = 0.74f;
        const float magOut = tb >= tbDrop && tb < tbIns0;
        n.magOut = magOut;
        n.magDrop = magOut ? 1.0f : (tb < tbDrop ? ramp(tb, 0.12f, tbDrop) : (1.0f - ramp(tb, tbIns0, tbIns1)));

        if (tb < 0.12f) n.handDrop = ramp(tb, 0.0f, 0.12f);
        else if (tb < tbDrop) n.handDrop = 1.0f + 0.14f * ramp(tb, 0.12f, tbDrop);
        else if (tb < tbIns0)
            n.handDrop = 1.14f + 0.30f * bell(tb, tbDrop, 0.5f * (tbDrop + tbIns0), tbIns0) -
                         0.06f * ramp(tb, 0.5f * (tbDrop + tbIns0), tbIns0);
        else if (tb < tbIns1) n.handDrop = lerp(1.08f, 1.0f, ramp(tb, tbIns0, tbIns1));
        else n.handDrop = empty ? 1.0f : (1.0f - ramp(tb, 0.77f, 0.97f));

        const float relNudge = dampedBump(tb, 0.12f, 0.10f);
        const float seatBump = dampedBump(tb, tbIns1, 0.16f);

        Vec3 pos = Vec3{-0.044f, 0.032f, 0.025f} * stance +
                   Vec3{0.002f, 0.015f, 0.005f} * seatBump;
        float yaw = 0.22f * stance;
        float pitch = -0.15f * stance + 0.018f * relNudge - 0.052f * seatBump;
        float roll = 0.26f * stance + 0.048f * seatBump;

        if (empty) {
            // Left-side folding charging handle unfolds outward, brisk pull & snap forward!
            const float toHandle = ramp(c, 0.0f, 0.24f);
            const float fromHandle = 1.0f - ramp(c, 0.60f, 0.96f);
            n.handDrop = 1.0f - toHandle;
            n.handCharge = toHandle * fromHandle;
            n.handAux = trapezoid(c, 0.08f, 0.22f, 0.52f, 0.66f); // folding handle unfolds & folds flush!
            const float pull = ramp(c, 0.24f, 0.47f);
            const float release = ramp(c, 0.48f, 0.57f);
            n.chargingHandle = pull * (1.0f - release);
            n.slide = c < 0.48f ? 1.0f : (1.0f - release);

            const float rackCant = trapezoid(c, 0.0f, 0.24f, 0.64f, 0.98f);
            const float pullBack = bell(c, 0.24f, 0.47f, 0.58f);
            const float slamBump = dampedBump(c, 0.51f, 0.32f);
            pos = pos + Vec3{0.012f, 0.004f, -0.004f} * rackCant +
                  Vec3{0.0f, -0.004f, -0.020f} * pullBack +
                  Vec3{0.003f, 0.005f, 0.013f} * slamBump;
            yaw += -0.10f * rackCant;
            pitch += 0.044f * pullBack - 0.040f * slamBump;
            roll += -0.52f * rackCant + 0.07f * slamBump;
        }
        n.weaponPos = pos;
        n.weaponYaw = yaw;
        n.weaponPitch = pitch;
        n.weaponRoll = roll;
        break;
    }

    // --- 8. AA-12: heavy drum/box unlatch, tilt & pull out, firm seat-in bump, charging hook rack on empty ---
    case WeaponClass::Aa12: {
        const float tbIns0 = 0.55f, tbIns1 = 0.79f;
        const float magOut = tb >= tbDrop && tb < tbIns0;
        const float rockOut = ramp(tb, 0.14f, 0.28f);
        const float pullOut = ramp(tb, 0.20f, tbDrop);
        const float pushIn = 1.0f - ramp(tb, tbIns0, tbIns1);
        const float rockIn = 1.0f - ramp(tb, tbIns1 - 0.12f, tbIns1);
        n.magOut = magOut;
        n.magDrop = magOut ? 1.0f : (tb < tbDrop ? pullOut : pushIn);
        n.magTilt = magOut ? -0.20f : (tb < tbDrop ? -0.22f * rockOut : -0.20f * rockIn);

        if (tb < 0.15f) n.handDrop = ramp(tb, 0.0f, 0.15f);
        else if (tb < tbDrop) n.handDrop = 1.0f + 0.16f * ramp(tb, 0.18f, tbDrop);
        else if (tb < tbIns0)
            n.handDrop = 1.16f + 0.34f * bell(tb, tbDrop, 0.5f * (tbDrop + tbIns0), tbIns0) -
                         0.08f * ramp(tb, 0.5f * (tbDrop + tbIns0), tbIns0);
        else if (tb < tbIns1) n.handDrop = lerp(1.08f, 1.0f, ramp(tb, tbIns0, tbIns1));
        else n.handDrop = empty ? 1.0f : (1.0f - ramp(tb, 0.83f, 0.99f));

        const float unlatchNudge = dampedBump(tb, 0.16f, 0.14f);
        const float seatBump = dampedBump(tb, tbIns1, 0.20f);
        const float heave = bell(tb, tbDrop, 0.5f * (tbDrop + tbIns0), tbIns0);

        Vec3 pos = Vec3{-0.056f, 0.042f, 0.028f} * stance +
                   Vec3{0.0f, -0.010f, 0.0f} * heave +
                   Vec3{0.005f, 0.022f, 0.005f} * seatBump;
        float yaw = 0.30f * stance;
        float pitch = -0.22f * stance + 0.030f * unlatchNudge + 0.032f * heave - 0.076f * seatBump;
        float roll = 0.30f * stance - 0.04f * unlatchNudge + 0.080f * seatBump;

        if (empty) {
            // Left hand rises cleanly to rack the brushed stainless charging hook!
            const float toHandle = ramp(c, 0.0f, 0.25f);
            const float fromHandle = 1.0f - ramp(c, 0.60f, 0.96f);
            n.handDrop = 1.0f - toHandle;
            n.handCharge = toHandle * fromHandle;
            const float pull = ramp(c, 0.24f, 0.48f);
            const float release = ramp(c, 0.49f, 0.58f);
            n.chargingHandle = pull * (1.0f - release);
            n.slide = n.chargingHandle;

            const float rackCant = trapezoid(c, 0.0f, 0.25f, 0.64f, 0.98f);
            const float pullBack = bell(c, 0.24f, 0.48f, 0.58f);
            const float slamBump = dampedBump(c, 0.52f, 0.34f);
            pos = pos + Vec3{0.016f, 0.004f, -0.004f} * rackCant +
                  Vec3{0.0f, -0.006f, -0.025f} * pullBack +
                  Vec3{0.004f, 0.007f, 0.017f} * slamBump;
            yaw += -0.16f * rackCant;
            pitch += 0.058f * pullBack - 0.050f * slamBump;
            roll += -0.54f * rackCant + 0.09f * slamBump;
        }
        n.weaponPos = pos;
        n.weaponYaw = yaw;
        n.weaponPitch = pitch;
        n.weaponRoll = roll;
        break;
    }

    // --- 8b. Browning 725: top-lever unlock, wide 46-deg break-action hinge open, bore-aligned shell insert, crisp snap shut ---
    case WeaponClass::Browning725: {
        // Bring the open stainless breech cleanly up & inward toward center-screen so the player watches
        // the wide-open twin chambers, split ejectors, and red 12ga shells sliding straight into the bores!
        const float openEnv = trapezoid(t, 0.08f, 0.22f, 0.76f, 0.90f);
        const float leverTwist = bell(t, 0.04f, 0.12f, 0.24f);
        const float breakSnap = dampedBump(t, 0.20f, 0.16f);
        const float closeSnap = dampedBump(t, 0.88f, 0.18f);
        const float shellBump1 = dampedBump(t, empty ? 0.44f : 0.56f, 0.16f);
        const float shellBump2 = empty ? dampedBump(t, 0.66f, 0.16f) : 0.0f;

        n.breakOpen = openEnv;
        n.handAux = leverTwist;             // drives Browning top tang lever rotation
        n.handAuxAlt = empty ? 1.0f : 0.0f; // 1 = two-shell empty reload, 0 = single-shell tactical reload
        n.shell = (t >= 0.20f && t <= 0.78f) ? std::clamp((t - 0.20f) / 0.58f, 0.0f, 1.0f) : -1.0f;

        n.weaponPos = Vec3{-0.032f, 0.020f, 0.095f} * stance +
                      Vec3{0.0f, -0.012f, -0.008f} * breakSnap +
                      Vec3{0.004f, 0.009f, 0.008f} * (shellBump1 + shellBump2) +
                      Vec3{0.008f, 0.024f, 0.012f} * closeSnap;
        n.weaponYaw = -0.22f * stance + 0.04f * closeSnap;
        n.weaponPitch = 0.02f * stance + 0.075f * breakSnap - 0.032f * (shellBump1 + shellBump2) - 0.095f * closeSnap;
        n.weaponRoll = -0.24f * stance - 0.07f * breakSnap + 0.11f * closeSnap;
        break;
    }

    // --- 9. SKS / Mk 14 EBR (DMR): tactical tilt + rock-out/rock-in mag, exposed bolt/op-rod pull-back on empty ---
    case WeaponClass::Dmr:
    case WeaponClass::Mk14Ebr: {
        const float tbIns0 = 0.53f, tbIns1 = 0.79f;
        const float magOut = tb >= tbDrop && tb < tbIns0;
        const float rockOut = ramp(tb, 0.13f, 0.28f);
        const float pullOut = ramp(tb, 0.22f, tbDrop);
        const float insertUp = 1.0f - ramp(tb, tbIns0, 0.70f);
        const float rockLock = 1.0f - ramp(tb, 0.67f, tbIns1);
        n.magOut = magOut;
        n.magDrop = magOut ? 1.0f : (tb < tbDrop ? pullOut : (insertUp * 0.92f + rockLock * 0.08f));
        n.magTilt = magOut ? -0.42f : (tb < tbDrop ? -0.44f * rockOut : -0.42f * rockLock);

        if (tb < 0.14f) n.handDrop = ramp(tb, 0.0f, 0.14f);
        else if (tb < tbDrop) n.handDrop = 1.0f + 0.14f * ramp(tb, 0.22f, tbDrop);
        else if (tb < tbIns0)
            n.handDrop = 1.14f + 0.34f * bell(tb, tbDrop, 0.5f * (tbDrop + tbIns0), tbIns0) -
                         0.08f * ramp(tb, 0.5f * (tbDrop + tbIns0), tbIns0);
        else if (tb < tbIns1) n.handDrop = lerp(1.06f, 1.0f, ramp(tb, tbIns0, tbIns1));
        else n.handDrop = empty ? 1.0f : (1.0f - ramp(tb, 0.82f, 0.99f));

        const float latchClick = dampedBump(tb, 0.16f, 0.12f);
        const float lockBump = dampedBump(tb, tbIns1, 0.18f);

        Vec3 pos = Vec3{-0.048f, 0.036f, 0.024f} * stance +
                   Vec3{0.003f, 0.017f, -0.005f} * lockBump;
        float yaw = 0.28f * stance;
        float pitch = -0.20f * stance + 0.026f * latchClick - 0.058f * lockBump;
        float roll = 0.28f * stance - 0.04f * latchClick + 0.060f * lockBump;

        if (empty) {
            // Exposed brushed steel SKS bolt locked open until pulled back off bolt-stop & released forward!
            const float toBolt = ramp(c, 0.0f, 0.26f);
            const float fromBolt = 1.0f - ramp(c, 0.58f, 0.96f);
            n.handDrop = 1.0f - toBolt;
            n.handCharge = toBolt * fromBolt;
            const float pull = ramp(c, 0.24f, 0.46f);
            const float release = ramp(c, 0.47f, 0.56f);
            n.chargingHandle = (0.72f + 0.28f * pull) * (1.0f - release);
            n.slide = n.chargingHandle;

            const float rackRoll = trapezoid(c, 0.0f, 0.26f, 0.62f, 0.98f);
            const float pullBack = bell(c, 0.24f, 0.46f, 0.56f);
            const float slamBump = dampedBump(c, 0.50f, 0.34f);
            pos = pos + Vec3{-0.010f, 0.014f, 0.008f} * rackRoll +
                  Vec3{0.0f, -0.005f, -0.020f} * pullBack +
                  Vec3{-0.004f, 0.006f, 0.015f} * slamBump;
            yaw += 0.10f * rackRoll;
            pitch += 0.05f * rackRoll + 0.045f * pullBack - 0.042f * slamBump;
            roll += 0.30f * rackRoll - 0.08f * slamBump;
        }
        n.weaponPos = pos;
        n.weaponYaw = yaw;
        n.weaponPitch = pitch;
        n.weaponRoll = roll;
        break;
    }

    // --- 10. L115A3 (Sniper): deliberate precision box mag swap + 4-stage bolt lift/pull/push/lock on empty ---
    case WeaponClass::Sniper: {
        const float tbIns0 = 0.55f, tbIns1 = 0.78f;
        const float magOut = tb >= tbDrop && tb < tbIns0;
        n.magOut = magOut;
        n.magDrop = magOut ? 1.0f : (tb < tbDrop ? ramp(tb, 0.16f, tbDrop) : (1.0f - ramp(tb, tbIns0, tbIns1)));
        n.magTilt = magOut ? -0.05f : (tb < tbDrop ? -0.06f * ramp(tb, 0.15f, 0.30f)
                                                   : -0.05f * (1.0f - ramp(tb, tbIns0, tbIns1)));

        // Left hand smoothly swaps box mag and ALWAYS returns cleanly to support the AICS forend before bolt cycle!
        if (tb < 0.16f) n.handDrop = ramp(tb, 0.0f, 0.16f);
        else if (tb < tbDrop) n.handDrop = 1.0f + 0.12f * ramp(tb, 0.16f, tbDrop);
        else if (tb < tbIns0)
            n.handDrop = 1.12f + 0.34f * bell(tb, tbDrop, 0.5f * (tbDrop + tbIns0), tbIns0) -
                         0.06f * ramp(tb, 0.5f * (tbDrop + tbIns0), tbIns0);
        else if (tb < tbIns1) n.handDrop = lerp(1.06f, 1.0f, ramp(tb, tbIns0, tbIns1));
        else n.handDrop = 1.0f - ramp(tb, 0.81f, 0.98f);

        const float seatBump = dampedBump(tb, tbIns1, 0.18f);

        Vec3 pos = Vec3{-0.040f, 0.028f, 0.016f} * stance +
                   Vec3{0.002f, 0.015f, 0.004f} * seatBump;
        float yaw = 0.20f * stance;
        float pitch = -0.14f * stance - 0.048f * seatBump;
        float roll = 0.20f * stance + 0.045f * seatBump;

        if (empty) {
            // 4-stage precision bolt cycle by RIGHT hand: grasp -> lift -> pull back -> push forward -> lock down!
            n.handCharge = trapezoid(c, 0.0f, 0.14f, 0.78f, 0.96f);
            n.boltLift = trapezoid(c, 0.11f, 0.25f, 0.64f, 0.77f);
            n.chargingHandle = trapezoid(c, 0.23f, 0.43f, 0.47f, 0.65f);

            const float boltCant = trapezoid(c, 0.0f, 0.16f, 0.78f, 0.98f);
            const float liftKick = dampedBump(c, 0.16f, 0.16f);
            const float pullShift = bell(c, 0.23f, 0.44f, 0.65f);
            const float lockSnap = dampedBump(c, 0.70f, 0.24f);
            pos = pos + Vec3{-0.008f, 0.006f, 0.008f} * boltCant +
                  Vec3{0.0f, -0.003f, -0.018f} * pullShift +
                  Vec3{0.004f, -0.005f, 0.008f} * lockSnap;
            yaw += -0.06f * boltCant;
            pitch += 0.04f * boltCant + 0.032f * pullShift + 0.028f * lockSnap;
            roll += 0.08f * boltCant - 0.055f * liftKick + 0.075f * lockSnap;
        }
        n.weaponPos = pos;
        n.weaponYaw = yaw;
        n.weaponPitch = pitch;
        n.weaponRoll = roll;
        break;
    }

    // --- 10b. Kar98k: Mauser 98 bolt open -> top stripper-clip press into internal 5-round mag -> bolt slam & lock ---
    case WeaponClass::Kar98k: {
        // Right hand lifts & pulls bolt back (0.04..0.28), holds open while left hand feeds stripper clip (0.30..0.72),
        // then right hand slams bolt forward & locks turned-down handle (0.74..0.95).
        n.boltLift = trapezoid(t, 0.07f, 0.16f, 0.80f, 0.90f);
        n.chargingHandle = trapezoid(t, 0.15f, 0.27f, 0.72f, 0.82f);
        n.handCharge = std::max(trapezoid(t, 0.02f, 0.10f, 0.24f, 0.34f),
                                trapezoid(t, 0.68f, 0.76f, 0.88f, 0.96f));
        n.handAux = trapezoid(t, 0.26f, 0.36f, 0.66f, 0.76f);
        n.shell = (t >= 0.30f && t <= 0.70f) ? std::clamp((t - 0.30f) / 0.40f, 0.0f, 1.0f) : -1.0f;

        const float openPull = bell(t, 0.15f, 0.25f, 0.35f);
        const float clipSeat = dampedBump(t, 0.40f, 0.14f);
        const float thumbPress = dampedBump(t, 0.58f, 0.18f);
        const float lockSnap = dampedBump(t, 0.84f, 0.20f);

        n.weaponPos = Vec3{-0.036f, 0.026f, 0.012f} * stance +
                      Vec3{0.0f, -0.004f, -0.016f} * openPull +
                      Vec3{0.003f, -0.008f, 0.003f} * (clipSeat + thumbPress) +
                      Vec3{0.005f, -0.006f, 0.012f} * lockSnap;
        n.weaponYaw = 0.14f * stance - 0.04f * openPull;
        n.weaponPitch = -0.10f * stance + 0.035f * openPull + 0.028f * thumbPress + 0.032f * lockSnap;
        n.weaponRoll = -0.24f * stance + 0.05f * openPull + 0.085f * lockSnap;
        break;
    }

    // --- 10c. Barrett M82A1 (.50 BMG): heavy steel box mag swap + authoritative right-side charging handle rack on empty ---
    case WeaponClass::BarrettM82: {
        const float tbIns0 = 0.56f, tbIns1 = 0.80f;
        const float magOut = tb >= tbDrop && tb < tbIns0;
        n.magOut = magOut;
        n.magDrop = magOut ? 1.0f : (tb < tbDrop ? ramp(tb, 0.16f, tbDrop) : (1.0f - ramp(tb, tbIns0, tbIns1)));
        n.magTilt = magOut ? -0.10f : (tb < tbDrop ? -0.12f * ramp(tb, 0.14f, 0.30f)
                                                   : -0.10f * (1.0f - ramp(tb, tbIns0, tbIns1)));

        if (tb < 0.16f) n.handDrop = ramp(tb, 0.0f, 0.16f);
        else if (tb < tbDrop) n.handDrop = 1.0f + 0.16f * ramp(tb, 0.16f, tbDrop);
        else if (tb < tbIns0)
            n.handDrop = 1.16f + 0.34f * bell(tb, tbDrop, 0.5f * (tbDrop + tbIns0), tbIns0) -
                         0.08f * ramp(tb, 0.5f * (tbDrop + tbIns0), tbIns0);
        else if (tb < tbIns1) n.handDrop = lerp(1.08f, 1.0f, ramp(tb, tbIns0, tbIns1));
        else n.handDrop = 1.0f - ramp(tb, 0.83f, 0.99f);

        const float seatBump = dampedBump(tb, tbIns1, 0.20f);
        Vec3 pos = Vec3{-0.044f, 0.032f, 0.018f} * stance +
                   Vec3{0.003f, 0.018f, 0.004f} * seatBump;
        float yaw = 0.22f * stance;
        float pitch = -0.16f * stance - 0.056f * seatBump;
        float roll = 0.22f * stance + 0.055f * seatBump;

        if (empty) {
            n.handCharge = trapezoid(c, 0.04f, 0.22f, 0.64f, 0.92f);
            const float pull = ramp(c, 0.20f, 0.50f);
            const float release = ramp(c, 0.52f, 0.62f);
            n.chargingHandle = pull * (1.0f - release);
            n.slide = n.chargingHandle;
            const float rackCant = trapezoid(c, 0.0f, 0.24f, 0.66f, 0.98f);
            const float slamBump = dampedBump(c, 0.58f, 0.32f);
            pos = pos + Vec3{-0.010f, 0.010f, 0.006f} * rackCant +
                  Vec3{0.004f, 0.008f, 0.014f} * slamBump;
            pitch += 0.05f * rackCant - 0.045f * slamBump;
            roll += 0.24f * rackCant - 0.07f * slamBump;
        }
        n.weaponPos = pos;
        n.weaponYaw = yaw;
        n.weaponPitch = pitch;
        n.weaponRoll = roll;
        break;
    }

    // --- 11. M249 / PKP Pecheneg / MG4 (LMGs): lift top cover -> swap belt box -> seat brass belt -> slam cover -> charge ---
    case WeaponClass::Lmg:
    case WeaponClass::PkpPecheneg:
    case WeaponClass::Mg4: {
        // Phase timing across tb (0..1, ~4.4s):
        //   0.00..0.22: left hand latches & lifts feed tray top cover open (0 -> 1)
        //   0.22..tbDrop: lift spent belt off tray & unlatch/pull heavy belt box down
        //   tbDrop..0.50: fetch fresh belt box (magOut = true)
        //   0.50..0.66: insert & lock fresh belt box onto bottom hanger (beltFeed stays 1.0)
        //   0.66..0.79: drape & seat brass ammo belt cleanly across exposed feed tray (beltFeed 1 -> 0)
        //   0.79..0.92: left hand lifts onto cover & slams top cover shut with heavy bump (topCover 1 -> 0)
        //   0.92..1.00: left hand returns cleanly to forend
        const float tbIns0 = 0.50f, tbIns1 = 0.66f;
        const float magOut = tb >= tbDrop && tb < tbIns0;
        n.magOut = magOut;

        // Hinged feed-tray top cover (+ optic) stays smoothly open from tb 0.21 to 0.84, slams shut 0.84..0.91!
        n.topCover = trapezoid(tb, 0.09f, 0.21f, 0.84f, 0.91f);

        // Ammo belt unseats as old box comes out, stays off tray until box is locked, then drapes onto tray 0.68..0.78!
        n.beltFeed = trapezoid(tb, 0.22f, 0.30f, 0.68f, 0.78f);

        // Belt box drop & slight tilt
        if (tb < 0.26f) {
            n.magDrop = 0.0f;
            n.magTilt = 0.0f;
        } else if (tb < tbDrop) {
            const float u = ramp(tb, 0.26f, tbDrop);
            n.magDrop = u;
            n.magTilt = -0.14f * ramp(tb, 0.26f, 0.34f);
        } else if (magOut) {
            n.magDrop = 1.0f;
            n.magTilt = -0.13f;
        } else if (tb < tbIns1) {
            const float u = 1.0f - ramp(tb, tbIns0, tbIns1);
            n.magDrop = u;
            n.magTilt = -0.12f * (1.0f - ramp(tb, tbIns0 + 0.04f, tbIns1));
        } else {
            n.magDrop = 0.0f;
            n.magTilt = 0.0f;
        }

        // Left hand seamlessly visits: forend -> top cover open (handAux) -> belt box (handDrop) ->
        // pouch -> belt box seat -> feed tray belt (handAuxAlt) -> top cover slam (handAux) -> forend!
        const float coverOpenHand = trapezoid(tb, 0.0f, 0.09f, 0.20f, 0.27f);
        const float coverCloseHand = trapezoid(tb, 0.78f, 0.84f, 0.91f, 0.99f);
        n.handAux = std::max(coverOpenHand, coverCloseHand);
        n.handAuxAlt = trapezoid(tb, 0.65f, 0.71f, 0.77f, 0.82f); // guiding brass belt onto feed tray

        if (tb < 0.21f) {
            n.handDrop = 0.0f;
        } else if (tb < 0.28f) {
            n.handDrop = ramp(tb, 0.21f, 0.28f);
        } else if (tb < tbDrop) {
            n.handDrop = 1.0f + 0.14f * ramp(tb, 0.28f, tbDrop);
        } else if (tb < tbIns0) {
            n.handDrop = 1.14f + 0.34f * bell(tb, tbDrop, 0.5f * (tbDrop + tbIns0), tbIns0) -
                         0.06f * ramp(tb, 0.5f * (tbDrop + tbIns0), tbIns0);
        } else if (tb < tbIns1) {
            n.handDrop = lerp(1.08f, 1.0f, ramp(tb, tbIns0, tbIns1));
        } else {
            n.handDrop = 1.0f - ramp(tb, tbIns1, 0.71f);
        }

        const float coverOpenBump = dampedBump(tb, 0.19f, 0.10f);
        const float boxLockBump = dampedBump(tb, tbIns1, 0.12f);
        const float beltSeatNudge = dampedBump(tb, 0.77f, 0.10f);
        const float coverSlamBump = dampedBump(tb, 0.90f, 0.14f);
        const float boxShift = trapezoid(tb, 0.24f, 0.32f, 0.62f, 0.72f);

        Vec3 pos = Vec3{-0.044f, 0.022f, 0.026f} * stance +
                   Vec3{-0.008f, 0.010f, 0.0f} * boxShift +
                   Vec3{0.0f, 0.008f, 0.0f} * coverOpenBump +
                   Vec3{0.004f, 0.015f, 0.003f} * boxLockBump +
                   Vec3{0.002f, -0.005f, 0.0f} * beltSeatNudge +
                   Vec3{0.008f, -0.024f, 0.008f} * coverSlamBump;
        float yaw = 0.24f * stance;
        float pitch = -0.14f * stance - 0.03f * coverOpenBump - 0.044f * boxLockBump +
                      0.022f * beltSeatNudge + 0.078f * coverSlamBump;
        float roll = 0.34f * stance + 0.08f * boxShift - 0.035f * coverOpenBump +
                     0.045f * boxLockBump - 0.11f * coverSlamBump;

        if (empty) {
            // Right hand leaves grip to rack the heavy right-side M249 charging handle!
            n.handCharge = trapezoid(c, 0.0f, 0.24f, 0.60f, 0.96f);
            const float pull = ramp(c, 0.24f, 0.48f);
            const float release = ramp(c, 0.49f, 0.58f);
            n.chargingHandle = pull * (1.0f - release);
            n.slide = n.chargingHandle;

            const float rackCant = trapezoid(c, 0.0f, 0.24f, 0.64f, 0.98f);
            const float pullBack = bell(c, 0.24f, 0.48f, 0.58f);
            const float slamBump = dampedBump(c, 0.52f, 0.34f);
            pos = pos + Vec3{-0.012f, 0.008f, 0.004f} * rackCant +
                  Vec3{0.0f, -0.006f, -0.024f} * pullBack +
                  Vec3{-0.004f, 0.007f, 0.016f} * slamBump;
            yaw += 0.06f * rackCant;
            pitch += 0.055f * pullBack - 0.048f * slamBump;
            roll += 0.14f * rackCant - 0.08f * slamBump;
        }
        n.weaponPos = pos;
        n.weaponYaw = yaw;
        n.weaponPitch = pitch;
        n.weaponRoll = roll;
        break;
    }

    default:
        n.customTransform = false;
        break;
    }
}

// Value along a list of {time, value} keys; eases in and out of every key.
float alongKeys(float t, std::initializer_list<std::pair<float, float>> keys) {
    float t0 = 0.0f, value = 0.0f;
    bool first = true;
    for (const auto& [t1, v1] : keys) {
        if (first) value = v1;
        else if (t > t0) value = lerp(value, v1, ramp(t, t0, t1));
        t0 = t1;
        first = false;
    }
    return value;
}

// Left hand from the loaded chamber down to the pouch. Pulling back to REVOLVER_HAND_ALIGN is only about a
// fifth of the way, so it gets a fifth of the motion (even speed instead of a jump).
float revolverHandToPouch(float t, float t0, float t1) {
    const float u = smoothstep((t - t0) / (t1 - t0));
    return u < 0.2f ? REVOLVER_HAND_SEATED - u / 0.2f : REVOLVER_HAND_ALIGN - (u - 0.2f) / 0.8f;
}

// Revolver: cylinder swings out, empties drop off the ejector star, rounds go in one by one (the cylinder
// indexes to the next empty chamber in between) or all at once from the speedloader, then it snaps shut.
// The cylinder stays open between single rounds; roundTime = duration of one round without perks.
void revolverReloadMotion(const WeaponState& w, bool single, bool openBolt, float roundTime, ReloadPose& n) {
    n.customTransform = true;
    const float t = std::clamp(w.reloadRatio, 0.0f, 1.0f);
    const float entry = ramp(w.reloadTime, 0.0f, 0.10f); // only matters right after the reload starts
    float flick = 0.0f;  // muzzle up, cases fall out
    float load = 1.0f;   // muzzle down, chambers face the shooter
    float stance = entry;
    float seatBump = 0.0f, pushBump = 0.0f, closeBump = 0.0f;
    n.shell = -1.0f;

    if (!single) {
        n.breakOpen = ramp(t, 0.03f, 0.11f) * (1.0f - ramp(t, 0.84f, 0.90f));
        n.ejector = ramp(t, 0.17f, REVOLVER_EJECT) * (1.0f - ramp(t, 0.27f, 0.35f));
        n.handAux = alongKeys(t, {{0.02f, REVOLVER_HAND_GRIP}, {0.13f, REVOLVER_HAND_EJECTOR}, {0.26f, REVOLVER_HAND_EJECTOR},
                                  {0.39f, REVOLVER_HAND_POUCH}, {0.43f, REVOLVER_HAND_POUCH}, {0.57f, REVOLVER_HAND_ALIGN},
                                  {0.61f, REVOLVER_HAND_ALIGN}, {0.69f, REVOLVER_HAND_SEATED}, {0.73f, REVOLVER_HAND_SEATED},
                                  {0.82f, REVOLVER_HAND_CLOSE}, {0.90f, REVOLVER_HAND_CLOSE}, {0.99f, REVOLVER_HAND_BACK}});
        const bool inserted = t >= 0.69f;
        n.drumRounds = t < REVOLVER_EJECT || inserted ? -1 : 0;
        if (t >= 0.41f && !inserted) n.shell = 0.0f;
        flick = trapezoid(t, 0.08f, 0.17f, 0.26f, 0.38f);
        load = trapezoid(t, 0.32f, 0.50f, 0.72f, 0.84f);
        stance *= ramp(t, 0.0f, 0.10f) * (1.0f - ramp(t, 0.88f, 1.0f));
        pushBump = dampedBump(t, 0.21f, 0.10f);
        seatBump = dampedBump(t, 0.665f, 0.10f);
        closeBump = dampedBump(t, 0.885f, 0.10f);
    } else {
        const bool last = w.ammo + 1 >= w.magazine + (openBolt ? 0 : 1) || w.reserve == 1;
        const bool first = w.reloadTime <= t * roundTime + 0.01f;
        const int held = std::clamp(6 - (w.magazine - w.ammo), 0, 5);
        const float seat = last ? 0.54f : 0.87f;
        n.breakOpen = first ? ramp(t, 0.02f, 0.16f) : entry;
        n.drumRounds = first && t < REVOLVER_EJECT ? -1 : held;
        if (first) {
            n.ejector = ramp(t, 0.15f, REVOLVER_EJECT) * (1.0f - ramp(t, 0.27f, 0.40f));
            pushBump = dampedBump(t, 0.21f, 0.20f);
            stance *= ramp(t, 0.0f, 0.15f);
        } else {
            n.drumTurn = 1.0f - (last ? ramp(t, 0.04f, 0.24f) : ramp(t, 0.08f, 0.34f));
        }
        if (last) {
            // One missing round leaves no time for the ejector rod: the hand goes straight to the pouch.
            n.handAuxAlt = first ? 1.0f : 0.0f;
            n.handAux = first ? alongKeys(t, {{0.02f, REVOLVER_HAND_GRIP}, {0.24f, REVOLVER_HAND_POUCH}, {0.41f, REVOLVER_HAND_ALIGN}})
                              : (t < 0.23f ? revolverHandToPouch(t, 0.0f, 0.23f)
                                          : alongKeys(t, {{0.23f, REVOLVER_HAND_POUCH}, {0.42f, REVOLVER_HAND_ALIGN}}));
            if (t > 0.42f) {
                n.handAux = alongKeys(t, {{0.42f, REVOLVER_HAND_ALIGN}, {seat, REVOLVER_HAND_SEATED}, {0.57f, REVOLVER_HAND_SEATED},
                                          {0.70f, REVOLVER_HAND_CLOSE}, {0.82f, REVOLVER_HAND_CLOSE}, {0.99f, REVOLVER_HAND_BACK}});
            }
            flick = first ? trapezoid(t, 0.05f, 0.17f, 0.24f, 0.40f) : 0.0f;
            load = (first ? ramp(t, 0.24f, 0.42f) : 1.0f) * (1.0f - ramp(t, 0.58f, 0.76f));
            n.breakOpen *= 1.0f - ramp(t, 0.71f, 0.82f);
            stance *= 1.0f - ramp(t, 0.80f, 1.0f);
            seatBump = dampedBump(t, 0.51f, 0.18f);
            closeBump = dampedBump(t, 0.79f, 0.20f);
        } else {
            n.handAux = first ? alongKeys(t, {{0.02f, REVOLVER_HAND_GRIP}, {0.16f, REVOLVER_HAND_EJECTOR}, {0.27f, REVOLVER_HAND_EJECTOR},
                                              {0.48f, REVOLVER_HAND_POUCH}, {0.69f, REVOLVER_HAND_ALIGN}, {0.72f, REVOLVER_HAND_ALIGN},
                                              {seat, REVOLVER_HAND_SEATED}})
                              : t < 0.34f ? revolverHandToPouch(t, 0.0f, 0.34f)
                              : alongKeys(t, {{0.34f, REVOLVER_HAND_POUCH}, {0.64f, REVOLVER_HAND_ALIGN},
                                              {0.67f, REVOLVER_HAND_ALIGN}, {seat, REVOLVER_HAND_SEATED}});
            flick = first ? trapezoid(t, 0.07f, 0.18f, 0.27f, 0.46f) : 0.0f;
            load = first ? ramp(t, 0.30f, 0.56f) : 1.0f;
            seatBump = dampedBump(t, 0.84f, 0.16f);
        }
        const float pick = last ? (first ? 0.24f : 0.23f) : (first ? 0.48f : 0.34f);
        if (t >= pick) n.shell = t < seat ? 0.0f : 1.0f; // 0 = between the fingers, 1 = in the chamber
    }

    n.weaponPos = Vec3{-0.052f, 0.030f, -0.080f} * stance + Vec3{0.010f, 0.030f, -0.020f} * flick +
                  Vec3{-0.006f, 0.010f, 0.010f} * load + Vec3{0.002f, 0.004f, -0.006f} * pushBump +
                  Vec3{0.0f, -0.002f, 0.005f} * seatBump + Vec3{0.008f, 0.002f, 0.0f} * closeBump;
    n.weaponYaw = -0.30f * stance - 0.10f * flick + 0.05f * closeBump;
    n.weaponPitch = -0.06f * stance - 0.48f * flick + 0.26f * load + 0.030f * seatBump - 0.035f * pushBump;
    n.weaponRoll = -0.10f * stance + 0.16f * flick - 0.16f * load - 0.12f * closeBump;
}

constexpr Vec3 HIP_LONG_GUN{0.130f, -0.125f, 0.50f}; // resting place of a long gun in camera space

// RPG-7: the left hand pulls the rocket bag to the front, draws a rocket out of it, swings it in front of the
// muzzle, slides it in and turns it until it locks; the bag goes back out of view meanwhile.
void rpgReloadMotion(const WeaponState& w, ReloadPose& n) {
    n.customTransform = true;
    const float t = std::clamp(w.reloadRatio, 0.0f, 1.0f);
    const float stance = ramp(t, 0.0f, 0.15f) * (1.0f - ramp(t, 0.83f, 1.0f));
    n.magOut = t < 0.06f;
    n.rocketBag = ramp(t, 0.06f, 0.18f) * (1.0f - ramp(t, 0.31f, 0.43f));
    n.bagRockets = w.reserve < 0 ? 2 : std::clamp(w.reserve - 1, 0, 2);
    // Just short of SEATED the rocket rests on its index pin until it is turned.
    const float onPin = RPG_HAND_SEATED - 0.04f;
    n.handAux = alongKeys(t, {{0.02f, RPG_HAND_GRIP}, {0.13f, RPG_HAND_BAG}, {0.18f, RPG_HAND_BAG}, {0.235f, RPG_HAND_GRAB},
                              {0.25f, RPG_HAND_GRAB}, {0.49f, RPG_HAND_ALIGN}, {0.52f, RPG_HAND_ALIGN}, {0.67f, onPin},
                              {0.755f, onPin}, {0.785f, RPG_HAND_SEATED}, {0.81f, RPG_HAND_SEATED}, {0.94f, RPG_HAND_BACK}});
    n.magTilt = -0.70f * (1.0f - ramp(t, 0.68f, 0.755f));

    const float pull = bell(t, 0.24f, 0.31f, 0.44f);
    const float slideIn = bell(t, 0.54f, 0.63f, 0.72f);
    const float pinBump = dampedBump(t, 0.655f, 0.09f);
    const float turn = bell(t, 0.67f, 0.72f, 0.78f);
    const float lockBump = dampedBump(t, 0.775f, 0.09f);
    n.weaponPos = (RPG_LOAD_POS - HIP_LONG_GUN) * stance + Vec3{0.008f, -0.012f, 0.0f} * pull +
                  Vec3{0.006f, 0.0f, -0.008f} * slideIn + Vec3{0.008f, -0.003f, -0.012f} * pinBump +
                  Vec3{0.006f, 0.003f, -0.009f} * lockBump;
    n.weaponYaw = RPG_LOAD_YAW * stance + 0.020f * pull + 0.015f * pinBump;
    n.weaponPitch = RPG_LOAD_PITCH * stance + 0.030f * pull - 0.025f * pinBump - 0.020f * lockBump;
    n.weaponRoll = RPG_LOAD_ROLL * stance + 0.050f * turn - 0.030f * lockBump;
}

ReloadPose reloadMotion(const WeaponState& w, WeaponClass weaponClass, bool shells, bool pistol, bool openBolt = false,
                        float roundTime = 0.0f) {
    ReloadPose n;
    if (!w.reloading) return n;
    if (actsLike(weaponClass, WeaponClass::Revolver) && !w.underbarrelActive) {
        revolverReloadMotion(w, shells, openBolt, roundTime, n);
        return n;
    }
    if (actsLike(weaponClass, WeaponClass::Rpg) && !w.underbarrelActive) {
        rpgReloadMotion(w, n);
        return n;
    }
    if (!w.underbarrelActive && isPrimaryReloadWeapon(weaponClass)) {
        primaryReloadMotion(w, weaponClass, shells, openBolt, n);
        return n;
    }
    const float t = std::clamp(w.reloadRatio, 0.0f, 1.0f);
    // Chambering (M5a): the end fraction belongs to chambering; before that the usual sequence runs (tb 0..1).
    const float a = w.underbarrelActive ? 0.0f : std::clamp(w.chamberRatio, 0.0f, 0.9f);
    const float tb = a > 0.0f ? std::min(t / (1.0f - a), 1.0f) : t;
    const float c = a > 0.0f ? std::clamp((t - (1.0f - a)) / a, 0.0f, 1.0f) : 0.0f;
    // The weapon only returns to base stance after chambering.
    const float outFrom = a > 0.0f ? 1.0f - 0.30f * a : 0.85f, outLen = 1.0f - outFrom;
    const float out = 1.0f - smoothstep((t - outFrom) / outLen);
    if (shells && !w.underbarrelActive) {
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

HandTransform weaponHandTransform(const GameState& s, bool pistol, const ReloadPose& reload, float sightHeight,
                                  bool sniper = false, float fireModeToggleAge = -1.0f) {
    const PlayerState& p = s.player;
    const ViewState& v = s.view;
    const WeaponState& w = s.weapon;
    const float aim = smoothstep(p.adsRatio);
    const float sprint = smoothstep(p.sprintRatio);
    const float tilt = reload.tilt;
    const float shotgunLoad = reload.shotgunLoad;

    const Vec3 hip = pistol ? Vec3{0.120f, -0.100f, 0.55f}
                     : sniper ? Vec3{0.135f, -0.140f, 0.58f}
                              : HIP_LONG_GUN;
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

    if (reload.customTransform) {
        pos = pos + reload.weaponPos;
        yaw += reload.weaponYaw;
        pitch += reload.weaponPitch;
        roll += reload.weaponRoll;
    } else {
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
        } else {
            pos = pos + Vec3{-0.060f, 0.050f, 0.045f} * tilt;
            yaw += 0.34f * tilt;
            pitch -= 0.18f * tilt;
            roll += 0.30f * tilt;
        }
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

    // Fire-mode toggle (V key): crisp inward cant/twist + mechanical detent click impulse
    // synchronized with SoundId::ToggleMode (~0..45 ms); gently damped in ADS so sight alignment holds.
    constexpr float FIRE_MODE_TOGGLE_DURATION = 0.26f;
    if (fireModeToggleAge >= 0.0f && fireModeToggleAge < FIRE_MODE_TOGGLE_DURATION && !w.reloading &&
        p.inspect <= 0.0f && p.inspectReturn <= 0.0f && busy < 0.99f) {
        const float age = fireModeToggleAge;
        const float active = 1.0f - busy;
        // Brisk C2 inward twist/cant (0..65 ms rise, short hold, smooth settle 115..260 ms).
        const float cant = ramp(age, 0.0f, 0.065f) * (1.0f - ramp(age, 0.115f, FIRE_MODE_TOGGLE_DURATION)) *
                           lerp(1.0f, 0.65f, sprint) * active;
        // Tactile mechanical click impulse peaking inside the 45 ms ToggleMode click sound.
        const float click = dampedBump(age, 0.008f, 0.115f) * active;
        const float alignDamp = lerp(1.0f, 0.16f, aim);
        const float rollDamp = lerp(1.0f, 0.34f, aim);
        const float zDamp = lerp(1.0f, 0.35f, aim);
        const float scale = pistol ? 1.12f : 1.0f;

        pos.x += (-0.015f * cant + 0.0028f * click) * alignDamp * scale;
        pos.y += (0.009f * cant - 0.0032f * click) * alignDamp * scale;
        pos.z += (-0.008f * cant - 0.0040f * click) * zDamp;
        yaw += (-0.048f * cant + 0.014f * click) * alignDamp * scale;
        pitch += (-0.045f * cant + 0.024f * click) * alignDamp * scale;
        roll += (0.175f * cant - 0.056f * click) * rollDamp * scale;
    }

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

// --- Akimbo 1st-person viewmodel: symmetrical left & right poses, arms, reload & inspect ---

struct AkimboMetrics {
    Vec3 hipRight;
    float baseYawRight = -0.055f;
    float baseRollRight = -0.055f;
    float basePitch = 0.0f;
    Vec3 gripCenter;
    float gripAngle = 0.28f;
    Vec3 gloveSize;
    Vec3 knucklePos;
    Vec3 knuckleSize;
    Vec3 thumbPos;
    Vec3 thumbSize;
    float thumbYaw = 0.22f;
    Vec3 forearmCenter;
    float forearmYaw = -0.32f;
    float forearmPitch = -0.45f;
    float forearmLen = 0.34f;
    float forearmThick = 0.058f;
};

AkimboMetrics akimboMetrics(WeaponClass wc) {
    AkimboMetrics m;
    switch (weaponArchetype(wc)) {
    case WeaponClass::Pistol:
        m.hipRight = {0.175f, -0.106f, 0.54f};
        m.baseYawRight = -0.055f;
        m.baseRollRight = -0.055f;
        m.gripCenter = {0.004f, -0.051f, -0.015f};
        m.gripAngle = 0.34f;
        m.gloveSize = {0.046f, 0.066f, 0.060f};
        m.knucklePos = {0.026f, -0.049f, -0.005f};
        m.knuckleSize = {0.007f, 0.048f, 0.022f};
        m.thumbPos = {-0.015f, -0.021f, -0.034f};
        m.thumbSize = {0.014f, 0.015f, 0.034f};
        m.thumbYaw = 0.22f;
        m.forearmCenter = {0.058f, -0.135f, -0.195f};
        m.forearmYaw = -0.32f;
        m.forearmPitch = -0.45f;
        m.forearmLen = 0.34f;
        m.forearmThick = 0.058f;
        return m;
    case WeaponClass::Deagle:
        m.hipRight = {0.185f, -0.112f, 0.56f};
        m.baseYawRight = -0.055f;
        m.baseRollRight = -0.055f;
        m.gripCenter = {0.004f, -0.060f, -0.0215f};
        m.gripAngle = 0.21f;
        m.gloveSize = {0.050f, 0.070f, 0.066f};
        m.knucklePos = {0.028f, -0.058f, -0.011f};
        m.knuckleSize = {0.007f, 0.050f, 0.024f};
        m.thumbPos = {-0.016f, -0.028f, -0.032f};
        m.thumbSize = {0.015f, 0.016f, 0.036f};
        m.thumbYaw = 0.22f;
        m.forearmCenter = {0.062f, -0.145f, -0.195f};
        m.forearmYaw = -0.32f;
        m.forearmPitch = -0.45f;
        m.forearmLen = 0.34f;
        m.forearmThick = 0.058f;
        return m;
    case WeaponClass::Revolver:
        m.hipRight = {0.180f, -0.110f, 0.56f};
        m.baseYawRight = -0.055f;
        m.baseRollRight = -0.055f;
        m.gripCenter = {0.004f, -0.056f, -0.032f};
        m.gripAngle = 0.32f;
        m.gloveSize = {0.045f, 0.068f, 0.052f};
        m.knucklePos = {0.025f, -0.054f, -0.024f};
        m.knuckleSize = {0.007f, 0.048f, 0.022f};
        m.thumbPos = {-0.015f, -0.026f, -0.038f};
        m.thumbSize = {0.014f, 0.015f, 0.034f};
        m.thumbYaw = 0.22f;
        m.forearmCenter = {0.060f, -0.140f, -0.195f};
        m.forearmYaw = -0.32f;
        m.forearmPitch = -0.45f;
        m.forearmLen = 0.34f;
        m.forearmThick = 0.058f;
        return m;
    case WeaponClass::Smg:
        m.hipRight = {0.195f, -0.132f, 0.49f};
        m.baseYawRight = -0.065f;
        m.baseRollRight = -0.075f;
        m.gripCenter = {0.004f, -0.086f, -0.073f};
        m.gripAngle = 0.28f;
        m.gloveSize = {0.052f, 0.072f, 0.056f};
        m.knucklePos = {0.029f, -0.084f, -0.063f};
        m.knuckleSize = {0.008f, 0.052f, 0.026f};
        m.thumbPos = {-0.018f, -0.052f, -0.083f};
        m.thumbSize = {0.018f, 0.018f, 0.042f};
        m.thumbYaw = 0.25f;
        m.forearmCenter = {0.050f, -0.158f, -0.210f};
        m.forearmYaw = -0.30f;
        m.forearmPitch = -0.45f;
        m.forearmLen = 0.36f;
        m.forearmThick = 0.062f;
        return m;
    case WeaponClass::P90:
        m.hipRight = {0.190f, -0.128f, 0.48f};
        m.baseYawRight = -0.065f;
        m.baseRollRight = -0.070f;
        m.gripCenter = {0.004f, -0.044f, 0.052f};
        m.gripAngle = 0.28f;
        m.gloveSize = {0.052f, 0.072f, 0.056f};
        m.knucklePos = {0.029f, -0.042f, 0.062f};
        m.knuckleSize = {0.008f, 0.052f, 0.026f};
        m.thumbPos = {-0.018f, -0.010f, 0.042f};
        m.thumbSize = {0.018f, 0.018f, 0.042f};
        m.thumbYaw = 0.25f;
        m.forearmCenter = {0.050f, -0.116f, -0.085f};
        m.forearmYaw = -0.30f;
        m.forearmPitch = -0.45f;
        m.forearmLen = 0.36f;
        m.forearmThick = 0.062f;
        return m;
    case WeaponClass::Vector:
    default:
        m.hipRight = {0.195f, -0.134f, 0.50f};
        m.baseYawRight = -0.065f;
        m.baseRollRight = -0.075f;
        m.gripCenter = {0.004f, -0.028f, -0.070f};
        m.gripAngle = 0.28f;
        m.gloveSize = {0.052f, 0.072f, 0.056f};
        m.knucklePos = {0.029f, -0.026f, -0.060f};
        m.knuckleSize = {0.008f, 0.052f, 0.026f};
        m.thumbPos = {-0.018f, 0.006f, -0.080f};
        m.thumbSize = {0.018f, 0.018f, 0.042f};
        m.thumbYaw = 0.25f;
        m.forearmCenter = {0.050f, -0.100f, -0.207f};
        m.forearmYaw = -0.30f;
        m.forearmPitch = -0.45f;
        m.forearmLen = 0.36f;
        m.forearmThick = 0.062f;
        return m;
    }
}

ReloadPose akimboReloadMotion(const WeaponState& w, WeaponClass wc, bool leftHand) {
    ReloadPose n;
    if (!w.reloading) return n;
    n.customTransform = true;
    const float t = std::clamp(w.reloadRatio, 0.0f, 1.0f);
    const std::uint8_t mask = w.akimboReloadMask != 0u ? w.akimboReloadMask : 3u;
    const bool reloadingThisHand = (mask & (leftHand ? 2u : 1u)) != 0u;
    const float side = leftHand ? -1.0f : 1.0f;

    if (!reloadingThisHand) {
        // Non-reloading hand stays at a subtle sympathetic low-ready while the other reloads.
        const float stance = ramp(t, 0.0f, 0.16f) * (1.0f - ramp(t, 0.80f, 1.0f));
        n.weaponPos = Vec3{side * 0.012f, -0.055f, -0.020f} * stance;
        n.weaponYaw = -side * 0.14f * stance;
        n.weaponPitch = 0.24f * stance;
        n.weaponRoll = side * 0.12f * stance;
        return n;
    }

    if (actsLike(wc, WeaponClass::Revolver)) {
        // Akimbo Colt Pythons: both cylinders swing out cleanly, flick eject, dip for speedloaders, snap shut!
        const float stance = ramp(t, 0.0f, 0.14f) * (1.0f - ramp(t, 0.84f, 1.0f));
        const float swingOut = ramp(t, 0.06f, 0.18f);
        const float swingIn = 1.0f - ramp(t, 0.72f, 0.84f);
        n.breakOpen = swingOut * swingIn;
        n.ejector = ramp(t, 0.17f, REVOLVER_EJECT) * (1.0f - ramp(t, 0.28f, 0.36f));
        n.drumRounds = t >= REVOLVER_EJECT && t < 0.60f ? 0 : -1;

        const float ejectFlick = bell(t, 0.16f, 0.26f, 0.38f);
        const float loadDip = trapezoid(t, 0.32f, 0.44f, 0.66f, 0.78f);
        const float seatBump = dampedBump(t, 0.62f, 0.16f);
        const float closeBump = dampedBump(t, 0.78f, 0.16f);

        n.weaponPos = Vec3{-side * 0.036f, -0.025f, -0.022f} * stance +
                      Vec3{0.0f, 0.032f, -0.015f} * ejectFlick +
                      Vec3{-side * 0.015f, -0.145f, -0.035f} * loadDip +
                      Vec3{0.0f, 0.016f, 0.005f} * seatBump +
                      Vec3{side * 0.018f, 0.008f, 0.0f} * closeBump;
        n.weaponYaw = -side * 0.32f * stance - side * 0.12f * loadDip;
        n.weaponPitch = -0.18f * stance - 0.35f * ejectFlick + 0.48f * loadDip - 0.05f * seatBump;
        n.weaponRoll = side * 0.58f * stance + side * 0.22f * loadDip - side * 0.18f * closeBump;
        return n;
    }

    const bool pistol = isPistol(wc);
    const float a = std::clamp(w.chamberRatio, 0.0f, 0.9f);
    const bool empty = a > 0.0f;
    const float tb = empty ? std::min(t / (1.0f - a), 1.0f) : t;
    const float c = empty ? std::clamp((t - (1.0f - a)) / a, 0.0f, 1.0f) : 0.0f;

    const float dropT = pistol ? MAG_DROP_PISTOL : MAG_DROP_LONG_GUN;
    const float tbDrop = empty ? std::min(dropT / (1.0f - a), 0.48f) : dropT;
    const float tbIns0 = pistol ? 0.50f : 0.54f;
    const float tbIns1 = pistol ? 0.76f : 0.80f;
    const bool magOut = tb >= tbDrop && tb < tbIns0;

    n.magOut = magOut;
    n.magDrop = magOut ? 1.0f : (tb < tbDrop ? ramp(tb, 0.08f, tbDrop) : (1.0f - ramp(tb, tbIns0, tbIns1)));
    if (actsLike(wc, WeaponClass::P90)) {
        n.magLift = n.magDrop;
        n.magTilt = 0.22f * n.magDrop;
    } else if (actsLike(wc, WeaponClass::Smg)) {
        n.magTilt = -0.14f * n.magDrop;
    }

    float boltBump = 0.0f;
    if (empty) {
        n.slide = c < 0.45f ? 1.0f : (1.0f - ramp(c, 0.45f, 0.58f));
        boltBump = dampedBump(c, 0.48f, 0.26f);
    }

    const float stanceOut = empty ? (1.0f - 0.34f * a) : 0.84f;
    const float stance = ramp(t, 0.0f, 0.13f) * (1.0f - ramp(t, stanceOut, 1.0f));
    const float beltDip = trapezoid(tb, std::max(0.05f, tbDrop - 0.04f), tbDrop + 0.10f, tbIns0 + 0.04f, tbIns1 + 0.04f);
    const float seatBump = dampedBump(tb, tbIns1, 0.18f);

    n.weaponPos = Vec3{-side * 0.032f, -0.035f, -0.015f} * stance +
                  Vec3{-side * 0.018f, -0.185f, -0.045f} * beltDip +
                  Vec3{0.0f, 0.022f, 0.008f} * seatBump +
                  Vec3{0.0f, -0.008f, 0.014f} * boltBump;
    n.weaponYaw = -side * 0.28f * stance - side * 0.14f * beltDip;
    n.weaponPitch = -0.22f * stance + 0.56f * beltDip - 0.065f * seatBump + 0.055f * boltBump;
    n.weaponRoll = side * 0.42f * stance + side * 0.26f * beltDip - side * 0.08f * seatBump;
    return n;
}

HandTransform akimboHandTransform(const GameState& s, WeaponClass wc, bool leftHand, const ReloadPose& reload,
                                  float handKick, float fireModeToggleAge = -1.0f) {
    const PlayerState& p = s.player;
    const ViewState& v = s.view;
    const WeaponState& w = s.weapon;
    const AkimboMetrics m = akimboMetrics(wc);
    const bool pistol = isPistol(wc);
    const float side = leftHand ? -1.0f : 1.0f; // +1 right, -1 left
    const float sprint = smoothstep(p.sprintRatio);

    HandTransform h;
    h.pos = {side * m.hipRight.x, m.hipRight.y, m.hipRight.z};
    h.yaw = side * m.baseYawRight;
    h.pitch = m.basePitch;
    h.roll = side * m.baseRollRight;

    // Walk bob: mirrored subtle lateral sway & opposite-phase Z stride rhythm.
    const float bob = v.bobStrength;
    h.pos.x += 0.008f * std::sin(v.bobPhase) * bob;
    h.pos.y += (0.006f * std::cos(2.0f * v.bobPhase) - 0.003f) * bob;
    h.pos.z += side * 0.008f * std::sin(v.bobPhase) * bob;

    // Dual sprint pose: both weapons raised/canted symmetrically inward with alternating arm swing.
    if (sprint > 0.001f) {
        const float swing = std::sin(v.bobPhase) * sprint;
        h.pos = h.pos + Vec3{-side * 0.024f, -0.072f + 0.010f * std::cos(2.0f * v.bobPhase),
                             -0.045f + side * 0.024f * swing} *
                            sprint;
        h.pitch -= 0.36f * sprint;
        h.yaw -= side * (0.26f + 0.06f * swing) * sprint;
        h.roll += side * 0.30f * sprint;
    }

    // Look sway.
    h.yaw += 1.15f * v.swayYaw;
    h.pitch += 1.15f * v.swayPitch;
    h.pos.x += 0.22f * v.swayYaw;

    // Independent per-hand recoil kick & muzzle climb.
    const float kick = std::clamp(handKick, 0.0f, 1.5f);
    h.pos.z -= (pistol ? 0.036f : 0.030f) * kick;
    h.pos.y += (pistol ? 0.012f : 0.009f) * kick;
    h.pitch -= (pistol ? 0.15f : 0.105f) * kick;
    h.roll -= side * (pistol ? 0.070f : 0.050f) * kick;

    // Dual reload choreography.
    h.pos = h.pos + reload.weaponPos;
    h.yaw += reload.weaponYaw;
    h.pitch += reload.weaponPitch;
    h.roll += reload.weaponRoll;

    // Akimbo weapon inspect (key I): showcases both weapons symmetrically side-by-side.
    if (p.inspect > 0.0f || p.inspectReturn > 0.0f) {
        const bool returning = p.inspect <= 0.0f;
        const float u = returning ? p.inspectCancel : p.inspect;
        float in = smoothstep(u / 0.40f) * (1.0f - smoothstep((u - (INSPECT_DURATION - 0.55f)) / 0.55f));
        if (returning) {
            const float rem = std::clamp(p.inspectReturn / INSPECT_RETURN, 0.0f, 1.0f);
            in *= rem * rem;
        }
        const float second = smoothstep((u - 1.40f) / 0.45f);
        const Vec3 showPos = pistol ? lerp(Vec3{side * 0.125f, -0.055f, 0.39f}, Vec3{side * 0.135f, -0.060f, 0.37f}, second)
                                    : lerp(Vec3{side * 0.145f, -0.075f, 0.45f}, Vec3{side * 0.155f, -0.080f, 0.43f}, second);
        h.pos = lerp(h.pos, showPos, in);
        h.yaw = lerp(h.yaw, side * lerp(0.55f, -0.78f, second), in);
        h.pitch = lerp(h.pitch, lerp(-0.18f, 0.08f, second), in);
        h.roll = lerp(h.roll, side * lerp(0.32f, -0.45f, second), in);
    }

    h.pos.y -= 0.035f * v.landing;
    if (p.mantling) {
        const float k = smoothstep(p.mantleRatio / 0.18f) * (1.0f - smoothstep((p.mantleRatio - 0.82f) / 0.18f));
        h.pos.y -= 0.52f * k;
        h.pitch += 0.90f * k;
    }

    const float knife = p.knifeRatio > 0.0f ? smoothstep(p.knifeRatio / 0.12f) * (1.0f - smoothstep((p.knifeRatio - 0.8f) / 0.2f)) : 0.0f;
    const float stim = p.stimRatio > 0.01f ? std::sin(std::clamp(1.0f - p.stimRatio, 0.0f, 1.0f) * PI) : 0.0f;
    const float swap = smoothstep(p.swapRatio);
    const float busy = std::max(
        {knife, stim, p.grenadeInHand != 0 ? 1.0f : 0.0f, p.plateRatio > 0.0f ? 1.0f : 0.0f, p.throwRatio, swap});

    // Fire-mode toggle (V key): synchronized crisp inward cant + detent click on both weapons.
    constexpr float FIRE_MODE_TOGGLE_DURATION = 0.26f;
    if (fireModeToggleAge >= 0.0f && fireModeToggleAge < FIRE_MODE_TOGGLE_DURATION && !w.reloading &&
        p.inspect <= 0.0f && p.inspectReturn <= 0.0f && busy < 0.99f) {
        const float age = fireModeToggleAge;
        const float active = 1.0f - busy;
        const float cant = ramp(age, 0.0f, 0.065f) * (1.0f - ramp(age, 0.115f, FIRE_MODE_TOGGLE_DURATION)) *
                           lerp(1.0f, 0.65f, sprint) * active;
        const float click = dampedBump(age, 0.008f, 0.115f) * active;
        const float sc = pistol ? 1.12f : 1.0f;
        h.pos.x += side * (-0.014f * cant + 0.0025f * click) * sc;
        h.pos.y += (0.009f * cant - 0.0030f * click) * sc;
        h.pos.z += (-0.008f * cant - 0.0038f * click);
        h.yaw += side * (-0.048f * cant + 0.014f * click) * sc;
        h.pitch += (-0.045f * cant + 0.022f * click) * sc;
        h.roll += side * (0.175f * cant - 0.054f * click) * sc;
    }

    h.pos.y -= 0.55f * busy;
    h.pos.z -= 0.15f * busy;
    h.pos.x += side * 0.05f * busy;
    h.pitch += 1.08f * busy;
    if (p.sliding) {
        h.roll += 0.14f;
        h.pos.y -= 0.015f;
    }
    return h;
}

void drawAkimboHandArm(std::vector<Instance>& nearInstances, const Mat4& weaponMat, const AkimboMetrics& m,
                       bool leftHand) {
    const float sgn = leftHand ? -1.0f : 1.0f;
    const unsigned int SLEEVE = armColors().sleeve, CUFF = armColors().cuff,
                       GLOVE = armColors().glove, KNUCKLE = armColors().knuckle;

    const Mat4 gripRot = rotationX(m.gripAngle);
    nearInstances.push_back(makeInstance(
        weaponMat * translation({sgn * m.gripCenter.x, m.gripCenter.y, m.gripCenter.z}) * gripRot *
            scaling(m.gloveSize),
        GLOVE, InstanceKind::WeaponPolymer, Shape::Bevel));
    nearInstances.push_back(makeInstance(
        weaponMat * translation({sgn * m.knucklePos.x, m.knucklePos.y, m.knucklePos.z}) * gripRot *
            scaling(m.knuckleSize),
        KNUCKLE, InstanceKind::WeaponPolymer, Shape::Bevel));
    nearInstances.push_back(makeInstance(
        weaponMat * translation({sgn * m.thumbPos.x, m.thumbPos.y, m.thumbPos.z}) * rotationY(sgn * m.thumbYaw) *
            scaling(m.thumbSize),
        GLOVE, InstanceKind::WeaponPolymer, Shape::Bevel));

    const Mat4 foreBasis = weaponMat * translation({sgn * m.forearmCenter.x, m.forearmCenter.y, m.forearmCenter.z}) *
                           rotationY(sgn * m.forearmYaw) * rotationX(m.forearmPitch);
    nearInstances.push_back(
        makeInstance(foreBasis * scaling({m.forearmThick, m.forearmThick * 0.94f, m.forearmLen}), SLEEVE,
                     InstanceKind::Normal, Shape::Bevel));
    nearInstances.push_back(
        makeInstance(foreBasis * translation({0.0f, 0.0f, 0.5f * m.forearmLen - 0.022f}) *
                         scaling({m.forearmThick * 1.05f, m.forearmThick * 0.98f, 0.040f}),
                     CUFF, InstanceKind::WeaponPolymer, Shape::Bevel));
    if (leftHand) {
        const float watchZ = 0.5f * m.forearmLen - 0.036f;
        nearInstances.push_back(
            makeInstance(foreBasis * translation({0.0f, 0.0f, watchZ}) *
                             scaling({m.forearmThick * 1.09f, m.forearmThick * 1.02f, 0.018f}),
                         0x1A1B1D, InstanceKind::WeaponPolymer, Shape::Bevel));
        nearInstances.push_back(
            makeInstance(foreBasis * translation({0.0f, 0.5f * m.forearmThick + 0.003f, watchZ}) *
                             scaling({0.026f, 0.009f, 0.026f}),
                         0x282C32, InstanceKind::WeaponSteel, Shape::Cylinder));
        nearInstances.push_back(
            makeInstance(foreBasis * translation({0.0f, 0.5f * m.forearmThick + 0.008f, watchZ}) *
                             scaling({0.019f, 0.002f, 0.019f}),
                         0x14262E, InstanceKind::Glass, Shape::Cylinder));
    }
}

void emitMuzzleFlashSpikes(std::vector<Instance>& nearInstances, const Mat4& weaponMat, Vec3 muzzleLocal,
                           float flashIntensity, int shotNumber, float aim) {
    if (flashIntensity <= 0.01f) return;
    const float f = flashIntensity * (1.0f - 0.45f * aim);
    const std::uint32_t shot = static_cast<std::uint32_t>(shotNumber);
    const float rot = 1.3f * static_cast<float>(shotNumber);
    const Vec3 muzzle = muzzleLocal + Vec3{0.0f, 0.0f, 0.02f};
    const int spikes = 3 + static_cast<int>(hashFloat(shot * 7u + 1u) * 2.999f);
    for (int k = 0; k < spikes; ++k) {
        const float len = 0.70f + 0.65f * hashFloat(shot * 13u + static_cast<std::uint32_t>(k));
        const Mat4 mTransform = weaponMat * translation(muzzle + Vec3{0.0f, 0.0f, 0.03f * f}) *
                                rotationZ(rot + static_cast<float>(k) * PI / static_cast<float>(spikes)) *
                                scaling({0.19f * f * len, 0.022f * f, 0.15f * f});
        nearInstances.push_back(makeInstance(mTransform, k % 2 ? 0xFFC060 : 0xFFD27A, InstanceKind::Emissive));
    }
    const float tongue = hashFloat(shot * 31u + 5u);
    if (tongue > 0.35f) {
        const float l = 0.10f + 0.16f * tongue;
        nearInstances.push_back(makeInstance(weaponMat * translation(muzzle + Vec3{0.0f, 0.0f, 0.5f * l * f}) *
                                                 rotationZ(rot) * scaling({0.040f * f, 0.040f * f, l * f}),
                                             0xFFE6A8, InstanceKind::Emissive));
    }
    nearInstances.push_back(makeInstance(weaponMat * translation(muzzle) * scaling({0.055f * f, 0.055f * f, 0.11f * f}),
                                         0xFFFFFF, InstanceKind::Emissive));
}

} // namespace

namespace scene_internal {

bool buildWeaponView(const Values* values, const WeaponValues* weaponValues, const Build* weaponBuild, const GameState& s,
                 const CameraData& camera, std::vector<Instance>& nearInstances, Vec3* laserSource, Vec3* laserDir,
                 FrameEffects& effects, float fireModeToggleAge,
                 bool* hasSecondLaser, Vec3* secondLaserOrigin, Vec3* secondLaserDir) {
    if (hasSecondLaser) *hasSecondLaser = false;
    const PlayerState& p = s.player;
    const ViewState& v = s.view;
    const WeaponState& w = s.weapon;
    const float aim = smoothstep(p.adsRatio);

    const WeaponClass weaponClass = weaponValues ? weaponValues->weaponClass : WeaponClass::AssaultRifle;
    const bool pistol = isPistol(weaponClass);
    const bool sniper = actsLike(weaponClass, WeaponClass::Sniper) || actsLike(weaponClass, WeaponClass::Kar98k) ||
                        actsLike(weaponClass, WeaponClass::BarrettM82);
    const bool rpg = actsLike(weaponClass, WeaponClass::Rpg);
    const bool shells = weaponValues && weaponValues->singleReload;
    const bool openBolt = weaponValues && weaponValues->openBolt;
    const OverdriveTempWeapon tempWep = s.player.overdrive.tempWeapon;
    const bool isPeaShooter = (tempWep == OverdriveTempWeapon::PeaShooter && weaponClass == WeaponClass::Pistol);
    const bool isQuadRpg = (tempWep == OverdriveTempWeapon::ForbiddenRpg && weaponClass == WeaponClass::Rpg);
    const bool akimbo = w.akimbo && !p.downed && !isQuadRpg;

    const Mat4 camera0 = cameraTransform(camera);
    const std::uint64_t valuesSum = values ? values->checksum : 0;

    bool hasLaser = false;
    auto isArmPart = [](unsigned int rawColor) {
        return rawColor == ARM_DEFAULT.sleeve || rawColor == ARM_DEFAULT.cuff || rawColor == ARM_DEFAULT.glove ||
               rawColor == ARM_DEFAULT.knuckle;
    };

    if (akimbo) {
        // Independent client-side smooth recoil decay per hand (falls back cleanly to muzzleFlash on shot tick).
        using Clock = std::chrono::steady_clock;
        static float kickRight = 0.0f, kickLeft = 0.0f;
        static int prevShotR = -1, prevShotL = -1;
        static WeaponClass prevAkClass = WeaponClass::Pistol;
        static Clock::time_point lastAkClock{};
        static bool hasAkClock = false;

        const Clock::time_point now = Clock::now();
        float dt = 0.0f;
        if (hasAkClock) dt = std::chrono::duration<float>(now - lastAkClock).count();
        lastAkClock = now;
        const bool resetAk = !hasAkClock || dt <= 0.0f || dt > 0.25f || prevAkClass != weaponClass;
        hasAkClock = true;
        prevAkClass = weaponClass;
        if (resetAk) {
            kickRight = std::sqrt(std::clamp(w.muzzleFlash, 0.0f, 1.0f));
            kickLeft = std::sqrt(std::clamp(w.muzzleFlashLeft, 0.0f, 1.0f));
            prevShotR = w.shotNumber;
            prevShotL = w.shotNumberLeft;
        } else {
            const float clampedDt = std::clamp(dt, 1.0e-4f, 0.05f);
            const float decay = std::exp(-14.0f * clampedDt);
            kickRight *= decay;
            kickLeft *= decay;
            if (w.shotNumber != prevShotR) {
                kickRight = 1.0f;
                prevShotR = w.shotNumber;
            }
            if (w.shotNumberLeft != prevShotL) {
                kickLeft = 1.0f;
                prevShotL = w.shotNumberLeft;
            }
            kickRight = std::max(kickRight, std::sqrt(std::clamp(w.muzzleFlash, 0.0f, 1.0f)));
            kickLeft = std::max(kickLeft, std::sqrt(std::clamp(w.muzzleFlashLeft, 0.0f, 1.0f)));
        }

        struct AkimboModelCache {
            WeaponModel model;
            Build build;
            WeaponClass wClass = WeaponClass::Pistol;
            std::uint64_t valuesSum = 0;
            WeaponPose pose;
            bool cached = false;
        };
        static AkimboModelCache akCache[2];
        static CharmPendulum akPendulum[2];
        static WeaponClass akCharmClass[2] = {WeaponClass::Pistol, WeaponClass::Pistol};
        static std::string akCharmId[2];
        static int akCharmShot[2] = {-1, -1};
        static Vec3 akFilteredVel{};
        static bool akPrevSliding = false;
        static float akPrevLanding = 0.0f;

        const AkimboMetrics metrics = akimboMetrics(weaponClass);
        const float clampedDt = resetAk ? 0.0f : std::clamp(dt, 1.0e-4f, 0.05f);
        if (resetAk) {
            akFilteredVel = p.moving;
            akPrevSliding = p.sliding;
            akPrevLanding = v.landing;
        } else {
            const float velAlpha = 1.0f - std::exp(-18.0f * clampedDt);
            akFilteredVel = lerp(akFilteredVel, p.moving, velAlpha);
        }
        Vec3 playerAccel = resetAk ? Vec3{} : (p.moving - akFilteredVel) * 14.0f;
        const float pAccLen = length(playerAccel);
        if (pAccLen > 16.0f) playerAccel = playerAccel * (16.0f / pAccLen);
        Vec3 windAccel = p.moving * -0.45f;
        const float windLen = length(windAccel);
        if (windLen > 5.5f) windAccel = windAccel * (5.5f / windLen);
        const float landRise = resetAk ? 0.0f : (v.landing - akPrevLanding);
        const bool slideStarted = !resetAk && p.sliding && !akPrevSliding;
        akPrevSliding = p.sliding;
        akPrevLanding = v.landing;

        CameraData camRotOnly = camera;
        camRotOnly.eye = {0.0f, 0.0f, 0.0f};
        const Mat4 camRotMat = cameraTransform(camRotOnly);

        for (int handIdx = 0; handIdx < 2; ++handIdx) {
            const bool leftHand = (handIdx == 1);
            const float flash = leftHand ? w.muzzleFlashLeft : w.muzzleFlash;
            const int shotNum = leftHand ? w.shotNumberLeft : w.shotNumber;
            const int handAmmo = leftHand ? w.ammoLeft : w.ammo;
            const float handKick = std::max(leftHand ? kickLeft : kickRight, 0.14f * v.weaponKick);

            const ReloadPose reload = akimboReloadMotion(w, weaponClass, leftHand);
            WeaponPose pose;
            pose.hands = false;
            pose.magDrop = reload.magDrop;
            pose.magRemoved = reload.magOut;
            pose.magTilt = reload.magTilt;
            pose.magLift = reload.magLift;
            pose.breakOpen = reload.breakOpen;
            pose.ejector = reload.ejector;
            pose.drumRounds = reload.drumRounds;
            if (!actsLike(weaponClass, WeaponClass::Revolver)) {
                pose.bolt = std::sqrt(std::clamp(flash, 0.0f, 1.0f));
                if (reload.slide >= 0.0f) pose.bolt = reload.slide;
                else if (handAmmo == 0 && !w.reloading) pose.bolt = 1.0f;
            }
            pose.stockVisible = false;

            AkimboModelCache& mc = akCache[handIdx];
            if (!mc.cached || !(pose == mc.pose) || valuesSum != mc.valuesSum || weaponClass != mc.wClass ||
                !weaponBuild || !(*weaponBuild == mc.build)) {
                std::vector<const AttachmentValues*> parts;
                if (values && weaponBuild) parts = partsOf(*values, *weaponBuild, weaponClass);
                buildWeaponModel(parts, pose, mc.model, weaponClass);
                mc.cached = weaponBuild != nullptr;
                if (weaponBuild) mc.build = *weaponBuild;
                mc.wClass = weaponClass;
                mc.valuesSum = valuesSum;
                mc.pose = pose;
            }
            const WeaponModel& model = mc.model;

            const HandTransform hand = akimboHandTransform(s, weaponClass, leftHand, reload, handKick, fireModeToggleAge);
            const Mat4 handMat = hand.transform();
            const Mat4 weaponMat = camera0 * handMat;
            if (!leftHand && invert(weaponMat, &effects.weaponInvView)) effects.weaponPatternView = true;

            Mat4 charmDelta{};
            const bool hasCharm = model.hasCharm && model.charmPartEnd > model.charmPartBegin;
            if (hasCharm) {
                const Mat4 weaponRel = camRotMat * handMat;
                const std::string charmId = weaponBuild ? weaponBuild->in(Slot::Charm) : std::string();
                const bool charmReset = resetAk || !akPendulum[handIdx].initialized ||
                                        akCharmClass[handIdx] != weaponClass || akCharmId[handIdx] != charmId;
                akCharmClass[handIdx] = weaponClass;
                akCharmId[handIdx] = charmId;
                if (charmReset) {
                    akPendulum[handIdx].settle(weaponRel, model.charmPivot, model.charmOutward);
                    akCharmShot[handIdx] = shotNum;
                } else {
                    const Vec3 weaponFwd = normalized({weaponRel.m[8], weaponRel.m[9], weaponRel.m[10]});
                    const Vec3 weaponOut = normalized(transformDirection(weaponRel, model.charmOutward));
                    if (shotNum != akCharmShot[handIdx]) {
                        const float sideScale = (shotNum & 1) ? 1.8f : 0.9f;
                        akPendulum[handIdx].addImpulse(weaponFwd * -4.8f + weaponOut * sideScale);
                        akCharmShot[handIdx] = shotNum;
                    }
                    if (slideStarted) {
                        akPendulum[handIdx].addImpulse(weaponFwd * -4.2f + weaponOut * 2.2f);
                    }
                    if (landRise > 0.08f) {
                        akPendulum[handIdx].addImpulse(Vec3{0.0f, -2.5f * landRise, 0.0f} + weaponOut * (3.0f * landRise));
                    }
                    akPendulum[handIdx].step(weaponRel, model.charmPivot, model.charmOutward, clampedDt,
                                             playerAccel * -0.85f + windAccel, 0.072f, 4.0f);
                }
                charmDelta = akPendulum[handIdx].localTransform(weaponRel, model.charmPivot);
            }

            for (std::size_t qi = 0; qi < model.parts.size(); ++qi) {
                const WeaponPart& q = model.parts[qi];
                if (hasCharm && qi >= model.charmPartBegin && qi < model.charmPartEnd) {
                    nearInstances.push_back(makeInstance(weaponMat * charmDelta * q.transform, armColor(q.color), q.kind, q.shape));
                } else if (isPeaShooter) {
                    const Mat4 tiny = translation({0.0f, -0.012f, 0.022f}) * scaling({0.55f, 0.55f, 0.55f}) *
                                      translation({0.0f, 0.012f, -0.022f}) * q.transform;
                    const unsigned int peaCol = (q.kind == InstanceKind::Emissive) ? q.color
                                                : ((q.color & 0xFFu) > 0x28u ? 0x62D832u : 0xFFD428u);
                    nearInstances.push_back(makeInstance(weaponMat * tiny, peaCol, q.kind, q.shape));
                } else {
                    nearInstances.push_back(makeInstance(weaponMat * q.transform, armColor(q.color), q.kind, q.shape));
                }
            }

            drawAkimboHandArm(nearInstances, weaponMat, metrics, leftHand);

            // Dual tactical lasers (one per weapon when side rail laser is equipped).
            // Subtract the static viewmodel toe-in (`baseYawRight`) from the beam direction so both
            // lasers run parallel to the camera line of sight (converging cleanly toward the crosshair
            // at distance without crossing in an X or clipping across the left barrel), while still
            // following dynamic recoil, sway, sprint, and reload motion.
            if (w.laserOn && model.hasSideRail) {
                const float side = leftHand ? -1.0f : 1.0f;
                const Mat4 laserRot = rotationY(hand.yaw - side * metrics.baseYawRight) * rotationX(hand.pitch) *
                                      rotationZ(hand.roll);
                const Vec3 lSrc = transformPoint(handMat, model.sideRail);
                const Vec3 lDir = normalized(transformDirection(laserRot, {0.0f, 0.0f, 1.0f}));
                if (!leftHand) {
                    if (laserSource) *laserSource = lSrc;
                    if (laserDir) *laserDir = lDir;
                    hasLaser = true;
                } else if (hasSecondLaser && secondLaserOrigin && secondLaserDir) {
                    *secondLaserOrigin = lSrc;
                    *secondLaserDir = lDir;
                    *hasSecondLaser = true;
                }
            }

            // Independent per-hand muzzle flash.
            const float fire = flash * std::clamp(w.muzzleFlashStrength, 0.0f, 1.5f);
            emitMuzzleFlashSpikes(nearInstances, weaponMat, model.muzzle, fire, shotNum, 0.0f);
        }
    } else {
    const float roundTime = weaponValues ? weaponValues->reloadTime : 0.0f;
    const ReloadPose reload = reloadMotion(w, weaponClass, shells, pistol, openBolt, roundTime);

    WeaponPose pose;
    pose.magDrop = reload.magDrop;
    pose.magRemoved = reload.magOut || (rpg && !w.reloading && w.ammo <= 0);
    pose.handDrop = reload.handDrop;
    pose.shell = reload.shell;
    pose.chargingHandle = reload.chargingHandle;
    pose.handCharging = reload.handCharge;
    pose.magTilt = reload.magTilt;
    pose.magLift = reload.magLift;
    pose.topCover = reload.topCover;
    pose.beltFeed = reload.beltFeed;
    pose.boltLift = reload.boltLift;
    pose.handAux = reload.handAux;
    pose.handAuxAlt = reload.handAuxAlt;
    pose.breakOpen = reload.breakOpen;
    pose.ejector = reload.ejector;
    pose.drumTurn = reload.drumTurn;
    pose.drumRounds = reload.drumRounds;
    pose.rocketBag = reload.rocketBag;
    pose.bagRockets = reload.bagRockets;
    const bool boltAction = sniper && weaponValues && weaponValues->pumpAction;
    if (!actsLike(weaponClass, WeaponClass::Shotgun) && !actsLike(weaponClass, WeaponClass::Browning725) &&
        !actsLike(weaponClass, WeaponClass::GrenadeLauncher) &&
        !actsLike(weaponClass, WeaponClass::Revolver) && !actsLike(weaponClass, WeaponClass::Crossbow) &&
        !actsLike(weaponClass, WeaponClass::Rpg) && !actsLike(weaponClass, WeaponClass::Flamethrower) && !boltAction && !w.underbarrelActive) {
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

    HandTransform hand =
        weaponHandTransform(s, pistol, reload, model.sightHeight, sniper, fireModeToggleAge);
    if (isQuadRpg) {
        hand.pos = hand.pos + Vec3{0.026f, -0.016f, -0.025f} * (1.0f - aim);
    }
    const Mat4 handMat = hand.transform();
    const Mat4 weapon = camera0 * handMat;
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

    if (w.laserOn && model.hasSideRail) {
        if (laserSource) *laserSource = transformPoint(handMat, model.sideRail);
        if (laserDir) *laserDir = normalized(transformDirection(handMat, {0.0f, 0.0f, 1.0f}));
        hasLaser = true;
    }

    const float fire = w.muzzleFlash * std::clamp(w.muzzleFlashStrength, 0.0f, 1.5f);
    if (fire > 0.01f && actsLike(weaponClass, WeaponClass::Flamethrower)) {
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
        emitMuzzleFlashSpikes(nearInstances, weapon, model.muzzle, fire, w.shotNumber, aim);
    }
    }

    // --- Knife, grenade, plate, and mantling in hand (M3/M5a/M5b) ---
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
                 WeaponPointKind kind, EjectionPoint* ejection, bool leftHand) {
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
    const bool akimbo = s.weapon.akimbo && !s.player.downed;
    HandTransform hand;
    if (akimbo) {
        const ReloadPose reload = akimboReloadMotion(s.weapon, weaponClass, leftHand);
        const float flash = leftHand ? s.weapon.muzzleFlashLeft : s.weapon.muzzleFlash;
        const float handKick = std::max(std::sqrt(std::clamp(flash, 0.0f, 1.0f)), 0.14f * s.view.weaponKick);
        hand = akimboHandTransform(s, weaponClass, leftHand, reload, handKick);
    } else {
        const ReloadPose reload = reloadMotion(s.weapon, weaponClass, shells, pistol, world.weapon()->openBolt,
                                               world.weapon()->reloadTime);
        hand = weaponHandTransform(s, pistol, reload, model.sightHeight,
                                   actsLike(weaponClass, WeaponClass::Sniper) || actsLike(weaponClass, WeaponClass::Kar98k) ||
                                       actsLike(weaponClass, WeaponClass::BarrettM82));
    }
    Vec3 inModel = kind == WeaponPointKind::Muzzle ? model.muzzle : model.ejectionPort;
    // Both akimbo cylinders swing out to the left, everything else is ejected outward.
    if (akimbo && leftHand && kind == WeaponPointKind::Ejection && !actsLike(weaponClass, WeaponClass::Revolver)) {
        inModel.x = -inModel.x;
    }
    if (mag) {
        inModel = pistol                                      ? Vec3{0.0f, -0.235f, -0.051f}
                  : actsLike(weaponClass, WeaponClass::Smg)                ? Vec3{0.0f, -0.315f, 0.120f}
                  : actsLike(weaponClass, WeaponClass::Sniper)             ? Vec3{0.0f, -0.293f, 0.095f}
                  : actsLike(weaponClass, WeaponClass::Lmg)                ? Vec3{0.0f, -0.320f, 0.050f}
                  : actsLike(weaponClass, WeaponClass::Dmr)                ? Vec3{0.0f, -0.300f, 0.060f}
                  : actsLike(weaponClass, WeaponClass::AssaultRifleSilenced) ? Vec3{0.0f, -0.305f, 0.055f}
                  : actsLike(weaponClass, WeaponClass::Aa12)               ? Vec3{0.0f, -0.315f, 0.075f}
                  : actsLike(weaponClass, WeaponClass::P90)                ? Vec3{0.0f, -0.060f, 0.060f}
                  : actsLike(weaponClass, WeaponClass::Vector)             ? Vec3{0.0f, -0.315f, 0.115f}
                  : actsLike(weaponClass, WeaponClass::ScarH)              ? Vec3{0.0f, -0.310f, 0.070f}
                  : actsLike(weaponClass, WeaponClass::Mk14Ebr)            ? Vec3{0.0f, -0.305f, 0.068f}
                  : actsLike(weaponClass, WeaponClass::FnFal)              ? Vec3{0.0f, -0.310f, 0.072f}
                  : actsLike(weaponClass, WeaponClass::BarrettM82)         ? Vec3{0.0f, -0.310f, 0.110f}
                  : actsLike(weaponClass, WeaponClass::PkpPecheneg)        ? Vec3{0.0f, -0.325f, 0.055f}
                  : actsLike(weaponClass, WeaponClass::Mg4)                ? Vec3{0.0f, -0.320f, 0.055f}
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
