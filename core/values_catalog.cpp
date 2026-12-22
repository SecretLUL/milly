// Progression catalog (config/progress.toml) and all enum ID/lookup tables.
#include "core/values_internal.h"

#include "core/game_state.h" // Medal and enemy IDs for player profile

#include <algorithm>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace milly {

namespace {

struct SlotName {
    Slot slot;
    const char* id;
    const char* title;
};
const SlotName SLOTS[SLOT_COUNT] = {
    {Slot::Optic, "optic", "Optic"},
    {Slot::Muzzle, "muzzle", "Muzzle"},
    {Slot::Barrel, "barrel", "Barrel"},
    {Slot::Underbarrel, "underbarrel", "Underbarrel"},
    {Slot::Magazine, "magazine", "Magazine"},
    {Slot::Ammo, "ammo", "Ammo"},
    {Slot::Stock, "stock", "Stock"},
    {Slot::Grip, "grip", "Grip"},
    {Slot::SideRail, "side_rail", "Side Rail"},
    {Slot::Trigger, "trigger", "Trigger"},
    {Slot::ConversionKit, "conversion", "Conversion Kit"},
    {Slot::Cosmetic, "cosmetic", "Camo"},
    {Slot::Charm, "charm", "Charm"},
};

std::vector<int> readCurve(const toml::table* t, const std::string& loc, const char* key,
                           std::vector<std::string>& errors) {
    std::vector<int> curve;
    const toml::array* list = t ? (*t)[key].as_array() : nullptr;
    if (!list || list->empty()) {
        errors.push_back(loc + "The list \"" + key + "\" is missing or empty.");
        return curve;
    }
    for (const toml::node& n : *list) {
        const std::optional<std::int64_t> val = n.value<std::int64_t>();
        if (!val || *val <= 0 || *val > 1000000000) {
            errors.push_back(loc + "In \"" + key + "\" only whole numbers above 0 are allowed.");
            return {};
        }
        if (!curve.empty() && *val <= curve.back()) {
            errors.push_back(loc + "The numbers in \"" + key + "\" must increase from level to level.");
            return {};
        }
        curve.push_back(static_cast<int>(*val));
    }
    return curve;
}

std::vector<ChallengeTemplate> readPool(const toml::table& file, const char* name, std::vector<std::string>& errors) {
    const std::string f = values_internal::FILES[6];
    std::vector<ChallengeTemplate> pool;
    const toml::array* list = file[name].as_array();
    if (!list) {
        errors.push_back(f + ": The challenges [[" + name + "]] are missing.");
        return pool;
    }
    int num = 0;
    for (const toml::node& n : *list) {
        ++num;
        const std::string loc = f + ", [[" + name + "]] number " + std::to_string(num) + ": ";
        const toml::table* t = n.as_table();
        if (!t) {
            errors.push_back(loc + "not a section.");
            continue;
        }
        ChallengeTemplate tpl;
        const std::optional<std::string> kindStr = (*t)["challenge"].value<std::string>();
        const std::optional<ChallengeKind> kind = kindStr ? challengeKindFromId(*kindStr) : std::nullopt;
        if (!kind) {
            errors.push_back(loc + "\"challenge\" is missing or unknown.");
            continue;
        }
        tpl.kind = *kind;
        const std::optional<std::int64_t> count = (*t)["count"].value<std::int64_t>();
        if (!count || *count < 1 || *count > 100000) {
            errors.push_back(loc + "\"count\" is missing or not between 1 and 100000.");
            continue;
        }
        tpl.target = static_cast<int>(*count);
        if (const std::optional<std::int64_t> xp = (*t)["xp"].value<std::int64_t>()) tpl.xp = static_cast<int>(*xp);
        if (tpl.kind == ChallengeKind::WeaponKills) {
            const std::optional<std::string> weaponStr = (*t)["weapon"].value<std::string>();
            const std::optional<WeaponClass> wc = weaponStr ? weaponFromId(*weaponStr) : std::nullopt;
            if (!wc) {
                errors.push_back(loc + "For kills_weapon, \"weapon\" is missing or unknown.");
                continue;
            }
            tpl.weapon = static_cast<int>(*wc);
        }
        for (const auto& [key, val] : *t) {
            (void)val;
            const std::string s(key.str());
            if (s != "challenge" && s != "count" && s != "xp" && s != "weapon") {
                errors.push_back(loc + "Unknown name \"" + s + "\". Maybe a typo?");
            }
        }
        pool.push_back(tpl);
    }
    return pool;
}

void readPlayerLevel(const toml::table& file, const std::string& f, ProgressValues& p,
                     std::vector<std::string>& errors) {
    values_internal::Section s(file, f, "player_level", errors);
    p.playerXp = readCurve(file["player_level"].as_table(), f + ", [player_level]: ", "xp", errors);
    s.mark("xp"); // list validated by readCurve
    p.weaponUnlockLevel.fill(1);
    p.weaponUnlockLevel[static_cast<int>(WeaponClass::Smg)] = s.integer("smg", 1, 1000);
    p.weaponUnlockLevel[static_cast<int>(WeaponClass::Shotgun)] = s.integer("shotgun", 1, 1000);
    p.weaponUnlockLevel[static_cast<int>(WeaponClass::Sniper)] =
        static_cast<int>(s.optNumber("sniper_rifle", 1, 1000, 1.0f) + 0.5f);
    p.weaponUnlockLevel[static_cast<int>(WeaponClass::Lmg)] =
        static_cast<int>(s.optNumber("lmg", 1, 1000, 1.0f) + 0.5f);
    p.weaponUnlockLevel[static_cast<int>(WeaponClass::GrenadeLauncher)] =
        static_cast<int>(s.optNumber("grenade_launcher", 1, 1000, 1.0f) + 0.5f);
    p.weaponUnlockLevel[static_cast<int>(WeaponClass::Dmr)] =
        static_cast<int>(s.optNumber("dmr", 1, 1000, 1.0f) + 0.5f);
    p.weaponUnlockLevel[static_cast<int>(WeaponClass::AssaultRifleSilenced)] =
        static_cast<int>(s.optNumber("assault_rifle_silenced", 1, 1000, 1.0f) + 0.5f);
    p.weaponUnlockLevel[static_cast<int>(WeaponClass::Deagle)] =
        static_cast<int>(s.optNumber("deagle", 1, 1000, 1.0f) + 0.5f);
    p.weaponUnlockLevel[static_cast<int>(WeaponClass::Revolver)] =
        static_cast<int>(s.optNumber("revolver", 1, 1000, 1.0f) + 0.5f);
    p.weaponUnlockLevel[static_cast<int>(WeaponClass::Aa12)] =
        static_cast<int>(s.optNumber("aa12", 1, 1000, 1.0f) + 0.5f);
    p.weaponUnlockLevel[static_cast<int>(WeaponClass::P90)] =
        static_cast<int>(s.optNumber("p90", 1, 1000, 1.0f) + 0.5f);
    p.weaponUnlockLevel[static_cast<int>(WeaponClass::Vector)] =
        static_cast<int>(s.optNumber("vector", 1, 1000, 1.0f) + 0.5f);
    p.weaponUnlockLevel[static_cast<int>(WeaponClass::Crossbow)] =
        static_cast<int>(s.optNumber("crossbow", 1, 1000, 1.0f) + 0.5f);
    p.weaponUnlockLevel[static_cast<int>(WeaponClass::Rpg)] =
        static_cast<int>(s.optNumber("rpg", 1, 1000, 15.0f) + 0.5f);
    p.weaponUnlockLevel[static_cast<int>(WeaponClass::Flamethrower)] =
        static_cast<int>(s.optNumber("flamethrower", 1, 1000, 16.0f) + 0.5f);
    p.weaponUnlockLevel[static_cast<int>(WeaponClass::ScarH)] =
        static_cast<int>(s.optNumber("scar_h", 1, 1000, 12.0f) + 0.5f);
    p.weaponUnlockLevel[static_cast<int>(WeaponClass::Browning725)] =
        static_cast<int>(s.optNumber("browning_725", 1, 1000, 16.0f) + 0.5f);
    p.weaponUnlockLevel[static_cast<int>(WeaponClass::Kar98k)] =
        static_cast<int>(s.optNumber("kar98k", 1, 1000, 9.0f) + 0.5f);
    p.weaponUnlockLevel[static_cast<int>(WeaponClass::Mk14Ebr)] =
        static_cast<int>(s.optNumber("mk14_ebr", 1, 1000, 22.0f) + 0.5f);
    p.weaponUnlockLevel[static_cast<int>(WeaponClass::FnFal)] =
        static_cast<int>(s.optNumber("fn_fal", 1, 1000, 14.0f) + 0.5f);
    p.weaponUnlockLevel[static_cast<int>(WeaponClass::BarrettM82)] =
        static_cast<int>(s.optNumber("barrett_m82", 1, 1000, 35.0f) + 0.5f);
    p.weaponUnlockLevel[static_cast<int>(WeaponClass::PkpPecheneg)] =
        static_cast<int>(s.optNumber("pkp_pecheneg", 1, 1000, 30.0f) + 0.5f);
    p.weaponUnlockLevel[static_cast<int>(WeaponClass::Mg4)] =
        static_cast<int>(s.optNumber("mg4", 1, 1000, 18.0f) + 0.5f);
    p.smokeUnlockLevel = s.integer("smoke_grenade", 1, 1000);
    p.lethalUnlockLevel = {1,
                           static_cast<int>(s.optNumber("molotov", 1, 1000, 4.0f) + 0.5f),
                           static_cast<int>(s.optNumber("c4", 1, 1000, 8.0f) + 0.5f),
                           static_cast<int>(s.optNumber("claymore", 1, 1000, 12.0f) + 0.5f),
                           static_cast<int>(s.optNumber("throwing_knife", 1, 1000, 14.0f) + 0.5f)};
    p.tacticalUnlockLevel = {1, p.smokeUnlockLevel,
                             static_cast<int>(s.optNumber("stim", 1, 1000, 7.0f) + 0.5f),
                             static_cast<int>(s.optNumber("emp_grenade", 1, 1000, 19.0f) + 0.5f),
                             static_cast<int>(s.optNumber("cryo_grenade", 1, 1000, 24.0f) + 0.5f)};
    p.fieldUnlockLevel = {1, static_cast<int>(s.optNumber("plates", 1, 1000, 9.0f) + 0.5f),
                          static_cast<int>(s.optNumber("medic", 1, 1000, 11.0f) + 0.5f),
                          static_cast<int>(s.optNumber("special_mag", 1, 1000, 15.0f) + 0.5f),
                          static_cast<int>(s.optNumber("adrenaline", 1, 1000, 19.0f) + 0.5f)};
    p.killstreakUnlockLevel = {1, 1, 1,
                               static_cast<int>(s.optNumber("jammer_pulse", 1, 1000, 5.0f) + 0.5f),
                               static_cast<int>(s.optNumber("sentry", 1, 1000, 10.0f) + 0.5f),
                               static_cast<int>(s.optNumber("drones", 1, 1000, 13.0f) + 0.5f),
                               static_cast<int>(s.optNumber("napalm", 1, 1000, 17.0f) + 0.5f),
                               static_cast<int>(s.optNumber("juggernaut", 1, 1000, 20.0f) + 0.5f),
                               static_cast<int>(s.optNumber("k9", 1, 1000, 28.0f) + 0.5f),
                               static_cast<int>(s.optNumber("a10_strafe", 1, 1000, 15.0f) + 0.5f)};
    p.perkSlotUnlockLevel = {1, s.integer("perk_slot_2", 1, 1000), s.integer("perk_slot_3", 1, 1000)};
    s.checkUnknown();
}

void readUnlocks(const toml::table& file, const std::string& f, Values& values,
                 std::vector<std::string>& errors) {
    ProgressValues& p = values.progress;
    if (const toml::table* unlocks = file["unlocks"].as_table()) {
        for (const auto& [key, val] : *unlocks) {
            const std::string weapon(key.str());
            const std::optional<WeaponClass> wc = weaponFromId(weapon);
            const toml::table* t = val.as_table();
            if (!wc || !t) {
                errors.push_back(f + ": Unknown section [unlocks." + weapon + "].");
                continue;
            }
            auto& list = p.partUnlockLevel[static_cast<std::size_t>(*wc)];
            for (const auto& [lkey, lval] : *t) {
                const std::string name(lkey.str());
                const std::string loc = f + ", [unlocks." + weapon + "] " + name + ": ";
                const int level = name.rfind("level_", 0) == 0 ? std::atoi(name.c_str() + 6) : 0;
                const toml::array* parts = lval.as_array();
                if (level < 1 || !parts) {
                    errors.push_back(loc + "Expected e.g. level_3 = [\"holo\", \"grip_tape\"].");
                    continue;
                }
                for (const toml::node& n : *parts) {
                    const std::optional<std::string> id = n.value<std::string>();
                    if (!id) continue;
                    bool exists = false;
                    for (const AttachmentValues& at : values.attachments) exists = exists || (at.id == *id && at.weaponClass == *wc);
                    if (!exists) {
                        errors.push_back(loc + "The part \"" + *id + "\" is not available for this weapon.");
                        continue;
                    }
                    for (const auto& [existing, l] : list) {
                        (void)l;
                        if (existing == *id) errors.push_back(loc + "The part \"" + *id + "\" appears twice in the list.");
                    }
                    list.push_back({*id, level});
                }
            }
        }
    } else {
        errors.push_back(f + ": The sections [unlocks.<weapon>] are missing.");
    }
}

void readCharmsAndSkins(const toml::table& file, const std::string& f, Values& values,
                        std::vector<std::string>& errors) {
    ProgressValues& p = values.progress;
    if (const toml::table* t = file["charms"].as_table()) {
        for (const auto& [key, val] : *t) {
            const std::string id(key.str());
            bool exists = false;
            for (const AttachmentValues& at : values.attachments) exists = exists || (at.id == id && at.slot == Slot::Charm);
            const std::optional<std::int64_t> level = val.value<std::int64_t>();
            if (!exists) {
                errors.push_back(f + ", [charms]: The charm \"" + id + "\" does not exist in attachments.toml.");
            } else if (!level || *level < 1 || *level > 1000) {
                errors.push_back(f + ", [charms]: \"" + id + "\" requires a player level (whole number, 1 or higher).");
            } else {
                p.charmUnlockLevel.push_back({id, static_cast<int>(*level)});
            }
        }
        std::stable_sort(p.charmUnlockLevel.begin(), p.charmUnlockLevel.end(),
                         [](const auto& a, const auto& b) { return a.second < b.second; });
    }
    if (const toml::table* t = file["skins_player_level"].as_table()) {
        for (const auto& [key, val] : *t) {
            const std::string id(key.str());
            bool exists = false;
            for (const AttachmentValues& at : values.attachments) exists = exists || (at.id == id && at.slot == Slot::Cosmetic);
            const std::optional<std::int64_t> level = val.value<std::int64_t>();
            if (!exists) {
                errors.push_back(f + ", [skins_player_level]: The camo \"" + id + "\" does not exist in attachments.toml.");
            } else if (!level || *level < 1 || *level > 1000) {
                errors.push_back(f + ", [skins_player_level]: \"" + id + "\" requires a player level (whole number, 1 or higher).");
            } else {
                p.skinUnlockLevel.push_back({id, static_cast<int>(*level)});
            }
        }
        std::stable_sort(p.skinUnlockLevel.begin(), p.skinUnlockLevel.end(),
                         [](const auto& a, const auto& b) { return a.second < b.second; });
    }
}

void readCamoChallenges(const toml::table& file, const std::string& f, Values& values, std::vector<std::string>& errors) {
    ProgressValues& p = values.progress;
    if (const toml::table* camos = file["camos"].as_table()) {
        // Preserve file order (toml++ sorts keys alphabetically otherwise).
        std::vector<std::pair<std::uint32_t, std::string>> order;
        for (const auto& [key, val] : *camos) {
            order.push_back({static_cast<std::uint32_t>(val.source().begin.line), std::string(key.str())});
        }
        std::sort(order.begin(), order.end());
        for (const auto& [line, id] : order) {
            (void)line;
            const toml::node& val = *camos->get(id);
            const std::string loc = f + ", [camos." + id + "]: ";
            const toml::table* t = val.as_table();
            bool exists = false;
            for (const AttachmentValues& at : values.attachments) exists = exists || (at.id == id && at.slot == Slot::Cosmetic);
            if (!t || !exists) {
                errors.push_back(loc + "This camo does not exist in attachments.toml (slot cosmetic).");
                continue;
            }
            CamoChallenge cc;
            cc.partId = id;
            const std::string kindStr = (*t)["challenge"].value_or(std::string());
            auto isCamoChallengeKind = [](ChallengeKind ck) {
                switch (ck) {
                case ChallengeKind::Kills:
                case ChallengeKind::Headshots:
                case ChallengeKind::Armored:
                case ChallengeKind::Rusher:
                case ChallengeKind::Specialists:
                case ChallengeKind::Infiltrator:
                case ChallengeKind::Grenadier:
                case ChallengeKind::Sniper:
                case ChallengeKind::Juggernaut:
                case ChallengeKind::Streak:
                case ChallengeKind::Moving:
                case ChallengeKind::K9: return true;
                default: return false;
                }
            };
            if (kindStr == "gold_alle") {
                cc.allGold = true;
            } else if (const std::optional<ChallengeKind> ck = challengeKindFromId(kindStr); ck && isCamoChallengeKind(*ck)) {
                cc.kind = *ck;
                cc.target = static_cast<int>((*t)["count"].value_or(std::int64_t{0}));
                if (cc.target < 1) errors.push_back(loc + "\"count\" is missing or less than 1.");
            } else {
                errors.push_back(loc + "\"challenge\" is unknown for a camo.");
                continue;
            }
            if (const toml::array* after = (*t)["after"].as_array()) {
                for (const toml::node& n : *after) {
                    if (const std::optional<std::string> v = n.value<std::string>()) cc.prerequisite.push_back(*v);
                }
            }
            if (cc.allGold && cc.prerequisite.empty()) {
                errors.push_back(loc + "For gold_alle, \"after\" must contain at least one camo that all weapons need.");
            }
            for (const auto& [k2, w2] : *t) {
                (void)w2;
                const std::string s(k2.str());
                if (s != "challenge" && s != "count" && s != "after") errors.push_back(loc + "Unknown name \"" + s + "\".");
            }
            p.camoChallenges.push_back(cc);
        }
    }
}

void readTrophies(const toml::table& file, const std::string& f, Values& values, std::vector<std::string>& errors) {
    ProgressValues& p = values.progress;
    if (const toml::table* troph = file["trophies"].as_table()) {
        std::vector<std::pair<std::uint32_t, std::string>> order;
        for (const auto& [key, val] : *troph) {
            order.push_back({static_cast<std::uint32_t>(val.source().begin.line), std::string(key.str())});
        }
        std::sort(order.begin(), order.end());
        for (const auto& [line, id] : order) {
            (void)line;
            const toml::table* t = troph->get(id)->as_table();
            const std::string loc = f + ", [trophies." + id + "]: ";
            bool exists = false;
            for (const AttachmentValues& at : values.attachments) exists = exists || (at.id == id && at.slot == Slot::Charm);
            if (!t || !exists) {
                errors.push_back(loc + "This Trophy Charm does not exist in attachments.toml (slot charm).");
                continue;
            }
            TrophyChallenge tc;
            tc.partId = id;
            const std::string kindStr = (*t)["challenge"].value_or(std::string());
            const std::optional<ChallengeKind> ck = challengeKindFromId(kindStr);
            if (!ck) {
                errors.push_back(loc + "\"challenge\" is missing or unknown.");
                continue;
            }
            tc.kind = *ck;
            tc.target = static_cast<int>((*t)["count"].value_or(std::int64_t{0}));
            if (tc.target < 1) errors.push_back(loc + "\"count\" is missing or less than 1.");
            for (const auto& [k2, w2] : *t) {
                (void)w2;
                const std::string s(k2.str());
                if (s != "challenge" && s != "count") errors.push_back(loc + "Unknown name \"" + s + "\".");
            }
            p.trophyChallenges.push_back(tc);
        }
    }
}

void readProfileItems(const toml::table& file, const std::string& f, Values& values, std::vector<std::string>& errors) {
    ProgressValues& p = values.progress;
    if (const toml::table* profile = file["profile"].as_table()) {
        std::vector<std::pair<std::uint32_t, std::string>> order;
        for (const auto& [key, val] : *profile) {
            order.push_back({static_cast<std::uint32_t>(val.source().begin.line), std::string(key.str())});
        }
        std::sort(order.begin(), order.end());
        for (const auto& [line, id] : order) {
            (void)line;
            const std::string loc = f + ", [profile." + id + "]: ";
            const toml::table* t = profile->get(id)->as_table();
            if (!t) {
                errors.push_back(loc + "Expected a section with type, order, name, and condition.");
                continue;
            }
            // The id is later stored unquoted in builds.toml: only a-z, 0-9, and _.
            bool idOk = !id.empty() && id.size() <= 40;
            for (const char c : id) idOk = idOk && ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_');
            if (!idOk) {
                errors.push_back(loc + "The name may only contain a-z, 0-9, and _ (max 40 characters).");
                continue;
            }
            ProfileItemValues item;
            item.id = id;
            const std::optional<ProfileKind> kind = profileKindFromId((*t)["type"].value_or(std::string()));
            if (!kind) {
                errors.push_back(loc + "\"type\" is missing or unknown (skin, accessory, picture, banner).");
                continue;
            }
            item.kind = *kind;
            item.num = static_cast<int>((*t)["order"].value_or(std::int64_t{0}));
            if (item.num < 1 || item.num > 255) errors.push_back(loc + "\"order\" is missing or not between 1 and 255.");
            for (const ProfileItemValues& existing : p.profileItems) {
                if (existing.kind == item.kind && existing.num == item.num) {
                    errors.push_back(loc + "Order number " + std::to_string(item.num) + " is already used by \"" + existing.id + "\".");
                }
            }
            item.name = (*t)["name"].value_or(std::string());
            if (item.name.empty()) errors.push_back(loc + "\"name\" is missing.");
            const std::string slot = (*t)["slot"].value_or(std::string());
            if (item.kind == ProfileKind::Accessory) {
                const std::optional<ProfileSlot> s = profileSlotFromId(slot);
                if (!s) errors.push_back(loc + "\"slot\" is missing or unknown (head, face, back).");
                else item.slot = *s;
            } else if (!slot.empty()) {
                errors.push_back(loc + "\"slot\" is only available for accessories.");
            }
            const std::optional<ProfileCondition> cond = profileConditionFromId((*t)["condition"].value_or(std::string()));
            if (!cond) {
                errors.push_back(loc + "\"condition\" is missing or unknown.");
                continue;
            }
            item.condition = *cond;
            item.target = static_cast<int>((*t)["count"].value_or(std::int64_t{0}));
            if (item.condition == ProfileCondition::Free) {
                item.target = 0;
            } else if (item.target < 1 || item.target > 100000000) {
                errors.push_back(loc + "\"count\" is missing or less than 1.");
            }
            const std::string enemy = (*t)["enemy"].value_or(std::string());
            if (item.condition == ProfileCondition::BossWin) {
                item.enemy = bossFromId(enemy);
                if (item.enemy < 0) {
                    errors.push_back(loc + "\"enemy\" is missing or not a boss (juggernaut, pyro, phantom, technician, vex).");
                }
            } else if (!enemy.empty()) {
                errors.push_back(loc + "\"enemy\" is only allowed with condition = \"boss_kill\".");
            }
            const std::string medal = (*t)["medal"].value_or(std::string());
            if (item.condition == ProfileCondition::Medal) {
                for (int m = 0; m < MEDAL_COUNT; ++m) {
                    if (medal == medalId(static_cast<Medal>(m))) item.medal = m;
                }
                if (item.medal < 0) errors.push_back(loc + "\"medal\" is missing or unknown.");
            } else if (!medal.empty()) {
                errors.push_back(loc + "\"medal\" is only allowed with condition = \"medal\".");
            }
            // Visual hints for renderer.
            item.icon = (*t)["icon"].value_or(std::string());
            item.file = (*t)["file"].value_or(std::string());
            item.pattern = (*t)["pattern"].value_or(std::string());
            if (!item.pattern.empty()) {
                bool exists = false;
                for (const AttachmentValues& at : values.attachments) exists = exists || (at.id == item.pattern && at.slot == Slot::Cosmetic);
                if (item.kind != ProfileKind::Banner) errors.push_back(loc + "\"pattern\" is only allowed for banners.");
                else if (!exists) errors.push_back(loc + "The camo \"" + item.pattern + "\" does not exist in attachments.toml.");
            }
            if (item.kind == ProfileKind::Picture && item.icon.empty() == item.file.empty()) {
                errors.push_back(loc + "A picture needs exactly one of \"icon\" or \"file\".");
            }
            if (item.kind != ProfileKind::Picture && (!item.icon.empty() || !item.file.empty())) {
                errors.push_back(loc + "\"icon\" and \"file\" are only allowed for pictures.");
            }
            for (const char c : item.file) {
                if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.')) {
                    errors.push_back(loc + "\"file\" may only contain a-z, 0-9, _, and . (must be in assets/profile).");
                    break;
                }
            }
            auto colorFrom = [&](const char* name, std::uint32_t* out) {
                const std::string text = (*t)[name].value_or(std::string());
                if (!text.empty() && !values_internal::parseColor(text, out)) {
                    errors.push_back(loc + "The color \"" + text + "\" for \"" + name + "\" is unreadable. Example: \"#6B7A4F\".");
                }
            };
            colorFrom("color", &item.color);
            colorFrom("reason", &item.background);
            colorFrom("band", &item.stripe);
            if (item.kind != ProfileKind::Skin && !(*t)["band"].value_or(std::string()).empty()) {
                errors.push_back(loc + "\"band\" is only allowed for skins.");
            }
            // Female figure (visual only; hitboxes remain identical) and hair color.
            const std::string body = (*t)["body"].value_or(std::string());
            if (body == "female") item.female = true;
            else if (!body.empty() && body != "male") errors.push_back(loc + "\"body\" is unknown (male, female).");
            if (item.kind != ProfileKind::Skin && !body.empty()) errors.push_back(loc + "\"body\" is only allowed for skins.");
            colorFrom("hair", &item.hair);
            if (!item.female && !(*t)["hair"].value_or(std::string()).empty()) {
                errors.push_back(loc + "\"hair\" is only available for skins with body = \"female\".");
            }
            const std::string frame = (*t)["frame"].value_or(std::string("gray"));
            if (frame == "gray") item.frame = ProfileFrame::Gray;
            else if (frame == "bronze") item.frame = ProfileFrame::Bronze;
            else if (frame == "silver") item.frame = ProfileFrame::Silver;
            else if (frame == "gold") item.frame = ProfileFrame::Gold;
            else errors.push_back(loc + "\"frame\" is unknown (gray, bronze, silver, gold).");
            item.replacesHelmet = (*t)["replaces_helmet"].value_or(false);
            if (item.replacesHelmet && !(item.kind == ProfileKind::Accessory && item.slot == ProfileSlot::Head)) {
                errors.push_back(loc + "\"replaces_helmet\" is only allowed for accessories in slot head.");
            }
            if (const toml::array* palette = (*t)["palette"].as_array()) {
                if (item.kind != ProfileKind::Skin) errors.push_back(loc + "\"palette\" is only allowed for skins.");
                for (const toml::node& n : *palette) {
                    std::uint32_t col = 0;
                    const std::string text = n.value_or(std::string());
                    if (!values_internal::parseColor(text, &col)) {
                        errors.push_back(loc + "The color \"" + text + "\" in \"palette\" is not readable.");
                        break;
                    }
                    item.palette.push_back(col);
                }
                if (item.palette.size() > 16) errors.push_back(loc + "\"palette\" has at most 16 colors.");
            }
            for (const auto& [k2, w2] : *t) {
                (void)w2;
                const std::string s(k2.str());
                static const char* const KNOWN[] = {"type", "order", "name", "slot", "condition", "count", "enemy",
                                                    "medal", "icon", "file", "pattern", "color", "reason",
                                                    "frame", "replaces_helmet", "palette", "band", "body", "hair"};
                bool isKnown = false;
                for (const char* b : KNOWN) isKnown = isKnown || s == b;
                if (!isKnown) errors.push_back(loc + "Unknown name \"" + s + "\".");
            }
            p.profileItems.push_back(std::move(item));
        }
    }
}

} // namespace

namespace values_internal {

void readProgress(const toml::table& file, Values& values, std::vector<std::string>& errors) {
    const std::string f = FILES[6];
    ProgressValues& p = values.progress;
    p.loaded = true;
    checkSections(file, f, {"player_level", "weapon_level", "unlocks", "charms", "skins_player_level",
                            "camos", "trophies", "profile", "challenges", "daily", "weekly"},
                  errors);
    readPlayerLevel(file, f, p, errors);
    {
        Section s(file, f, "weapon_level", errors);
        p.weaponXp = readCurve(file["weapon_level"].as_table(), f + ", [weapon_level]: ", "xp", errors);
        s.mark("xp");
        s.checkUnknown();
    }
    readUnlocks(file, f, values, errors);
    readCharmsAndSkins(file, f, values, errors);
    readCamoChallenges(file, f, values, errors);
    readTrophies(file, f, values, errors);
    readProfileItems(file, f, values, errors);
    {
        Section s(file, f, "challenges", errors);
        p.dailyCount = s.integer("daily_count", 0, 10);
        p.weeklyCount = s.integer("weekly_count", 0, 10);
        p.dailyXp = s.integer("daily_xp", 0, 10000000);
        p.weeklyXp = s.integer("weekly_xp", 0, 10000000);
        s.checkUnknown();
    }
    p.daily = readPool(file, "daily", errors);
    p.weekly = readPool(file, "weekly", errors);
}

} // namespace values_internal

const char* slotId(Slot slot) {
    return SLOTS[static_cast<int>(slot)].id;
}

const char* slotTitle(Slot slot) {
    return SLOTS[static_cast<int>(slot)].title;
}

const char* weaponId(WeaponClass weaponClass) {
    switch (weaponClass) {
    case WeaponClass::AssaultRifle: return "assault_rifle";
    case WeaponClass::Smg: return "smg";
    case WeaponClass::Shotgun: return "shotgun";
    case WeaponClass::Pistol: return "pistol";
    case WeaponClass::Sniper: return "sniper_rifle";
    case WeaponClass::Lmg: return "lmg";
    case WeaponClass::GrenadeLauncher: return "grenade_launcher";
    case WeaponClass::Dmr: return "dmr";
    case WeaponClass::AssaultRifleSilenced: return "assault_rifle_silenced";
    case WeaponClass::Deagle: return "deagle";
    case WeaponClass::Revolver: return "revolver";
    case WeaponClass::Aa12: return "aa12";
    case WeaponClass::P90: return "p90";
    case WeaponClass::Vector: return "vector";
    case WeaponClass::Crossbow: return "crossbow";
    case WeaponClass::Rpg: return "rpg";
    case WeaponClass::Flamethrower: return "flamethrower";
    case WeaponClass::ScarH: return "scar_h";
    case WeaponClass::Browning725: return "browning_725";
    case WeaponClass::Kar98k: return "kar98k";
    case WeaponClass::Mk14Ebr: return "mk14_ebr";
    case WeaponClass::FnFal: return "fn_fal";
    case WeaponClass::BarrettM82: return "barrett_m82";
    case WeaponClass::PkpPecheneg: return "pkp_pecheneg";
    case WeaponClass::Mg4: return "mg4";
    }
    return "assault_rifle";
}

WeaponCategory weaponCategory(WeaponClass weaponClass) {
    switch (weaponClass) {
    case WeaponClass::AssaultRifle: return WeaponCategory::AssaultRifles;
    case WeaponClass::Smg: return WeaponCategory::Smgs;
    case WeaponClass::Shotgun: return WeaponCategory::Shotguns;
    case WeaponClass::Sniper: return WeaponCategory::SniperRifles;
    case WeaponClass::Lmg: return WeaponCategory::Lmgs;
    case WeaponClass::Pistol: return WeaponCategory::Pistols;
    case WeaponClass::GrenadeLauncher: return WeaponCategory::SpecialWeapons;
    case WeaponClass::Dmr: return WeaponCategory::Dmr;
    case WeaponClass::AssaultRifleSilenced: return WeaponCategory::AssaultRifles;
    case WeaponClass::Deagle: return WeaponCategory::Pistols;
    case WeaponClass::Revolver: return WeaponCategory::Pistols;
    case WeaponClass::Aa12: return WeaponCategory::Shotguns;
    case WeaponClass::P90: return WeaponCategory::Smgs;
    case WeaponClass::Vector: return WeaponCategory::Smgs;
    case WeaponClass::Crossbow: return WeaponCategory::SpecialWeapons;
    case WeaponClass::Rpg: return WeaponCategory::SpecialWeapons;
    case WeaponClass::Flamethrower: return WeaponCategory::SpecialWeapons;
    case WeaponClass::ScarH: return WeaponCategory::AssaultRifles;
    case WeaponClass::Browning725: return WeaponCategory::Shotguns;
    case WeaponClass::Kar98k: return WeaponCategory::SniperRifles;
    case WeaponClass::Mk14Ebr: return WeaponCategory::Dmr;
    case WeaponClass::FnFal: return WeaponCategory::Dmr;
    case WeaponClass::BarrettM82: return WeaponCategory::SniperRifles;
    case WeaponClass::PkpPecheneg: return WeaponCategory::Lmgs;
    case WeaponClass::Mg4: return WeaponCategory::Lmgs;
    }
    return WeaponCategory::AssaultRifles;
}

const char* categoryId(WeaponCategory category) {
    switch (category) {
    case WeaponCategory::AssaultRifles: return "assault_rifles";
    case WeaponCategory::Smgs: return "smgs";
    case WeaponCategory::Shotguns: return "shotguns";
    case WeaponCategory::Dmr: return "dmrs";
    case WeaponCategory::SniperRifles: return "sniper_rifles";
    case WeaponCategory::Lmgs: return "lmgs";
    case WeaponCategory::Pistols: return "pistols";
    case WeaponCategory::SpecialWeapons: return "special_weapons";
    }
    return "assault_rifles";
}

const char* categoryName(WeaponCategory category) {
    switch (category) {
    case WeaponCategory::AssaultRifles: return "Assault Rifles";
    case WeaponCategory::Smgs: return "SMGs";
    case WeaponCategory::Shotguns: return "Shotguns";
    case WeaponCategory::Dmr: return "DMRs";
    case WeaponCategory::SniperRifles: return "Sniper Rifles";
    case WeaponCategory::Lmgs: return "LMGs";
    case WeaponCategory::Pistols: return "Pistols";
    case WeaponCategory::SpecialWeapons: return "Special Weapons";
    }
    return "";
}

const char* categoryShortName(WeaponCategory category) {
    switch (category) {
    case WeaponCategory::AssaultRifles: return "AR";
    case WeaponCategory::Smgs: return "SMG";
    case WeaponCategory::Shotguns: return "SHOTGUN";
    case WeaponCategory::Dmr: return "DMR";
    case WeaponCategory::SniperRifles: return "SNIPER";
    case WeaponCategory::Lmgs: return "LMG";
    case WeaponCategory::Pistols: return "PISTOL";
    case WeaponCategory::SpecialWeapons: return "SPECIAL";
    }
    return "AR";
}

std::optional<WeaponClass> weaponFromId(const std::string& id) {
    for (int i = 0; i < WEAPON_COUNT; ++i) {
        if (id == weaponId(static_cast<WeaponClass>(i))) return static_cast<WeaponClass>(i);
    }
    return std::nullopt;
}

const WeaponValues& Values::baseWeapon(WeaponClass weaponClass) const {
    switch (weaponClass) {
    case WeaponClass::AssaultRifle: return assaultRifle;
    case WeaponClass::Smg: return smg;
    case WeaponClass::Shotgun: return shotgun;
    case WeaponClass::Pistol: return pistol;
    case WeaponClass::Sniper: return sniper;
    case WeaponClass::Lmg: return lmg;
    case WeaponClass::GrenadeLauncher: return grenadeLauncherWeapon;
    case WeaponClass::Dmr: return dmr;
    case WeaponClass::AssaultRifleSilenced: return assaultRifleSilenced;
    case WeaponClass::Deagle: return deagle;
    case WeaponClass::Revolver: return revolver;
    case WeaponClass::Aa12: return aa12;
    case WeaponClass::P90: return p90;
    case WeaponClass::Vector: return vector;
    case WeaponClass::Crossbow: return crossbow;
    case WeaponClass::Rpg: return rpg;
    case WeaponClass::Flamethrower: return flamethrower;
    case WeaponClass::ScarH: return scarH;
    case WeaponClass::Browning725: return browning725;
    case WeaponClass::Kar98k: return kar98k;
    case WeaponClass::Mk14Ebr: return mk14Ebr;
    case WeaponClass::FnFal: return fnFal;
    case WeaponClass::BarrettM82: return barrettM82;
    case WeaponClass::PkpPecheneg: return pkpPecheneg;
    case WeaponClass::Mg4: return mg4;
    }
    return assaultRifle;
}

WeaponValues& Values::baseWeapon(WeaponClass weaponClass) {
    return const_cast<WeaponValues&>(static_cast<const Values&>(*this).baseWeapon(weaponClass));
}

std::optional<Slot> slotFromId(const std::string& id) {
    for (const SlotName& s : SLOTS) {
        if (id == s.id) return s.slot;
    }
    return std::nullopt;
}

const char* perkSlotName(int slot) {
    switch (slot) {
    case 0: return "Tempo";
    case 1: return "Equipment";
    case 2: return "Survival";
    }
    return "";
}

const PerkValues* findPerk(const Values& values, const std::string& id) {
    if (id.empty()) return nullptr;
    for (const PerkValues& p : values.perks) {
        if (p.id == id) return &p;
    }
    return nullptr;
}

const char* skinCategoryId(SkinCategory k) {
    switch (k) {
    case SkinCategory::Tactical: return "tactical";
    case SkinCategory::Design: return "design";
    case SkinCategory::Metallic: return "metal";
    case SkinCategory::Animated: return "animated";
    case SkinCategory::Reactive: return "reactive";
    }
    return "tactical";
}

const char* skinCategoryName(SkinCategory k) {
    switch (k) {
    case SkinCategory::Tactical: return "Tactical";
    case SkinCategory::Design: return "Design";
    case SkinCategory::Metallic: return "Metal & Crystal";
    case SkinCategory::Animated: return "Animated";
    case SkinCategory::Reactive: return "Reactive";
    }
    return "Tactical";
}

namespace {
struct ChallengeName {
    ChallengeKind kind;
    const char* id;
};
const ChallengeName CHALLENGES[] = {
    {ChallengeKind::Kills, "kills"},
    {ChallengeKind::WeaponKills, "kills_weapon"},
    {ChallengeKind::Headshots, "headshots"},
    {ChallengeKind::Knife, "knife"},
    {ChallengeKind::Grenades, "grenades"},
    {ChallengeKind::Barrels, "barrels"},
    {ChallengeKind::Armored, "heavies"},
    {ChallengeKind::Rusher, "rushers"},
    {ChallengeKind::Wave, "wave"},
    {ChallengeKind::Specialists, "specialists"},
    {ChallengeKind::Infiltrator, "infiltrator"},
    {ChallengeKind::Grenadier, "grenadier"},
    {ChallengeKind::Sniper, "sniper"},
    {ChallengeKind::Juggernaut, "juggernaut"},
    {ChallengeKind::Streak, "streak"},
    {ChallengeKind::Moving, "on_the_move"},
    {ChallengeKind::Bomber, "bomber"},
    {ChallengeKind::Shieldbearer, "shieldbearers"},
    {ChallengeKind::HardcoreWave, "hardcore_wave"},
    {ChallengeKind::Evacuation, "evacuation"},
    {ChallengeKind::OverdriveWave, "overdrive_wave"},
    {ChallengeKind::K9, "k9"},
    {ChallengeKind::FortressKills, "fortress_kills"},
};
} // namespace

const char* lethalId(LethalKind kind) {
    switch (kind) {
    case LethalKind::Frag: return "splinter";
    case LethalKind::Molotov: return "molotov";
    case LethalKind::C4: return "c4";
    case LethalKind::Claymore: return "claymore";
    case LethalKind::ThrowingKnife: return "throwing_knife";
    }
    return "splinter";
}

std::optional<LethalKind> lethalFromId(const std::string& id) {
    for (int i = 0; i < LETHAL_COUNT; ++i) {
        const LethalKind k = static_cast<LethalKind>(i);
        if (id == lethalId(k)) return k;
    }
    return std::nullopt;
}

const char* tacticalId(TacticalKind kind) {
    switch (kind) {
    case TacticalKind::Flash: return "flash";
    case TacticalKind::Smoke: return "smoke";
    case TacticalKind::Stim: return "stim";
    case TacticalKind::Emp: return "emp";
    case TacticalKind::Cryo: return "cryo";
    }
    return "flash";
}

std::optional<TacticalKind> tacticalFromId(const std::string& id) {
    for (int i = 0; i < TACTICAL_COUNT; ++i) {
        const TacticalKind k = static_cast<TacticalKind>(i);
        if (id == tacticalId(k)) return k;
    }
    return std::nullopt;
}

int tacticalToGrenadeKind(TacticalKind kind) {
    switch (kind) {
    case TacticalKind::Flash: return 2; // GRENADE_FLASH
    case TacticalKind::Smoke: return 3; // GRENADE_SMOKE
    case TacticalKind::Stim: return 8;  // GRENADE_STIM
    case TacticalKind::Emp: return 10;  // GRENADE_EMP
    case TacticalKind::Cryo: return 12; // GRENADE_CRYO
    }
    return 2;
}

TacticalKind tacticalFromGrenadeKind(int grenadeKind) {
    switch (grenadeKind) {
    case 3: return TacticalKind::Smoke;
    case 8: return TacticalKind::Stim;
    case 10: return TacticalKind::Emp;
    case 12: return TacticalKind::Cryo;
    default: return TacticalKind::Flash;
    }
}

const char* fieldUpgradeId(FieldUpgradeKind kind) {
    switch (kind) {
    case FieldUpgradeKind::AmmoBox: return "ammo";
    case FieldUpgradeKind::PlateBox: return "plates";
    case FieldUpgradeKind::MedicStation: return "medic";
    case FieldUpgradeKind::SpecialMagazine: return "special_mag";
    case FieldUpgradeKind::EmergencyAdrenaline: return "adrenaline";
    }
    return "ammo";
}

FieldUpgradeInfo fieldUpgradeInfo(FieldUpgradeKind kind) {
    switch (kind) {
    case FieldUpgradeKind::AmmoBox:
        return {kind, "ammo", "field_ammo", "equipment.ammo_box", "Ammo", "equipment.ammo_box_2",
                "Ammo Box", "equipment.deploys_a_box_that_restocks",
                "Deploys a crate that refills ammo and grenades for the team."};
    case FieldUpgradeKind::PlateBox:
        return {kind, "plates", "field_plates", "equipment.plate_box", "Plates", "equipment.plate_box_2",
                "Plate Box", "equipment.deploys_a_box_that_supplies",
                "Deploys a crate that supplies reserve armor plates to the team."};
    case FieldUpgradeKind::MedicStation:
        return {kind, "medic", "field_medic", "equipment.medic", "Medic",
                "equipment.medic_station", "Medic Station", "equipment.case_with_a_green_heal",
                "Case with a green heal ring: heals inside the ring and speeds up revives."};
    case FieldUpgradeKind::SpecialMagazine:
        return {kind, "special_mag", "field_special_mag", "equipment.special_mag", "Special Mag.",
                "equipment.special_magazine", "Special Magazine", "equipment.instantly_loads_armor_piercing_rounds",
                "Instantly loads armor-piercing ammo: more damage, full helmet and armor penetration."};
    case FieldUpgradeKind::EmergencyAdrenaline:
        return {kind, "adrenaline", "field_adrenaline", "equipment.adrenaline", "Adrenaline",
                "equipment.emergency_adrenaline", "Emergency Adrenaline", "equipment.at_full_charge_you_get",
                "At full charge, you get back up once on your own if you go down – even solo."};
    }
    return fieldUpgradeInfo(FieldUpgradeKind::AmmoBox);
}

std::optional<FieldUpgradeKind> fieldUpgradeFromId(const std::string& id) {
    for (int i = 0; i < FIELD_COUNT; ++i) {
        const FieldUpgradeKind k = static_cast<FieldUpgradeKind>(i);
        if (id == fieldUpgradeId(k)) return k;
    }
    return std::nullopt;
}

bool isSelectableKillstreak(KillstreakKind kind) {
    const int idx = static_cast<int>(kind);
    return idx >= 0 && idx < KILLSTREAK_COUNT && kind != KillstreakKind::K9Unit;
}

const char* killstreakId(KillstreakKind kind) {
    switch (kind) {
    case KillstreakKind::Uav: return "uav";
    case KillstreakKind::MortarStrike: return "mortar";
    case KillstreakKind::Overdrive: return "overdrive";
    case KillstreakKind::JammerPulse: return "jammer_pulse";
    case KillstreakKind::PlayerSentry: return "sentry";
    case KillstreakKind::HunterDrones: return "drones";
    case KillstreakKind::Napalm: return "napalm";
    case KillstreakKind::JuggernautSuit: return "juggernaut";
    case KillstreakKind::K9Unit: return "k9";
    case KillstreakKind::A10Strafe: return "a10_strafe";
    }
    return "uav";
}

std::optional<KillstreakKind> killstreakFromId(const std::string& id) {
    for (int i = 0; i < KILLSTREAK_COUNT; ++i) {
        const KillstreakKind k = static_cast<KillstreakKind>(i);
        if (id == killstreakId(k)) return k;
    }
    if (id == "mortar") return KillstreakKind::MortarStrike;
    return std::nullopt;
}

KillstreakInfo killstreakInfo(KillstreakKind kind) {
    switch (kind) {
    case KillstreakKind::Uav:
        return {KillstreakKind::Uav, "uav", "workbench.uav_recon_drone", "events.uav",
                "workbench.marks_enemies_on_radar_for", "streak_uav", 7, "UAV · Recon Drone", "UAV",
                "Marks enemies on radar for 25 s", 0x48E8FF};
    case KillstreakKind::MortarStrike:
        return {KillstreakKind::MortarStrike, "mortar", "events.mortar_strike", "events.mortar",
                "workbench.green_target_laser_5_rapid", "streak_mortar", 14, "Mortar Strike", "Mortar",
                "5 artillery salvos on target position", 0xFF8436};
    case KillstreakKind::Overdrive:
        return {KillstreakKind::Overdrive, "overdrive", "events.combat_overdrive", "events.overdrive",
                "workbench.k_15_s_25_damage_fire", "streak_overdrive", 18, "Combat Overdrive", "Overdrive",
                "15 s +30 % Damage/ROF/Reload, +25 % Speed, -30 % Recoil", 0xFFD034};
    case KillstreakKind::JammerPulse:
        return {kind, "jammer_pulse", "events.jammer_pulse", "events.jammer",
                "workbench.emp_flyover_brief_stun_then", "streak_jammer_pulse", 11, "Jammer Pulse", "Jammer Pulse",
                "EMP flyover: brief stun, then enemies are less accurate & slower", 0x60B9EE};
    case KillstreakKind::PlayerSentry:
        return {kind, "sentry", "events.sentry_gun", "events.sentry",
                "workbench.deployable_turret_45_s_or", "streak_sentry", 18, "Sentry Gun", "Sentry Gun",
                "Deployable sentry gun: 45 s or 120 shots", 0x8CE05A};
    case KillstreakKind::HunterDrones:
        return {kind, "drones", "events.hunter_drone_swarm", "events.drones",
                "workbench.k_3_kamikaze_drones_hunt_dangerous", "streak_drones", 24, "Hunter Drone Swarm", "Drones",
                "5 kamikaze drones hunt dangerous enemies", 0xC08CFF};
    case KillstreakKind::Napalm:
        return {kind, "napalm", "events.napalm_strike", "events.napalm",
                "workbench.laser_marked_fire_carpet_12", "streak_napalm", 16, "Napalm Strike", "Napalm",
                "Tactical map fire carpet (12 s)", 0xFF5A24};
    case KillstreakKind::JuggernautSuit:
        return {kind, "juggernaut", "events.juggernaut_suit", "events.juggernaut",
                "workbench.own_minigun_300_shots_thick", "streak_juggernaut", 30, "Juggernaut Suit", "Juggernaut",
                "Minigun (450 shots) + heavy bonus armor", 0xE23A3A};
    case KillstreakKind::K9Unit:
        return {kind, "k9", "events.k9_unit", "events.k9",
                "workbench.k9_unit_desc", "streak_k9", 12, "K9 Unit", "K9 Unit",
                "Deploys 3 tactical K9 dogs for 30 s", 0x38D4FF};
    case KillstreakKind::A10Strafe:
        return {kind, "a10_strafe", "events.a10_strafe", "events.a10",
                "workbench.a10_strafe_desc", "streak_a10", 15, "A-10 Strafing Run", "A-10 BRRRT",
                "Low-altitude 30mm gun run shredding armor & hordes", 0x4EC8FF};
    }
    return killstreakInfo(KillstreakKind::Uav);
}

int killstreakKills(const KillstreakValues& ks, KillstreakKind kind) {
    switch (kind) {
    case KillstreakKind::Uav: return ks.uavKills;
    case KillstreakKind::MortarStrike: return ks.mortarKills;
    case KillstreakKind::Overdrive: return ks.overdriveKills;
    case KillstreakKind::JammerPulse: return ks.jammerPulse.kills;
    case KillstreakKind::PlayerSentry: return ks.sentry.kills;
    case KillstreakKind::HunterDrones: return ks.drones.kills;
    case KillstreakKind::Napalm: return ks.napalm.kills;
    case KillstreakKind::JuggernautSuit: return ks.juggernaut.kills;
    case KillstreakKind::K9Unit: return ks.k9.kills;
    case KillstreakKind::A10Strafe: return ks.a10.kills;
    }
    return ks.uavKills;
}

int killstreakProgress(int streak, int required) {
    if (required <= 0 || streak <= 0) return 0;
    return streak % required;
}

const char* killstreakSlotKey(int slot) {
    switch (slot) {
    case 0: return "[4]";
    case 1: return "[5]";
    case 2: return "[6]";
    }
    return "";
}

const char* challengeKindId(ChallengeKind kind) {
    for (const ChallengeName& c : CHALLENGES) {
        if (c.kind == kind) return c.id;
    }
    return "kills";
}

std::optional<ChallengeKind> challengeKindFromId(const std::string& id) {
    for (const ChallengeName& c : CHALLENGES) {
        if (id == c.id) return c.kind;
    }
    return std::nullopt;
}

// --- Player Profile: IDs ----------------------------------------------------
namespace {
const char* const PROFILE_KIND_NAMES[PROFILE_KIND_COUNT] = {"skin", "accessory", "picture", "banner"};
const char* const PROFILE_SLOT_NAMES[PROFILE_SLOT_COUNT] = {"head", "face", "back"};
const char* const PROFILE_CONDITION_NAMES[PROFILE_CONDITION_COUNT] = {
    "free", "player_level", "kills", "headshots", "best_wave", "matches", "playtime_hours",
    "medal", "boss_kill", "wave_boss_kills", "hardcore_wave", "revives", "evacuations", "overdrive_wave"};
} // namespace

const char* profileKindId(ProfileKind kind) {
    const int i = static_cast<int>(kind);
    return i >= 0 && i < PROFILE_KIND_COUNT ? PROFILE_KIND_NAMES[i] : "picture";
}

std::optional<ProfileKind> profileKindFromId(const std::string& id) {
    for (int i = 0; i < PROFILE_KIND_COUNT; ++i) {
        if (id == PROFILE_KIND_NAMES[i]) return static_cast<ProfileKind>(i);
    }
    return std::nullopt;
}

std::optional<ProfileSlot> profileSlotFromId(const std::string& id) {
    for (int i = 0; i < PROFILE_SLOT_COUNT; ++i) {
        if (id == PROFILE_SLOT_NAMES[i]) return static_cast<ProfileSlot>(i);
    }
    return std::nullopt;
}

const char* profileConditionId(ProfileCondition condition) {
    const int i = static_cast<int>(condition);
    return i >= 0 && i < PROFILE_CONDITION_COUNT ? PROFILE_CONDITION_NAMES[i] : "free";
}

std::optional<ProfileCondition> profileConditionFromId(const std::string& id) {
    for (int i = 0; i < PROFILE_CONDITION_COUNT; ++i) {
        if (id == PROFILE_CONDITION_NAMES[i]) return static_cast<ProfileCondition>(i);
    }
    return std::nullopt;
}

const char* bossId(int enemyType) {
    switch (static_cast<EnemyType>(enemyType)) {
    case EnemyType::Juggernaut: return "juggernaut";
    case EnemyType::Pyro: return "pyro";
    case EnemyType::Phantom: return "phantom";
    case EnemyType::Technician: return "technician";
    case EnemyType::CommanderVex: return "vex";
    default: return nullptr;
    }
}

int bossFromId(const std::string& id) {
    for (int g = 0; g < ENEMY_TYPE_COUNT; ++g) {
        const char* k = bossId(g);
        if (k && id == k) return g;
    }
    return -1;
}

} // namespace milly
