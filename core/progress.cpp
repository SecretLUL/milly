#include "core/progress.h"

#include "core/random.h"

#include <toml++/toml.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>

namespace milly {

// ---------------------------------------------------------------------------
// Calendar
// ---------------------------------------------------------------------------

int dayNumber(int year, int month, int day) {
    // Days since 1970-01-01 (Howard Hinnant's days_from_civil).
    const int y = year - (month <= 2 ? 1 : 0);
    const int era = (y >= 0 ? y : y - 399) / 400;
    const int yoe = y - era * 400;
    const int doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    const int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

int mondayOfWeek(int day) {
    // 1970-01-01 (day 0) was a Thursday; Monday = 0 ... Sunday = 6.
    const int weekday = ((day + 3) % 7 + 7) % 7;
    return day - weekday;
}

std::string dateText(int day) {
    const int z = day + 719468;
    const int era = (z >= 0 ? z : z - 146096) / 146097;
    const int doe = z - era * 146097;
    const int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const int mp = (5 * doy + 2) / 153;
    const int d = doy - (153 * mp + 2) / 5 + 1;
    const int m = mp + (mp < 10 ? 3 : -9);
    const int y = yoe + era * 400 + (m <= 2 ? 1 : 0);
    char text[32];
    std::snprintf(text, sizeof text, "%02d.%02d.%04d", d, m, y);
    return text;
}

// ---------------------------------------------------------------------------
// Levels
// ---------------------------------------------------------------------------

namespace {

LevelInfo levelFrom(const std::vector<int>& curve, int xp) {
    LevelInfo l;
    std::size_t reached = 0;
    while (reached < curve.size() && xp >= curve[reached]) ++reached;
    l.level = 1 + static_cast<int>(reached);
    const int start = reached == 0 ? 0 : curve[reached - 1];
    l.xpInLevel = xp - start;
    if (reached < curve.size()) {
        l.xpForLevel = curve[reached] - start;
    } else {
        l.maxed = true;
        l.xpForLevel = 0;
    }
    return l;
}

bool contains(const std::vector<std::string>& list, const std::string& id) {
    return std::find(list.begin(), list.end(), id) != list.end();
}

const CamoChallenge* camoChallenge(const ProgressValues& pv, const std::string& id) {
    for (const CamoChallenge& t : pv.camoChallenges) {
        if (t.partId == id) return &t;
    }
    return nullptr;
}

std::string partName(const Values& values, WeaponClass k, const std::string& id) {
    const AttachmentValues* a = findAttachment(values, id, k);
    return a ? a->name : id;
}

// "A", "A and B", "A, B and C"
std::string joinList(const std::vector<std::string>& parts) {
    std::string text;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (i > 0) text += i + 1 == parts.size() ? " and " : ", ";
        text += parts[i];
    }
    return text;
}

int& camoProgressOf(WeaponProgress& wf, const std::string& id) {
    for (auto& [part, prog] : wf.camoProgress) {
        if (part == id) return prog;
    }
    wf.camoProgress.push_back({id, 0});
    return wf.camoProgress.back().second;
}

int getCamoProgress(const WeaponProgress& wf, const std::string& id) {
    for (const auto& [part, prog] : wf.camoProgress) {
        if (part == id) return prog;
    }
    return 0;
}

} // namespace

LevelInfo playerLevel(const ProgressValues& w, int xp) {
    return levelFrom(w.playerXp, xp);
}

LevelInfo weaponLevel(const ProgressValues& w, int xp) {
    return levelFrom(w.weaponXp, xp);
}

int maxPlayerLevel(const ProgressValues& w) {
    return 1 + static_cast<int>(w.playerXp.size());
}

int maxWeaponLevel(const ProgressValues& w) {
    return 1 + static_cast<int>(w.weaponXp.size());
}

// ---------------------------------------------------------------------------
// Unlocks
// ---------------------------------------------------------------------------

int partUnlockPlayerLevel(const Values& values, const std::string& id) {
    const ProgressValues& pv = values.progress;
    for (const auto& [part, level] : pv.charmUnlockLevel) {
        if (part == id) return level;
    }
    for (const auto& [part, level] : pv.skinUnlockLevel) {
        if (part == id) return level;
    }
    return 0;
}

int partUnlockWeaponLevel(const Values& values, WeaponClass weaponClass, const std::string& id) {
    const ProgressValues& pv = values.progress;
    for (const auto& [part, level] : pv.partUnlockLevel[static_cast<std::size_t>(weaponClass)]) {
        if (part == id) return level;
    }
    for (const auto& [part, level] : pv.charmUnlockLevel) {
        if (part == id) return 0;
    }
    for (const auto& [part, level] : pv.skinUnlockLevel) {
        if (part == id) return 0;
    }
    for (const TrophyChallenge& tc : pv.trophyChallenges) {
        if (tc.partId == id) return 0;
    }
    if (camoChallenge(pv, id)) return 0;
    return 1;
}

bool isPartUnlocked(const Values& values, const Progress& p, WeaponClass weaponClass, const std::string& id) {
    const ProgressValues& pv = values.progress;
    if (!pv.loaded || id.empty()) return true;
    for (const auto& [part, level] : pv.partUnlockLevel[static_cast<std::size_t>(weaponClass)]) {
        if (part == id) return weaponLevel(pv, p.weapon(weaponClass).xp).level >= level;
    }
    for (const auto& [part, level] : pv.charmUnlockLevel) {
        if (part == id) return playerLevel(pv, p.playerXp).level >= level;
    }
    for (const TrophyChallenge& tc : pv.trophyChallenges) {
        if (tc.partId == id) return isTrophyUnlocked(values, p, id);
    }
    for (const auto& [part, level] : pv.skinUnlockLevel) {
        if (part == id) return playerLevel(pv, p.playerXp).level >= level;
    }
    if (camoChallenge(pv, id)) return contains(p.weapon(weaponClass).unlockedCamos, id);
    return true;
}

std::string lockReason(const Values& values, const Progress& p, WeaponClass weaponClass, const std::string& id) {
    if (isPartUnlocked(values, p, weaponClass, id)) return {};
    const ProgressValues& pv = values.progress;
    for (const auto& [part, level] : pv.partUnlockLevel[static_cast<std::size_t>(weaponClass)]) {
        if (part == id) return "Weapon Level " + std::to_string(level);
    }
    for (const auto& [part, level] : pv.charmUnlockLevel) {
        if (part == id) return "Player Level " + std::to_string(level);
    }
    for (const TrophyChallenge& tc : pv.trophyChallenges) {
        if (tc.partId == id) return trophyLockReason(values, p, id);
    }
    for (const auto& [part, level] : pv.skinUnlockLevel) {
        if (part == id) return "Player Level " + std::to_string(level);
    }
    if (const CamoChallenge* t = camoChallenge(pv, id)) {
        if (t->allGold) {
            int done = 0;
            for (const WeaponProgress& wf : p.weapons) {
                bool hasAll = !t->prerequisite.empty();
                for (const std::string& prev : t->prerequisite) hasAll = hasAll && contains(wf.unlockedCamos, prev);
                done += hasAll ? 1 : 0;
            }
            std::vector<std::string> names;
            for (const std::string& prev : t->prerequisite) names.push_back(partName(values, weaponClass, prev));
            return joinList(names) + " on all " + std::to_string(WEAPON_COUNT) +
                   " weapons (" + std::to_string(done) + "/" + std::to_string(WEAPON_COUNT) + ")";
        }
        const WeaponProgress& wf = p.weapon(weaponClass);
        std::vector<std::string> missing;
        for (const std::string& prev : t->prerequisite) {
            if (!contains(wf.unlockedCamos, prev)) missing.push_back(partName(values, weaponClass, prev));
        }
        std::string what;
        const bool isExplosiveProjectile = values.baseWeapon(weaponClass).isProjectile &&
                                           values.baseWeapon(weaponClass).projectileEffect == ProjectileEffect::Explosion;
        const std::string countStr = std::to_string(t->target);
        const bool one = t->target == 1;
        switch (t->kind) {
        case ChallengeKind::Headshots:
            what = countStr + (isExplosiveProjectile ? (one ? " Direct Hit" : " Direct Hits") : (one ? " Headshot" : " Headshots"));
            break;
        case ChallengeKind::Armored: what = countStr + " Armored"; break;
        case ChallengeKind::Rusher: what = countStr + (one ? " Rusher" : " Rushers"); break;
        case ChallengeKind::Specialists: what = countStr + (one ? " Specialist" : " Specialists"); break;
        case ChallengeKind::Infiltrator: what = countStr + (one ? " Infiltrator" : " Infiltrators"); break;
        case ChallengeKind::Grenadier: what = countStr + (one ? " Grenadier" : " Grenadiers"); break;
        case ChallengeKind::Sniper: what = countStr + (one ? " Sniper" : " Snipers"); break;
        case ChallengeKind::Juggernaut: what = countStr + (one ? " Juggernaut" : " Juggernauts"); break;
        case ChallengeKind::Streak: what = countStr + (one ? " Streak" : " Streaks"); break;
        case ChallengeKind::Moving: what = countStr + (one ? " Kill on the Move" : " Kills on the Move"); break;
        case ChallengeKind::K9: what = countStr + (one ? " K9 Dog" : " K9 Dogs"); break;
        default: what = countStr + (one ? " Kill" : " Kills"); break;
        }
        if (!t->prerequisite.empty()) what = countStr + " more" + what.substr(countStr.size());
        if (!missing.empty()) return "First " + joinList(missing) + ", then " + what;
        return what + " with this weapon (" + std::to_string(getCamoProgress(wf, id)) + "/" + countStr + ")";
    }
    return "locked";
}

bool isWeaponUnlocked(const Values& values, const Progress& p, WeaponClass weaponClass) {
    const ProgressValues& pv = values.progress;
    if (!pv.loaded) return true;
    return playerLevel(pv, p.playerXp).level >= pv.weaponUnlockLevel[static_cast<std::size_t>(weaponClass)];
}

bool isSmokeUnlocked(const Values& values, const Progress& p) {
    return isTacticalUnlocked(values, p, TacticalKind::Smoke);
}

int unlockedPerkSlots(const Values& values, const Progress& p) {
    const ProgressValues& pv = values.progress;
    if (!pv.loaded) return PERK_SLOTS;
    const int level = playerLevel(pv, p.playerXp).level;
    int slots = 0;
    for (int req : pv.perkSlotUnlockLevel) slots += level >= req ? 1 : 0;
    return slots;
}

bool isPerkSlotUnlocked(const Values& values, const Progress& p, int slot) {
    const ProgressValues& pv = values.progress;
    if (slot < 0 || slot >= PERK_SLOTS) return false;
    if (!pv.loaded) return true;
    return playerLevel(pv, p.playerXp).level >= pv.perkSlotUnlockLevel[static_cast<std::size_t>(slot)];
}

bool isPerkUnlocked(const Values& values, const Progress& p, const std::string& id) {
    const PerkValues* pk = findPerk(values, id);
    if (!pk) return false;
    const ProgressValues& pv = values.progress;
    if (!pv.loaded) return true;
    return playerLevel(pv, p.playerXp).level >= pk->unlockLevel;
}

Loadout effectiveLoadout(const Loadout& loadout, const Values& values, const Progress* p) {
    Loadout l = loadout;
    if (!p || !values.progress.loaded) {
        sanitize(l, values);
        return l;
    }
    if (!isWeaponUnlocked(values, *p, l.primary)) l.primary = WeaponClass::AssaultRifle;
    if (!isWeaponUnlocked(values, *p, l.secondary)) l.secondary = WeaponClass::Pistol;
    if (!isLethalUnlocked(values, *p, l.lethal)) l.lethal = LethalKind::Frag;
    if (l.tactical == TacticalKind::Flash && l.smoke) l.tactical = TacticalKind::Smoke;
    if (!isTacticalUnlocked(values, *p, l.tactical)) l.tactical = TacticalKind::Flash;
    l.smoke = (l.tactical == TacticalKind::Smoke);
    if (!isFieldUpgradeUnlocked(values, *p, l.field)) l.field = FieldUpgradeKind::AmmoBox;
    for (KillstreakKind& ks : l.killstreaks) {
        if (!isKillstreakUnlocked(values, *p, ks)) ks = static_cast<KillstreakKind>(KILLSTREAK_COUNT);
    }
    for (int k = 0; k < WEAPON_COUNT; ++k) {
        Build& build = l.builds[static_cast<std::size_t>(k)];
        for (std::string& part : build.part) {
            if (!part.empty() && !isPartUnlocked(values, *p, static_cast<WeaponClass>(k), part)) part.clear();
        }
    }
    sortPerks(l.perks, values);
    for (int i = 0; i < PERK_SLOTS; ++i) {
        std::string& perk = l.perks[static_cast<std::size_t>(i)];
        if (perk.empty()) continue;
        if (!isPerkSlotUnlocked(values, *p, i) || !isPerkUnlocked(values, *p, perk)) perk.clear();
    }
    if (computePerkEffect(values, l).thirdWeaponSlot && !isWeaponUnlocked(values, *p, l.special)) {
        for (std::string& perk : l.perks) {
            if (const PerkValues* pk = findPerk(values, perk); pk && pk->thirdWeaponSlot) perk.clear();
        }
    }
    sanitize(l, values);
    return l;
}

Build generateRandomBuild(const Values& values, WeaponClass weaponClass, const Progress* p, Random& rng,
                          bool withCosmetics, float emptyRatio) {
    Build build;
    if (p && !isWeaponUnlocked(values, *p, weaponClass)) return build;
    const float emptyProb = std::clamp(emptyRatio, 0.0f, 1.0f);
    const std::vector<const AttachmentValues*> all = partsFor(values, weaponClass);

    std::array<std::vector<const AttachmentValues*>, SLOT_COUNT> unlockedBySlot;
    for (const AttachmentValues* a : all) {
        if (!a) continue;
        if (!withCosmetics && isCosmeticSlot(a->slot)) continue;
        if (p && !isPartUnlocked(values, *p, weaponClass, a->id)) continue;
        unlockedBySlot[static_cast<std::size_t>(a->slot)].push_back(a);
    }

    int equipped = 0;
    std::vector<int> availableSlots;
    std::vector<int> availableTechSlots;
    for (int i = 0; i < SLOT_COUNT; ++i) {
        const auto& candidates = unlockedBySlot[static_cast<std::size_t>(i)];
        if (candidates.empty()) continue;
        const Slot sl = static_cast<Slot>(i);
        availableSlots.push_back(i);
        if (!isCosmeticSlot(sl)) availableTechSlots.push_back(i);

        const float slotEmpty = (sl == Slot::Charm) ? std::max(emptyProb, 0.55f)
                              : (sl == Slot::Cosmetic ? std::max(emptyProb, 0.35f) : emptyProb);
        if (rng.unit() < slotEmpty) continue;
        const std::uint32_t choice = rng.nextInt(static_cast<std::uint32_t>(candidates.size()));
        build.in(sl) = candidates[choice]->id;
        ++equipped;
    }

    if (equipped == 0 && emptyProb < 1.0f && !availableSlots.empty()) {
        const auto& source = !availableTechSlots.empty() ? availableTechSlots : availableSlots;
        const int slotIdx = source[rng.nextInt(static_cast<std::uint32_t>(source.size()))];
        const auto& candidates = unlockedBySlot[static_cast<std::size_t>(slotIdx)];
        build.in(static_cast<Slot>(slotIdx)) = candidates[rng.nextInt(static_cast<std::uint32_t>(candidates.size()))]->id;
    }

    sanitize(build, values, weaponClass);
    return build;
}

// ---------------------------------------------------------------------------
// Recording Events
// ---------------------------------------------------------------------------

namespace {

void markUnseen(Progress& p, const std::string& key) {
    if (key.empty() || contains(p.unseen, key)) return;
    if (p.unseen.size() >= 400) p.unseen.erase(p.unseen.begin());
    p.unseen.push_back(key);
}

std::vector<std::string> newAtPlayerLevel(const Values& values, int level) {
    const ProgressValues& pv = values.progress;
    std::vector<std::string> items;
    for (int k = 0; k < WEAPON_COUNT; ++k) {
        if (pv.weaponUnlockLevel[static_cast<std::size_t>(k)] == level) items.push_back(values.baseWeapon(static_cast<WeaponClass>(k)).name);
    }
    if (pv.smokeUnlockLevel == level) items.push_back("Smoke Grenade");
    for (int i = 1; i < PERK_SLOTS; ++i) {
        if (pv.perkSlotUnlockLevel[static_cast<std::size_t>(i)] == level) items.push_back("Perk Slot " + std::to_string(i + 1));
    }
    for (const PerkValues& p : values.perks) {
        if (p.unlockLevel == level) items.push_back("Perk \"" + p.name + "\"");
    }
    for (const auto& [part, req] : pv.charmUnlockLevel) {
        if (req == level) items.push_back(partName(values, WeaponClass::AssaultRifle, part));
    }
    for (const auto& [part, req] : pv.skinUnlockLevel) {
        if (req == level) items.push_back(partName(values, WeaponClass::AssaultRifle, part));
    }
    return items;
}

std::vector<std::string> newAtWeaponLevel(const Values& values, WeaponClass k, int level) {
    std::vector<std::string> items;
    for (const auto& [part, req] : values.progress.partUnlockLevel[static_cast<std::size_t>(k)]) {
        if (req == level) items.push_back(partName(values, k, part));
    }
    return items;
}

void grantPlayerXp(Progress& p, const Values& values, int xp, std::vector<ProgressNotice>& notices) {
    if (xp <= 0) return;
    const ProgressValues& pv = values.progress;
    const int before = playerLevel(pv, p.playerXp).level;
    p.playerXp = static_cast<int>(std::min<long long>(static_cast<long long>(p.playerXp) + xp, 1000000000LL));
    const int after = playerLevel(pv, p.playerXp).level;
    for (int level = before + 1; level <= after; ++level) {
        ProgressNotice m;
        m.kind = ProgressNotice::Kind::PlayerLevel;
        m.level = level;
        const std::vector<std::string> items = newAtPlayerLevel(values, level);
        m.text = "Player Level " + std::to_string(level) + (items.empty() ? "" : " - new: " + joinList(items));
        for (const auto& [part, req] : pv.skinUnlockLevel) {
            if (req == level) {
                m.itemId = part;
                break;
            }
        }
        if (m.itemId.empty()) {
            for (const auto& [part, req] : pv.charmUnlockLevel) {
                if (req == level) {
                    m.itemId = part;
                    break;
                }
            }
        }
        notices.push_back(m);
        for (int k = 0; k < WEAPON_COUNT; ++k) {
            if (pv.weaponUnlockLevel[static_cast<std::size_t>(k)] == level) markUnseen(p, unseenKeyWeapon(static_cast<WeaponClass>(k)));
        }
        for (const PerkValues& pk : values.perks) {
            if (pk.unlockLevel == level) markUnseen(p, unseenKeyPerk(pk.id));
        }
        for (const auto& [part, req] : pv.charmUnlockLevel) {
            if (req != level) continue;
            for (int k = 0; k < WEAPON_COUNT; ++k) {
                if (findAttachment(values, part, static_cast<WeaponClass>(k))) markUnseen(p, unseenKeyPart(static_cast<WeaponClass>(k), part));
            }
        }
        for (const auto& [part, req] : pv.skinUnlockLevel) {
            if (req != level) continue;
            for (int k = 0; k < WEAPON_COUNT; ++k) {
                if (findAttachment(values, part, static_cast<WeaponClass>(k))) markUnseen(p, unseenKeyPart(static_cast<WeaponClass>(k), part));
            }
        }
    }
}

void grantWeaponXp(Progress& p, const Values& values, WeaponClass k, int xp, std::vector<ProgressNotice>& notices) {
    if (xp <= 0) return;
    const ProgressValues& pv = values.progress;
    WeaponProgress& wf = p.weapon(k);
    const int before = weaponLevel(pv, wf.xp).level;
    wf.xp = static_cast<int>(std::min<long long>(static_cast<long long>(wf.xp) + xp, 1000000000LL));
    const int after = weaponLevel(pv, wf.xp).level;
    for (int level = before + 1; level <= after; ++level) {
        ProgressNotice m;
        m.kind = ProgressNotice::Kind::WeaponLevel;
        m.weapon = static_cast<int>(k);
        m.level = level;
        const std::vector<std::string> items = newAtWeaponLevel(values, k, level);
        m.text = values.baseWeapon(k).name + " Level " + std::to_string(level) + (items.empty() ? "" : " - new: " + joinList(items));
        for (const auto& [part, req] : pv.partUnlockLevel[static_cast<std::size_t>(k)]) {
            if (req != level) continue;
            const AttachmentValues* att = findAttachment(values, part, k);
            if (att && (att->slot == Slot::Cosmetic || att->slot == Slot::Charm)) {
                m.itemId = part;
                break;
            }
        }
        notices.push_back(m);
        for (const auto& [part, req] : pv.partUnlockLevel[static_cast<std::size_t>(k)]) {
            if (req == level) markUnseen(p, unseenKeyPart(k, part));
        }
    }
}

bool isSpecialist(EnemyType type) {
    return isSpecialistEnemy(type);
}

bool camoCounts(ChallengeKind kind, const ProgressEvent& e) {
    if (e.kind == ProgressEvent::Kind::Kill) {
        switch (kind) {
        case ChallengeKind::Kills: return true;
        case ChallengeKind::Headshots: return e.headshot;
        case ChallengeKind::Armored: return e.enemy == EnemyType::Armored;
        case ChallengeKind::Rusher: return e.enemy == EnemyType::Rusher;
        case ChallengeKind::Specialists: return isSpecialist(e.enemy);
        case ChallengeKind::Infiltrator: return e.enemy == EnemyType::Infiltrator;
        case ChallengeKind::Grenadier: return e.enemy == EnemyType::Grenadier;
        case ChallengeKind::Sniper: return e.enemy == EnemyType::Sniper;
        case ChallengeKind::Juggernaut: return e.enemy == EnemyType::Juggernaut;
        case ChallengeKind::K9: return e.enemy == EnemyType::K9;
        default: return false;
        }
    }
    if (e.kind == ProgressEvent::Kind::Streak) {
        return kind == ChallengeKind::Streak && e.streak >= 2;
    }
    if (e.kind == ProgressEvent::Kind::Medal) {
        return kind == ChallengeKind::Moving && e.medal == Medal::OnTheMove;
    }
    return false;
}

void recordCamos(Progress& p, const Values& values, WeaponClass k, const ProgressEvent& e,
                 std::vector<ProgressNotice>& notices) {
    const ProgressValues& pv = values.progress;
    WeaponProgress& wf = p.weapon(k);
    for (const CamoChallenge& t : pv.camoChallenges) {
        if (t.allGold || contains(wf.unlockedCamos, t.partId)) continue;
        bool ready = true;
        for (const std::string& prev : t.prerequisite) ready = ready && contains(wf.unlockedCamos, prev);
        if (!ready) continue;
        if (!camoCounts(t.kind, e)) continue;
        int& prog = camoProgressOf(wf, t.partId);
        ++prog;
        if (prog >= t.target) {
            wf.unlockedCamos.push_back(t.partId);
            markUnseen(p, unseenKeyPart(k, t.partId));
            ProgressNotice m;
            m.kind = ProgressNotice::Kind::Camo;
            m.weapon = static_cast<int>(k);
            m.itemId = t.partId;
            m.text = values.baseWeapon(k).name + ": Camo \"" + partName(values, k, t.partId) + "\" unlocked";
            notices.push_back(m);
        }
    }
    // Diamond / Dark Matter: once all weapons have all prerequisite camos, unlock for all weapons.
    for (const CamoChallenge& t : pv.camoChallenges) {
        if (!t.allGold || t.prerequisite.empty()) continue;
        bool all = true, alreadyUnlocked = true;
        for (const WeaponProgress& w : p.weapons) {
            for (const std::string& prev : t.prerequisite) all = all && contains(w.unlockedCamos, prev);
            alreadyUnlocked = alreadyUnlocked && contains(w.unlockedCamos, t.partId);
        }
        if (!all || alreadyUnlocked) continue;
        for (WeaponProgress& w : p.weapons) {
            if (!contains(w.unlockedCamos, t.partId)) w.unlockedCamos.push_back(t.partId);
        }
        for (int wk = 0; wk < WEAPON_COUNT; ++wk) markUnseen(p, unseenKeyPart(static_cast<WeaponClass>(wk), t.partId));
        ProgressNotice m;
        m.kind = ProgressNotice::Kind::Camo;
        m.itemId = t.partId;
        m.text = "Camo \"" + partName(values, k, t.partId) + "\" unlocked for all weapons";
        notices.push_back(m);
    }
}

bool challengeCounts(const ChallengeState& c, const ProgressEvent& e) {
    if (e.kind == ProgressEvent::Kind::Wave) return c.templateData.kind == ChallengeKind::Wave;
    if (e.kind == ProgressEvent::Kind::Streak) return c.templateData.kind == ChallengeKind::Streak && e.streak >= 2;
    if (e.kind == ProgressEvent::Kind::Medal) {
        return c.templateData.kind == ChallengeKind::Moving && e.medal == Medal::OnTheMove;
    }
    if (e.kind != ProgressEvent::Kind::Kill) return false;
    switch (c.templateData.kind) {
    case ChallengeKind::Kills: return true;
    case ChallengeKind::WeaponKills: return e.source == KillSource::Weapon && e.weapon == c.templateData.weapon;
    case ChallengeKind::Headshots: return e.headshot;
    case ChallengeKind::Knife: return e.source == KillSource::Knife;
    case ChallengeKind::Grenades: return e.source == KillSource::Grenade;
    case ChallengeKind::Barrels: return e.source == KillSource::Barrel;
    case ChallengeKind::Armored: return e.enemy == EnemyType::Armored;
    case ChallengeKind::Rusher: return e.enemy == EnemyType::Rusher;
    case ChallengeKind::Specialists: return isSpecialist(e.enemy);
    case ChallengeKind::Infiltrator: return e.enemy == EnemyType::Infiltrator;
    case ChallengeKind::Grenadier: return e.enemy == EnemyType::Grenadier;
    case ChallengeKind::Sniper: return e.enemy == EnemyType::Sniper;
    case ChallengeKind::Juggernaut: return e.enemy == EnemyType::Juggernaut;
    case ChallengeKind::Bomber: return e.enemy == EnemyType::Bomber;
    case ChallengeKind::Shieldbearer: return e.enemy == EnemyType::Shieldbearer;
    case ChallengeKind::K9: return e.enemy == EnemyType::K9;
    case ChallengeKind::FortressKills: return e.source == KillSource::Fortress;
    case ChallengeKind::Wave:
    case ChallengeKind::Streak:
    case ChallengeKind::Moving:
    case ChallengeKind::HardcoreWave:
    case ChallengeKind::Evacuation:
    case ChallengeKind::OverdriveWave: return false;
    }
    return false;
}

void recordChallenges(Progress& p, const Values& values, const ProgressEvent& e,
                      std::vector<ProgressNotice>& notices) {
    for (int weekly = 0; weekly < 2; ++weekly) {
        std::vector<ChallengeState>& list = weekly ? p.weekly : p.daily;
        for (ChallengeState& c : list) {
            if (c.completed || !challengeCounts(c, e)) continue;
            if (c.templateData.kind == ChallengeKind::Wave) c.progress = std::max(c.progress, e.wave);
            else ++c.progress;
            if (c.progress < c.templateData.target) continue;
            c.progress = c.templateData.target;
            c.completed = true;
            ProgressNotice m;
            m.kind = ProgressNotice::Kind::Challenge;
            m.xp = challengeXp(c, values, weekly == 1);
            m.text = std::string(weekly ? "Weekly" : "Daily") + " challenge completed: " + challengeText(c, values) +
                     " (+" + std::to_string(m.xp) + " XP)";
            notices.push_back(m);
            grantPlayerXp(p, values, m.xp, notices);
        }
    }
}

} // namespace

std::vector<ProgressNotice> recordProgressEvent(Progress& p, const Values& values, const ProgressEvent& e) {
    std::vector<ProgressNotice> notices;
    const std::vector<std::uint8_t> profileBefore = unlockedProfileItems(values, p);
    switch (e.kind) {
    case ProgressEvent::Kind::Kill: {
        if (e.pvp) {
            if (p.stats.pvpKills < 1000000000) ++p.stats.pvpKills;
            if (e.headshot && p.stats.pvpHeadshots < 1000000000) ++p.stats.pvpHeadshots;
        } else {
            ++p.stats.kills;
            if (e.headshot) ++p.stats.headshots;
            if (e.source == KillSource::Fortress && p.stats.fortressKills < 1000000000) ++p.stats.fortressKills;
        }
        grantPlayerXp(p, values, e.xp, notices);
        if (e.source == KillSource::Weapon && e.weapon >= 0 && e.weapon < WEAPON_COUNT) {
            const WeaponClass k = static_cast<WeaponClass>(e.weapon);
            ++p.weapon(k).kills;
            if (e.headshot) ++p.weapon(k).headKills;
            grantWeaponXp(p, values, k, e.xp, notices);
            recordCamos(p, values, k, e, notices);
        }
        break;
    }
    case ProgressEvent::Kind::PvpDeath:
        if (p.stats.pvpDeaths < 1000000000) ++p.stats.pvpDeaths;
        break;
    case ProgressEvent::Kind::PvpMatchEnd:
        if (p.stats.pvpMatches < 1000000000) ++p.stats.pvpMatches;
        if (e.wave > 0) {
            if (p.stats.pvpWins < 1000000000) ++p.stats.pvpWins;
            grantPlayerXp(p, values, e.xp, notices);
        } else {
            if (p.stats.pvpLosses < 1000000000) ++p.stats.pvpLosses;
        }
        break;
    case ProgressEvent::Kind::Wave:
        p.stats.bestWave = std::max(p.stats.bestWave, e.wave);
        if (e.hardcore) p.stats.bestHardcoreWave = std::max(p.stats.bestHardcoreWave, e.wave);
        break;
    case ProgressEvent::Kind::BossWin: {
        const std::size_t g = static_cast<std::size_t>(e.enemy);
        if (isBossEnemy(e.enemy) && g < p.stats.bossWins.size() && p.stats.bossWins[g] < 1000000000) {
            ++p.stats.bossWins[g];
        }
        break;
    }
    case ProgressEvent::Kind::Revive:
        if (p.stats.revives < 1000000000) ++p.stats.revives;
        break;
    case ProgressEvent::Kind::Evacuation:
        if (p.stats.evacuations < 1000000000) ++p.stats.evacuations;
        if (e.wave > 0) p.stats.bestWave = std::max(p.stats.bestWave, e.wave);
        if (e.wave > values.overdrive.fromWave) p.stats.bestOverdriveWave = std::max(p.stats.bestOverdriveWave, e.wave);
        grantPlayerXp(p, values, e.xp, notices);
        break;
    case ProgressEvent::Kind::OverdriveWave:
        if (e.wave > 0) p.stats.bestWave = std::max(p.stats.bestWave, e.wave);
        if (e.wave > values.overdrive.fromWave) p.stats.bestOverdriveWave = std::max(p.stats.bestOverdriveWave, e.wave);
        break;
    case ProgressEvent::Kind::DuelWin:
        if (p.stats.duelWins < 1000000000) ++p.stats.duelWins;
        break;
    case ProgressEvent::Kind::MysteryCrate:
        if (p.stats.mysteryCrates < 1000000000) ++p.stats.mysteryCrates;
        break;
    case ProgressEvent::Kind::Checkpoint:
    case ProgressEvent::Kind::TeamBonus:
        grantPlayerXp(p, values, e.xp, notices);
        break;
    case ProgressEvent::Kind::Streak:
        p.stats.bestStreak = std::max(p.stats.bestStreak, e.streak);
        grantPlayerXp(p, values, e.xp, notices);
        if (e.streak >= 2 && e.source == KillSource::Weapon && e.weapon >= 0 && e.weapon < WEAPON_COUNT) {
            recordCamos(p, values, static_cast<WeaponClass>(e.weapon), e, notices);
        }
        break;
    case ProgressEvent::Kind::Medal: {
        const std::size_t m = static_cast<std::size_t>(e.medal);
        if (m < p.stats.medals.size()) ++p.stats.medals[m];
        grantPlayerXp(p, values, e.xp, notices);
        if (e.medal == Medal::OnTheMove && e.source == KillSource::Weapon && e.weapon >= 0 && e.weapon < WEAPON_COUNT) {
            recordCamos(p, values, static_cast<WeaponClass>(e.weapon), e, notices);
        }
        break;
    }
    }
    recordChallenges(p, values, e, notices);
    recordTrophies(p, values, e, notices);
    markNewProfileUnlocks(p, values, profileBefore, &notices);
    return notices;
}

void recordRoundEnd(Progress& p, int wave, float seconds) {
    ++p.stats.rounds;
    p.stats.bestWave = std::max(p.stats.bestWave, wave);
    p.stats.playtime += std::max(seconds, 0.0f);
}

void recordRoundEnd(Progress& p, int wave, float seconds, const HudState& round) {
    recordRoundEnd(p, wave, seconds);
    p.stats.longestHit = std::max(p.stats.longestHit, std::min(round.longestHit, 100000.0f));
    p.stats.bestKills = std::max(p.stats.bestKills, round.kills);
    for (int k = 0; k < WEAPON_COUNT && k < WEAPON_COUNTER_COUNT; ++k) {
        WeaponProgress& wf = p.weapons[static_cast<std::size_t>(k)];
        const WeaponCounter& z = round.weapons[static_cast<std::size_t>(k)];
        wf.shots = static_cast<int>(std::min<long long>(static_cast<long long>(wf.shots) + std::max(z.shots, 0), 1000000000LL));
        wf.hits = static_cast<int>(std::min<long long>(static_cast<long long>(wf.hits) + std::max(z.hits, 0), 1000000000LL));
    }
}

void recordRoundEnd(Progress& p, const Values& values, int wave, float seconds, const HudState& round) {
    const std::vector<std::uint8_t> profileBefore = unlockedProfileItems(values, p);
    recordRoundEnd(p, wave, seconds, round);
    markNewProfileUnlocks(p, values, profileBefore, nullptr);
}

// --- "NEW" Badge ------------------------------------------------------------

std::string unseenKeyPart(WeaponClass weaponClass, const std::string& part) {
    return std::string(weaponId(weaponClass)) + ":" + part;
}

std::string unseenKeyPerk(const std::string& id) {
    return "perk:" + id;
}

std::string unseenKeyWeapon(WeaponClass weaponClass) {
    return std::string("waffe:") + weaponId(weaponClass);
}

bool isUnseen(const Progress& p, const std::string& key) {
    return contains(p.unseen, key);
}

bool clearUnseen(Progress& p, const std::string& key) {
    const auto it = std::find(p.unseen.begin(), p.unseen.end(), key);
    if (it == p.unseen.end()) return false;
    p.unseen.erase(it);
    return true;
}

// --- "Almost There!" --------------------------------------------------------

std::vector<NextGoal> nextGoals(const Progress& p, const Values& values, std::size_t count) {
    std::vector<NextGoal> goals;
    const ProgressValues& pv = values.progress;
    if (!pv.loaded) return goals;
    auto onlyLeft = [](int rem) { return std::string(rem <= 10 ? "Only " : "") + std::to_string(rem); };

    const LevelInfo sl = playerLevel(pv, p.playerXp);
    if (!sl.maxed && sl.xpForLevel > 0) {
        NextGoal z;
        z.kind = NextGoal::Kind::PlayerLevel;
        z.remaining = sl.xpForLevel - sl.xpInLevel;
        z.ratio = static_cast<float>(sl.xpInLevel) / static_cast<float>(sl.xpForLevel);
        z.text = std::to_string(z.remaining) + " XP to Player Level " + std::to_string(sl.level + 1);
        goals.push_back(z);
    }
    for (int k = 0; k < WEAPON_COUNT; ++k) {
        const WeaponClass wc = static_cast<WeaponClass>(k);
        const WeaponProgress& wf = p.weapon(wc);
        if (!isWeaponUnlocked(values, p, wc) || (wf.xp <= 0 && wf.kills <= 0)) continue;
        const std::string name = values.baseWeapon(wc).name;
        const LevelInfo wl = weaponLevel(pv, wf.xp);
        if (!wl.maxed && wl.xpForLevel > 0) {
            NextGoal z;
            z.kind = NextGoal::Kind::WeaponLevel;
            z.weapon = k;
            z.remaining = wl.xpForLevel - wl.xpInLevel;
            z.ratio = static_cast<float>(wl.xpInLevel) / static_cast<float>(wl.xpForLevel);
            z.text = std::to_string(z.remaining) + " XP to " + name + " Level " + std::to_string(wl.level + 1);
            goals.push_back(z);
        }
        for (const CamoChallenge& t : pv.camoChallenges) {
            if (t.allGold || t.target <= 0 || contains(wf.unlockedCamos, t.partId)) continue;
            bool ready = true;
            for (const std::string& prev : t.prerequisite) ready = ready && contains(wf.unlockedCamos, prev);
            if (!ready) continue;
            int prog = 0;
            for (const auto& [id, n] : wf.camoProgress) prog = id == t.partId ? n : prog;
            NextGoal z;
            z.kind = NextGoal::Kind::Camo;
            z.weapon = k;
            z.remaining = std::max(t.target - prog, 1);
            z.ratio = std::clamp(static_cast<float>(prog) / static_cast<float>(t.target), 0.0f, 1.0f);
            const bool one = z.remaining == 1;
            const bool isExplosiveProjectile = values.baseWeapon(wc).isProjectile &&
                                               values.baseWeapon(wc).projectileEffect == ProjectileEffect::Explosion;
            const char* what = one ? "Kill" : "Kills";
            switch (t.kind) {
            case ChallengeKind::Headshots:
                what = isExplosiveProjectile ? (one ? "Direct Hit" : "Direct Hits") : (one ? "Headshot" : "Headshots");
                break;
            case ChallengeKind::Armored: what = "Armored"; break;
            case ChallengeKind::Rusher: what = one ? "Rusher" : "Rushers"; break;
            case ChallengeKind::Specialists: what = one ? "Specialist" : "Specialists"; break;
            case ChallengeKind::Infiltrator: what = one ? "Infiltrator" : "Infiltrators"; break;
            case ChallengeKind::Grenadier: what = one ? "Grenadier" : "Grenadiers"; break;
            case ChallengeKind::Sniper: what = one ? "Sniper" : "Snipers"; break;
            case ChallengeKind::Juggernaut: what = one ? "Juggernaut" : "Juggernauts"; break;
            case ChallengeKind::Streak: what = one ? "Streak" : "Streaks"; break;
            case ChallengeKind::Moving: what = one ? "Kill on the Move" : "Kills on the Move"; break;
            case ChallengeKind::K9: what = one ? "K9 Dog" : "K9 Dogs"; break;
            default: break;
            }
            z.text = onlyLeft(z.remaining) + " " + what + " to " + partName(values, wc, t.partId) + " (" + name + ")";
            goals.push_back(z);
        }
    }
    for (int weekly = 0; weekly < 2; ++weekly) {
        for (const ChallengeState& c : weekly ? p.weekly : p.daily) {
            if (c.completed || c.templateData.kind == ChallengeKind::Wave || c.templateData.target <= 0) continue;
            NextGoal z;
            z.kind = NextGoal::Kind::Challenge;
            z.remaining = std::max(c.templateData.target - c.progress, 1);
            z.ratio = std::clamp(static_cast<float>(c.progress) / static_cast<float>(c.templateData.target), 0.0f, 1.0f);
            z.text = onlyLeft(z.remaining) + " left for " + (weekly ? "Weekly" : "Daily") + " \"" +
                     challengeText(c, values) + "\" (+" + std::to_string(challengeXp(c, values, weekly == 1)) + " XP)";
            goals.push_back(z);
        }
    }
    std::stable_sort(goals.begin(), goals.end(), [](const NextGoal& a, const NextGoal& b) { return a.ratio > b.ratio; });
    if (goals.size() > count) goals.resize(count);
    return goals;
}

// ---------------------------------------------------------------------------
// Daily and Weekly Challenges
// ---------------------------------------------------------------------------

namespace {

void rollChallenges(std::vector<ChallengeState>& dst, const std::vector<ChallengeTemplate>& pool, int count, int defaultXp,
                    std::uint64_t seed, const Values& values, const Progress& p) {
    std::vector<ChallengeTemplate> possible;
    for (const ChallengeTemplate& v : pool) {
        if (v.kind == ChallengeKind::WeaponKills && !isWeaponUnlocked(values, p, static_cast<WeaponClass>(v.weapon))) continue;
        possible.push_back(v);
    }
    Random rng(seed);
    // Fisher-Yates shuffle and take the first `count`: no duplicate challenges.
    for (std::size_t i = possible.size(); i > 1; --i) {
        const std::size_t j = rng.nextInt(static_cast<std::uint32_t>(i));
        std::swap(possible[i - 1], possible[j]);
    }
    dst.clear();
    for (std::size_t i = 0; i < possible.size() && static_cast<int>(i) < count; ++i) {
        ChallengeState c;
        c.templateData = possible[i];
        if (c.templateData.xp <= 0) c.templateData.xp = defaultXp;
        dst.push_back(c);
    }
}

} // namespace

bool refreshChallenges(Progress& p, const Values& values, int today) {
    const ProgressValues& pv = values.progress;
    if (!pv.loaded) return false;
    bool updated = false;
    if (p.dailyDay != today) {
        rollChallenges(p.daily, pv.daily, pv.dailyCount, pv.dailyXp,
                       p.seed ^ (static_cast<std::uint64_t>(today) * 0x9E3779B97F4A7C15ull), values, p);
        p.dailyDay = today;
        updated = true;
    }
    const int week = mondayOfWeek(today);
    if (p.weeklyWeek != week) {
        rollChallenges(p.weekly, pv.weekly, pv.weeklyCount, pv.weeklyXp,
                       p.seed ^ (static_cast<std::uint64_t>(week) * 0xC2B2AE3D27D4EB4Full + 0x165667B19E3779F9ull), values, p);
        p.weeklyWeek = week;
        updated = true;
    }
    return updated;
}

std::string challengeText(const ChallengeState& c, const Values& values) {
    const int n = c.templateData.target;
    const std::string num = std::to_string(n);
    switch (c.templateData.kind) {
    case ChallengeKind::Kills: return num + (n == 1 ? " Kill" : " Kills");
    case ChallengeKind::WeaponKills: {
        const std::string weapon = c.templateData.weapon >= 0 && c.templateData.weapon < WEAPON_COUNT
                                       ? values.baseWeapon(static_cast<WeaponClass>(c.templateData.weapon)).name
                                       : std::string("?");
        return num + (n == 1 ? " Kill" : " Kills") + " with " + weapon;
    }
    case ChallengeKind::Headshots: return num + (n == 1 ? " Headshot Kill" : " Headshot Kills");
    case ChallengeKind::Knife: return num + (n == 1 ? " Knife Kill" : " Knife Kills");
    case ChallengeKind::Grenades: return num + (n == 1 ? " Grenade Kill" : " Grenade Kills");
    case ChallengeKind::Barrels: return num + (n == 1 ? " Barrel Kill" : " Barrel Kills");
    case ChallengeKind::Armored: return "Eliminate " + num + " Armored";
    case ChallengeKind::Rusher: return "Eliminate " + num + (n == 1 ? " Rusher" : " Rushers");
    case ChallengeKind::Wave: return "Reach Wave " + num;
    case ChallengeKind::Specialists: return "Eliminate " + num + (n == 1 ? " Specialist" : " Specialists");
    case ChallengeKind::Infiltrator: return "Eliminate " + num + (n == 1 ? " Infiltrator" : " Infiltrators");
    case ChallengeKind::Grenadier: return "Eliminate " + num + (n == 1 ? " Grenadier" : " Grenadiers");
    case ChallengeKind::Sniper: return "Eliminate " + num + (n == 1 ? " Sniper" : " Snipers");
    case ChallengeKind::Juggernaut: return "Eliminate " + num + (n == 1 ? " Juggernaut" : " Juggernauts");
    case ChallengeKind::Streak: return num + (n == 1 ? " Streak" : " Streaks");
    case ChallengeKind::Moving: return num + (n == 1 ? " Kill on the Move" : " Kills on the Move");
    case ChallengeKind::Bomber: return "Eliminate " + num + (n == 1 ? " Bomber" : " Bombers");
    case ChallengeKind::Shieldbearer: return "Eliminate " + num + (n == 1 ? " Shieldbearer" : " Shieldbearers");
    case ChallengeKind::HardcoreWave: return "Reach Wave " + num + " (Hardcore)";
    case ChallengeKind::Evacuation: return num + (n == 1 ? " Evacuation" : " Evacuations");
    case ChallengeKind::OverdriveWave: return "Reach Overdrive Wave " + num;
    case ChallengeKind::K9: return "Eliminate " + num + (n == 1 ? " K9 Dog" : " K9 Dogs");
    case ChallengeKind::FortressKills: return num + (n == 1 ? " Fortress Turret Kill" : " Fortress Turret Kills");
    }
    return num;
}

int challengeXp(const ChallengeState& c, const Values& values, bool weekly) {
    if (c.templateData.xp > 0) return c.templateData.xp;
    return weekly ? values.progress.weeklyXp : values.progress.dailyXp;
}

// ---------------------------------------------------------------------------
// File Persistence
// ---------------------------------------------------------------------------

namespace {

toml::array challengesToToml(const std::vector<ChallengeState>& list) {
    toml::array a;
    for (const ChallengeState& s : list) {
        toml::table t;
        t.insert("challenge", challengeKindId(s.templateData.kind));
        if (s.templateData.weapon >= 0 && s.templateData.weapon < WEAPON_COUNT) {
            t.insert("weapon", weaponId(static_cast<WeaponClass>(s.templateData.weapon)));
        }
        t.insert("count", s.templateData.target);
        t.insert("xp", s.templateData.xp);
        t.insert("progress", s.progress);
        t.insert("done", s.completed);
        a.push_back(std::move(t));
    }
    return a;
}

std::vector<ChallengeState> challengesFromToml(const toml::array* a) {
    std::vector<ChallengeState> list;
    if (!a) return list;
    for (const toml::node& n : *a) {
        const toml::table* t = n.as_table();
        if (!t) continue;
        const std::optional<ChallengeKind> kind = challengeKindFromId((*t)["challenge"].value_or(std::string()));
        if (!kind) continue;
        ChallengeState s;
        s.templateData.kind = *kind;
        if (const std::optional<WeaponClass> k = weaponFromId((*t)["weapon"].value_or(std::string()))) {
            s.templateData.weapon = static_cast<int>(*k);
        }
        if (s.templateData.kind == ChallengeKind::WeaponKills && s.templateData.weapon < 0) continue;
        s.templateData.target = std::max(1, static_cast<int>((*t)["count"].value_or(std::int64_t{1})));
        s.templateData.xp = std::max(0, static_cast<int>((*t)["xp"].value_or(std::int64_t{0})));
        s.progress = std::clamp(static_cast<int>((*t)["progress"].value_or(std::int64_t{0})), 0, s.templateData.target);
        s.completed = (*t)["done"].value_or(false);
        list.push_back(s);
    }
    return list;
}

template <typename View>
int clampInt(const View& n, int defaultVal = 0) {
    const std::int64_t val = n.value_or(static_cast<std::int64_t>(defaultVal));
    return static_cast<int>(std::clamp<std::int64_t>(val, 0, 1000000000));
}

} // namespace

std::string toText(const Progress& p) {
    toml::table t;
    t.insert("version", 1);
    t.insert("player_xp", p.playerXp);
    t.insert("seed", static_cast<std::int64_t>(p.seed & 0x3FFFFFFFFFFFFFFFull));

    toml::table weapons;
    for (int k = 0; k < WEAPON_COUNT; ++k) {
        const WeaponProgress& wf = p.weapons[static_cast<std::size_t>(k)];
        toml::table w;
        w.insert("xp", wf.xp);
        w.insert("kills", wf.kills);
        w.insert("head_kills", wf.headKills);
        w.insert("kills_before_head_count", wf.killsBeforeHeadTracking);
        w.insert("shots", wf.shots);
        w.insert("hits", wf.hits);
        toml::array unlocked;
        for (const std::string& id : wf.unlockedCamos) unlocked.push_back(id);
        w.insert("camos", std::move(unlocked));
        toml::table prog;
        for (const auto& [id, n] : wf.camoProgress) prog.insert(id, n);
        w.insert("camo_progress", std::move(prog));
        weapons.insert(weaponId(static_cast<WeaponClass>(k)), std::move(w));
    }
    t.insert("weapons", std::move(weapons));

    toml::table challenges;
    challenges.insert("day", p.dailyDay);
    challenges.insert("week", p.weeklyWeek);
    challenges.insert("daily", challengesToToml(p.daily));
    challenges.insert("weekly", challengesToToml(p.weekly));
    t.insert("challenges", std::move(challenges));

    toml::table stats;
    stats.insert("matches", p.stats.rounds);
    stats.insert("kills", p.stats.kills);
    stats.insert("headshots", p.stats.headshots);
    stats.insert("best_wave", p.stats.bestWave);
    stats.insert("playtime_seconds", p.stats.playtime);
    stats.insert("best_streak", p.stats.bestStreak);
    stats.insert("longest_hit", static_cast<double>(p.stats.longestHit));
    stats.insert("best_kills", p.stats.bestKills);
    toml::table medals;
    for (int m = 0; m < MEDAL_COUNT; ++m) {
        medals.insert(medalId(static_cast<Medal>(m)), p.stats.medals[static_cast<std::size_t>(m)]);
    }
    stats.insert("medals", std::move(medals));
    if (p.stats.bestHardcoreWave > 0) stats.insert("best_hardcore_wave", p.stats.bestHardcoreWave);
    if (p.stats.revives > 0) stats.insert("revives", p.stats.revives);
    if (p.stats.pvpMatches > 0) stats.insert("pvp_matches", p.stats.pvpMatches);
    if (p.stats.pvpWins > 0) stats.insert("pvp_wins", p.stats.pvpWins);
    if (p.stats.pvpLosses > 0) stats.insert("pvp_losses", p.stats.pvpLosses);
    if (p.stats.pvpKills > 0) stats.insert("pvp_kills", p.stats.pvpKills);
    if (p.stats.pvpDeaths > 0) stats.insert("pvp_deaths", p.stats.pvpDeaths);
    if (p.stats.pvpHeadshots > 0) stats.insert("pvp_headshots", p.stats.pvpHeadshots);
    if (p.stats.evacuations > 0) stats.insert("evacuations", p.stats.evacuations);
    if (p.stats.bestOverdriveWave > 0) stats.insert("best_overdrive_wave", p.stats.bestOverdriveWave);
    if (p.stats.duelWins > 0) stats.insert("duel_wins", p.stats.duelWins);
    if (p.stats.mysteryCrates > 0) stats.insert("mystery_crates", p.stats.mysteryCrates);
    if (p.stats.fortressKills > 0) stats.insert("fortress_kills", p.stats.fortressKills);
    toml::table bossWins;
    for (int g = 0; g < ENEMY_TYPE_COUNT; ++g) {
        const char* id = bossId(g);
        const int wins = p.stats.bossWins[static_cast<std::size_t>(g)];
        if (id && wins > 0) bossWins.insert(id, wins);
    }
    if (!bossWins.empty()) stats.insert("boss_kills", std::move(bossWins));
    t.insert("stats", std::move(stats));

    toml::array unseenArr;
    for (const std::string& key : p.unseen) unseenArr.push_back(key);
    t.insert("new", std::move(unseenArr));

    if (!p.unlockedTrophies.empty()) {
        toml::array tf;
        for (const std::string& s : p.unlockedTrophies) tf.push_back(s);
        t.insert("trophies_unlocked", std::move(tf));
    }
    if (!p.trophyProgress.empty()) {
        toml::table ts;
        for (const auto& [id, n] : p.trophyProgress) ts.insert(id, n);
        t.insert("trophy_progress", std::move(ts));
    }

    std::ostringstream text;
    text << "# Milly save file (levels, unlocks, camos, challenges).\n";
    text << "# Written by the game: after each wave, at round end, and on exit.\n";
    text << "# The previous version is kept alongside as a backup.\n\n";
    text << t << "\n";
    return text.str();
}

bool progressFromText(const std::string& text, Progress* dst, std::string* error) {
    toml::table t;
    try {
        t = toml::parse(text);
    } catch (const toml::parse_error& e) {
        if (error) {
            std::ostringstream m;
            m << "Line " << e.source().begin.line << ": " << e.description();
            *error = m.str();
        }
        return false;
    }
    const std::optional<std::int64_t> version = t["version"].value<std::int64_t>();
    if (!version || *version != 1 || !t["player_xp"].value<std::int64_t>()) {
        if (error) *error = "Not a valid save file (version or player_xp missing).";
        return false;
    }
    Progress p;
    p.playerXp = clampInt(t["player_xp"]);
    p.seed = static_cast<std::uint64_t>(t["seed"].value_or(std::int64_t{1}));
    for (int k = 0; k < WEAPON_COUNT; ++k) {
        const auto w = t["weapons"][weaponId(static_cast<WeaponClass>(k))];
        WeaponProgress& wf = p.weapons[static_cast<std::size_t>(k)];
        wf.xp = clampInt(w["xp"]);
        wf.kills = clampInt(w["kills"]);
        wf.headKills = clampInt(w["head_kills"]);
        wf.killsBeforeHeadTracking = w["head_kills"] ? std::min(clampInt(w["kills_before_head_count"]), wf.kills) : wf.kills;
        wf.shots = clampInt(w["shots"]);
        wf.hits = clampInt(w["hits"]);
        if (const toml::array* unlocked = w["camos"].as_array()) {
            for (const toml::node& n : *unlocked) {
                if (const std::optional<std::string> id = n.value<std::string>(); id && !contains(wf.unlockedCamos, *id)) {
                    wf.unlockedCamos.push_back(*id);
                }
            }
        }
        if (const toml::table* prog = w["camo_progress"].as_table()) {
            for (const auto& [id, n] : *prog) {
                wf.camoProgress.push_back({std::string(id.str()), static_cast<int>(std::max<std::int64_t>(n.value_or(std::int64_t{0}), 0))});
            }
        }
    }
    p.dailyDay = static_cast<int>(t["challenges"]["day"].value_or(std::int64_t{-1}));
    p.weeklyWeek = static_cast<int>(t["challenges"]["week"].value_or(std::int64_t{-1}));
    p.daily = challengesFromToml(t["challenges"]["daily"].as_array());
    p.weekly = challengesFromToml(t["challenges"]["weekly"].as_array());
    p.stats.rounds = clampInt(t["stats"]["matches"]);
    p.stats.kills = clampInt(t["stats"]["kills"]);
    p.stats.headshots = clampInt(t["stats"]["headshots"]);
    p.stats.bestWave = clampInt(t["stats"]["best_wave"]);
    p.stats.playtime = std::max(t["stats"]["playtime_seconds"].value_or(0.0), 0.0);
    p.stats.bestStreak = clampInt(t["stats"]["best_streak"]);
    p.stats.longestHit =
        static_cast<float>(std::clamp(t["stats"]["longest_hit"].value_or(0.0), 0.0, 100000.0));
    p.stats.bestKills = clampInt(t["stats"]["best_kills"]);
    for (int m = 0; m < MEDAL_COUNT; ++m) {
        p.stats.medals[static_cast<std::size_t>(m)] = clampInt(t["stats"]["medals"][medalId(static_cast<Medal>(m))]);
    }
    p.stats.bestHardcoreWave = clampInt(t["stats"]["best_hardcore_wave"]);
    p.stats.revives = clampInt(t["stats"]["revives"]);
    p.stats.pvpMatches = clampInt(t["stats"]["pvp_matches"]);
    p.stats.pvpWins = clampInt(t["stats"]["pvp_wins"]);
    p.stats.pvpLosses = clampInt(t["stats"]["pvp_losses"]);
    p.stats.pvpKills = clampInt(t["stats"]["pvp_kills"]);
    p.stats.pvpDeaths = clampInt(t["stats"]["pvp_deaths"]);
    p.stats.pvpHeadshots = clampInt(t["stats"]["pvp_headshots"]);
    p.stats.evacuations = clampInt(t["stats"]["evacuations"]);
    p.stats.bestOverdriveWave = clampInt(t["stats"]["best_overdrive_wave"]);
    p.stats.duelWins = clampInt(t["stats"]["duel_wins"]);
    p.stats.mysteryCrates = clampInt(t["stats"]["mystery_crates"]);
    p.stats.fortressKills = clampInt(t["stats"]["fortress_kills"]);
    for (int g = 0; g < ENEMY_TYPE_COUNT; ++g) {
        if (const char* id = bossId(g)) {
            p.stats.bossWins[static_cast<std::size_t>(g)] = clampInt(t["stats"]["boss_kills"][id]);
        }
    }
    if (const toml::array* unseenArr = t["new"].as_array()) {
        for (const toml::node& n : *unseenArr) {
            const std::optional<std::string> key = n.value<std::string>();
            if (!key || key->empty()) continue;
            constexpr std::string_view pfx = ":trophaee_prestige_stern";
            constexpr std::string_view obsoleteFireMode = ":fire_mode_conversion";
            if ((key->size() >= pfx.size() &&
                 key->compare(key->size() - pfx.size(), pfx.size(), pfx) == 0) ||
                (key->size() >= obsoleteFireMode.size() &&
                 key->compare(key->size() - obsoleteFireMode.size(), obsoleteFireMode.size(), obsoleteFireMode) == 0)) {
                continue;
            }
            if (p.unseen.size() < 400 && !contains(p.unseen, *key)) p.unseen.push_back(*key);
        }
    }
    const toml::array* tf = t["trophies_unlocked"].as_array();
    if (!tf) tf = t["trophies"].as_array();
    if (tf) {
        for (const toml::node& n : *tf) {
            const std::optional<std::string> s = n.value<std::string>();
            if (s && !s->empty() && *s != "trophaee_prestige_stern" && p.unlockedTrophies.size() < 200 &&
                !contains(p.unlockedTrophies, *s)) {
                p.unlockedTrophies.push_back(*s);
            }
        }
    }
    if (const toml::table* ts = t["trophy_progress"].as_table()) {
        for (const auto& [id, n] : *ts) {
            if (id.str() == "trophaee_prestige_stern") continue;
            p.trophyProgress.push_back({std::string(id.str()), static_cast<int>(std::max<std::int64_t>(n.value_or(std::int64_t{0}), 0))});
        }
    }
    *dst = p;
    return true;
}

namespace {

std::string withSuffix(const std::string& file, const char* suffix) {
    const std::string ext = ".toml";
    if (file.size() > ext.size() && file.compare(file.size() - ext.size(), ext.size(), ext) == 0) {
        return file.substr(0, file.size() - ext.size()) + "." + suffix + ext;
    }
    return file + "." + suffix;
}

// 0 = missing, 1 = loaded, 2 = corrupt
int readSaveFile(const std::string& file, Progress* p, std::string* error) {
    std::error_code ec;
    if (!std::filesystem::exists(file, ec)) return 0;
    std::ifstream in(file, std::ios::binary);
    if (!in) return 2;
    std::ostringstream content;
    content << in.rdbuf();
    return progressFromText(content.str(), p, error) ? 1 : 2;
}

} // namespace

std::string backupPathOf(const std::string& file) {
    return withSuffix(file, "backup");
}

std::string corruptPathOf(const std::string& file) {
    return withSuffix(file, "broken");
}

ProgressLoadResult loadProgress(const std::string& file) {
    ProgressLoadResult res;
    std::string error;
    const int mainRes = readSaveFile(file, &res.progress, &error);
    if (mainRes == 1) return res;

    std::string backupError;
    const int backupRes = readSaveFile(backupPathOf(file), &res.progress, &backupError);
    if (mainRes == 2) {
        res.mainCorrupt = true;
        if (backupRes == 1) {
            res.fromBackup = true;
            res.message = "Save file was corrupted (" + error + "). Loaded backup; the corrupted file " +
                          "will be preserved as " + corruptPathOf(file) + " on next save.";
        } else {
            res.isNew = true;
            res.progress = Progress{};
            res.message = "Save file was corrupted (" + error + ") and backup was unreadable. Starting fresh; " +
                          "the corrupted file will be preserved as " + corruptPathOf(file) + ".";
        }
        return res;
    }
    if (backupRes == 1) {
        res.fromBackup = true;
        res.message = "Save file was missing; loaded backup.";
    } else {
        res.isNew = true;
        res.progress = Progress{};
    }
    return res;
}

bool saveProgress(const Progress& p, const std::string& file, bool* mainCorrupt, std::string* error) {
    namespace fs = std::filesystem;
    const std::string tmp = withSuffix(file, "new");
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) {
            if (error) *error = "Cannot write file " + tmp + ".";
            return false;
        }
        out << toText(p);
        out.flush();
        if (!out) {
            if (error) *error = "Write error on " + tmp + ".";
            return false;
        }
    }
    std::error_code ec;
    if (fs::exists(file, ec)) {
        if (mainCorrupt && *mainCorrupt) {
            fs::remove(corruptPathOf(file), ec);
            fs::rename(file, corruptPathOf(file), ec);
            if (ec) {
                if (error) *error = "Could not move corrupted save aside: " + ec.message();
                return false;
            }
        } else {
            fs::copy_file(file, backupPathOf(file), fs::copy_options::overwrite_existing, ec);
            if (ec) {
                if (error) *error = "Could not write backup: " + ec.message();
                return false;
            }
        }
    }
    if (mainCorrupt) *mainCorrupt = false;
    fs::rename(tmp, file, ec);
    if (ec) {
        ec.clear();
        fs::remove(file, ec);
        fs::rename(tmp, file, ec);
        if (ec) {
            if (error) *error = "Could not replace save file: " + ec.message();
            return false;
        }
    }
    return true;
}

} // namespace milly
