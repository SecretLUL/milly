// K9 Dogs (Enemy K9 + K9 Unit Killstreak):
//   - Shared procedural quadruped 3D K9 model (articulated galloping legs, sculpted torso/haunches,
//     head/snout/jaws/ears, animated tail, tactical harness).
//     * Enemy K9: dark obsidian/charcoal coat, crimson/red harness markings, glowing red eyes & collar strobe.
//     * Friendly K9: tactical shepherd tan/sable coat, cyan/blue tactical vest + glowing cyan stripes,
//       tactical cyan K9 goggles, floating rotating cyan friendly diamond marker, and world HP bar when damaged.
//   - World lights, HUD active status bar & friendly dog pips, and procedural K9 bark/growl/bite/whistle audio.
#include "client/audio_extras.h"
#include "client/color.h"
#include "client/hud_extras.h"
#include "client/icons.h"
#include "client/scene_extras.h"
#include "client/text.h"

#include "core/world.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

namespace milly {

namespace {

bool ksK9Own(std::int8_t owner, bool coopActive, int ownSlot) {
    return !coopActive || owner == ownSlot;
}

// Helper for hanging limb box extending downward along -Y from joint frame.
Mat4 k9LimbBox(const Mat4& joint, float len, float w, float d) {
    return joint * translation({0.0f, -0.5f * len, 0.0f}) * scaling({w, len, d});
}

void drawK9DogInternal(std::vector<Instance>& world, std::vector<Instance>& shadowless, Vec3 pos, float yaw,
                       float walkPhase, float stride, float lunge, float biteRatio, float hitFlash, float burning,
                       float blinded, float scale, bool friendly, float hpRatio, float gameTime, float cryoSlow,
                       const CameraData* camera) {
    const float p = walkPhase;
    const float st = std::clamp(stride, 0.0f, 1.0f);
    const float lg = std::clamp(lunge, 0.0f, 1.0f);
    const float bt = std::clamp(biteRatio, 0.0f, 1.0f);
    const float sc = std::clamp(scale, 0.25f, 4.0f);
    const float flash = std::clamp(hitFlash, 0.0f, 1.0f);

    // Distinct palettes: Enemy K9 (dark charcoal + aggressive crimson red) vs Friendly K9 (shepherd tan + cyan/blue).
    unsigned int furPrimary = friendly ? 0x9C754B : 0x1D2024;
    unsigned int furDark = friendly ? 0x3A2E24 : 0x101215;
    unsigned int furLight = friendly ? 0xC49B6B : 0x353940;
    unsigned int harnessBase = friendly ? 0x1B3148 : 0x1A1B1E;
    unsigned int harnessPouch = friendly ? 0x264463 : 0x2A2224;
    unsigned int accentEmissive = friendly ? 0x2ED8FF : 0xFF2820;
    unsigned int accentBright = friendly ? 0x9AF0FF : 0xFF7A66;
    unsigned int collarColor = friendly ? 0x1D4870 : 0x5A1614;

    auto tint = [&](unsigned int col) {
        if (burning > 0.0f) col = blendColor(col, 0xFF6A14, 0.45f);
        if (cryoSlow > 0.01f) col = blendColor(col, 0x7CE0FF, std::clamp(cryoSlow, 0.35f, 0.60f));
        if (blinded > 0.5f) col = blendColor(col, 0xE8E8C8, 0.25f);
        if (flash > 0.05f) col = blendColor(col, 0xFFF2E0, 0.55f * flash);
        return col;
    };

    const auto addPart = [&](const Mat4& m, unsigned int col, InstanceKind kind = InstanceKind::Normal,
                             Shape shape = Shape::Bevel) {
        world.push_back(makeInstance(m, kind == InstanceKind::Emissive ? col : tint(col), kind, shape));
    };
    const auto addGlow = [&](const Mat4& m, unsigned int col, Shape shape = Shape::Bevel) {
        shadowless.push_back(makeInstance(m, col, InstanceKind::Emissive, shape));
    };

    // Gallop cycle bob, spine flex, and lunge pounce posture.
    const float bob = (0.045f * std::sin(2.0f * p) * st + 0.085f * lg) * sc;
    const float spinePitch = -0.10f * std::cos(p) * st - 0.16f * lg + 0.05f * bt;
    const float breath = 0.008f * std::sin(gameTime * 5.0f + pos.x);
    const Mat4 root = translation({pos.x, pos.y + bob, pos.z}) * rotationY(yaw) * scaling({sc, sc, sc});
    const Mat4 spine = root * translation({0.0f, 0.45f + breath, 0.0f}) * rotationX(spinePitch);

    // 1. Torso: deep muscular ribcage + tapered athletic waist + sloped shepherd hindquarters.
    const Mat4 chestJ = spine * translation({0.0f, 0.04f, 0.15f});
    const Mat4 waistJ = spine * translation({0.0f, 0.02f, -0.08f}) * rotationX(0.06f * std::cos(p) * st);
    const Mat4 hipJ = spine * translation({0.0f, 0.00f, -0.24f}) * rotationX(0.10f + 0.08f * std::cos(p) * st);

    addPart(chestJ * scaling({0.26f, 0.26f, 0.36f}), furDark);
    // Lighter chest ruff & belly fur
    addPart(chestJ * translation({0.0f, -0.05f, 0.12f}) * scaling({0.21f, 0.17f, 0.18f}), furLight);
    addPart(waistJ * scaling({0.21f, 0.20f, 0.22f}), furPrimary);
    addPart(hipJ * scaling({0.24f, 0.23f, 0.26f}), furPrimary);
    // Dark saddle across back for classic shepherd look
    addPart(waistJ * translation({0.0f, 0.06f, 0.02f}) * scaling({0.22f, 0.10f, 0.28f}), furDark);

    // 2. Tactical K9 Harness / Vest + MOLLE pouches + bright friend/foe emissive markings!
    addPart(chestJ * translation({0.0f, 0.01f, -0.01f}) * scaling({0.295f, 0.275f, 0.30f}), harnessBase,
            InstanceKind::Normal, Shape::Bevel);
    // Top grab handle on vest
    addPart(chestJ * translation({0.0f, 0.155f, -0.02f}) * scaling({0.06f, 0.03f, 0.14f}), harnessPouch,
            InstanceKind::WeaponSteel, Shape::Box);
    // Side tactical pouches (left & right)
    for (float side : {-1.0f, 1.0f}) {
        addPart(chestJ * translation({side * 0.158f, 0.01f, -0.02f}) * scaling({0.045f, 0.12f, 0.18f}), harnessPouch,
                InstanceKind::Normal, Shape::Bevel);
        // Unmistakable glowing side identification stripe (cyan for friendly, red for enemy)
        addGlow(chestJ * translation({side * 0.184f, 0.025f, -0.01f}) * scaling({0.014f, 0.042f, 0.21f}),
                accentEmissive, Shape::Box);
        addGlow(chestJ * translation({side * 0.184f, -0.035f, 0.03f}) * scaling({0.014f, 0.020f, 0.12f}),
                accentBright, Shape::Box);
    }
    // Emissive spine beacon strip along back of vest
    addGlow(chestJ * translation({0.0f, 0.145f, -0.10f}) * scaling({0.095f, 0.018f, 0.11f}), accentEmissive,
            Shape::Bevel);
    // Chest front strap + glowing front ID patch
    addPart(chestJ * translation({0.0f, 0.00f, 0.165f}) * scaling({0.22f, 0.13f, 0.04f}), harnessBase,
            InstanceKind::Normal, Shape::Bevel);
    addGlow(chestJ * translation({0.0f, 0.01f, 0.188f}) * scaling({0.11f, 0.048f, 0.014f}), accentEmissive,
            Shape::Box);

    // 3. Muscular Neck, Tactical Collar, Head, Snout, Openable Jaws, Fangs & Pointed Ears!
    const float headPitch = -0.10f + 0.18f * lg - 0.12f * bt;
    const Mat4 neckJ = chestJ * translation({0.0f, 0.10f, 0.16f}) * rotationX(0.45f - 0.18f * lg);
    addPart(neckJ * translation({0.0f, 0.06f, 0.02f}) * scaling({0.165f, 0.18f, 0.165f}), furPrimary);
    // Tactical collar with glowing ID light
    addPart(neckJ * translation({0.0f, 0.07f, 0.02f}) * scaling({0.195f, 0.055f, 0.195f}), collarColor,
            InstanceKind::WeaponSteel, Shape::Bevel);
    const float strobe = friendly ? 1.0f : (0.55f + 0.45f * std::sin(gameTime * 11.0f));
    addGlow(neckJ * translation({0.0f, 0.07f, 0.120f}) * scaling({0.06f, 0.030f, 0.020f}),
            strobe > 0.7f ? accentBright : accentEmissive, Shape::Bevel);

    const Mat4 headJ =
        chestJ * translation({0.0f, 0.21f - 0.03f * lg, 0.26f + 0.05f * lg}) * rotationX(headPitch);
    // Cranium / skull
    addPart(headJ * scaling({0.175f, 0.165f, 0.20f}), furPrimary);
    // Forehead ridge / dark mask
    addPart(headJ * translation({0.0f, 0.035f, 0.04f}) * scaling({0.145f, 0.10f, 0.14f}), furDark);
    // Tapered upper snout / muzzle
    addPart(headJ * translation({0.0f, -0.010f, 0.155f}) * scaling({0.105f, 0.082f, 0.165f}), furDark);
    // Wet black nose button at tip
    addPart(headJ * translation({0.0f, 0.012f, 0.242f}) * scaling({0.052f, 0.038f, 0.032f}), 0x0B0C0E,
            InstanceKind::WeaponSteel, Shape::Bevel);

    // Articulated lower jaw (snaps wide open during lunge or bite!)
    const float jawOpen = 0.06f + 0.42f * std::max(lg, bt);
    const Mat4 jawJ = headJ * translation({0.0f, -0.048f, 0.065f}) * rotationX(jawOpen);
    addPart(jawJ * translation({0.0f, -0.015f, 0.075f}) * scaling({0.088f, 0.044f, 0.145f}), furDark);
    if (jawOpen > 0.14f) {
        // Inner tongue/mouth + sharp white canine fangs
        addPart(jawJ * translation({0.0f, 0.008f, 0.065f}) * scaling({0.055f, 0.018f, 0.095f}), 0xB83238,
                InstanceKind::Normal, Shape::Box);
        for (float side : {-1.0f, 1.0f}) {
            addPart(headJ * translation({side * 0.034f, -0.056f, 0.195f}) * scaling({0.016f, 0.034f, 0.016f}),
                    0xF4F2EC, InstanceKind::Normal, Shape::Wedge);
            addPart(jawJ * translation({side * 0.030f, 0.016f, 0.118f}) * scaling({0.014f, 0.028f, 0.014f}),
                    0xF4F2EC, InstanceKind::Normal, Shape::Wedge);
        }
    }

    // Pointed alert German Shepherd ears (canted slightly back when lunging!)
    const float earPitch = -0.10f - 0.35f * lg;
    for (float side : {-1.0f, 1.0f}) {
        const Mat4 earJ =
            headJ * translation({side * 0.062f, 0.082f, -0.030f}) * rotationZ(side * -0.18f) * rotationX(earPitch);
        addPart(earJ * translation({0.0f, 0.055f, 0.0f}) * scaling({0.052f, 0.125f, 0.044f}), furDark,
                InstanceKind::Normal, Shape::Wedge);
        addPart(earJ * translation({0.0f, 0.046f, 0.016f}) * scaling({0.028f, 0.085f, 0.016f}), furLight,
                InstanceKind::Normal, Shape::Wedge);
    }

    // Eyes / Tactical K9 Goggles:
    if (friendly) {
        // Friendly K9 wears tactical "Rex Specs" dog goggles with cyan glowing visor!
        addPart(headJ * translation({0.0f, 0.025f, 0.095f}) * scaling({0.182f, 0.062f, 0.048f}), 0x142230,
                InstanceKind::WeaponSteel, Shape::Bevel);
        addGlow(headJ * translation({0.0f, 0.025f, 0.118f}) * scaling({0.148f, 0.040f, 0.018f}), 0x4CE6FF,
                Shape::Bevel);
        // Goggle retention strap around head
        addPart(headJ * translation({0.0f, 0.025f, 0.01f}) * scaling({0.185f, 0.024f, 0.17f}), 0x1A2E44,
                InstanceKind::Normal, Shape::Box);
    } else {
        // Enemy K9 has fierce glowing crimson eyes!
        for (float side : {-1.0f, 1.0f}) {
            addGlow(headJ * translation({side * 0.054f, 0.028f, 0.098f}) * scaling({0.028f, 0.022f, 0.022f}),
                    0xFF2218, Shape::Bevel);
        }
    }

    // 4. Four Articulated Galloping Legs + Paws!
    auto drawLeg = [&](const Mat4& anchor, float sideX, float zOff, float phase, bool front) {
        const float s = std::sin(phase) * st;
        const float upperSwing = (front ? 0.65f : 0.70f) * s + (front ? 0.30f : -0.25f) * lg;
        const float kneeBend =
            (front ? -0.32f : 0.45f) + (front ? -0.48f : 0.52f) * std::max(0.0f, std::cos(phase)) * st;
        const float upperL = 0.23f;
        const float lowerL = 0.23f;

        const Mat4 top = anchor * translation({sideX, -0.02f, zOff}) * rotationX(-upperSwing);
        const Mat4 mid = top * translation({0.0f, -upperL, 0.0f}) * rotationX(kneeBend);
        const Mat4 paw = mid * translation({0.0f, -lowerL, 0.028f});

        addPart(k9LimbBox(top, upperL + 0.025f, front ? 0.082f : 0.095f, front ? 0.098f : 0.125f), furPrimary);
        addPart(k9LimbBox(mid, lowerL, 0.064f, 0.072f), furLight);
        // Paw
        addPart(paw * scaling({0.074f, 0.050f, 0.105f}), furDark);
        // Subtle leg-wrap accent band on front legs for tactical K9 readability
        if (front) {
            addPart(mid * translation({0.0f, -0.08f, 0.0f}) * scaling({0.072f, 0.055f, 0.080f}), harnessBase,
                    InstanceKind::Normal, Shape::Box);
        }
    };

    drawLeg(chestJ, +0.115f, 0.09f, p, true);
    drawLeg(chestJ, -0.115f, 0.09f, p + 0.65f, true);
    drawLeg(hipJ, +0.115f, -0.05f, p + PI, false);
    drawLeg(hipJ, -0.115f, -0.05f, p + PI + 0.65f, false);

    // 5. Articulated Bushy Tail (streams back when galloping, wags excitedly when friendly!)
    const float tailWag = (friendly ? 0.34f : 0.14f) * std::sin(gameTime * (friendly ? 11.0f : 7.5f) + pos.z);
    const float tailLift = 0.45f + 0.35f * st + 0.25f * lg;
    const Mat4 tailBase =
        hipJ * translation({0.0f, 0.06f, -0.13f}) * rotationY(tailWag) * rotationX(tailLift);
    addPart(tailBase * translation({0.0f, -0.09f, -0.06f}) * scaling({0.062f, 0.18f, 0.068f}), furDark);
    const Mat4 tailTip = tailBase * translation({0.0f, -0.16f, -0.10f}) * rotationX(-0.35f) * rotationY(tailWag * 0.6f);
    addPart(tailTip * translation({0.0f, -0.08f, -0.04f}) * scaling({0.048f, 0.16f, 0.052f}), furPrimary);

    // 6. Friendly K9 Only: Floating Rotating Cyan Friendly Diamond Marker + World HP Bar when damaged!
    if (friendly) {
        const float bobY = 0.04f * std::sin(gameTime * 3.8f + pos.x);
        const Vec3 markerPos = pos + Vec3{0.0f, (1.16f + bobY) * sc, 0.0f};
        const Mat4 diamond = translation(markerPos) * rotationY(gameTime * 2.1f) * rotationZ(0.25f * PI) *
                             rotationX(0.25f * PI) * scaling({0.11f * sc, 0.11f * sc, 0.11f * sc});
        addGlow(diamond, 0x3CE0FF, Shape::Bevel);
        addGlow(translation(markerPos) * rotationY(-gameTime * 1.4f) * scaling({0.055f * sc, 0.055f * sc, 0.055f * sc}),
                0xC4FAFF, Shape::Bevel);

        if (hpRatio < 0.995f && hpRatio > 0.0f) {
            const float barW = 0.42f * sc;
            const float barH = 0.040f * sc;
            const Vec3 barPos = pos + Vec3{0.0f, 0.98f * sc, 0.0f};
            float barYaw = yaw;
            if (camera) {
                const float dx = camera->eye.x - barPos.x;
                const float dz = camera->eye.z - barPos.z;
                barYaw = (dx * dx + dz * dz > 1.0e-6f) ? yawTo(barPos, camera->eye) : (camera->yaw + PI);
            }
            const Mat4 barFrame = translation(barPos) * rotationY(barYaw);
            // Dark backing frame (Z in [-0.006, +0.006]) and centered double-sided fill (Z in [-0.012, +0.012])
            // so the colored bar protrudes cleanly on both front and back faces without Z-fighting from any angle.
            addGlow(barFrame * scaling({barW + 0.03f, barH + 0.02f, 0.012f}), 0x101822, Shape::Box);
            const float fillW = std::max(barW * std::clamp(hpRatio, 0.0f, 1.0f), 0.01f);
            const unsigned int hpCol = hpRatio < 0.35f ? 0xFF5540 : 0x38D8FF;
            addGlow(barFrame * translation({-0.5f * (barW - fillW), 0.0f, 0.0f}) * scaling({fillW, barH, 0.024f}),
                    hpCol, Shape::Box);
        }
    }
}

} // namespace

void drawK9Dog(std::vector<Instance>& world, std::vector<Instance>& shadowless, Vec3 pos, float yaw, float walkPhase,
               float stride, float lunge, float biteRatio, float hitFlash, float burning, float blinded, float scale,
               bool friendly, float hpRatio, float gameTime, float cryoSlow) {
    drawK9DogInternal(world, shadowless, pos, yaw, walkPhase, stride, lunge, biteRatio, hitFlash, burning, blinded,
                      scale, friendly, hpRatio, gameTime, cryoSlow, nullptr);
}

void appendSceneKsK9(const World& world, const GameState& s, const CameraData& camera, double gameTime,
                     SceneFrame& frame, std::vector<Instance>& shadowless) {
    (void)world;
    const float t = static_cast<float>(gameTime);
    for (const FriendlyK9& dog : s.fieldKs.k9.dogs) {
        if (dog.health <= 0.0f) continue;
        const float hpRatio = dog.healthMax > 0.0f ? std::clamp(dog.health / dog.healthMax, 0.0f, 1.0f) : 1.0f;
        const float lunge = dog.targetEnemy >= 0 ? std::clamp(dog.biteRatio + 0.25f * dog.stride, 0.0f, 1.0f) : 0.0f;
        drawK9DogInternal(frame.world, shadowless, dog.pos, dog.yaw, dog.walkPhase, dog.stride, lunge, dog.biteRatio,
                          dog.hitFlash, 0.0f, 0.0f, 1.0f, true /* friendly */, hpRatio, t, 0.0f, &camera);
    }
}

void appendKsK9Lights(const GameState& s, SceneFrame& frame, double visualTime) {
    const float pulse = 0.85f + 0.15f * std::sin(static_cast<float>(visualTime) * 5.0f);
    int added = 0;
    for (const FriendlyK9& dog : s.fieldKs.k9.dogs) {
        if (dog.health <= 0.0f || frame.effects.lightCount >= MAX_LIGHTS || added >= 3) break;
        PointLight l;
        l.pos = dog.pos + Vec3{0.0f, 0.65f, 0.0f};
        l.color[0] = 0.08f * pulse;
        l.color[1] = 0.45f * pulse;
        l.color[2] = 0.72f * pulse;
        l.radius = 2.0f;
        frame.effects.lights[frame.effects.lightCount++] = l;
        ++added;
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// HUD
// ---------------------------------------------------------------------------------------------------------------------

void drawHudKsK9(const HudContext& ctx) {
    const KsK9World& w = ctx.s.fieldKs.k9;
    if (w.dogs.empty()) return;

    const K9KillstreakValues* cfg =
        (ctx.extras.world && ctx.extras.world->values()) ? &ctx.extras.world->values()->killstreaks.k9 : nullptr;
    const float maxDur = cfg ? std::max(cfg->duration, 1.0f) : 30.0f;

    int ownCount = 0;
    float maxRem = 0.0f;
    for (const FriendlyK9& dog : w.dogs) {
        if (dog.health <= 0.0f) continue;
        if (!ksK9Own(dog.owner, ctx.extras.coopActive, ctx.extras.ownSlot)) continue;
        ++ownCount;
        maxRem = std::max(maxRem, dog.remaining);
    }
    if (ownCount > 0) {
        const std::string label = T("events.k9_unit", "K9 Unit");
        const std::string right = std::to_string(ownCount) + "x · " +
                                  std::to_string(std::max(0, static_cast<int>(std::ceil(maxRem)))) + " s";
        const float ratio = std::clamp(maxRem / maxDur, 0.0f, 1.0f);
        ctx.hud.drawLeftStatusBar("streak_k9", label, right, ratio, Color{56, 212, 255, 255}, ctx.m, ctx.smallFont);
    }

    // Subtle on-screen friendly "K9" chevron tag above nearby friendly dogs so players identify allies at a glance.
    const float fw = static_cast<float>(ctx.width);
    const float fh = static_cast<float>(ctx.height);
    if (fw <= 1.0f || fh <= 1.0f) return;
    const float aspect = fw / std::max(fh, 1.0f);
    const float halfTan = std::tan(degToRad(ctx.camera.fovDeg) * 0.5f);
    const Mat4 camPose = cameraTransform(ctx.camera);
    const Vec3 rightV{camPose.m[0], camPose.m[1], camPose.m[2]};
    const Vec3 upV{camPose.m[4], camPose.m[5], camPose.m[6]};
    const Vec3 fwdV{camPose.m[8], camPose.m[9], camPose.m[10]};

    const float m = ctx.m;
    const float sz = 0.64f * ctx.smallFont;
    for (const FriendlyK9& dog : w.dogs) {
        if (dog.health <= 0.0f) continue;
        const Vec3 tagWorld = dog.pos + Vec3{0.0f, 1.32f, 0.0f};
        const Vec3 d = tagWorld - ctx.camera.eye;
        const float depth = dot(d, fwdV);
        if (depth <= 0.4f || depth > 45.0f) continue;
        const float nx = 0.5f + 0.5f * dot(d, rightV) / (depth * halfTan * std::max(aspect, 0.1f));
        const float ny = 0.5f - 0.5f * dot(d, upV) / (depth * halfTan);
        if (nx < 0.04f || nx > 0.96f || ny < 0.05f || ny > 0.93f) continue;
        const float sx = nx * fw;
        const float sy = ny * fh;
        const std::string tag = T("events.k9_tag", "K9");
        const float tw = ctx.hud.textWidth(tag, sz);
        const float alpha = std::clamp(1.1f - depth / 45.0f, 0.35f, 0.92f);
        ctx.hud.text(tag, sx - 0.5f * tw, sy - sz * 0.5f, sz, withAlpha(Color{88, 228, 255, 255}, alpha));
    }
}

bool ksK9HudActive(KillstreakKind kind, const HudContext& ctx) {
    if (kind != KillstreakKind::K9Unit) return false;
    for (const FriendlyK9& dog : ctx.s.fieldKs.k9.dogs) {
        if (dog.health > 0.0f && ksK9Own(dog.owner, ctx.extras.coopActive, ctx.extras.ownSlot)) return true;
    }
    return false;
}

// ---------------------------------------------------------------------------------------------------------------------
// Procedural Audio Synthesis (48 kHz mono float PCM, matching client/audio.cpp AUDIO_SAMPLE_RATE)
// ---------------------------------------------------------------------------------------------------------------------

namespace {

// client/audio.cpp plays generated buffers at 48000 Hz.
constexpr double K9_RATE = 48000.0;
constexpr double K9_TWO_PI = 6.283185307179586;

// Single canine bark burst with pitch sweep, vocal tract formants, and throaty noise.
double barkSample(double u, double dur, double baseF0, double formant1, double formant2, double noiseVal, double grit) {
    if (u < 0.0 || u > dur) return 0.0;
    const double env = std::pow(std::sin(3.141592653589793 * u / dur), 0.65) * std::exp(-u * 4.5);
    const double f0 = baseF0 * (1.28 - 0.52 * (u / dur));
    const double glottal = 0.65 * std::sin(K9_TWO_PI * f0 * u) + 0.35 * std::sin(K9_TWO_PI * 2.0 * f0 * u) +
                           0.20 * std::sin(K9_TWO_PI * 3.0 * f0 * u);
    const double f1 = std::sin(K9_TWO_PI * formant1 * u);
    const double f2 = std::sin(K9_TWO_PI * formant2 * u);
    const double vocal = glottal * (0.55 + 0.45 * f1 + 0.25 * f2);
    const double snarl = grit * noiseVal * (0.6 + 0.4 * std::sin(K9_TWO_PI * 52.0 * u));
    return env * (0.72 * vocal + 0.38 * snarl);
}

void genK9BarkEnemy(SoundPcm& out) {
    constexpr double DUR = 0.48;
    const int n = static_cast<int>(DUR * K9_RATE);
    out.channels = 1;
    out.data.resize(static_cast<std::size_t>(n));
    LcgNoise rng(0x4B39B101u);
    double lp = 0.0;
    for (int i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / K9_RATE;
        const double rawNoise = rng.next();
        lp += 0.22 * (rawNoise - lp);
        // Aggressive double bark ("WOLF-WOLF!")
        const double b1 = barkSample(t - 0.01, 0.16, 215.0, 520.0, 1280.0, lp, 0.78);
        const double b2 = barkSample(t - 0.22, 0.19, 195.0, 490.0, 1180.0, lp, 0.85);
        out.data[static_cast<std::size_t>(i)] = static_cast<float>(std::tanh(1.5 * (b1 + b2)) * fadeInOut(t, DUR, 0.004, 0.03));
    }
    normalizePcm(out.data, 0.90f);
}

void genK9Growl(SoundPcm& out) {
    constexpr double DUR = 0.42;
    const int n = static_cast<int>(DUR * K9_RATE);
    out.channels = 1;
    out.data.resize(static_cast<std::size_t>(n));
    LcgNoise rng(0x4B39C202u);
    double lp = 0.0;
    for (int i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / K9_RATE;
        lp += 0.14 * (rng.next() - lp);
        const double rattle = 0.55 + 0.45 * std::sin(K9_TWO_PI * (36.0 + 10.0 * t) * t);
        const double bass = 0.55 * std::sin(K9_TWO_PI * (92.0 + 25.0 * t) * t) +
                            0.35 * std::sin(K9_TWO_PI * (184.0 + 40.0 * t) * t) +
                            0.22 * std::sin(K9_TWO_PI * 310.0 * t);
        const double env = fadeInOut(t, DUR, 0.03, 0.09);
        out.data[static_cast<std::size_t>(i)] = static_cast<float>(std::tanh(1.4 * (bass * rattle + 0.75 * lp * rattle)) * env);
    }
    normalizePcm(out.data, 0.86f);
}

void genK9Bite(SoundPcm& out) {
    constexpr double DUR = 0.20;
    const int n = static_cast<int>(DUR * K9_RATE);
    out.channels = 1;
    out.data.resize(static_cast<std::size_t>(n));
    LcgNoise rng(0x4B39D303u);
    double hp = 0.0, prev = 0.0;
    for (int i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / K9_RATE;
        const double noise = rng.next();
        hp = 0.82 * (hp + noise - prev);
        prev = noise;
        // Jaw snap transient + meaty crunch + brief snarl
        const double snap = std::exp(-t * 85.0) * (0.8 * hp + 0.5 * std::sin(K9_TWO_PI * 1650.0 * t));
        const double crunch = std::exp(-std::max(t - 0.015, 0.0) * 28.0) * (t > 0.015 ? 0.65 * noise : 0.0);
        const double thud = std::exp(-t * 32.0) * 0.55 * std::sin(K9_TWO_PI * 145.0 * t);
        out.data[static_cast<std::size_t>(i)] = static_cast<float>(std::tanh(1.6 * (snap + crunch + thud)) * fadeInOut(t, DUR, 0.001, 0.02));
    }
    normalizePcm(out.data, 0.92f);
}

void genK9DeployWhistle(SoundPcm& out) {
    constexpr double DUR = 0.68;
    const int n = static_cast<int>(DUR * K9_RATE);
    out.channels = 1;
    out.data.resize(static_cast<std::size_t>(n));
    LcgNoise rng(0x4B39E404u);
    double lp = 0.0;
    for (int i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / K9_RATE;
        lp += 0.25 * (rng.next() - lp);
        // Tactical handler two-note whistle (0.00..0.28 s) + eager K9 unit double-bark (0.30..0.66 s)
        double whistle = 0.0;
        if (t < 0.27) {
            const double wEnv = fadeInOut(t, 0.27, 0.012, 0.035);
            const double freq = t < 0.12 ? (2150.0 + 480.0 * (t / 0.12)) : (2630.0 + 340.0 * ((t - 0.12) / 0.15));
            const double vibr = 1.0 + 0.014 * std::sin(K9_TWO_PI * 26.0 * t);
            whistle = wEnv * (0.62 * std::sin(K9_TWO_PI * freq * vibr * t) + 0.14 * lp);
        }
        const double b1 = barkSample(t - 0.29, 0.14, 270.0, 620.0, 1480.0, lp, 0.45);
        const double b2 = barkSample(t - 0.46, 0.16, 295.0, 660.0, 1540.0, lp, 0.42);
        out.data[static_cast<std::size_t>(i)] = static_cast<float>(std::tanh(1.25 * (whistle + 0.85 * (b1 + b2))) * fadeInOut(t, DUR, 0.004, 0.03));
    }
    normalizePcm(out.data, 0.90f);
}

void genK9BarkFriendly(SoundPcm& out) {
    constexpr double DUR = 0.34;
    const int n = static_cast<int>(DUR * K9_RATE);
    out.channels = 1;
    out.data.resize(static_cast<std::size_t>(n));
    LcgNoise rng(0x4B39F505u);
    double lp = 0.0;
    for (int i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / K9_RATE;
        lp += 0.24 * (rng.next() - lp);
        const double b = barkSample(t - 0.01, 0.17, 275.0, 640.0, 1520.0, lp, 0.40);
        out.data[static_cast<std::size_t>(i)] = static_cast<float>(std::tanh(1.3 * b) * fadeInOut(t, DUR, 0.004, 0.03));
    }
    normalizePcm(out.data, 0.86f);
}

void genK9Whine(SoundPcm& out) {
    constexpr double DUR = 0.36;
    const int n = static_cast<int>(DUR * K9_RATE);
    out.channels = 1;
    out.data.resize(static_cast<std::size_t>(n));
    LcgNoise rng(0x4B39A606u);
    double lp = 0.0;
    for (int i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / K9_RATE;
        lp += 0.20 * (rng.next() - lp);
        const double f = 680.0 * std::exp(-t * 2.6) + 210.0;
        const double env = fadeInOut(t, DUR, 0.015, 0.14) * std::exp(-t * 2.8);
        const double tone = 0.72 * std::sin(K9_TWO_PI * f * t) + 0.28 * std::sin(K9_TWO_PI * 2.0 * f * t) + 0.15 * lp;
        out.data[static_cast<std::size_t>(i)] = static_cast<float>(std::tanh(1.2 * tone) * env);
    }
    normalizePcm(out.data, 0.82f);
}

} // namespace

bool generateTrackSoundKsK9(SoundId sound, SoundPcm& out) {
    switch (sound) {
    case SoundId::K9BarkEnemy: genK9BarkEnemy(out); return true;
    case SoundId::K9Growl: genK9Growl(out); return true;
    case SoundId::K9Bite: genK9Bite(out); return true;
    case SoundId::K9DeployWhistle: genK9DeployWhistle(out); return true;
    case SoundId::K9BarkFriendly: genK9BarkFriendly(out); return true;
    case SoundId::K9Whine: genK9Whine(out); return true;
    default: return false;
    }
}

bool playTrackEventKsK9(const Event& e, const SoundEventContext& ctx) {
    const bool occ = ctx.occluded(e.pos);
    switch (e.kind) {
    case EventKind::K9Bark:
        if (e.value == 1) {
            // Friendly K9 Unit deployment whistle + pack bark (non-spatial for caller so it feels punchy)
            const bool own = (ctx.ownSlot < 0 || e.player == ctx.ownSlot);
            ctx.audio.play(SoundId::K9DeployWhistle, own ? nullptr : &e.pos, 0.96f, ctx.pitch(0.03f), e.delay,
                           own ? false : occ);
        } else if (e.value == 2) {
            ctx.audio.play(SoundId::K9BarkFriendly, &e.pos, 0.78f * e.strength, ctx.pitch(0.08f), e.delay, occ);
        } else if (e.value == 3) {
            ctx.audio.play(SoundId::K9Growl, &e.pos, 0.92f, ctx.pitch(0.07f), e.delay, occ);
        } else {
            ctx.audio.play(SoundId::K9BarkEnemy, &e.pos, 0.94f, ctx.pitch(0.08f), e.delay, occ);
        }
        return true;
    case EventKind::K9Bite:
        ctx.audio.play(SoundId::K9Bite, &e.pos, std::clamp(e.strength, 0.45f, 1.0f), ctx.pitch(0.09f), e.delay, occ);
        return true;
    case EventKind::K9Whine:
        ctx.audio.play(SoundId::K9Whine, &e.pos, 0.82f, ctx.pitch(0.08f), e.delay, occ);
        return true;
    default:
        return false;
    }
}

} // namespace milly
