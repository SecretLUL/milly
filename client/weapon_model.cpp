// Central dispatcher for all weapon models (1 file per weapon under client/weapons/).
#include "client/weapons/builder.h"

namespace milly {

Vec3 slotAnchor(Slot slot, WeaponClass weaponClass) {
    switch (weaponClass) {
    case WeaponClass::AssaultRifle: return slotAnchorAssaultRifle(slot);
    case WeaponClass::Smg: return slotAnchorSmg(slot);
    case WeaponClass::Shotgun: return slotAnchorShotgun(slot);
    case WeaponClass::Pistol: return slotAnchorPistol(slot);
    case WeaponClass::Sniper: return slotAnchorSniper(slot);
    case WeaponClass::Lmg: return slotAnchorLmg(slot);
    case WeaponClass::GrenadeLauncher: return slotAnchorGrenadeLauncher(slot);
    case WeaponClass::Dmr: return slotAnchorDmr(slot);
    case WeaponClass::AssaultRifleSilenced: return slotAnchorAssaultRifleSilenced(slot);
    case WeaponClass::Deagle: return slotAnchorDeagle(slot);
    case WeaponClass::Revolver: return slotAnchorRevolver(slot);
    case WeaponClass::Aa12: return slotAnchorAa12(slot);
    case WeaponClass::P90: return slotAnchorP90(slot);
    case WeaponClass::Vector: return slotAnchorVector(slot);
    case WeaponClass::Crossbow: return slotAnchorCrossbow(slot);
    case WeaponClass::Rpg: return slotAnchorRpg(slot);
    case WeaponClass::Flamethrower: return slotAnchorFlamethrower(slot);
    case WeaponClass::ScarH: return slotAnchorScarH(slot);
    case WeaponClass::Browning725: return slotAnchorBrowning725(slot);
    case WeaponClass::Kar98k: return slotAnchorKar98k(slot);
    case WeaponClass::Mk14Ebr: return slotAnchorMk14Ebr(slot);
    case WeaponClass::FnFal: return slotAnchorFnFal(slot);
    case WeaponClass::BarrettM82: return slotAnchorBarrettM82(slot);
    case WeaponClass::PkpPecheneg: return slotAnchorPkpPecheneg(slot);
    case WeaponClass::Mg4: return slotAnchorMg4(slot);
    }
    return slotAnchorAssaultRifle(slot);
}

void buildWeaponModel(const std::vector<const AttachmentValues*>& parts, const WeaponPose& pose,
                      WeaponModel& model, WeaponClass weaponClass) {
    model.parts.clear();
    model.hasSideRail = false;
    model.hasCharm = false;
    model.charmPivot = {};
    model.charmOutward = {-1.0f, 0.0f, 0.0f};
    model.charmScale = 1.0f;
    model.charmMountBegin = 0;
    model.charmPartBegin = 0;
    model.charmPartEnd = 0;
    EquippedParts equipped;
    for (const AttachmentValues* a : parts) {
        if (a) equipped.slot[static_cast<int>(a->slot)] = a;
    }
    switch (weaponClass) {
    case WeaponClass::AssaultRifle: buildAssaultRifle(equipped, pose, model); break;
    case WeaponClass::Smg: buildSmg(equipped, pose, model); break;
    case WeaponClass::Shotgun: buildShotgun(equipped, pose, model); break;
    case WeaponClass::Pistol: buildPistol(equipped, pose, model); break;
    case WeaponClass::Sniper: buildSniper(equipped, pose, model); break;
    case WeaponClass::Lmg: buildLmg(equipped, pose, model); break;
    case WeaponClass::GrenadeLauncher: buildGrenadeLauncher(equipped, pose, model); break;
    case WeaponClass::Dmr: buildDmr(equipped, pose, model); break;
    case WeaponClass::AssaultRifleSilenced: buildAssaultRifleSilenced(equipped, pose, model); break;
    case WeaponClass::Deagle: buildDeagle(equipped, pose, model); break;
    case WeaponClass::Revolver: buildRevolver(equipped, pose, model); break;
    case WeaponClass::Aa12: buildAa12(equipped, pose, model); break;
    case WeaponClass::P90: buildP90(equipped, pose, model); break;
    case WeaponClass::Vector: buildVector(equipped, pose, model); break;
    case WeaponClass::Crossbow: buildCrossbow(equipped, pose, model); break;
    case WeaponClass::Rpg: buildRpg(parts, pose, model); break;
    case WeaponClass::Flamethrower: buildFlamethrower(equipped, pose, model); break;
    case WeaponClass::ScarH: buildScarH(equipped, pose, model); break;
    case WeaponClass::Browning725: buildBrowning725(equipped, pose, model); break;
    case WeaponClass::Kar98k: buildKar98k(equipped, pose, model); break;
    case WeaponClass::Mk14Ebr: buildMk14Ebr(equipped, pose, model); break;
    case WeaponClass::FnFal: buildFnFal(equipped, pose, model); break;
    case WeaponClass::BarrettM82: buildBarrettM82(equipped, pose, model); break;
    case WeaponClass::PkpPecheneg: buildPkpPecheneg(equipped, pose, model); break;
    case WeaponClass::Mg4: buildMg4(equipped, pose, model); break;
    }
}

InstanceKind camoPatternToInstanceKind(CamoPattern pattern) {
    switch (pattern) {
    case CamoPattern::None: return InstanceKind::Normal;
    case CamoPattern::Woodland: return InstanceKind::Woodland;
    case CamoPattern::Tiger: return InstanceKind::Tiger;
    case CamoPattern::Digital: return InstanceKind::Digital;
    case CamoPattern::Gold: return InstanceKind::Gold;
    case CamoPattern::Diamond: return InstanceKind::Diamond;
    case CamoPattern::Arctic: return InstanceKind::Arctic;
    case CamoPattern::Carbon: return InstanceKind::Carbon;
    case CamoPattern::Splinter: return InstanceKind::Splinter;
    case CamoPattern::Hex: return InstanceKind::Hex;
    case CamoPattern::BloodTiger: return InstanceKind::BloodTiger;
    case CamoPattern::Hazard: return InstanceKind::Hazard;
    case CamoPattern::Topography: return InstanceKind::Topography;
    case CamoPattern::Prototype: return InstanceKind::Prototype;
    case CamoPattern::Viper: return InstanceKind::Viper;
    case CamoPattern::Marble: return InstanceKind::Marble;
    case CamoPattern::Wasteland: return InstanceKind::Wasteland;
    case CamoPattern::Splatter: return InstanceKind::Splatter;
    case CamoPattern::Chrome: return InstanceKind::Chrome;
    case CamoPattern::Copper: return InstanceKind::Copper;
    case CamoPattern::Damascus: return InstanceKind::Damascus;
    case CamoPattern::Titanium: return InstanceKind::Titanium;
    case CamoPattern::Obsidian: return InstanceKind::Obsidian;
    case CamoPattern::Ruby: return InstanceKind::Ruby;
    case CamoPattern::Emerald: return InstanceKind::Emerald;
    case CamoPattern::Magma: return InstanceKind::Magma;
    case CamoPattern::Plasma: return InstanceKind::Plasma;
    case CamoPattern::Circuit: return InstanceKind::Circuit;
    case CamoPattern::Lightning: return InstanceKind::Lightning;
    case CamoPattern::DataStream: return InstanceKind::DataStream;
    case CamoPattern::Galaxy: return InstanceKind::Galaxy;
    case CamoPattern::Mercury: return InstanceKind::Mercury;
    case CamoPattern::Biohazard: return InstanceKind::Biohazard;
    case CamoPattern::Hologram: return InstanceKind::Hologram;
    case CamoPattern::DarkMatter: return InstanceKind::DarkMatter;
    case CamoPattern::Overheated: return InstanceKind::Overheated;
    case CamoPattern::StreakEnergy: return InstanceKind::StreakEnergy;
    case CamoPattern::Leopard: return InstanceKind::Leopard;
    case CamoPattern::LeopardPink: return InstanceKind::LeopardPink;
    case CamoPattern::MulticamArid: return InstanceKind::MulticamArid;
    case CamoPattern::NightOps: return InstanceKind::NightOps;
    case CamoPattern::Sakura: return InstanceKind::Sakura;
    case CamoPattern::CrimsonCarbon: return InstanceKind::CrimsonCarbon;
    case CamoPattern::Synthwave: return InstanceKind::Synthwave;
    case CamoPattern::Sapphire: return InstanceKind::Sapphire;
    case CamoPattern::Platinum: return InstanceKind::Platinum;
    case CamoPattern::Cobalt: return InstanceKind::Cobalt;
    case CamoPattern::Aurora: return InstanceKind::Aurora;
    case CamoPattern::VoidRift: return InstanceKind::VoidRift;
    case CamoPattern::Frostbite: return InstanceKind::Frostbite;
    case CamoPattern::Bloodlust: return InstanceKind::Bloodlust;
    }
    return InstanceKind::Normal;
}

// --- Special weapons (29.11.2026) ---
const char* specialWeaponModelId(SpecialWeaponModel w) {
    switch (w) {
    case SpecialWeaponModel::None: return "";
    case SpecialWeaponModel::Minigun: return "minigun";
    }
    return "";
}

std::optional<SpecialWeaponModel> specialWeaponModelFromId(const std::string& id) {
    for (int i = 1; i <= SPECIAL_WEAPON_MODEL_COUNT; ++i) {
        const auto w = static_cast<SpecialWeaponModel>(i);
        if (id == specialWeaponModelId(w)) return w;
    }
    return std::nullopt;
}

void buildSpecialWeaponModel(SpecialWeaponModel w, const WeaponPose& pose, WeaponModel& model) {
    switch (w) {
    case SpecialWeaponModel::Minigun: buildMinigun(pose, model); return;
    case SpecialWeaponModel::None: break;
    }
    model = WeaponModel{};
}

namespace {

void extractWeaponBasis(const Mat4& m, Vec3& ex, Vec3& ey, Vec3& ez, float& scale) {
    const Vec3 c0{m.m[0], m.m[1], m.m[2]};
    const Vec3 c1{m.m[4], m.m[5], m.m[6]};
    const Vec3 c2{m.m[8], m.m[9], m.m[10]};
    const float l0 = length(c0), l1 = length(c1), l2 = length(c2);
    scale = std::max(l0, 0.25f);
    ex = l0 > 1.0e-5f ? c0 * (1.0f / l0) : Vec3{1.0f, 0.0f, 0.0f};
    ey = l1 > 1.0e-5f ? c1 * (1.0f / l1) : Vec3{0.0f, 1.0f, 0.0f};
    ez = l2 > 1.0e-5f ? c2 * (1.0f / l2) : Vec3{0.0f, 0.0f, 1.0f};
}

void constrainCharmState(Vec3& dirWorld, Vec3& velWorld, Vec3 ex, Vec3 ey, Vec3 ez, Vec3 outwardLocal) {
    const Vec3 outN = length(outwardLocal) > 0.5f ? normalized(outwardLocal) : Vec3{-1.0f, 0.0f, 0.0f};
    const Vec3 outW = ex * outN.x + ey * outN.y + ez * outN.z;

    Vec3 dl{dot(dirWorld, ex), dot(dirWorld, ey), dot(dirWorld, ez)};

    // 1. Hard hull clearance plane: never let the charm swing inward across the receiver wall.
    const float outProj = dot(dl, outN);
    if (outProj < 0.0f) {
        dl = dl - outN * outProj;
        const float vOut = dot(velWorld, outW);
        if (vOut < 0.0f) velWorld = velWorld - outW * (1.15f * vOut);
    } else if (outProj > 0.88f) {
        dl = dl - outN * (outProj - 0.88f);
        const float vOut = dot(velWorld, outW);
        if (vOut > 0.0f) velWorld = velWorld - outW * (1.1f * vOut);
    }

    // Fallback when gravity points straight into the weapon side (e.g. lying flat on the loadout table).
    const float len0 = length(dl);
    if (len0 < 0.05f) {
        dl = {0.0f, -1.0f, 0.0f};
    } else {
        dl = dl * (1.0f / len0);
    }

    // 2. Prevent flipping vertically upward into top rails/optics or gimbal singularity (+Y).
    constexpr float MAX_UP_Y = 0.20f;
    if (dl.y > MAX_UP_Y) {
        dl.y = MAX_UP_Y;
        const float targetXz = std::sqrt(1.0f - MAX_UP_Y * MAX_UP_Y);
        const float xz = std::hypot(dl.x, dl.z);
        if (xz > 1.0e-4f) {
            const float s = targetXz / xz;
            dl.x *= s;
            dl.z *= s;
        } else {
            dl = normalized(outN * targetXz + Vec3{0.0f, MAX_UP_Y, 0.0f});
        }
        const float vUp = dot(velWorld, ey);
        if (vUp > 0.0f) velWorld = velWorld - ey * (1.1f * vUp);
    }

    // 3. Clamp fore-aft swing angle (~58 deg) so the charm stays naturally below the eyelet.
    constexpr float MAX_ABS_Z = 0.85f;
    if (std::fabs(dl.z) > MAX_ABS_Z) {
        const float signZ = dl.z > 0.0f ? 1.0f : -1.0f;
        dl.z = signZ * MAX_ABS_Z;
        const float targetXy = std::sqrt(1.0f - MAX_ABS_Z * MAX_ABS_Z);
        const float xy = std::hypot(dl.x, dl.y);
        if (xy > 1.0e-4f) {
            const float s = targetXy / xy;
            dl.x *= s;
            dl.y *= s;
        } else {
            dl.x = 0.0f;
            dl.y = -targetXy;
        }
        const float vZ = dot(velWorld, ez);
        if (vZ * signZ > 0.0f) velWorld = velWorld - ez * (1.1f * vZ);
    }

    // Re-enforce outward half-space after cone clamps and normalize.
    const float outProjFinal = dot(dl, outN);
    if (outProjFinal < 0.0f) dl = dl - outN * outProjFinal;
    dl = length(dl) > 1.0e-4f ? normalized(dl) : Vec3{0.0f, -1.0f, 0.0f};

    dirWorld = normalized(ex * dl.x + ey * dl.y + ez * dl.z);
    // Keep velocity strictly tangent to unit sphere and bounded.
    velWorld = velWorld - dirWorld * dot(velWorld, dirWorld);
    const float speed = length(velWorld);
    if (speed > 18.0f) velWorld = velWorld * (18.0f / speed);
}

} // namespace

void CharmPendulum::settle(const Mat4& weaponTransform, Vec3 charmPivotLocal, Vec3 charmOutwardLocal) {
    Vec3 ex, ey, ez;
    float scale = 1.0f;
    extractWeaponBasis(weaponTransform, ex, ey, ez, scale);
    dirWorld = {0.0f, -1.0f, 0.0f};
    velWorld = {0.0f, 0.0f, 0.0f};
    constrainCharmState(dirWorld, velWorld, ex, ey, ez, charmOutwardLocal);
    prevPivotWorld = transformPoint(weaponTransform, charmPivotLocal);
    prevPivotVelWorld = {0.0f, 0.0f, 0.0f};
    initialized = true;
}

void CharmPendulum::step(const Mat4& weaponTransform, Vec3 charmPivotLocal, Vec3 charmOutwardLocal, float dt,
                         Vec3 extraAccelWorld, float effectiveLength, float damping) {
    if (!initialized || dt <= 0.0f || dt > 0.25f) {
        settle(weaponTransform, charmPivotLocal, charmOutwardLocal);
        return;
    }

    Vec3 ex, ey, ez;
    float weaponScale = 1.0f;
    extractWeaponBasis(weaponTransform, ex, ey, ez, weaponScale);

    const float clampedDt = std::min(dt, 0.05f);
    const Vec3 pivotWorld = transformPoint(weaponTransform, charmPivotLocal);
    const float invDt = 1.0f / std::max(clampedDt, 1.0e-4f);
    const Vec3 pivotVel = (pivotWorld - prevPivotWorld) * invDt;
    Vec3 pivotAccel = (pivotVel - prevPivotVelWorld) * invDt;
    // Normalize by weapon visual scale so scaled workbench weapons (e.g. pistols) have consistent weight.
    pivotAccel = pivotAccel * (1.0f / weaponScale);
    const float pAccLen = length(pivotAccel);
    if (pAccLen > 32.0f) pivotAccel = pivotAccel * (32.0f / pAccLen);

    prevPivotWorld = pivotWorld;
    prevPivotVelWorld = pivotVel;

    // Gravity pulls downward (-Y); d'Alembert inertial force opposes pivot acceleration (-pivotAccel).
    const Vec3 totalAccel = Vec3{0.0f, -9.81f, 0.0f} - pivotAccel + extraAccelWorld;

    const int subSteps = std::clamp(static_cast<int>(std::ceil(clampedDt / (1.0f / 120.0f))), 1, 6);
    const float h = clampedDt / static_cast<float>(subSteps);
    const float invL = 1.0f / std::max(effectiveLength, 0.02f);
    const float dampFactor = std::exp(-std::max(damping, 0.0f) * h);

    for (int i = 0; i < subSteps; ++i) {
        const Vec3 aTan = totalAccel - dirWorld * dot(totalAccel, dirWorld);
        velWorld = (velWorld + aTan * (invL * h)) * dampFactor;
        dirWorld = normalized(dirWorld + velWorld * h);
        constrainCharmState(dirWorld, velWorld, ex, ey, ez, charmOutwardLocal);
    }
}

void CharmPendulum::addImpulse(Vec3 impulseWorld) {
    if (!initialized) return;
    const Vec3 tangent = impulseWorld - dirWorld * dot(impulseWorld, dirWorld);
    velWorld = velWorld + tangent;
    const float speed = length(velWorld);
    if (speed > 18.0f) velWorld = velWorld * (18.0f / speed);
}

Mat4 CharmPendulum::localTransform(const Mat4& weaponTransform, Vec3 charmPivotLocal) const {
    if (!initialized) return Mat4{};
    Vec3 ex, ey, ez;
    float scale = 1.0f;
    extractWeaponBasis(weaponTransform, ex, ey, ez, scale);
    Vec3 d{dot(dirWorld, ex), dot(dirWorld, ey), dot(dirWorld, ez)};
    const float l = length(d);
    if (l < 0.5f) return Mat4{};
    d = d * (1.0f / l);
    // Shortest-arc (twist-free Rodrigues) rotation mapping local (0, -1, 0) -> d.
    const float c = -d.y;
    if (c > 0.99999f) return Mat4{};
    if (c < -0.999f) return Mat4{};
    const float vx = -d.z;
    const float vz = d.x;
    const float k = 1.0f / (1.0f + c);
    Mat4 rot{};
    rot.m[0] = 1.0f - k * vz * vz;
    rot.m[1] = vz;
    rot.m[2] = k * vx * vz;
    rot.m[4] = -vz;
    rot.m[5] = c;
    rot.m[6] = vx;
    rot.m[8] = k * vx * vz;
    rot.m[9] = -vx;
    rot.m[10] = 1.0f - k * vx * vx;
    return translation(charmPivotLocal) * rot * translation(charmPivotLocal * -1.0f);
}

} // namespace milly
