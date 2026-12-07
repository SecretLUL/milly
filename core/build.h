// Weapon "Build": which attachment is in which slot, and the resulting weapon stats.
// Plus "Loadout": primary weapon, secondary weapon, special weapon (with Gunsmith),
// builds for all weapons, equipment, perks, and killstreaks.
//
// Rules live in the core simulation rather than the renderer so they can be tested
// headlessly and computed authoritatively by the multiplayer server.
#pragma once

#include "core/values_types.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace milly {

// Attachment ID per slot (matching section name in attachments.toml).
// An empty string means the slot is empty.
struct Build {
    std::array<std::string, SLOT_COUNT> part;
    // Legacy tactical grenade field: false = flash, true = smoke.
    // Kept for backward compatibility with older serialized builds and tests.
    bool smoke = false;

    const std::string& in(Slot slot) const { return part[static_cast<std::size_t>(slot)]; }
    std::string& in(Slot slot) { return part[static_cast<std::size_t>(slot)]; }
    bool empty() const;
    int count() const;

    bool operator==(const Build&) const = default;
};

// Build as a single-line string, e.g. "optic=red_dot,muzzle=silencer".
// A bare weapon is "-". Contains no spaces.
std::string toText(const Build& build);
// Unreadable or unknown entries are skipped.
Build buildFromText(const std::string& text);

// Finds the attachment for this weapon (a part can have different values per weapon).
const AttachmentValues* findAttachment(const Values& values, const std::string& id,
                                       WeaponClass weaponClass = WeaponClass::AssaultRifle);

// Removes parts that do not exist (for this weapon), are in the wrong slot, or are blocked by the active conversion kit.
// Returns how many were removed.
int sanitize(Build& build, const Values& values, WeaponClass weaponClass = WeaponClass::AssaultRifle);

// True if this build has an Akimbo conversion kit equipped for this weapon.
bool isAkimboBuild(const Values& values, const Build& build, WeaponClass weaponClass);

// True if `slot` is incompatible with Akimbo (Optic, Underbarrel, Stock).
inline bool isSlotBlockedByAkimbo(Slot slot) {
    return slot == Slot::Optic || slot == Slot::Underbarrel || slot == Slot::Stock;
}

// True if `slot` is blocked by the currently equipped build (e.g., Optic/Underbarrel/Stock while Akimbo is equipped).
bool isSlotBlockedByBuild(const Values& values, const Build& build, WeaponClass weaponClass, Slot slot);

// Equipped parts in slot order.
std::vector<const AttachmentValues*> partsOf(const Values& values, const Build& build,
                                             WeaponClass weaponClass = WeaponClass::AssaultRifle);

// All parts that fit this weapon, in file order.
std::vector<const AttachmentValues*> partsFor(const Values& values, WeaponClass weaponClass);
// Does this weapon have any part for this slot? (e.g., pistols have no underbarrel.)
bool hasSlot(const Values& values, WeaponClass weaponClass, Slot slot);

// Computes final weapon stats from the base weapon and equipped parts,
// including total weight penalties.
WeaponValues computeWeapon(const Values& values, const Build& build,
                           WeaponClass weaponClass = WeaponClass::AssaultRifle);

// Does the part have at least one positive effect? (Cosmetics are exempt.)
bool hasAdvantage(const AttachmentValues& part);

// Deterministically generates a fully equipped legendary rental weapon build
// with a rare/animated skin and matching attachments (without touching saved loadouts).
Build generateRentalWeaponBuild(const Values& values, WeaponClass weaponClass, std::uint32_t seed);

// --- Loadout ----------------------------------------------------------------
// Primary weapon, secondary weapon (pistol or special), and (with Gunsmith perk)
// a special weapon in slot 3, plus per-weapon builds, equipment, perks, and killstreaks.
struct Loadout {
    WeaponClass primary = WeaponClass::AssaultRifle;
    WeaponClass secondary = WeaponClass::Pistol;
    WeaponClass special = WeaponClass::GrenadeLauncher; // Slot 3, only with Gunsmith perk
    std::array<Build, WEAPON_COUNT> builds;
    bool smoke = false; // legacy tactical grenade field (kept synced with tactical == TacticalKind::Smoke)
    LethalKind lethal = LethalKind::Frag;
    TacticalKind tactical = TacticalKind::Flash;
    FieldUpgradeKind field = FieldUpgradeKind::AmmoBox;
    // Up to 3 perks (IDs from perks.toml; empty = slot empty).
    // perks[0] = Mobility, perks[1] = Equipment, perks[2] = Survival.
    std::array<std::string, PERK_SLOTS> perks;
    // 3 configurable killstreak slots (default: UAV / Mortar Strike / Combat Overdrive).
    std::array<KillstreakKind, KILLSTREAK_SLOTS> killstreaks = DEFAULT_KILLSTREAKS;

    const Build& buildOf(WeaponClass weaponClass) const { return builds[static_cast<std::size_t>(weaponClass)]; }
    Build& buildOf(WeaponClass weaponClass) { return builds[static_cast<std::size_t>(weaponClass)]; }
    // Weapon in slot 0 (primary), 1 (secondary), or 2 (special with Gunsmith perk).
    WeaponClass weaponInSlot(int slot) const {
        if (slot == 0) return primary;
        if (slot == 2) return special;
        return secondary;
    }

    TacticalKind effectiveTactical() const { return (tactical == TacticalKind::Flash && smoke) ? TacticalKind::Smoke : tactical; }

    bool operator==(const Loadout& o) const {
        return primary == o.primary && secondary == o.secondary && special == o.special && builds == o.builds &&
               lethal == o.lethal && effectiveTactical() == o.effectiveTactical() && field == o.field &&
               perks == o.perks && killstreaks == o.killstreaks;
    }
};

// Is this weapon in one of the active slots of this loadout? (Accounts for slot 3.)
bool isInLoadout(const Loadout& loadout, const Values& values, WeaponClass weaponClass);
// How many weapon slots are active with these perks (2 or 3)?
int weaponSlotCount(const Loadout& loadout, const Values& values);

// A loadout with this exact build on the assault rifle.
Loadout loadoutWith(const Build& assaultRifle);

// Single-line text without spaces.
std::string toText(const Loadout& loadout);
// Like toText, but only includes builds for the equipped weapons (primary, secondary, special)
// in that order. Used over the network to stay within packet string limits.
std::string toTextEquipped(const Loadout& loadout);
Loadout loadoutFromText(const std::string& text);
// Removes unknown parts and perks and places each perk in its assigned slot.
// Returns how many parts and perks were removed.
int sanitize(Loadout& loadout, const Values& values);

// Places each perk into its assigned slot (`slot` in perks.toml).
// Returns how many invalid or duplicate entries were removed.
int sortPerks(std::array<std::string, PERK_SLOTS>& perks, const Values& values);
// Does this perk fit in this slot (0 to 2)?
bool perkFitsSlot(const Values& values, const std::string& id, int slot);

// Ensures all 3 killstreak slots contain valid, unique entries.
// Returns how many invalid or duplicate entries were fixed.
int sortKillstreaks(std::array<KillstreakKind, KILLSTREAK_SLOTS>& killstreaks);
// Sets a killstreak in slot 0..2; if already in another slot, swaps the two slots.
void setKillstreakSlot(Loadout& loadout, int slot, KillstreakKind kind);

// Combined effect of all perks in the loadout.
PerkEffect computePerkEffect(const Values& values, const Loadout& loadout);

// --- Stat bars for the workbench --------------------------------------------
struct WeaponStat {
    const char* name = "";
    const char* unit = "";
    float value = 0.0f;
    float min = 0.0f, max = 1.0f;
    bool higherIsBetter = true;
    int decimals = 0;
};
// Always the same stats in the same order.
std::vector<WeaponStat> weaponStats(const WeaponValues& weapon);

// --- Overview bars in the workbench -----------------------------------------
enum class CoreBarKind : std::uint8_t { Damage, FireRate, Range, Control, Mobility, Handling };
inline constexpr int CORE_BAR_COUNT = 6;
// Minimum change threshold for a bar to be considered moving.
inline constexpr float CORE_BAR_THRESHOLD = 0.05f;
struct CoreBar {
    CoreBarKind kind = CoreBarKind::Damage;
    float ratio = 0.0f;         // 0..1 bar fill
    float value = 0.0f;         // number next to the bar
    int pellets = 1;            // Damage only: pellets per shot
    bool projectileSpeed = false; // Range only: projectile weapon, value is speed in m/s
};
std::array<CoreBar, CORE_BAR_COUNT> coreBars(const WeaponValues& weapon);

// Changes between two builds not covered by the six core bars ("Also" lines in workbench).
struct ExtraStatChange {
    const char* id = "";
    bool isToggle = false; // true: feature added (after = 1) or removed (after = 0)
    float before = 0.0f, after = 0.0f;
    const char* unit = "";
    int decimals = 0;
    int rating = 0; // +1 better, -1 worse, 0 neutral
};
std::vector<ExtraStatChange> extraStatChanges(const WeaponValues& before, const WeaponValues& after);

// --- Practical stats for the workbench (computed from weapon & enemy values) -
struct PracticalStats {
    float soldierHealth = 100.0f;    // reference HP from enemies.toml ([soldier])
    float referenceDistance = 25.0f; // reference distance in meters for TTK
    float damageClose = 0.0f;        // full body damage per shot (all pellets)
    float damageDistant = 0.0f;      // min body damage per shot (beyond rangeMin)
    float headDamageClose = 0.0f;    // full head damage per shot
    float headDamageDistant = 0.0f;  // min head damage per shot
    int bodyHitsClose = 1;           // body hits to kill soldier (<= rangeFull)
    int bodyHitsDistant = 1;         // body hits to kill soldier (>= rangeMin)
    int headHitsClose = 1;           // head hits to kill soldier (<= rangeFull)
    int headHitsDistant = 1;         // head hits to kill soldier (>= rangeMin)
    int bodyHits25m = 1;             // body hits to kill at reference distance
    int headHits25m = 1;             // head hits to kill at reference distance
    float dps = 0.0f;                // damage per second (close, vs soldier)
    float ttkBody25m = 0.0f;         // time to kill in seconds (reference distance, body)
    float ttkHead25m = 0.0f;         // time to kill in seconds (reference distance, head)
    float reloadTactical = 0.0f;     // seconds (single reload: 1 shell)
    float reloadEmpty = 0.0f;        // seconds (from empty incl. chambering; single reload: full mag)
    bool singleReload = false;       // true: shell-by-shell
    int magazine = 1;
    float weightKg = 0.0f;
    float hearRangeMeters = 0.0f;    // gunshot hearing range for enemies (meters)
};
PracticalStats computePracticalStats(const Values& values, const WeaponValues& weapon, float referenceDistance = 25.0f);

// --- Player Appearance (Player Profile) -------------------------------------
// Selected profile items: each an ID from [profile.<id>] in progress.toml.
// Empty string means default item (or no accessory). Applies to the player, not per loadout.
struct Appearance {
    std::string skin;             // Character skin
    std::string head, face, back; // Accessories per slot
    std::string picture, banner;  // Profile picture and banner

    bool empty() const {
        return skin.empty() && head.empty() && face.empty() && back.empty() && picture.empty() && banner.empty();
    }
    bool operator==(const Appearance&) const = default;
};
// Single-line text without spaces, e.g. "skin=skin_desert,head=head_bear_ears,picture=pic_vex".
// Default appearance is "-".
std::string toText(const Appearance& appearance);
// Unreadable entries and unknown names are skipped. Unlock status is checked by effectiveAppearance.
Appearance appearanceFromText(const std::string& text);

// Network representation of appearance: fixed `order` number 0..255 per item + player level.
struct NetAppearance {
    std::uint8_t level = 0;
    std::uint8_t skin = 0, head = 0, face = 0, back = 0, picture = 0, banner = 0;
    bool operator==(const NetAppearance&) const = default;
};

// --- Saved Loadouts ---------------------------------------------------------
inline constexpr int LOADOUT_PRESET_SLOTS = 5;

struct BuildStore {
    Loadout current; // last used loadout, loaded on startup
    std::array<Loadout, LOADOUT_PRESET_SLOTS> slots;
    std::array<bool, LOADOUT_PRESET_SLOTS> occupied{};
    int activeSlot = 0; // active loadout tab (0..LOADOUT_PRESET_SLOTS-1)
    Appearance appearance;
};

// Dynamic loadout slots (starts with 1 slot, expandable up to LOADOUT_PRESET_SLOTS).
int loadoutSlotCount(const BuildStore& store);
void normalizeLoadoutSlots(BuildStore& store, const Loadout& fallback);
int addLoadoutSlot(BuildStore& store, const Loadout& templateLoadout = Loadout{});
bool deleteLoadoutSlot(BuildStore& store, int index);

std::string toText(const BuildStore& store);
BuildStore buildStoreFromText(const std::string& text, const Values& values);
BuildStore loadBuildStore(const std::string& file, const Values& values);
bool saveBuildStore(const BuildStore& store, const std::string& file);

} // namespace milly
