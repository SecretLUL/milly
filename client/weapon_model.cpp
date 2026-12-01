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
    }
    return slotAnchorAssaultRifle(slot);
}

void buildWeaponModel(const std::vector<const AttachmentValues*>& parts, const WeaponPose& pose,
                      WeaponModel& model, WeaponClass weaponClass) {
    model.parts.clear();
    model.hasSideRail = false;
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

} // namespace milly
