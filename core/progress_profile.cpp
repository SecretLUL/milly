// Player Profile: character skins, accessories, profile pictures, and banners.
// Catalog lives in progress.toml ([profile.<id>]); unlock rules are evaluated here.
#include "core/progress.h"

#include <algorithm>
#include <string>

namespace milly {

namespace {

// What the player has achieved for this condition so far (unclamped).
int achieved(const ProfileItemValues& p, const Progress& prog, int level) {
    const PlayerStats& s = prog.stats;
    switch (p.condition) {
    case ProfileCondition::Free: return 0;
    case ProfileCondition::PlayerLevel: return level;
    case ProfileCondition::Kills: return s.kills;
    case ProfileCondition::Headshots: return s.headshots;
    case ProfileCondition::BestWave: return s.bestWave;
    case ProfileCondition::Rounds: return s.rounds;
    case ProfileCondition::PlaytimeHours:
        return static_cast<int>(std::min(std::max(s.playtime, 0.0) / 3600.0, 1000000.0));
    case ProfileCondition::Medal:
        return p.medal >= 0 && p.medal < MEDAL_COUNT ? s.medals[static_cast<std::size_t>(p.medal)] : 0;
    case ProfileCondition::BossWin:
        return p.enemy >= 0 && p.enemy < ENEMY_TYPE_COUNT ? s.bossWins[static_cast<std::size_t>(p.enemy)] : 0;
    case ProfileCondition::WaveBossWins: {
        // The four wave bosses combined; Commander VEX has its own condition (boss_kill).
        long long sum = 0;
        for (int g = 0; g < ENEMY_TYPE_COUNT; ++g) {
            const EnemyType type = static_cast<EnemyType>(g);
            if (isBossEnemy(type) && !isFinalBoss(type)) sum += s.bossWins[static_cast<std::size_t>(g)];
        }
        return static_cast<int>(std::min<long long>(sum, 1000000000LL));
    }
    case ProfileCondition::HardcoreWave: return s.bestHardcoreWave;
    case ProfileCondition::Revives: return s.revives;
    case ProfileCondition::Evacuations: return s.evacuations;
    case ProfileCondition::OverdriveWave: return s.bestOverdriveWave;
    }
    return 0;
}

bool isUnlocked(const ProfileItemValues& p, const Progress& prog, int level) {
    return p.condition == ProfileCondition::Free || achieved(p, prog, level) >= std::max(p.target, 1);
}

// Returns the item only if it matches the given kind (and slot for accessories).
const ProfileItemValues* itemFor(const Values& values, const std::string& id, ProfileKind kind, const ProfileSlot* slot) {
    const ProfileItemValues* p = findProfileItem(values, id);
    if (!p || p->kind != kind) return nullptr;
    if (slot && p->slot != *slot) return nullptr;
    return p;
}

std::string bossName(int enemy) {
    switch (static_cast<EnemyType>(enemy)) {
    case EnemyType::Juggernaut: return "Juggernaut";
    case EnemyType::Pyro: return "Pyro";
    case EnemyType::Phantom: return "Phantom";
    case EnemyType::Technician: return "Technician";
    case EnemyType::CommanderVex: return "Commander VEX";
    default: return "Boss";
    }
}

} // namespace

const ProfileItemValues* findProfileItem(const Values& values, const std::string& id) {
    if (id.empty()) return nullptr;
    for (const ProfileItemValues& p : values.progress.profileItems) {
        if (p.id == id) return &p;
    }
    return nullptr;
}

const ProfileItemValues* findProfileItemByNum(const Values& values, ProfileKind kind, int num) {
    if (num <= 0) return nullptr;
    for (const ProfileItemValues& p : values.progress.profileItems) {
        if (p.kind == kind && p.num == num) return &p;
    }
    return nullptr;
}

ProfileLock profileItemLock(const Values& values, const Progress& prog, const std::string& id) {
    ProfileLock lock;
    const ProgressValues& pv = values.progress;
    if (id.empty()) return lock; // default item
    const ProfileItemValues* p = findProfileItem(values, id);
    if (!p) {
        lock.unlocked = false; // unknown: never unlocked
        lock.target = 1;
        return lock;
    }
    lock.condition = p->condition;
    lock.enemy = p->enemy;
    lock.medal = p->medal;
    if (p->condition == ProfileCondition::Free) return lock;
    lock.target = std::max(p->target, 1);
    const int val = achieved(*p, prog, playerLevel(pv, prog.playerXp).level);
    lock.current = std::clamp(val, 0, lock.target);
    lock.unlocked = !pv.loaded || val >= lock.target;
    return lock;
}

bool isProfileItemUnlocked(const Values& values, const Progress& prog, const std::string& id) {
    return profileItemLock(values, prog, id).unlocked;
}

std::string profileLockReason(const Values& values, const Progress& prog, const std::string& id) {
    const ProfileLock s = profileItemLock(values, prog, id);
    if (s.unlocked) return {};
    const std::string target = std::to_string(s.target);
    const std::string progress = " (" + std::to_string(s.current) + " / " + target + ")";
    switch (s.condition) {
    case ProfileCondition::Free: break;
    case ProfileCondition::PlayerLevel: return "Reach Player Level " + target + progress;
    case ProfileCondition::Kills: return "Get " + target + " kills" + progress;
    case ProfileCondition::Headshots: return "Get " + target + " headshot kills" + progress;
    case ProfileCondition::BestWave: return "Reach Wave " + target + progress;
    case ProfileCondition::Rounds: return "Play " + target + " rounds" + progress;
    case ProfileCondition::PlaytimeHours: return "Play " + target + " hours" + progress;
    case ProfileCondition::Medal:
        return "Earn " + target + "x Medal \"" +
               (s.medal >= 0 && s.medal < MEDAL_COUNT ? medalName(static_cast<Medal>(s.medal)) : "?") +
               "\"" + progress;
    case ProfileCondition::BossWin: return "Defeat " + bossName(s.enemy) + " " + target + "x" + progress;
    case ProfileCondition::WaveBossWins: return "Defeat " + target + " wave bosses" + progress;
    case ProfileCondition::HardcoreWave: return "Reach Wave " + target + " in Hardcore" + progress;
    case ProfileCondition::Revives: return "Revive " + target + " teammates" + progress;
    case ProfileCondition::Evacuations:
        return "Complete " + target + (s.target == 1 ? " Evacuation" : " Evacuations") + progress;
    case ProfileCondition::OverdriveWave: return "Reach Overdrive Wave " + target + progress;
    }
    return "locked";
}

Appearance effectiveAppearance(const Appearance& appearance, const Values& values, const Progress* prog) {
    Appearance out;
    const int level = prog ? playerLevel(values.progress, prog->playerXp).level : 0;
    auto check = [&](const std::string& id, ProfileKind kind, const ProfileSlot* slot) -> std::string {
        const ProfileItemValues* p = itemFor(values, id, kind, slot);
        if (!p) return {};
        if (prog && values.progress.loaded && !isUnlocked(*p, *prog, level)) return {};
        return id;
    };
    const ProfileSlot head = ProfileSlot::Head, face = ProfileSlot::Face, back = ProfileSlot::Back;
    out.skin = check(appearance.skin, ProfileKind::Skin, nullptr);
    out.head = check(appearance.head, ProfileKind::Accessory, &head);
    out.face = check(appearance.face, ProfileKind::Accessory, &face);
    out.back = check(appearance.back, ProfileKind::Accessory, &back);
    out.picture = check(appearance.picture, ProfileKind::Picture, nullptr);
    out.banner = check(appearance.banner, ProfileKind::Banner, nullptr);
    return out;
}

NetAppearance appearanceToNet(const Values& values, const Appearance& appearance, int level) {
    auto num = [&](const std::string& id, ProfileKind kind) -> std::uint8_t {
        const ProfileItemValues* p = findProfileItem(values, id);
        return p && p->kind == kind ? static_cast<std::uint8_t>(std::clamp(p->num, 0, 255)) : std::uint8_t{0};
    };
    NetAppearance n;
    n.level = static_cast<std::uint8_t>(std::clamp(level, 0, 255));
    n.skin = num(appearance.skin, ProfileKind::Skin);
    n.head = num(appearance.head, ProfileKind::Accessory);
    n.face = num(appearance.face, ProfileKind::Accessory);
    n.back = num(appearance.back, ProfileKind::Accessory);
    n.picture = num(appearance.picture, ProfileKind::Picture);
    n.banner = num(appearance.banner, ProfileKind::Banner);
    return n;
}

Appearance appearanceFromNet(const Values& values, const NetAppearance& net) {
    auto id = [&](std::uint8_t num, ProfileKind kind, const ProfileSlot* slot) -> std::string {
        const ProfileItemValues* p = findProfileItemByNum(values, kind, num);
        if (!p || (slot && p->slot != *slot)) return {};
        return p->id;
    };
    const ProfileSlot head = ProfileSlot::Head, face = ProfileSlot::Face, back = ProfileSlot::Back;
    Appearance a;
    a.skin = id(net.skin, ProfileKind::Skin, nullptr);
    a.head = id(net.head, ProfileKind::Accessory, &head);
    a.face = id(net.face, ProfileKind::Accessory, &face);
    a.back = id(net.back, ProfileKind::Accessory, &back);
    a.picture = id(net.picture, ProfileKind::Picture, nullptr);
    a.banner = id(net.banner, ProfileKind::Banner, nullptr);
    return a;
}

std::string unseenKeyProfile(const std::string& id) {
    return "profil:" + id;
}

std::vector<std::uint8_t> unlockedProfileItems(const Values& values, const Progress& prog) {
    const ProgressValues& pv = values.progress;
    std::vector<std::uint8_t> list(pv.profileItems.size(), 1);
    if (!pv.loaded) return list;
    const int level = playerLevel(pv, prog.playerXp).level;
    for (std::size_t i = 0; i < pv.profileItems.size(); ++i) {
        list[i] = isUnlocked(pv.profileItems[i], prog, level) ? 1 : 0;
    }
    return list;
}

void markNewProfileUnlocks(Progress& prog, const Values& values, const std::vector<std::uint8_t>& before,
                           std::vector<ProgressNotice>* notices) {
    const ProgressValues& pv = values.progress;
    if (!pv.loaded || before.size() != pv.profileItems.size()) return;
    const int level = playerLevel(pv, prog.playerXp).level;
    for (std::size_t i = 0; i < pv.profileItems.size(); ++i) {
        const ProfileItemValues& p = pv.profileItems[i];
        if (before[i] || !isUnlocked(p, prog, level)) continue;
        const std::string key = unseenKeyProfile(p.id);
        if (std::find(prog.unseen.begin(), prog.unseen.end(), key) == prog.unseen.end()) {
            if (prog.unseen.size() >= 400) prog.unseen.erase(prog.unseen.begin());
            prog.unseen.push_back(key);
        }
        if (notices) {
            const char* kindStr = "Profile Picture";
            if (p.kind == ProfileKind::Skin) kindStr = "Skin";
            else if (p.kind == ProfileKind::Accessory) kindStr = "Accessory";
            else if (p.kind == ProfileKind::Banner) kindStr = "Banner";
            ProgressNotice m;
            m.kind = ProgressNotice::Kind::Profile;
            m.itemId = p.id;
            m.text = std::string(kindStr) + " \"" + p.name + "\" unlocked";
            notices->push_back(std::move(m));
        }
    }
}

} // namespace milly
