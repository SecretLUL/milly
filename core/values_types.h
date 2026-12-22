// Lightweight value types: slots, weapon classes, equipment and killstreak kinds,
// camo patterns, and individual attachments. These change infrequently. core/values.h
// includes this file; modules that only need Build, Loadout, or weapon models
// (core/build.h, client/weapon_model.h, all weapon files) do not need to recompile
// whenever a tuning number is added to core/values.h.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace milly {

// Forward declarations; full definitions are in core/values.h.
struct Values;
struct WeaponValues;
struct PerkEffect;

// --- Attachments ------------------------------------------------------------

// Weapon attachment slots. Exactly one part fits per slot.
enum class Slot : std::uint8_t {
    Optic,
    Muzzle,
    Barrel,
    Underbarrel,
    Magazine,
    Ammo,
    Stock,
    Grip,
    SideRail,
    Trigger,
    ConversionKit,
    Cosmetic, // Camo pattern (ID stays "cosmetic" for backward compatibility with saved builds)
    Charm,    // Dedicated slot so camo and charm can be equipped simultaneously
};
inline constexpr int SLOT_COUNT = 13;
// Visual-only slots: camo patterns and charms.
inline bool isCosmeticSlot(Slot slot) { return slot == Slot::Cosmetic || slot == Slot::Charm; }

// Weapon fire modes (stored in WeaponState::fireMode and network snapshots).
inline constexpr int FIRE_MODE_AUTO = 0;
inline constexpr int FIRE_MODE_BURST = 1;
inline constexpr int FIRE_MODE_SEMI = 2;
inline constexpr int MAX_FIRE_MODES = 3;

// Slot identifier in config/save files, e.g. "muzzle".
const char* slotId(Slot slot);
// Display title of the slot, e.g. "Muzzle".
const char* slotTitle(Slot slot);
std::optional<Slot> slotFromId(const std::string& id);

enum class OpticKind : std::uint8_t { None, RedDot, Holo, Scope, Thermal };
enum class UnderbarrelKind : std::uint8_t { None, GrenadeLauncher, Shotgun };
// Impact behavior of projectile weapons (M32 GL = Explosion, Crossbow = Bolt/Explosive/Flash/Smoke, RPG-7 = Rocket).
enum class ProjectileEffect : std::uint8_t { Explosion, Bolt, ExplosiveBolt, FlashBolt, SmokeBolt, Rocket };

// Equipment types: Lethal (G), Tactical (Q), Field Upgrade (C).
enum class LethalKind : std::uint8_t { Frag = 0, Molotov = 1, C4 = 2, Claymore = 3, ThrowingKnife = 4 };
inline constexpr int LETHAL_COUNT = 5;
const char* lethalId(LethalKind kind);
std::optional<LethalKind> lethalFromId(const std::string& id);

enum class TacticalKind : std::uint8_t { Flash = 0, Smoke = 1, Stim = 2, Emp = 3, Cryo = 4 };
inline constexpr int TACTICAL_COUNT = 5;
const char* tacticalId(TacticalKind kind);
std::optional<TacticalKind> tacticalFromId(const std::string& id);
int tacticalToGrenadeKind(TacticalKind kind);
TacticalKind tacticalFromGrenadeKind(int grenadeKind);

// Field Upgrade [C]. Numeric values are stored in saves/loadouts and over the network: never reorder, only append.
enum class FieldUpgradeKind : std::uint8_t {
    AmmoBox = 0,
    PlateBox = 1,
    MedicStation = 2,       // Case with green healing ring ([feld_sanitaeter] in player.toml)
    SpecialMagazine = 3,    // Immediately loads armor-piercing rounds ([feld_spezialmagazin])
    EmergencyAdrenaline = 4, // One-time self-revive when downed/dead ([feld_adrenalin])
};
inline constexpr int FIELD_COUNT = 5;
const char* fieldUpgradeId(FieldUpgradeKind kind);
std::optional<FieldUpgradeKind> fieldUpgradeFromId(const std::string& id);
// Display metadata for a field upgrade (workbench, HUD): localization keys and icon from assets/icons.
struct FieldUpgradeInfo {
    FieldUpgradeKind kind = FieldUpgradeKind::AmmoBox;
    const char* id = "";           // matches fieldUpgradeId (loadout text "field=...")
    const char* icon = "";         // SVG icon name, e.g. "field_ammo"
    const char* shortKey = "";
    const char* shortDefault = "";
    const char* longKey = "";
    const char* longDefault = "";
    const char* infoKey = "";
    const char* infoDefault = "";
};
FieldUpgradeInfo fieldUpgradeInfo(FieldUpgradeKind kind);
// Ammo and plate boxes place a world crate; the three newer field upgrades do not.
inline bool isFieldCrate(FieldUpgradeKind kind) {
    return kind == FieldUpgradeKind::AmmoBox || kind == FieldUpgradeKind::PlateBox;
}

// Killstreaks (3 slots in loadout, extensible pool).
struct KillstreakValues;
// Numeric values are stored in saves/loadouts and over the network (KillstreakReady: value = kind + 1): never reorder.
enum class KillstreakKind : std::uint8_t {
    Uav = 0,
    MortarStrike = 1,
    Overdrive = 2,
    JammerPulse = 3,    // EMP flyover, map-wide brief stun + debuff ([ks_stoerimpuls])
    PlayerSentry = 4,   // Deployable automated turret ([ks_sentry])
    HunterDrones = 5,   // 3 kamikaze drones ([ks_drohnen])
    Napalm = 6,         // Laser-targeted fire carpet ([ks_napalm])
    JuggernautSuit = 7, // Suit with minigun + bonus armor ([ks_juggernaut])
    K9Unit = 8,         // 3 friendly tactical K9 dogs for 30 s ([ks_k9], moved to Fortress Shop)
    A10Strafe = 9,      // A-10 "BRRRT" low-altitude 30mm strafing run ([ks_a10], 15 kills)
};
inline constexpr int KILLSTREAK_COUNT = 10;
inline constexpr int KILLSTREAK_SLOTS = 3;
inline constexpr std::array<KillstreakKind, KILLSTREAK_SLOTS> DEFAULT_KILLSTREAKS = {
    KillstreakKind::Uav,
    KillstreakKind::MortarStrike,
    KillstreakKind::Overdrive,
};
struct KillstreakInfo {
    KillstreakKind kind = KillstreakKind::Uav;
    const char* id = "";       // serialization, e.g. "uav", "mortar", "overdrive"
    const char* nameKey = "";  // localization key for display name
    const char* shortKey = ""; // localization key for short name
    const char* descKey = "";  // localization key for 1-line description
    const char* icon = "";     // SVG icon name (e.g. "streak_uav")
    int defaultKills = 7;      // default kills without config (7 / 14 / 18)
    const char* nameDefault = "";
    const char* shortDefault = "";
    const char* descDefault = "";
    unsigned int color = 0xFFFFFF; // 0xRRGGBB
};
// True if this killstreak can be equipped in a loadout slot (K9Unit moved out of killstreak picker for M1 Shop).
bool isSelectableKillstreak(KillstreakKind kind);
const char* killstreakId(KillstreakKind kind);
std::optional<KillstreakKind> killstreakFromId(const std::string& id);
KillstreakInfo killstreakInfo(KillstreakKind kind);
int killstreakKills(const KillstreakValues& ks, KillstreakKind kind);
// Progress of a (not-ready) killstreak slot for "x/N" display: a slot becomes ready again
// at every multiple of its kill requirement, so the display counts up from 0 after use.
int killstreakProgress(int streak, int required);
const char* killstreakSlotKey(int slot); // 0 -> "[4]", 1 -> "[5]", 2 -> "[6]"

// Camo pattern: how camouflage is rendered on the weapon.
enum class CamoPattern : std::uint8_t {
    None,
    Woodland,
    Tiger,
    Digital,
    Gold,
    Diamond,
    Arctic,
    Carbon,
    Splinter,
    Hex,
    BloodTiger,
    Hazard,
    Topography,
    Prototype,
    Viper,
    Marble,
    Wasteland,
    Splatter,
    Chrome,
    Copper,
    Damascus,
    Titanium,
    Obsidian,
    Ruby,
    Emerald,
    Magma,
    Plasma,
    Circuit,
    Lightning,
    DataStream,
    Galaxy,
    Mercury,
    Biohazard,
    Hologram,
    DarkMatter,
    Overheated,
    StreakEnergy,
    Leopard,
    LeopardPink,
    MulticamArid,
    NightOps,
    Sakura,
    CrimsonCarbon,
    Synthwave,
    Sapphire,
    Platinum,
    Cobalt,
    Aurora,
    VoidRift,
    Frostbite,
    Bloodlust,
};

// Categories for weapon skins in the cosmetic slot.
enum class SkinCategory : std::uint8_t {
    Tactical = 0,
    Design = 1,
    Metallic = 2,
    Animated = 3,
    Reactive = 4,
};
inline constexpr int SKIN_CATEGORY_COUNT = 5;
const char* skinCategoryId(SkinCategory k);
const char* skinCategoryName(SkinCategory k);

// Player weapon classes. Only these classes exist in code; display names live in weapons.toml.
// New weapons are always appended at the end so numeric indices in saves and recordings stay stable.
enum class WeaponClass : std::uint8_t {
#define MILLY_WEAPON(name, ...) name,
#include "core/weapons.def"
#undef MILLY_WEAPON
};
#define MILLY_WEAPON(...) +1
inline constexpr int WEAPON_COUNT = 0
#include "core/weapons.def"
    ;
#undef MILLY_WEAPON
inline constexpr int MAX_WEAPON_SLOTS = 3; // Primary + Secondary (+ Special weapon with Gunsmith perk)

// Class identifier in config/save files, e.g. "smg".
const char* weaponId(WeaponClass weaponClass);
std::optional<WeaponClass> weaponFromId(const std::string& id);
// --- Weapon Categories ------------------------------------------------------
// Menus show categories first, then the weapons in the chosen category.
// Mapping from weapon class to category is defined in one place (core/weapons.def).
enum class WeaponCategory : std::uint8_t {
    AssaultRifles,
    Smgs,
    Shotguns,
    Dmr,
    SniperRifles,
    Lmgs,
    Pistols,
    SpecialWeapons
};
inline constexpr int CATEGORY_COUNT = 8;

// Static facts about a weapon (core/weapons.def); balancing values live in config/weapons.toml.
struct WeaponInfo {
    const char* id;
    WeaponCategory category;
    int defaultUnlockLevel;
    WeaponClass actsLike;
    float figureLength;
    bool inLootPool, inMirrorPool;
};
inline constexpr std::array<WeaponInfo, WEAPON_COUNT> WEAPON_INFOS = {{
#define MILLY_WEAPON(name, id, category, member, unlock, like, length, loot, mirror)                                   \
    {id, WeaponCategory::category, unlock, WeaponClass::like, length, loot, mirror},
#include "core/weapons.def"
#undef MILLY_WEAPON
}};
// Out-of-range values (corrupt data) fall back to the first weapon.
constexpr const WeaponInfo& weaponInfo(WeaponClass weaponClass) {
    const auto i = static_cast<std::size_t>(weaponClass);
    return WEAPON_INFOS[i < WEAPON_INFOS.size() ? i : 0];
}
constexpr WeaponCategory weaponCategory(WeaponClass weaponClass) { return weaponInfo(weaponClass).category; }
// The weapon whose hand-written behavior and presentation this one uses (usually itself).
constexpr WeaponClass weaponArchetype(WeaponClass weaponClass) {
    return static_cast<int>(weaponClass) < WEAPON_COUNT ? weaponInfo(weaponClass).actsLike : weaponClass;
}
constexpr bool actsLike(WeaponClass weaponClass, WeaponClass archetype) {
    return weaponArchetype(weaponClass) == archetype;
}
// All weapons selected by a predicate on WeaponInfo, in table order.
template <typename Predicate>
constexpr auto weaponPool(Predicate) {
    constexpr std::size_t count = [] {
        std::size_t n = 0;
        for (const WeaponInfo& info : WEAPON_INFOS) n += Predicate{}(info) ? 1u : 0u;
        return n;
    }();
    std::array<WeaponClass, count> pool{};
    std::size_t n = 0;
    for (std::size_t i = 0; i < WEAPON_INFOS.size(); ++i) {
        if (Predicate{}(WEAPON_INFOS[i])) pool[n++] = static_cast<WeaponClass>(i);
    }
    return pool;
}
// Weapon class roles: primary (slot 1), pistols (slot 2), special weapons (slot 2 or slot 3 with Gunsmith).
inline bool isPistol(WeaponClass weaponClass) { return weaponCategory(weaponClass) == WeaponCategory::Pistols; }
inline bool isSpecialWeapon(WeaponClass weaponClass) {
    return weaponCategory(weaponClass) == WeaponCategory::SpecialWeapons;
}
inline bool isSecondaryWeapon(WeaponClass weaponClass) { return isPistol(weaponClass) || isSpecialWeapon(weaponClass); }
inline bool isPrimaryWeapon(WeaponClass weaponClass) { return !isSecondaryWeapon(weaponClass); }

const char* categoryId(WeaponCategory category);
const char* categoryName(WeaponCategory category);
// Short text tag for workbench & weapon switcher (AR, SMG, SHOTGUN, DMR, SNIPER, LMG, PISTOL, SPECIAL).
const char* categoryShortName(WeaponCategory category);
inline const char* weaponCategoryShortName(WeaponClass weaponClass) {
    return categoryShortName(weaponCategory(weaponClass));
}
// Which loadout group does the category belong to?
inline bool isPrimaryCategory(WeaponCategory category) {
    return category != WeaponCategory::Pistols && category != WeaponCategory::SpecialWeapons;
}
inline bool isSecondaryCategory(WeaponCategory category) {
    return category == WeaponCategory::Pistols || category == WeaponCategory::SpecialWeapons;
}
inline bool isSpecialCategory(WeaponCategory category) { return category == WeaponCategory::SpecialWeapons; }

// An attachment as defined in config/attachments.toml. A part that fits multiple weapons
// is stored once per weapon (with the values for that weapon).
// "relative" means: 0.10 = +10%, -0.15 = -15%.
struct AttachmentValues {
    std::string id;          // section name, e.g. "muzzle_brake"
    std::string name;        // display name, e.g. "Muzzle Brake"
    std::string description; // one-line description for the workbench
    std::string model;       // visual model identifier
    Slot slot = Slot::Optic;
    WeaponClass weaponClass = WeaponClass::AssaultRifle; // weapon this entry applies to
    float weightKg = 0.0f;

    // relative modifiers
    float damage = 0, fireRate = 0, range = 0;
    float recoilUp = 0, recoilSide = 0;
    float hipSpread = 0, adsSpread = 0;
    float adsTime = 0, sprintToFire = 0, moveSpeed = 0, reloadTime = 0;
    float adsMoveSpeed = 0, slideSpeed = 0; // relative: ADS strafe speed & slide impulse
    float magazine = 0, loudness = 0, muzzleFlash = 0;
    float damageUnarmored = 0, damageArmored = 0;

    // flat modifiers
    float penetration = 0; // meters of wall penetration, added
    float zoom = 0;        // optic magnification (0 = unchanged)

    // special behavior
    OpticKind optic = OpticKind::None;
    UnderbarrelKind underbarrel = UnderbarrelKind::None;
    bool suppressor = false, removeSuppressor = false, noTracer = false, laser = false, flashlight = false, fireModes = false;
    bool hasFireModeOverride = false;
    std::array<std::uint8_t, MAX_FIRE_MODES> fireModeList = {FIRE_MODE_AUTO, FIRE_MODE_SEMI, FIRE_MODE_SEMI};
    int fireModeCount = 0;
    float bipodRecoil = 0;       // relative, applies only when deployed (0 = no bipod)
    float fastReload = 0;        // relative, applies to every second reload
    float burstFireRate = 0;     // relative, applies in burst mode
    int burstCount = 0;          // flat: rounds per burst (0 = default 3)
    bool forceBurst = false;     // conversion kit: forces burst fire mode as default
    float headFactor = 0;        // relative: headshot multiplier modifier
    float burnDamagePerSec = 0, burnDuration = 0;
    bool fireZone = false;       // leaves a lingering ground fire zone on impact / gel stream
    bool hasColor = false;
    std::uint32_t color = 0; // 0xRRGGBB (camo or color tag)

    float drawTime = 0;      // relative: weapon draw time
    float pelletSpread = 0;  // relative: shotgun pellet cone
    int pellets = 0;         // flat: pellets per shot (0 = unchanged)
    bool noPump = false;     // shotgun fires without pumping
    int fastShells = 0;      // number of shells loaded faster per reload (with fastReload)

    CamoPattern pattern = CamoPattern::None;
    SkinCategory skinCategory = SkinCategory::Tactical;

    float sway = 0;                 // relative: scope sway
    float cameraKick = 0;           // relative: ADS/scope camera kick
    bool helmetPenetration = false; // penetrates armored helmet (e.g. L115A3 AP ammo)

    float explosionRadius = 0;   // relative: explosion radius for projectile weapons
    float projectileSpeed = 0;   // relative: projectile velocity
    float projectileGravity = 0; // relative: projectile gravity (negative = flatter arc)
    bool noSingleReload = false; // speedloader cylinder: loads all chambers at once
    bool semiAuto = false;       // conversion kit: forces semi-auto fire mode (e.g. SCAR-H SSR)
    bool akimbo = false;         // conversion kit: dual-wield two weapons (no ADS, independent left/right fire)
    bool doubleSalvo = false;    // conversion kit: fires both barrels simultaneously (2x pellets, 1 salvo per reload)

    bool hasProjectileEffect = false;
    ProjectileEffect projectileEffect = ProjectileEffect::Explosion;
    float fixedExplosionRadius = 0.0f; // meters: fixed explosion radius (e.g. explosive bolts)
    float projectileFuse = 0.0f;       // seconds: sticky fuse after impact
};

// Perk slots in loadout (Mobility / Equipment / Survival).
inline constexpr int PERK_SLOTS = 3;

} // namespace milly
