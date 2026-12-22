// Player progression: player level, weapon levels, unlocks, camo challenges,
// daily and weekly challenges, and persistent save state.
//
// Everything here runs headlessly in the game core (and authoritatively on the server).
// Gameplay rules themselves know nothing about locks: locking is enforced only
// where a loadout enters gameplay (effectiveLoadout).
#pragma once

#include "core/build.h"
#include "core/game_state.h"
#include "core/values.h"
#include "core/random.h"

#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace milly {

// --- Calendar (for daily and weekly challenges) -----------------------------
// A calendar day as a sequential integer: days since 1970-01-01.
// The client reads the system clock; the core only receives this integer for determinism.
int dayNumber(int year, int month, int day);
// The Monday of the week containing this day (as a day number).
int mondayOfWeek(int day);
// e.g. "21.11.2026"
std::string dateText(int day);

// --- Save State -------------------------------------------------------------
struct ChallengeState {
    ChallengeTemplate templateData;
    int progress = 0;
    bool completed = false;
};

struct WeaponProgress {
    int xp = 0;
    std::vector<std::string> unlockedCamos;            // camos unlocked via challenges
    std::vector<std::pair<std::string, int>> camoProgress; // progress of active camo challenges
    int kills = 0;                                     // display only
    int headKills = 0;                                 // headshot kills
    int killsBeforeHeadTracking = 0;                   // legacy kills before per-weapon headshot tracking
    int shots = 0, hits = 0;                           // accuracy tracking (excluding underbarrel)
};

struct PlayerStats {
    int rounds = 0, kills = 0, headshots = 0, bestWave = 0;
    double playtime = 0.0; // seconds in wave mode
    int bestStreak = 0;    // highest multi-kill streak
    std::array<int, MEDAL_COUNT> medals{}; // count per medal
    float longestHit = 0.0f;               // longest hit distance on an enemy (meters)
    int bestKills = 0;                     // most kills in a single round
    std::array<int, ENEMY_TYPE_COUNT> bossWins{}; // times each boss was defeated
    int bestHardcoreWave = 0;              // best wave reached in Hardcore mode
    int revives = 0;                       // teammates revived
    // --- Separate PvP stats (1v1 / FFA) ---
    int pvpMatches = 0;
    int pvpWins = 0;
    int pvpLosses = 0;
    int pvpKills = 0;
    int pvpDeaths = 0;
    int pvpHeadshots = 0;
    // --- v3.0 Overdrive stats ---
    int evacuations = 0;
    int bestOverdriveWave = 0;
    int duelWins = 0;
    int mysteryCrates = 0;
    // --- v4.0 Operation Fortress stats ---
    int fortressKills = 0;
};

struct Progress {
    int playerXp = 0;
    std::array<WeaponProgress, WEAPON_COUNT> weapons;
    int dailyDay = -1;   // day number when daily challenges were rolled
    int weeklyWeek = -1; // Monday day number of weekly challenges
    std::vector<ChallengeState> daily, weekly;
    std::uint64_t seed = 1; // for rolling challenges (unique per save)
    PlayerStats stats;
    // Newly unlocked items not yet viewed in the workbench ("NEW" badge).
    // Entries like "smg:holo", "perk:tough", or "weapon:smg".
    std::vector<std::string> unseen;
    std::vector<std::string> unlockedTrophies;
    std::vector<std::pair<std::string, int>> trophyProgress;

    const WeaponProgress& weapon(WeaponClass k) const { return weapons[static_cast<std::size_t>(k)]; }
    WeaponProgress& weapon(WeaponClass k) { return weapons[static_cast<std::size_t>(k)]; }
};

// --- Levels -----------------------------------------------------------------
struct LevelInfo {
    int level = 1;
    int xpInLevel = 0;  // XP earned within current level
    int xpForLevel = 0; // XP needed to reach next level (0 = max level)
    bool maxed = false;
};
LevelInfo playerLevel(const ProgressValues& w, int xp);
LevelInfo weaponLevel(const ProgressValues& w, int xp);
int maxPlayerLevel(const ProgressValues& w);
int maxWeaponLevel(const ProgressValues& w);

// --- Unlocks ----------------------------------------------------------------
// Without progress.toml (ProgressValues::loaded == false), everything is unlocked.
bool isPartUnlocked(const Values& values, const Progress& p, WeaponClass weaponClass, const std::string& id);
// Why a part is locked, e.g. "Unlocks at Weapon Level 7" (empty if unlocked).
std::string lockReason(const Values& values, const Progress& p, WeaponClass weaponClass, const std::string& id);
// Weapon level at which a part unlocks (1 = from start; 0 = not unlocked by weapon level).
int partUnlockWeaponLevel(const Values& values, WeaponClass weaponClass, const std::string& id);
// Player level at which a part (charm or player-level skin) unlocks (0 = not unlocked by player level).
int partUnlockPlayerLevel(const Values& values, const std::string& id);
bool isWeaponUnlocked(const Values& values, const Progress& p, WeaponClass weaponClass);
bool isSmokeUnlocked(const Values& values, const Progress& p);
bool isLethalUnlocked(const Values& values, const Progress& p, LethalKind kind);
bool isTacticalUnlocked(const Values& values, const Progress& p, TacticalKind kind);
bool isFieldUpgradeUnlocked(const Values& values, const Progress& p, FieldUpgradeKind kind);
bool isKillstreakUnlocked(const Values& values, const Progress& p, KillstreakKind kind);
bool isTrophyUnlocked(const Values& values, const Progress& p, const std::string& id);
std::string trophyLockReason(const Values& values, const Progress& p, const std::string& id);
int unlockedPerkSlots(const Values& values, const Progress& p);
// Is this perk slot (0 = Mobility, 1 = Equipment, 2 = Survival) unlocked?
bool isPerkSlotUnlocked(const Values& values, const Progress& p, int slot);
bool isPerkUnlocked(const Values& values, const Progress& p, const std::string& id);

// --- Trophies (core/progress_trophies.cpp) ----------------------------------
void recordTrophies(Progress& p, const Values& values, const ProgressEvent& e,
                    std::vector<struct ProgressNotice>& notices);

// --- Player Profile (core/progress_profile.cpp) -----------------------------
// Skins, accessories, profile pictures, and banners. Unlock status is computed on demand
// from save state (level, stats, counters) and never stored separately.
const ProfileItemValues* findProfileItem(const Values& values, const std::string& id);
// For networking: item of this kind with this fixed order number (nullptr for 0 = default or unknown).
const ProfileItemValues* findProfileItemByNum(const Values& values, ProfileKind kind, int num);
struct ProfileLock {
    bool unlocked = true;
    ProfileCondition condition = ProfileCondition::Free;
    int current = 0, target = 0; // for progress bar (current is clamped to target)
    int enemy = -1;              // EnemyType as int for BossWin
    int medal = -1;              // Medal as int for Medal
};
ProfileLock profileItemLock(const Values& values, const Progress& p, const std::string& id);
// Without progress.toml everything is unlocked; an unknown item is never unlocked.
bool isProfileItemUnlocked(const Values& values, const Progress& p, const std::string& id);
// Why an item is locked, e.g. "Reach Player Level 9 (4 / 9)" (empty if unlocked).
std::string profileLockReason(const Values& values, const Progress& p, const std::string& id);
// Effective appearance for gameplay: strips unknown items, wrong-slot items, and (with Progress)
// locked items (falling back to default). With p == nullptr (sandbox), only unknown/wrong-slot are stripped.
Appearance effectiveAppearance(const Appearance& appearance, const Values& values, const Progress* p);
// For networking: IDs <-> fixed numbers (unknown numbers become default).
NetAppearance appearanceToNet(const Values& values, const Appearance& appearance, int level);
Appearance appearanceFromNet(const Values& values, const NetAppearance& net);
std::string unseenKeyProfile(const std::string& id); // "profil:head_bear_ears"
// Which profile items are currently unlocked (one entry per catalog item, in catalog order).
std::vector<std::uint8_t> unlockedProfileItems(const Values& values, const Progress& p);
// Marks "NEW" for anything unlocked since `before` (and emits notices if requested).
void markNewProfileUnlocks(Progress& p, const Values& values, const std::vector<std::uint8_t>& before,
                           std::vector<struct ProgressNotice>* notices);

// Effective loadout for gameplay: strips locked parts, locked weapons (falls back to
// assault rifle), locked smoke grenade (falls back to flash), and locked perks.
// With p == nullptr (sandbox), everything stays as is.
Loadout effectiveLoadout(const Loadout& loadout, const Values& values, const Progress* p);

// Generates a random, valid build for this weapon from currently unlocked parts.
// With p == nullptr (sandbox), all parts are considered unlocked; if weapon is locked, returns empty build.
Build generateRandomBuild(const Values& values, WeaponClass weaponClass, const Progress* p, Random& rng,
                          bool withCosmetics = true, float emptyRatio = 0.22f);

// --- Recording Events -------------------------------------------------------
struct ProgressNotice {
    enum class Kind : std::uint8_t { PlayerLevel, WeaponLevel, Challenge, Camo, Trophy, Profile };
    Kind kind = Kind::PlayerLevel;
    std::string text;   // ready for display, e.g. "MP5 Level 4 - new: Holo Sight"
    std::string itemId; // unlocked cosmetic/item id when applicable (camo, charm/trophy, profile item)
    int weapon = -1;    // WeaponClass as int (WeaponLevel, Camo)
    int level = 0;
    int xp = 0;         // XP of a completed challenge
};

// Records an in-game progression event: XP, levels, camos, challenges, stats.
// Returns newly triggered notices (level up, challenge completed, ...).
std::vector<ProgressNotice> recordProgressEvent(Progress& p, const Values& values, const ProgressEvent& e);
// At round end (or when quitting mid-round).
void recordRoundEnd(Progress& p, int wave, float seconds);
// Same, including round counters: bests, shots, and hits per weapon.
void recordRoundEnd(Progress& p, int wave, float seconds, const HudState& round);
// Same, plus "NEW" badges for profile items unlocked at round end (rounds, playtime, best wave).
void recordRoundEnd(Progress& p, const Values& values, int wave, float seconds, const HudState& round);

// --- "NEW" Badge ------------------------------------------------------------
std::string unseenKeyPart(WeaponClass weaponClass, const std::string& part); // "smg:holo"
std::string unseenKeyPerk(const std::string& id);                              // "perk:tough"
std::string unseenKeyWeapon(WeaponClass weaponClass);                          // "weapon:smg"
bool isUnseen(const Progress& p, const std::string& key);
// Player viewed it: badge disappears. Returns true if anything changed.
bool clearUnseen(Progress& p, const std::string& key);

// --- "Almost There!" --------------------------------------------------------
// Closest goals: next player level, next weapon level, active camos, and open challenges.
// Sorted closest-first.
struct NextGoal {
    enum class Kind : std::uint8_t { PlayerLevel, WeaponLevel, Camo, Challenge };
    Kind kind = Kind::PlayerLevel;
    int weapon = -1;   // WeaponClass as int (WeaponLevel, Camo)
    int remaining = 0; // remaining XP, kills, headshots, ...
    float ratio = 0.0f; // 0 to 1: completion ratio
    std::string text;  // ready for display
};
std::vector<NextGoal> nextGoals(const Progress& p, const Values& values, std::size_t count = 3);

// Rolls new daily/weekly challenges if a new day/week has started since last roll.
// Returns true if anything was newly rolled.
bool refreshChallenges(Progress& p, const Values& values, int today);
// e.g. "40 Kills with MP5"
std::string challengeText(const ChallengeState& c, const Values& values);
// XP for a completed challenge.
int challengeXp(const ChallengeState& c, const Values& values, bool weekly);

// --- File Persistence -------------------------------------------------------
std::string toText(const Progress& p);
// False on corrupt text (*p remains unchanged).
bool progressFromText(const std::string& text, Progress* p, std::string* error);

struct ProgressLoadResult {
    Progress progress;
    bool isNew = false;       // no save file existed yet
    bool fromBackup = false;  // main save was corrupt, loaded backup
    bool mainCorrupt = false; // main file is corrupt; moving aside on save instead of overwriting backup
    std::string message;      // for log and UI notice
};
// Loads save file. If corrupt, loads backup; if that is also corrupt, starts fresh
// (corrupt files are preserved).
ProgressLoadResult loadProgress(const std::string& file);
// Writes to a temp file first and replaces the save; previous version becomes FILE.backup.
// If mainCorrupt is true, the corrupt file is moving to FILE.broken instead so the good backup is kept.
bool saveProgress(const Progress& p, const std::string& file, bool* mainCorrupt, std::string* error);
std::string backupPathOf(const std::string& file);
std::string corruptPathOf(const std::string& file);

} // namespace milly
