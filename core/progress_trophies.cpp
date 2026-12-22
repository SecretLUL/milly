// Trophy charms and equipment unlocks.
#include "core/progress.h"

#include <algorithm>
#include <string>

namespace milly {

namespace {

bool containsText(const std::vector<std::string>& list, const std::string& id) {
    return std::find(list.begin(), list.end(), id) != list.end();
}

int& trophyProgressOf(Progress& p, const std::string& id) {
    for (auto& [tid, prog] : p.trophyProgress) {
        if (tid == id) return prog;
    }
    p.trophyProgress.push_back({id, 0});
    return p.trophyProgress.back().second;
}

int readTrophyProgress(const Progress& p, const std::string& id) {
    for (const auto& [tid, prog] : p.trophyProgress) {
        if (tid == id) return prog;
    }
    return 0;
}

std::string trophyDisplayName(const Values& values, const std::string& id) {
    const AttachmentValues* a = findAttachment(values, id, WeaponClass::AssaultRifle);
    return a ? a->name : id;
}

void markTrophyUnseen(Progress& p, const Values& values, const std::string& id) {
    for (int k = 0; k < WEAPON_COUNT; ++k) {
        const WeaponClass wc = static_cast<WeaponClass>(k);
        if (!findAttachment(values, id, wc)) continue;
        const std::string key = unseenKeyPart(wc, id);
        if (key.empty() || containsText(p.unseen, key)) continue;
        if (p.unseen.size() >= 400) p.unseen.erase(p.unseen.begin());
        p.unseen.push_back(key);
    }
}

void unlockTrophy(Progress& p, const Values& values, const TrophyChallenge& tc,
                  std::vector<ProgressNotice>* notices) {
    if (containsText(p.unlockedTrophies, tc.partId)) return;
    p.unlockedTrophies.push_back(tc.partId);
    markTrophyUnseen(p, values, tc.partId);
    if (notices) {
        ProgressNotice m;
        m.kind = ProgressNotice::Kind::Trophy;
        m.itemId = tc.partId;
        m.text = "Trophy \"" + trophyDisplayName(values, tc.partId) + "\" unlocked";
        notices->push_back(std::move(m));
    }
}

bool isSpecialistType(EnemyType type) {
    return isSpecialistEnemy(type);
}

} // namespace

bool isLethalUnlocked(const Values& values, const Progress& p, LethalKind kind) {
    const ProgressValues& pv = values.progress;
    if (!pv.loaded) return true;
    const int idx = static_cast<int>(kind);
    if (idx < 0 || idx >= LETHAL_COUNT) return false;
    return playerLevel(pv, p.playerXp).level >= pv.lethalUnlockLevel[static_cast<std::size_t>(idx)];
}

bool isTacticalUnlocked(const Values& values, const Progress& p, TacticalKind kind) {
    const ProgressValues& pv = values.progress;
    if (!pv.loaded) return true;
    const int idx = static_cast<int>(kind);
    if (idx < 0 || idx >= TACTICAL_COUNT) return false;
    return playerLevel(pv, p.playerXp).level >= pv.tacticalUnlockLevel[static_cast<std::size_t>(idx)];
}

bool isFieldUpgradeUnlocked(const Values& values, const Progress& p, FieldUpgradeKind kind) {
    const ProgressValues& pv = values.progress;
    if (!pv.loaded) return true;
    const int idx = static_cast<int>(kind);
    if (idx < 0 || idx >= FIELD_COUNT) return false;
    return playerLevel(pv, p.playerXp).level >= pv.fieldUnlockLevel[static_cast<std::size_t>(idx)];
}

bool isKillstreakUnlocked(const Values& values, const Progress& p, KillstreakKind kind) {
    if (!isSelectableKillstreak(kind)) return false;
    const ProgressValues& pv = values.progress;
    if (!pv.loaded) return true;
    const int idx = static_cast<int>(kind);
    return playerLevel(pv, p.playerXp).level >= pv.killstreakUnlockLevel[static_cast<std::size_t>(idx)];
}

bool isTrophyUnlocked(const Values& values, const Progress& p, const std::string& id) {
    const ProgressValues& pv = values.progress;
    if (!pv.loaded || id.empty()) return true;
    return containsText(p.unlockedTrophies, id);
}

std::string trophyLockReason(const Values& values, const Progress& p, const std::string& id) {
    if (isTrophyUnlocked(values, p, id)) return {};
    for (const TrophyChallenge& tc : values.progress.trophyChallenges) {
        if (tc.partId != id) continue;
        const int target = std::max(tc.target, 1);
        const int current = std::clamp(readTrophyProgress(p, id), 0, target);
        const std::string prog = " (" + std::to_string(current) + " / " + std::to_string(target) + ")";
        switch (tc.kind) {
        case ChallengeKind::Juggernaut:
            return "Eliminate " + std::to_string(target) + " Juggernauts" + prog;
        case ChallengeKind::Barrels:
            return "Get " + std::to_string(target) + " barrel kills" + prog;
        case ChallengeKind::Sniper:
            return "Eliminate " + std::to_string(target) + " Snipers" + prog;
        case ChallengeKind::Bomber:
            return "Eliminate " + std::to_string(target) + " Bombers" + prog;
        case ChallengeKind::Shieldbearer:
            return "Eliminate " + std::to_string(target) + " Shieldbearers" + prog;
        case ChallengeKind::HardcoreWave:
            return "Reach Wave " + std::to_string(target) + " in Hardcore" + prog;
        case ChallengeKind::Evacuation:
            return "Complete " + std::to_string(target) + (target == 1 ? " Evacuation" : " Evacuations") + prog;
        case ChallengeKind::OverdriveWave:
            return "Reach Wave " + std::to_string(target) + " in Overdrive" + prog;
        case ChallengeKind::FortressKills:
            return "Get " + std::to_string(target) + " Fortress turret kills" + prog;
        default:
            return "Trophy Challenge" + prog;
        }
    }
    return "locked";
}

void recordTrophies(Progress& p, const Values& values, const ProgressEvent& e,
                    std::vector<ProgressNotice>& notices) {
    const ProgressValues& pv = values.progress;
    if (!pv.loaded) return;
    for (const TrophyChallenge& tc : pv.trophyChallenges) {
        if (tc.partId.empty() || containsText(p.unlockedTrophies, tc.partId)) continue;
        const int target = std::max(tc.target, 1);
        bool changed = false;
        int nextVal = readTrophyProgress(p, tc.partId);

        if (tc.kind == ChallengeKind::HardcoreWave) {
            if (e.kind == ProgressEvent::Kind::Wave && e.hardcore && e.wave > nextVal) {
                nextVal = e.wave;
                changed = true;
            }
        } else if (tc.kind == ChallengeKind::Evacuation) {
            if (e.kind == ProgressEvent::Kind::Evacuation) {
                ++nextVal;
                changed = true;
            }
        } else if (tc.kind == ChallengeKind::OverdriveWave) {
            if ((e.kind == ProgressEvent::Kind::OverdriveWave ||
                 (e.kind == ProgressEvent::Kind::Evacuation && e.wave > values.overdrive.fromWave)) &&
                e.wave > nextVal) {
                nextVal = e.wave;
                changed = true;
            }
        } else if (tc.kind == ChallengeKind::Wave) {
            if (e.kind == ProgressEvent::Kind::Wave && e.wave > nextVal) {
                nextVal = e.wave;
                changed = true;
            }
        } else if (e.kind == ProgressEvent::Kind::Kill) {
            bool counts = false;
            switch (tc.kind) {
            case ChallengeKind::Kills: counts = true; break;
            case ChallengeKind::Headshots: counts = e.headshot; break;
            case ChallengeKind::Knife: counts = e.source == KillSource::Knife; break;
            case ChallengeKind::Grenades: counts = e.source == KillSource::Grenade; break;
            case ChallengeKind::Barrels: counts = e.source == KillSource::Barrel; break;
            case ChallengeKind::Armored: counts = e.enemy == EnemyType::Armored; break;
            case ChallengeKind::Rusher: counts = e.enemy == EnemyType::Rusher; break;
            case ChallengeKind::Specialists: counts = isSpecialistType(e.enemy); break;
            case ChallengeKind::Infiltrator: counts = e.enemy == EnemyType::Infiltrator; break;
            case ChallengeKind::Grenadier: counts = e.enemy == EnemyType::Grenadier; break;
            case ChallengeKind::Sniper: counts = e.enemy == EnemyType::Sniper; break;
            case ChallengeKind::Juggernaut: counts = e.enemy == EnemyType::Juggernaut; break;
            case ChallengeKind::Bomber: counts = e.enemy == EnemyType::Bomber; break;
            case ChallengeKind::Shieldbearer: counts = e.enemy == EnemyType::Shieldbearer; break;
            case ChallengeKind::K9: counts = e.enemy == EnemyType::K9; break;
            case ChallengeKind::FortressKills: counts = e.source == KillSource::Fortress; break;
            default: break;
            }
            if (counts) {
                ++nextVal;
                changed = true;
            }
        } else if (e.kind == ProgressEvent::Kind::Streak && tc.kind == ChallengeKind::Streak && e.streak >= 2) {
            ++nextVal;
            changed = true;
        } else if (e.kind == ProgressEvent::Kind::Medal && tc.kind == ChallengeKind::Moving &&
                   e.medal == Medal::OnTheMove) {
            ++nextVal;
            changed = true;
        }

        if (!changed) continue;
        int& prog = trophyProgressOf(p, tc.partId);
        prog = std::min(nextVal, target);
        if (prog >= target) unlockTrophy(p, values, tc, &notices);
    }
}

} // namespace milly
