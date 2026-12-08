#include "client/weapons/builder.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace milly {

// ---------------------------------------------------------------------------
// 23. Barrett M82A1 (.50 BMG Semi-Auto Anti-Materiel Sniper Rifle)
//     Calibrated from level-rotated 90-deg side profile + 3/4 reference:
//     Total length 144.0 cm (z = -0.394 .. +1.032 m), stowed H = 30.8 cm
//     (y = -0.132 .. +0.170 m), bore BARREL_Y = +0.028 m, default 8x scope
//     sightHeight = +0.124 m.
//     Features: monolithic slab-sided stamped steel upper receiver, open rear
//     monopod stock frame with canted sorbothane recoil buttpad, trapezoidal
//     angled magwell shroud, A2-style pistol grip & curved trigger guard,
//     massive 10-round .50 BMG ribbed box magazine, right-side ejection port
//     & reciprocating heavy charging handle, left-side folded wire-and-grip
//     carry handle, perforated barrel shroud (2x7 oval cooling slots per side),
//     folded front & rear backup iron sights, integral telescoping perforated
//     M60 bipod (stows rearward cleanly, splays +/-17 deg in X-Y when deployed),
//     29" fluted .50 BMG barrel, iconic symmetrical swept-back dual-chamber
//     arrowhead tank brake, skeletonized elevated Picatinny riser & built-in
//     8x tactical scope with flip-up lens caps, plus M82A1 CQ Carbine Kit &
//     Raufoss Mk 211 Anti-Materiel Kit.
// ---------------------------------------------------------------------------

namespace m82_parts {
constexpr float BARREL_Y = 0.028f;

// Local attachment mount points
constexpr Vec3 OPTIC{0.0f, 0.076f, 0.038f};
constexpr Vec3 UNDERBARREL{0.0f, -0.012f, 0.365f};
constexpr Vec3 STOCK{0.0f, 0.012f, -0.200f};
constexpr Vec3 GRIP{0.0f, -0.082f, -0.084f};
constexpr Vec3 TRIGGER{0.0f, -0.048f, -0.016f};
constexpr Vec3 MAGAZINE{0.0f, -0.036f, 0.100f};
constexpr Vec3 AMMO_TAG{-0.0292f, 0.026f, 0.095f};
constexpr Vec3 CHARM{-0.0280f, 0.024f, -0.140f};

// Authentic Barrett M82A1 parkerized gunmetal palette
constexpr unsigned int M82_STEEL = 0x32373E;   // matte parkerized steel receiver & shroud
constexpr unsigned int M82_DARK = 0x22262B;    // darker parkerized lower, mag & brake
constexpr unsigned int RAUFOSS_GRN = 0x4A6B38; // Mk 211 Raufoss AP identification green
} // namespace m82_parts

void buildBarrettM82(const EquippedParts& t, const WeaponPose& pose, WeaponModel& model) {
    WeaponBuilder b{model};

    // --- 0. Materials & 41-skin camo wiring (never raw darken on camoed colors!) ---
    const bool camoed = t.model(Slot::Cosmetic) == "camo";
    unsigned int bodyCol = m82_parts::M82_STEEL;
    unsigned int lowerCol = m82_parts::M82_DARK;
    unsigned int shroudCol = m82_parts::M82_STEEL;
    unsigned int stockCol = m82_parts::M82_STEEL;
    unsigned int trimCol = 0x282C32;
    unsigned int gripCol = RUBBER;
    if (camoed) {
        const unsigned int light = t.colorOf(Slot::Cosmetic, m82_parts::M82_STEEL);
        const unsigned int dark = darken(light, 0.72f);
        b.applyCamo(light, dark, t.pattern());
        bodyCol = light;
        lowerCol = dark;
        shroudCol = b.tone(light, 0.94f);
        stockCol = b.tone(light, 0.88f);
        trimCol = b.tone(dark, 0.88f);
        gripCol = b.tone(dark, 0.86f);
    }

    const std::string& conv = t.model(Slot::ConversionKit);
    const bool cq = conv == "m82_cq";
    const bool ap = conv == "m82_ap";
    const std::string& stock = t.model(Slot::Stock);
    const std::string& grip = t.model(Slot::Grip);
    const std::string& optic = t.model(Slot::Optic);
    const std::string& ub = t.model(Slot::Underbarrel);
    const std::string& side = t.model(Slot::SideRail);
    const std::string& barrel = t.model(Slot::Barrel);
    const std::string& muzzle = t.model(Slot::Muzzle);
    const std::string& mag = t.model(Slot::Magazine);
    const bool stdStock = stock.empty();

    // --- 1. Massive Slab-Sided Stamped Steel Upper Receiver (-0.365 .. +0.255) ---
    // Terminate rear receiver cleanly at -0.200 when aftermarket stock is mounted or stockVisible == false.
    const float upperBack = (stdStock && pose.stockVisible) ? -0.365f : -0.200f;
    const float upperFront = 0.255f;
    const float upperLen = upperFront - upperBack;
    const float upperMid = 0.5f * (upperBack + upperFront);
    const PartBox upper = b.steel({0.0f, 0.028f, upperMid}, {0.056f, 0.060f, upperLen}, bodyCol);

    // Subtle folded sheet-steel top crown & lower flank stiffener bead (proud >= 0.8 mm -> 0 Z-fight)
    b.steel({0.0f, 0.0588f, upperMid}, {0.044f, 0.0024f, upperLen - 0.012f}, trimCol, Mat4{}, Shape::Box);
    for (float sx : {-1.0f, 1.0f}) {
        b.steel({sx * 0.0284f, 0.0045f, upperMid}, {0.0014f, 0.0055f, upperLen - 0.018f}, trimCol, Mat4{}, Shape::Box);
    }

    // Heavy cross-receiver takedown pins & rear retaining pin (bare steel)
    b.cylinderX({0.0f, 0.008f, -0.114f}, 0.0095f, 0.0588f, PIN, InstanceKind::WeaponBare);
    b.cylinderX({0.0f, 0.008f, 0.226f}, 0.0095f, 0.0588f, PIN, InstanceKind::WeaponBare);
    if (stdStock && pose.stockVisible) {
        b.cylinderX({0.0f, 0.018f, -0.344f}, 0.0090f, 0.0584f, PIN, InstanceKind::WeaponBare);
    }

    // Raufoss Mk 211 Anti-Materiel Kit: reinforced upper receiver side stiffener ribs
    if (ap) {
        for (float sx : {-1.0f, 1.0f}) {
            b.steel({sx * 0.0294f, 0.042f, -0.010f}, {0.0032f, 0.012f, 0.310f}, lowerCol);
        }
    }

    // Right-side (+X) large rectangular ejection port, bright machined bolt & reciprocating charging handle
    const float boltStroke = 0.075f * std::max(pose.bolt, pose.chargingHandle);
    model.ejectionPort = {0.032f, 0.026f, 0.128f};
    // Recessed black port opening (outer face at +0.0290, 1.0 mm proud of +0.0280 receiver wall -> 0 Z-fight)
    b.part({0.0282f, 0.027f, 0.128f}, {0.0016f, 0.028f, 0.132f}, BLACK, Mat4{}, InstanceKind::Normal);
    // Reciprocating bright steel bolt carrier inside port (outer face at +0.0306 -> 1.6 mm proud of black port)
    b.bare({0.0294f, 0.027f, 0.136f - boltStroke}, {0.0024f, 0.020f, 0.082f}, BOLT_METAL, Mat4{}, Shape::Box);
    // Heavy right-side reciprocating charging handle shaft & knurled cylindrical knob
    const float chZ = 0.156f - boltStroke;
    b.steel({0.033f, 0.025f, chZ}, {0.014f, 0.009f, 0.011f}, DARK);
    b.cylinderX({0.041f, 0.025f, chZ}, 0.0150f, 0.012f, DARK);
    b.cylinderX({0.0475f, 0.025f, chZ}, 0.0110f, 0.003f, PIN, InstanceKind::WeaponBare);
    const Vec3 chPos{0.042f, 0.025f, chZ};

    // --- 2. Perforated Barrel Shroud / Handguard (+0.255 .. shroudFront) ---
    // Heavy junction seam collar joining solid upper receiver to barrel shroud
    b.steel({0.0f, 0.027f, upperFront}, {0.0585f, 0.0625f, 0.014f}, lowerCol);

    const float shroudLen = cq ? 0.220f : 0.300f;
    const PartBox shroud = b.inFrontOf(upper, {0.054f, 0.060f, shroudLen}, shroudCol, {0.0f, -0.0020f, 0.0f});
    const float shroudFront = shroud.front();

    // Two rows of oval/oblong cooling slots on BOTH left (-X) and right (+X) shroud flanks (7 per row, 5 on CQ)
    const int slotCount = cq ? 5 : 7;
    const float slotZStart = upperFront + 0.030f;
    const float slotZEnd = shroudFront - 0.034f;
    const float slotStep = (slotCount > 1) ? (slotZEnd - slotZStart) / static_cast<float>(slotCount - 1) : 0.0f;
    for (int i = 0; i < slotCount; ++i) {
        const float sz = slotZStart + slotStep * static_cast<float>(i);
        for (float sx : {-1.0f, 1.0f}) {
            // Outer face at +/-0.0284 vs shroud wall +/-0.0270 -> 1.4 mm proud, 0.4 mm embedded -> 0 Z-fight!
            b.part({sx * 0.0275f, 0.037f, sz}, {0.0018f, 0.0115f, 0.022f}, BLACK, Mat4{}, InstanceKind::Normal,
                   Shape::Bevel);
            b.part({sx * 0.0275f, 0.010f, sz}, {0.0018f, 0.0115f, 0.022f}, BLACK, Mat4{}, InstanceKind::Normal,
                   Shape::Bevel);
        }
        // Top heat-vent slots (skip frontmost slot under folded front backup sight)
        if (i < slotCount - 1) {
            b.part({0.0f, 0.0566f, sz}, {0.018f, 0.0018f, 0.018f}, BLACK, Mat4{}, InstanceKind::Normal, Shape::Bevel);
        }
    }
    // Front shroud nose bushing & stepped steel barrel sleeve ring
    b.cylinderZ({0.0f, m82_parts::BARREL_Y, shroudFront + 0.004f}, 0.038f, 0.012f, DARK);
    b.cylinderZ({0.0f, m82_parts::BARREL_Y, shroudFront + 0.011f}, 0.034f, 0.005f, STEEL);

    // Folded low-profile backup iron sights (rear on receiver behind scope riser, front on shroud nose)
    // Rear folded sight (-0.132 .. -0.100, top +0.070 -> clears all optics!)
    b.steel({0.0f, 0.062f, -0.116f}, {0.022f, 0.009f, 0.028f}, DARK);
    b.steel({0.0f, 0.068f, -0.124f}, {0.016f, 0.006f, 0.022f}, STEEL, rotationX(0.18f));
    b.cylinderX({0.0f, 0.064f, -0.110f}, 0.0055f, 0.0245f, PIN, InstanceKind::WeaponBare);
    // Front folded flip-up sight near shroud tip (top +0.066 -> clears all optics!)
    const float frontSightZ = shroudFront - 0.032f;
    b.steel({0.0f, 0.060f, frontSightZ}, {0.020f, 0.008f, 0.028f}, DARK);
    b.steel({0.0f, 0.065f, frontSightZ - 0.004f}, {0.013f, 0.004f, 0.022f}, STEEL);
    b.cylinderX({0.0f, 0.061f, frontSightZ + 0.008f}, 0.0050f, 0.0225f, PIN, InstanceKind::WeaponBare);

    // --- 3. Rear Monopod Stock Frame & Thick Canted Recoil Buttpad ---
    if (pose.stockVisible) {
        if (stdStock) {
            // Open rectangular rear monopod / hand-hook frame (clean hollow window -0.340 .. -0.244!)
            b.steel({0.0f, -0.033f, -0.350f}, {0.044f, 0.074f, 0.018f}, stockCol); // rear vertical frame spine
            b.steel({0.0f, -0.062f, -0.296f}, {0.040f, 0.016f, 0.120f}, stockCol); // lower horizontal hand-rest bar
            b.polymer({0.0f, -0.071f, -0.296f}, {0.036f, 0.005f, 0.104f}, RUBBER); // rubber bag-rider sole
            b.strut({0.0f, -0.060f, -0.242f}, {0.0f, 0.002f, -0.224f}, 0.040f, 0.016f, stockCol); // angled front strut
            // Rear steel buttplate mount + thick canted sorbothane rubber recoil pad
            const Mat4 padTilt = rotationX(-0.14f);
            b.steel({0.0f, -0.012f, -0.362f}, {0.052f, 0.130f, 0.010f}, DARK, padTilt);
            b.polymer({0.0f, -0.012f, -0.376f}, {0.056f, 0.136f, 0.024f}, RUBBER, padTilt);
            // 4 crisp horizontal rubber traction ribs on back face of buttpad
            for (int i = 0; i < 4; ++i) {
                const float dy = -0.042f + 0.028f * static_cast<float>(i);
                const Vec3 ribPos = Vec3{0.0f, -0.012f, -0.376f} +
                                    transformDirection(padTilt, {0.0f, dy, -0.0132f});
                b.part(ribPos, {0.048f, 0.007f, 0.003f}, BLACK, padTilt, InstanceKind::WeaponPolymer);
            }
        } else if (stock == "no_stock") {
            b.behind(upper, {0.052f, 0.056f, 0.016f}, DARK);
            b.polymer({0.0f, 0.028f, upperBack - 0.020f}, {0.050f, 0.054f, 0.014f}, RUBBER);
            b.cylinderZ({0.0f, 0.028f, upperBack - 0.029f}, 0.014f, 0.006f, PIN, InstanceKind::WeaponBare);
        } else {
            b.behind(upper, {0.050f, 0.056f, 0.018f}, DARK);
            b.setBasis(offsetBox(M4_STOCK, m82_parts::STOCK));
            drawStock(b, stock, stockCol);
            b.resetBasis();
        }
    }

    // --- 4. Lower Receiver & Iconic Angled Trapezoidal Magwell Shroud ---
    // Rear trigger housing (-0.110 .. +0.024) + angled rear transition bevel behind pistol grip
    b.steel({0.0f, -0.017f, -0.043f}, {0.050f, 0.034f, 0.134f}, lowerCol);
    b.wedge({0.0f, -0.017f, -0.122f}, {0.049f, 0.032f, 0.028f}, lowerCol, rotationX(PI) * rotationY(PI));
    // Left-side (-X) rotary thumb safety selector above pistol grip
    b.cylinderX({-0.0265f, -0.014f, -0.056f}, 0.011f, 0.006f, PIN, InstanceKind::WeaponBare);
    b.steel({-0.0285f, -0.014f, -0.065f}, {0.004f, 0.0065f, 0.020f}, DARK, rotationX(-0.32f));

    // Iconic Barrett trapezoidal angled magwell housing (+0.020 .. +0.214):
    // Deep at rear of magwell (y = -0.052), sloping cleanly upward toward shroud front (y = -0.002)
    b.steel({0.0f, -0.016f, 0.104f}, {0.052f, 0.034f, 0.168f}, lowerCol);
    b.wedge({0.0f, -0.043f, 0.102f}, {0.0512f, 0.022f, 0.164f}, lowerCol, rotationX(PI));
    b.wedge({0.0f, -0.015f, 0.200f}, {0.0505f, 0.030f, 0.034f}, lowerCol, rotationX(PI));
    // Magazine catch paddle behind magwell
    b.steel({0.0f, -0.046f, 0.019f}, {0.020f, 0.022f, 0.008f}, DARK);

    // --- 5. Pistol Grip & Curved Trigger Guard ---
    // Solid grip mounting tang docking both default grip & all 4 drawGrip variants with 0 mm gap!
    b.steel({0.0f, -0.037f, -0.084f}, {0.031f, 0.018f, 0.046f}, lowerCol);
    if (grip.empty()) {
        const Mat4 gTilt = rotationX(0.46f);
        b.polymer({0.0f, -0.080f, -0.084f}, {0.033f, 0.096f, 0.043f}, gripCol, gTilt);
        b.polymer({0.0f, -0.080f, -0.084f}, {0.0352f, 0.064f, 0.028f}, b.tone(gripCol, 0.85f), gTilt);
        // A2 finger-groove ridge on frontstrap & flared rubber heel cap
        b.polymer({0.0f, -0.069f, -0.060f}, {0.024f, 0.009f, 0.008f}, gripCol, gTilt);
        b.polymer({0.0f, -0.124f, -0.105f}, {0.036f, 0.010f, 0.046f}, RUBBER, gTilt);
    } else {
        b.setBasis(offsetBox(M4_GRIP, m82_parts::GRIP));
        drawGrip(b, grip, gripCol);
        b.resetBasis();
    }

    // Curved steel trigger guard + trigger + left-side upgraded trigger accent pin
    const unsigned int trigCol = triggerAccentColor(t.model(Slot::Trigger));
    b.arc({0.0f, -0.032f, -0.050f}, {0.0f, -0.084f, -0.017f}, {0.0f, -0.032f, 0.016f}, 0.014f, 0.005f, 10, DARK);
    b.steel({0.0f, -0.047f, -0.016f}, {0.0055f, 0.026f, 0.0065f}, trigCol ? trigCol : DARK, rotationX(-0.22f));
    if (trigCol) {
        b.cylinderX({-0.0265f, -0.018f, -0.016f}, 0.010f, 0.006f, trigCol);
        b.steel({-0.0278f, -0.018f, -0.002f}, {0.004f, 0.0055f, 0.020f}, trigCol, Mat4{}, Shape::Box);
    }

    // --- 6. Massive 10-Round .50 BMG Ribbed Steel Box Magazine & Ammo ---
    const float drop = pose.magDrop;
    const Vec3 magPivot{0.0f, -0.036f, 0.100f};
    const Vec3 magOffset{0.0f, -0.24f * drop, 0.028f * drop};
    const bool magMoving = drop > 1.0e-5f || std::fabs(pose.magTilt) > 1.0e-5f;
    const Mat4 magMat = magMoving ? magReloadTransform(magPivot, magOffset, pose.magTilt) : Mat4{};
    float magH = 0.104f;
    if (mag == "mag_extended") magH = 0.158f;
    else if (mag == "mag_compact") magH = 0.068f;
    const float magTop = -0.024f;
    float magBottom = magTop - magH;
    const float magCenterY = 0.5f * (magTop + magBottom);
    const Mat4 magTilt = rotationX(-0.045f);

    if (!pose.magRemoved) {
        if (magMoving) b.setBasis(magMat);
        b.steel({0.0f, magCenterY, 0.100f}, {0.036f, magH, 0.144f}, lowerCol, magTilt);
        // Two authentic vertical stamped reinforcement ribs on both flanks (1.2 mm proud -> 0 Z-fight)
        for (float rz : {0.064f, 0.130f}) {
            b.steel({0.0f, magCenterY - 0.004f, rz}, {0.0384f, magH - 0.020f, 0.011f}, trimCol, magTilt, Shape::Box);
        }
        // Raufoss Mk 211 AP identification stripe on magazine (follows exact magTilt local axis -> 0 Z-fight)
        if (ap) {
            const float apY = magBottom + 0.028f;
            const float apZ = 0.100f + std::sin(0.045f) * (magCenterY - apY);
            b.steel({0.0f, apY, apZ}, {0.0394f, 0.009f, 0.148f}, m82_parts::RAUFOSS_GRN, magTilt, Shape::Box);
        }
        if (mag == "mag_fast") {
            constexpr unsigned int LOOP_ACCENT = 0xD4682A;
            b.polymer({0.0f, magBottom - 0.007f, 0.102f}, {0.043f, 0.015f, 0.152f}, RUBBER, magTilt);
            b.polymer({0.0f, magBottom - 0.021f, 0.072f}, {0.024f, 0.020f, 0.008f}, LOOP_ACCENT, magTilt);
            b.polymer({0.0f, magBottom - 0.021f, 0.132f}, {0.024f, 0.020f, 0.008f}, LOOP_ACCENT, magTilt);
            b.polymer({0.0f, magBottom - 0.031f, 0.102f}, {0.026f, 0.008f, 0.068f}, LOOP_ACCENT, magTilt);
            magBottom -= 0.035f;
        } else {
            // Flared heavy steel floorplate
            b.steel({0.0f, magBottom - 0.004f, 0.102f}, {0.040f, 0.009f, 0.150f}, DARK, magTilt);
        }
        if (t.has(Slot::Ammo)) {
            const unsigned int ammoCol = t.colorOf(Slot::Ammo, 0xC8A23C);
            const float amY = magTop - magH + 0.014f;
            const float amZ = 0.100f + std::sin(0.045f) * (magCenterY - amY);
            b.polymer({0.0f, amY, amZ}, {0.0396f, 0.010f, 0.148f}, ammoCol, magTilt);
        }
        if (magMoving) b.resetBasis();
    }
    if (t.has(Slot::Ammo)) {
        b.setBasis(offsetBox(M4_AMMO_TAG, m82_parts::AMMO_TAG));
        drawAmmoTag(b, t.colorOf(Slot::Ammo, 0xC8A23C));
        b.resetBasis();
    }

    // --- 7. Folded Carry Handle (-X Left Side, Clear of Top Rail & Scope) ---
    // Heavy saddle clamp hinged at receiver/shroud junction (z = +0.248), folded downward on -X
    b.steel({-0.027f, 0.056f, 0.248f}, {0.015f, 0.012f, 0.024f}, DARK);
    b.cylinderZ({-0.032f, 0.056f, 0.248f}, 0.007f, 0.026f, PIN, InstanceKind::WeaponBare);
    // Steel wire bail dropping vertically along -X, cradling ribbed polymer handle, returning to lower catch
    b.cylinderY({-0.032f, -0.003f, 0.248f}, 0.0062f, 0.120f, DARK);
    b.cylinderZ({-0.032f, -0.062f, 0.203f}, 0.0185f, 0.086f, RUBBER, InstanceKind::WeaponPolymer);
    for (int i = 0; i < 4; ++i) {
        b.cylinderZ({-0.032f, -0.062f, 0.174f + 0.019f * static_cast<float>(i)}, 0.0206f, 0.006f, DARK);
    }
    b.cylinderY({-0.032f, -0.045f, 0.159f}, 0.0062f, 0.036f, DARK);
    b.steel({-0.025f, -0.028f, 0.159f}, {0.016f, 0.009f, 0.012f}, DARK);

    // --- 8. Integral Telescoping Perforated M60 Bipod / Underbarrel ---
    const float bipodZ = shroudFront - 0.110f;
    const float open = std::clamp(pose.bipodRatio, 0.0f, 1.0f);
    Vec3 leftHand{-0.006f, -0.026f, std::min(0.335f, shroudFront - 0.130f)};

    if (ub.empty() || ub == "bipod") {
        // Heavy under-shroud bipod mounting yoke & transverse bare steel hinge axle
        b.steel({0.0f, -0.011f, bipodZ}, {0.048f, 0.018f, 0.030f}, DARK);
        b.cylinderX({0.0f, -0.016f, bipodZ}, 0.011f, 0.056f, PIN, InstanceKind::WeaponBare);
        if (ub == "bipod") {
            // Tactical quick-detach cant lock knob & reinforced clamp lever when bipod attachment is equipped
            b.steel({0.0f, -0.010f, bipodZ - 0.022f}, {0.032f, 0.014f, 0.020f}, STEEL);
            b.cylinderY({0.0f, -0.022f, bipodZ - 0.022f}, 0.014f, 0.012f, PIN, InstanceKind::WeaponBare);
        }
        // Telescoping perforated M60 legs: compact (17.8 cm) stowed rearward clear of carry handle,
        // extending to full 26.5 cm and splaying +/-17 deg in X-Y when deployed!
        const float upperLegLen = cq ? 0.145f : 0.165f;
        const float innerExt = 0.014f + 0.086f * open;
        const float totalLegLen = upperLegLen + innerExt;
        for (float sideX : {-1.0f, 1.0f}) {
            const Mat4 joint = translation({sideX * 0.024f, -0.016f, bipodZ}) *
                               rotationZ(sideX * 0.30f * open) * rotationX(-0.5f * PI * open);
            // Outer perforated steel channel leg
            b.raw(joint * translation({0.0f, 0.0f, -0.5f * upperLegLen}) * scaling({0.014f, 0.017f, upperLegLen}),
                  DARK, InstanceKind::WeaponSteel, Shape::Bevel);
            // 6 perforated circular lightening holes along outer leg flank (0.6 mm proud -> 0 Z-fight)
            for (int h = 0; h < 6; ++h) {
                const float hz = -0.024f - (upperLegLen - 0.046f) * (static_cast<float>(h) / 5.0f);
                b.raw(joint * translation({sideX * 0.0072f, 0.0f, hz}) * rotationZ(0.5f * PI) *
                          scaling({0.0062f, 0.0016f, 0.0062f}),
                      BLACK, InstanceKind::Normal, Shape::Cylinder);
            }
            // Spring locking collar + telescoping notched inner shaft (terminates inside steel foot -> 0 Z-fight)
            b.raw(joint * translation({0.0f, 0.0f, -upperLegLen}) * scaling({0.0175f, 0.0195f, 0.012f}), STEEL,
                  InstanceKind::WeaponSteel, Shape::Bevel);
            b.raw(joint * translation({0.0f, 0.0f, -upperLegLen - 0.5f * innerExt + 0.003f}) *
                      scaling({0.0105f, 0.0115f, innerExt + 0.006f}),
                  STEEL, InstanceKind::WeaponSteel, Shape::Bevel);
            // Hinged flat rectangular skid foot (lies sleek & horizontal both stowed AND deployed!)
            const Mat4 footMat =
                joint * translation({0.0f, 0.0f, -totalLegLen}) * rotationX(0.5f * PI * (1.0f - open));
            b.raw(footMat * scaling({0.034f, 0.044f, 0.008f}), DARK, InstanceKind::WeaponSteel, Shape::Bevel);
            b.raw(footMat * translation({0.0f, 0.0f, -0.0052f}) * scaling({0.030f, 0.040f, 0.0034f}), RUBBER,
                  InstanceKind::WeaponPolymer, Shape::Box);
        }
    } else {
        // Underbarrel rail docked solidly under barrel shroud for handstop / stubby_grip
        const float railMid = std::min(m82_parts::UNDERBARREL.z, shroudFront - 0.085f);
        b.steel({0.0f, -0.008f, railMid}, {0.024f, 0.011f, 0.130f}, DARK);
        b.setBasis(offsetBox(M4_UNDERBARREL, {0.0f, m82_parts::UNDERBARREL.y, railMid}));
        leftHand = b.point(drawUnderbarrel(b, model, ub, pose.bipodRatio, lowerCol));
        b.resetBasis();
    }

    // --- 9. 29" Heavy Fluted .50 BMG Barrel & Iconic Swept-Back Arrowhead Muzzle Brake ---
    float barrelLen = cq ? 0.270f : (ap ? 0.432f : 0.392f);
    float barrelDia = ap ? 0.031f : 0.027f;
    if (barrel == "barrel_short") barrelLen *= 0.72f;
    else if (barrel == "barrel_long") barrelLen *= 1.18f;
    else if (barrel == "barrel_heavy") {
        barrelLen *= 1.06f;
        barrelDia = 0.034f;
    } else if (barrel == "barrel_carbon") {
        barrelDia = 0.0285f;
    }

    const float barrelStart = shroudFront - 0.008f;
    const float barrelEnd = barrelStart + barrelLen;
    const unsigned int barrelCol = (barrel == "barrel_carbon") ? 0x202328 : lowerCol;
    // Heavy breech recoil collar tapering cleanly into fluted barrel
    b.frustumZ({0.0f, m82_parts::BARREL_Y, shroudFront + 0.024f}, barrelDia + 0.007f, barrelDia, 0.036f, lowerCol);
    b.cylinderZ({0.0f, m82_parts::BARREL_Y, barrelStart + 0.5f * barrelLen}, barrelDia, barrelLen, barrelCol);

    // 4 longitudinal barrel fluting channels (0.45 mm proud -> crisp highlights, 0 Z-fight)
    {
        const float fFrom = shroudFront + 0.048f;
        const float fTo = barrelEnd - 0.026f;
        if (fTo > fFrom + 0.040f) {
            const float fMid = 0.5f * (fFrom + fTo);
            const float fLen = fTo - fFrom;
            const float r = 0.5f * barrelDia + 0.00045f;
            b.part({r, m82_parts::BARREL_Y, fMid}, {0.0018f, 0.0055f, fLen}, BLACK, Mat4{}, InstanceKind::Normal);
            b.part({-r, m82_parts::BARREL_Y, fMid}, {0.0018f, 0.0055f, fLen}, BLACK, Mat4{}, InstanceKind::Normal);
            b.part({0.0f, m82_parts::BARREL_Y + r, fMid}, {0.0055f, 0.0018f, fLen}, BLACK, Mat4{},
                   InstanceKind::Normal);
            b.part({0.0f, m82_parts::BARREL_Y - r, fMid}, {0.0055f, 0.0018f, fLen}, BLACK, Mat4{},
                   InstanceKind::Normal);
        }
    }

    // Barrel variant & conversion kit visual cues
    if (barrel == "barrel_carbon") {
        for (int i = 0; i < 3; ++i) {
            const float rz = shroudFront + 0.075f + 0.080f * static_cast<float>(i);
            if (rz < barrelEnd - 0.035f) {
                b.cylinderZ({0.0f, m82_parts::BARREL_Y, rz}, barrelDia + 0.0028f, 0.0055f, BOLT_METAL,
                            InstanceKind::WeaponBare);
            }
        }
    } else if (barrel == "barrel_heavy") {
        for (int i = 0; i < 2; ++i) {
            const float rz = shroudFront + 0.095f + 0.110f * static_cast<float>(i);
            if (rz < barrelEnd - 0.045f) {
                b.cylinderZ({0.0f, m82_parts::BARREL_Y, rz}, barrelDia + 0.0045f, 0.012f, DARK);
            }
        }
    }
    if (ap) {
        // Raufoss Mk 211 high-pressure barrel collar + signature green & silver AP bands
        b.cylinderZ({0.0f, m82_parts::BARREL_Y, shroudFront + 0.036f}, barrelDia + 0.010f, 0.044f, DARK);
        b.cylinderZ({0.0f, m82_parts::BARREL_Y, shroudFront + 0.030f}, barrelDia + 0.0116f, 0.009f,
                    m82_parts::RAUFOSS_GRN);
        b.cylinderZ({0.0f, m82_parts::BARREL_Y, shroudFront + 0.045f}, barrelDia + 0.0116f, 0.006f, BOLT_METAL,
                    InstanceKind::WeaponBare);
    }

    // Iconic Barrett M82A1 Symmetrical Dual-Chamber Arrowhead Muzzle Brake (W=7.4 cm, H=4.6 cm, L=10.0 cm)
    if (muzzle.empty()) {
        const float bz = barrelEnd;
        // Rear hex jam-nut & barrel mounting collar
        b.cylinderZ({0.0f, m82_parts::BARREL_Y, bz + 0.004f}, barrelDia + 0.008f, 0.014f, DARK);
        b.cylinderZ({0.0f, m82_parts::BARREL_Y, bz + 0.002f}, barrelDia + 0.010f, 0.005f, PIN,
                    InstanceKind::WeaponBare);
        // Central bore spine (runs cleanly through both chambers, never coplanar with top/bottom caps)
        b.steel({0.0f, m82_parts::BARREL_Y, bz + 0.052f}, {0.028f, 0.032f, 0.088f}, lowerCol);
        // Top & bottom arrowhead cap plates (wider middle, narrower nose) + swept arrowhead chevron side wings!
        for (float sy : {-1.0f, 1.0f}) {
            const float capY = m82_parts::BARREL_Y + sy * 0.0188f;
            b.steel({0.0f, capY, bz + 0.052f}, {0.064f, 0.0082f, 0.088f}, lowerCol);
            // Swept-back arrowhead outer chevron wings on +/-X (tapers narrower forward in view_top!)
            for (float sx : {-1.0f, 1.0f}) {
                b.steel({sx * 0.027f, capY, bz + 0.050f}, {0.016f, 0.0074f, 0.084f}, lowerCol,
                        rotationY(-sx * 0.16f));
            }
        }
        // Three transverse baffle walls (rear, center, front nose) — rear/center full 7.4 cm arrowhead width,
        // front nose tapered to 6.2 cm for unmistakable swept-back arrowhead silhouette in view_top!
        b.steel({0.0f, m82_parts::BARREL_Y, bz + 0.014f}, {0.074f, 0.045f, 0.013f}, lowerCol);
        b.steel({0.0f, m82_parts::BARREL_Y, bz + 0.052f}, {0.070f, 0.045f, 0.012f}, lowerCol);
        b.steel({0.0f, m82_parts::BARREL_Y, bz + 0.089f}, {0.060f, 0.045f, 0.015f}, lowerCol);
        // Two deep dark hollow lateral blast baffle chambers (inset cleanly between walls & caps -> 0 Z-fight!)
        b.part({0.0f, m82_parts::BARREL_Y, bz + 0.033f}, {0.054f, 0.028f, 0.024f}, BLACK, Mat4{}, InstanceKind::Normal);
        b.part({0.0f, m82_parts::BARREL_Y, bz + 0.070f}, {0.050f, 0.028f, 0.024f}, BLACK, Mat4{}, InstanceKind::Normal);
        // Deep .50 BMG front bore crown & exit hole
        b.cylinderZ({0.0f, m82_parts::BARREL_Y, bz + 0.0972f}, 0.022f, 0.003f, DARK);
        b.cylinderZ({0.0f, m82_parts::BARREL_Y, bz + 0.0985f}, 0.0185f, 0.0025f, BLACK, InstanceKind::Normal);
        model.muzzle = {0.0f, m82_parts::BARREL_Y, bz + 0.099f};
    } else {
        b.setBasis(offsetBox({0.0f, 0.010f, barrelEnd}, {0.0f, m82_parts::BARREL_Y, barrelEnd}, 1.25f));
        model.muzzle = b.point({0.0f, 0.010f, drawMuzzle(b, muzzle, barrelEnd)});
        b.resetBasis();
    }

    // --- 10. Skeletonized Elevated Picatinny Riser & Built-in 8x Tactical Scope ---
    // Iconic elevated skeletonized rail bridge (-0.058 .. +0.122, 4 genuine open air cutouts!)
    b.steel({0.0f, 0.0600f, 0.032f}, {0.025f, 0.0046f, 0.180f}, DARK);
    b.steel({0.0f, 0.0735f, 0.032f}, {0.023f, 0.0052f, 0.180f}, DARK);
    drawRailNotches(b, 0.0772f, -0.052f, 0.114f, 0.019f);
    for (float pz : {-0.050f, -0.008f, 0.034f, 0.076f, 0.115f}) {
        b.steel({0.0f, 0.0668f, pz}, {0.021f, 0.0135f, 0.012f}, DARK);
    }

    if (optic.empty()) {
        const float sy = 0.124f;
        const float tz = 0.042f; // turret centerline
        // 34mm main tube + conical flared objective bell + 56mm objective housing + recessed lens
        b.cylinderZ({0.0f, sy, 0.044f}, 0.034f, 0.214f, DARK);
        b.frustumZ({0.0f, sy, 0.172f}, 0.034f, 0.056f, 0.048f, DARK);
        b.cylinderZ({0.0f, sy, 0.217f}, 0.058f, 0.046f, DARK);
        b.cylinderZ({0.0f, sy, 0.238f}, 0.0596f, 0.005f, STEEL); // front objective retaining ring
        b.cylinderZ({0.0f, sy, 0.2405f}, 0.049f, 0.003f, GLASS, InstanceKind::Glass);
        // Flipped-up front Butler-Creek lens cap hinged on top of objective bell (matches reference!)
        b.steel({0.0f, sy + 0.029f, 0.226f}, {0.014f, 0.007f, 0.014f}, DARK);
        b.polymer({0.0f, sy + 0.034f, 0.215f}, {0.042f, 0.005f, 0.032f}, RUBBER, rotationX(-0.28f));

        // Rear magnification ring, throw lever, ocular bell, rubber eyecup & flipped-up rear lens cap
        b.cylinderZ({0.0f, sy, -0.056f}, 0.041f, 0.015f, STEEL);
        b.steel({0.018f, sy + 0.016f, -0.056f}, {0.0055f, 0.016f, 0.0055f}, PIN, rotationZ(-0.55f));
        b.cylinderZ({0.0f, sy, -0.080f}, 0.045f, 0.040f, DARK);
        b.cylinderZ({0.0f, sy, -0.100f}, 0.047f, 0.010f, RUBBER, InstanceKind::WeaponPolymer);
        b.cylinderZ({0.0f, sy, -0.1055f}, 0.038f, 0.002f, BLACK, InstanceKind::Normal);
        b.cylinderZ({0.0f, sy, -0.1065f}, 0.034f, 0.0025f, GLASS, InstanceKind::Glass);
        // Flipped-up rear lens cap angled up-and-back (signature detail from photo!)
        b.steel({0.0f, sy + 0.023f, -0.088f}, {0.013f, 0.007f, 0.013f}, DARK);
        b.polymer({0.0f, sy + 0.032f, -0.077f}, {0.034f, 0.005f, 0.032f}, RUBBER, rotationX(0.48f));

        // Tall tactical target turrets (elevation, right windage, left parallax) with silver index rings
        b.cylinderY({0.0f, sy + 0.029f, tz}, 0.025f, 0.030f, DARK);
        b.cylinderY({0.0f, sy + 0.044f, tz}, 0.0265f, 0.006f, STEEL);
        b.cylinderY({0.0f, sy + 0.021f, tz}, 0.0262f, 0.003f, PIN, InstanceKind::WeaponBare);
        b.cylinderX({0.027f, sy, tz}, 0.024f, 0.022f, DARK);
        b.cylinderX({0.020f, sy, tz}, 0.0252f, 0.003f, PIN, InstanceKind::WeaponBare);
        b.cylinderX({-0.027f, sy, tz}, 0.023f, 0.021f, DARK);
        b.cylinderX({-0.020f, sy, tz}, 0.0242f, 0.003f, PIN, InstanceKind::WeaponBare);

        // Dual heavy tactical 34mm rings with side clamp bars & bare steel bolts
        for (float rz : {-0.008f, 0.096f}) {
            b.steel({0.0f, 0.095f, rz}, {0.027f, 0.042f, 0.022f}, STEEL);
            b.cylinderZ({0.0f, sy, rz}, 0.042f, 0.022f, STEEL);
            b.cylinderX({-0.0155f, 0.082f, rz}, 0.0075f, 0.005f, PIN, InstanceKind::WeaponBare);
            b.cylinderY({-0.0195f, sy + 0.015f, rz}, 0.005f, 0.013f, PIN, InstanceKind::WeaponBare);
            b.cylinderY({0.0195f, sy + 0.015f, rz}, 0.005f, 0.013f, PIN, InstanceKind::WeaponBare);
        }
        model.sightHeight = sy;
    } else {
        b.setBasis(offsetBox(M4_OPTIC, m82_parts::OPTIC));
        model.sightHeight = b.point({0.0f, drawOptic(b, optic), 0.0f}).y;
        b.resetBasis();
    }

    // --- 11. Side Rail & Charm ---
    model.hasSideRail = !side.empty();
    if (model.hasSideRail) {
        const float sideZ = shroudFront - 0.110f;
        b.steel({-0.0285f, 0.026f, sideZ}, {0.008f, 0.015f, 0.074f}, DARK);
        b.setBasis(offsetBox(M4_SIDE, {-0.034f, 0.026f, sideZ}));
        model.sideRail = b.point(drawSideRail(b, side));
        b.resetBasis();
    }
    if (t.has(Slot::Charm)) {
        drawCharmAt(b, m82_parts::CHARM, t.model(Slot::Charm), t.colorOf(Slot::Charm, 0xD4AF37), pose.charmSwing,
                    pose.charmTilt);
    }

    // --- 12. First-Person & Studio Hands ---
    if (pose.hands) {
        const Vec3 rightHand{0.004f, -0.080f, -0.078f};
        Vec3 hand = leftHand;
        if (pose.handDrop >= 0.0f || pose.handCharging > 0.0f) {
            const float hMag = std::clamp(pose.handDrop, 0.0f, 1.0f);
            const float hPouch = std::max(pose.handDrop - 1.0f, 0.0f);
            const Vec3 magGrip = transformPoint(magMat, {-0.016f, std::max(magBottom + 0.036f, -0.165f), 0.100f}) +
                                 Vec3{-0.085f, -0.22f, -0.055f} * hPouch;
            hand = blendReloadHand(leftHand, magGrip, hMag, leftHand, 0.0f, chPos, pose.handCharging);
        }
        drawLongGunHands(b, rightHand, hand);
    }
}

Vec3 slotAnchorBarrettM82(Slot slot) {
    switch (slot) {
    case Slot::Optic: return {0.0f, 0.155f, 0.038f};
    case Slot::Muzzle: return {0.0f, m82_parts::BARREL_Y, 1.030f};
    case Slot::Barrel: return {0.0f, 0.058f, 0.740f};
    case Slot::Underbarrel: return {0.0f, -0.065f, 0.445f};
    case Slot::Magazine: return {0.0f, -0.112f, 0.100f};
    case Slot::Ammo: return {-0.036f, 0.026f, 0.095f};
    case Slot::Stock: return {0.0f, -0.015f, -0.300f};
    case Slot::Grip: return {0.0f, -0.122f, -0.092f};
    case Slot::SideRail: return {-0.042f, 0.026f, 0.445f};
    case Slot::Trigger: return {0.0f, -0.056f, -0.016f};
    case Slot::ConversionKit: return {0.0f, 0.030f, 0.200f};
    case Slot::Cosmetic: return {0.0f, 0.025f, 0.360f};
    case Slot::Charm: return m82_parts::CHARM + Vec3{-0.016f, -0.012f, 0.0f};
    }
    return {};
}

} // namespace milly
