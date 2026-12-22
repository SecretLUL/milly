#include "core/values_internal.h"

#include "core/game_state.h" // Medal IDs for player.toml [medals]

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>

namespace milly {

namespace {

using values_internal::Section;
using values_internal::FILE_COUNT;
using values_internal::FILES;
using values_internal::FILES_IN_CHECKSUM;
using values_internal::parseColor;
using values_internal::checkSections;

int optInteger(Section& s, const char* key, int min, int max, int defaultVal) {
    return static_cast<int>(s.optNumber(key, min, max, static_cast<float>(defaultVal)) + 0.5f);
}

void readEquipment(const toml::table& file, Values& w, std::vector<std::string>& errors) {
    const std::string f = FILES[0];
    {
        Section s(file, f, "armor", errors);
        w.armor.plates = s.integer("plates", 0, 10);
        w.armor.pointsPerPlate = s.number("points_per_plate", 1, 10000);
        w.armor.startSparePlates = s.integer("reserve_start", 0, 100);
        w.armor.maxSparePlates = s.integer("reserve_max", 0, 100);
        w.armor.insertDuration = s.number("insert_duration", 0.05, 30);
        s.checkUnknown();
        if (errors.empty() && w.armor.startSparePlates > w.armor.maxSparePlates) {
            errors.push_back(f + ", [armor]: reserve_start must not exceed reserve_max.");
        }
    }
    {
        Section s(file, f, "knife", errors);
        w.knife.damage = s.number("damage", 0, 100000);
        w.knife.range = s.number("range", 0.5, 10);
        w.knife.lungeRange = s.number("lunge_range", 0.5, 10);
        w.knife.duration = s.number("duration", 0.1, 5);
        w.knife.hitDelay = s.number("hit_delay", 0.0, 5);
        w.knife.backstabAngle = s.number("backstab_angle", 0, 180);
        w.knife.equippedSpeedFactor = s.optNumber("equipped_speed_factor", 0.5, 2.5, 1.15f);
        w.knife.equippedSlideFactor = s.optNumber("equipped_slide_factor", 0.5, 2.5, 1.08f);
        w.knife.drawTime = s.optNumber("draw_time", 0.05, 3.0, 0.28f);
        w.knife.quickDuration = s.optNumber("quick_duration", 0.1, 5.0, 0.34f);
        w.knife.quickHitDelay = s.optNumber("quick_hit_delay", 0.0, 5.0, 0.11f);
        w.knife.quickDamage = s.optNumber("quick_damage", 0, 100000, 110.0f);
        w.knife.quickRange = s.optNumber("quick_range", 0.5, 10.0, 2.3f);
        w.knife.heavyDuration = s.optNumber("heavy_duration", 0.1, 5.0, 0.56f);
        w.knife.heavyHitDelay = s.optNumber("heavy_hit_delay", 0.0, 5.0, 0.17f);
        w.knife.heavyDamage = s.optNumber("heavy_damage", 0, 100000, 180.0f);
        w.knife.heavyRange = s.optNumber("heavy_range", 0.5, 10.0, 3.1f);
        s.checkUnknown();
        if (errors.empty() && w.knife.hitDelay >= w.knife.duration) {
            errors.push_back(f + ", [knife]: hit_delay must be less than duration.");
        }
        if (errors.empty() && w.knife.quickHitDelay >= w.knife.quickDuration) {
            errors.push_back(f + ", [knife]: quick_hit_delay must be less than quick_duration.");
        }
        if (errors.empty() && w.knife.heavyHitDelay >= w.knife.heavyDuration) {
            errors.push_back(f + ", [knife]: heavy_hit_delay must be less than heavy_duration.");
        }
    }
    {
        Section s(file, f, "ammo", errors);
        w.ammo.grenadeLauncherReserve = s.integer("grenade_launcher_reserve", 0, 1000);
        w.ammo.shotgunReserve = s.integer("buckshot_reserve", 0, 1000);
        s.checkUnknown();
    }
    {
        Section s(file, f, "streaks", errors);
        w.streaks.window = s.number("window", 0.1, 30);
        w.streaks.xpDouble = s.integer("xp_double", 0, 100000);
        w.streaks.xpTriple = s.integer("xp_triple", 0, 100000);
        w.streaks.xpQuad = s.integer("xp_quad", 0, 100000);
        w.streaks.xpRampage = s.integer("xp_rampage", 0, 100000);
        w.streaks.xpUnstoppable = optInteger(s, "xp_unstoppable", 0, 100000, 125);
        w.streaks.xpDominating = optInteger(s, "xp_dominating", 0, 100000, 150);
        w.streaks.xpMegaKill = optInteger(s, "xp_mega_kill", 0, 100000, 175);
        w.streaks.xpUltraKill = optInteger(s, "xp_ultra_kill", 0, 100000, 200);
        w.streaks.xpMonsterKill = optInteger(s, "xp_monster_kill", 0, 100000, 250);
        w.streaks.xpLudicrous = optInteger(s, "xp_ludicrous", 0, 100000, 275);
        w.streaks.xpGodlike = optInteger(s, "xp_godlike", 0, 100000, 300);
        w.streaks.xpBeyondGodlike = optInteger(s, "xp_beyond_godlike", 0, 100000, 325);
        w.streaks.xpExtinction = optInteger(s, "xp_extinction", 0, 100000, 375);
        w.streaks.xpApocalypse = optInteger(s, "xp_apocalypse", 0, 100000, 450);
        w.streaks.xpAscended = optInteger(s, "xp_ascended", 0, 100000, 500);
        s.checkUnknown();
    }
    {
        static_assert(MEDAL_COUNT == 45, "Check MedalValues::xp size");
        Section s(file, f, "medals", errors);
        w.medals.longshotMinDist = s.number("long_shot_min", 1, 1000);
        w.medals.closeCallMaxHp = s.number("knife_edge_max", 1, 1000);
        w.medals.quickscopeMaxTime = s.optNumber("snapshot_max", 0.05, 10, 0.65f);
        w.medals.quickdrawMaxTime = s.optNumber("quick_draw_max", 0.1, 15, 2.0f);
        w.medals.defusedMaxDist = s.optNumber("defused_max", 0.5, 50, 5.0f);
        w.medals.deathFromAboveMinHeight = s.optNumber("death_from_above_min", 0.5, 50, 3.0f);
        w.medals.parkourMaxTime = s.optNumber("parkour_max", 0.1, 15, 2.5f);
        w.medals.pyroWindow = s.optNumber("firebug_window", 0.5, 30, 4.0f);
        w.medals.nightHunterKills = s.integer("night_hunter_kills", 1, 100);
        for (int m = 0; m < MEDAL_COUNT; ++m) {
            const std::string key = std::string("xp_") + medalId(static_cast<Medal>(m));
            w.medals.xp[static_cast<std::size_t>(m)] = s.integer(key.c_str(), 0, 100000);
        }
        s.checkUnknown();
    }
    if (file.contains("coop")) {
        Section s(file, f, "coop", errors);
        CoopValues& kp = w.coop;
        kp.reviveShieldDuration = s.number("revive_shield_duration", 0, 30);
        kp.reviveShieldFactor = s.number("revive_shield_factor", 0, 1);
        kp.assistMinDamageRatio = s.number("assist_min_damage_share", 0.01, 1);
        kp.assistXp = s.integer("assist_xp", 0, 100000);
        kp.saviorWindow = s.number("savior_window", 0.1, 30);
        kp.saviorXp = s.integer("savior_xp", 0, 100000);
        kp.medicXp = s.integer("medic_xp", 0, 100000);
        s.checkUnknown();
    }
    if (file.contains("field_equipment")) {
        Section s(file, f, "field_equipment", errors);
        FieldUpgradeValues& fu = w.field;
        fu.cooldownAmmo = s.number("cooldown_ammo", 1, 600);
        fu.cooldownPlates = s.number("cooldown_plates", 1, 600);
        fu.cooldownMedic = s.optNumber("cooldown_medic", 1, 600, 80.0f);
        fu.cooldownSpecialMag = s.optNumber("cooldown_special_mag", 1, 600, 60.0f);
        fu.cooldownAdrenaline = s.optNumber("cooldown_adrenaline", 1, 900, 150.0f);
        fu.killBonus = s.number("kill_bonus", 0, 60);
        fu.reviveBonus = s.number("revive_bonus", 0, 60);
        fu.startCharge = s.number("start_charge", 0, 1);
        fu.duration = s.number("duration", 5, 600);
        fu.charges = s.integer("charges", 1, 20);
        fu.range = s.number("range", 0.5, 10);
        fu.platesBonus = s.integer("plates_bonus", 0, 10);
        s.checkUnknown();
    }
    if (file.contains("killstreaks")) {
        Section s(file, f, "killstreaks", errors);
        KillstreakValues& ks = w.killstreaks;
        ks.uavKills = s.integer("uav_kills", 1, 100);
        ks.uavDuration = s.number("uav_duration", 2, 120);
        ks.mortarKills = s.integer("mortar_kills", 1, 100);
        ks.mortarSalvos = s.integer("mortar_salvos", 1, 20);
        ks.mortarDuration = s.number("mortar_duration", 0.5, 30);
        ks.mortarWarning = s.number("mortar_warning", 0.2, 10);
        ks.mortarSpread = s.number("mortar_spread", 0.5, 40);
        ks.mortarDamage = s.number("mortar_damage", 1, 10000);
        ks.mortarRadius = s.number("mortar_radius", 0.5, 30);
        ks.overdriveKills = s.integer("overdrive_kills", 1, 100);
        ks.overdriveDuration = s.number("overdrive_duration", 2, 120);
        ks.overdriveDamageFactor = s.number("overdrive_damage_factor", 1, 5);
        ks.overdriveSpeedFactor = s.number("overdrive_speed_factor", 1, 3);
        ks.overdriveFireRateFactor = s.optNumber("overdrive_fire_rate_factor", 1, 3, 1.30f);
        ks.overdriveReloadFactor = s.optNumber("overdrive_reload_factor", 0.2, 1, 0.70f);
        ks.overdriveRecoilFactor = s.optNumber("overdrive_recoil_factor", 0.1, 1, 0.70f);
        s.checkUnknown();
    }
    if (file.contains("field_medic")) {
        Section s(file, f, "field_medic", errors);
        MedicStationValues& ms = w.medicStation;
        ms.radius = s.number("radius", 0.5, 30);
        ms.duration = s.number("duration", 1, 300);
        ms.healPerSec = s.number("heal_per_sec", 0, 1000);
        ms.reviveFactor = s.number("revive_factor", 0.05, 1);
        ms.stationHp = s.number("station_hp", 0, 100000);
        ms.explosionDamage = s.optNumber("explosion_damage", 0, 100000, 160.0f);
        s.checkUnknown();
    }
    if (file.contains("field_special_mag")) {
        Section s(file, f, "field_special_mag", errors);
        SpecialMagazineValues& sm = w.specialMagazine;
        sm.damageFactor = s.number("damage_factor", 1, 5);
        sm.helmetPenetration = s.number("helmet_penetration", 0, 1);
        sm.armorPenetration = s.number("armor_penetration", 0, 1);
        sm.magazines = s.integer("magazine", 1, 10);
        s.checkUnknown();
    }
    if (file.contains("field_adrenaline")) {
        Section s(file, f, "field_adrenaline", errors);
        AdrenalineValues& ad = w.adrenaline;
        ad.hpRatio = s.number("hp_share", 0.05, 1);
        ad.invulnerableDuration = s.number("invulnerable", 0, 10);
        ad.standUpDuration = s.number("self_revive_duration", 0, 5);
        s.checkUnknown();
    }
    if (file.contains("ks_jammer_pulse")) {
        Section s(file, f, "ks_jammer_pulse", errors);
        JammerPulseValues& jp = w.killstreaks.jammerPulse;
        jp.kills = s.integer("kills", 1, 100);
        jp.warningTime = s.number("warning_time", 0, 10);
        jp.stunDuration = s.number("stun_duration", 0, 10);
        jp.debuffDuration = s.number("debuff_duration", 0, 120);
        jp.accuracyFactor = s.number("accuracy_factor", 0, 1);
        jp.speedFactor = s.number("speed_factor", 0.1, 1);
        jp.bossFactor = s.number("boss_factor", 0, 1);
        s.checkUnknown();
    }
    if (file.contains("ks_napalm")) {
        Section s(file, f, "ks_napalm", errors);
        NapalmValues& na = w.killstreaks.napalm;
        na.kills = s.integer("kills", 1, 100);
        na.length = s.number("length", 2, 80);
        na.width = s.number("width", 1, 30);
        na.duration = s.number("duration", 1, 60);
        na.damagePerSec = s.number("damage_per_sec", 0, 5000);
        na.warningTime = s.number("warning_time", 0, 10);
        na.targetRange = s.number("target_range", 5, 300);
        na.playerDamageFactor = s.number("player_damage_factor", 0, 1);
        s.checkUnknown();
    }
    if (file.contains("ks_sentry")) {
        Section s(file, f, "ks_sentry", errors);
        PlayerSentryValues& se = w.killstreaks.sentry;
        se.kills = s.integer("kills", 1, 100);
        se.duration = s.number("duration", 1, 600);
        se.ammo = s.integer("ammo", 1, 5000);
        se.damage = s.number("damage", 0, 10000);
        se.fireRate = s.number("fire_rate", 1, 6000);
        se.range = s.number("range", 1, 200);
        se.turnSpeed = s.number("turn_speed", 1, 3600);
        se.spread = s.number("spread", 0, 30);
        se.hp = s.number("hp", 1, 100000);
        se.deployTime = s.number("deploy_time", 0, 10);
        se.placeDistance = s.number("deploy_distance", 0.8, 3);
        se.enemyHitClose = s.number("enemy_hit_near", 0, 1);
        se.enemyHitDistant = s.number("enemy_hit_far", 0, 1);
        se.enemyRange = s.number("enemy_range", 0, 200);
        s.checkUnknown();
    }
    if (file.contains("ks_drones")) {
        Section s(file, f, "ks_drones", errors);
        HunterDroneValues& dr = w.killstreaks.drones;
        dr.kills = s.integer("kills", 1, 100);
        dr.count = s.integer("count", 1, 8); // up to 8 per swarm (global cap MAX_HUNTER_DRONES)
        dr.speed = s.number("speed", 1, 80);
        dr.blastRadius = s.number("blast_radius", 0.5, 30);
        dr.blastDamage = s.number("blast_damage", 0, 100000);
        dr.lifetime = s.number("lifetime", 1, 120);
        dr.launchInterval = s.number("start_abstand", 0, 5);
        dr.searchRadius = s.number("search_radius", 1, 300);
        dr.flightHeight = s.number("flight_height", 0.6, 2.0);
        dr.detonateDistance = s.number("detonate_distance", 0.3, 5);
        dr.prioSniper = s.number("prio_sniper", 0, 100);
        dr.prioGrenadier = s.number("prio_grenadier", 0, 100);
        dr.prioHvt = s.number("prio_hvt", 0, 100);
        dr.prioBoss = s.number("prio_boss", 0, 100);
        dr.prioGroup = s.number("prio_group", 0, 100);
        s.checkUnknown();
    }
    if (file.contains("ks_juggernaut")) {
        Section s(file, f, "ks_juggernaut", errors);
        JuggernautSuitValues& js = w.killstreaks.juggernaut;
        js.kills = s.integer("kills", 1, 100);
        js.ammo = s.integer("ammo", 1, 5000);
        js.damage = s.number("damage", 0, 10000);
        js.fireRate = s.number("fire_rate", 1, 6000);
        js.spinupTime = s.number("spinup_time", 0, 5);
        js.spread = s.number("spread", 0, 30);
        js.bonusArmor = s.number("bonus_armor", 0, 100000);
        js.speedFactor = s.number("speed_factor", 0.1, 2);
        js.damageFactor = s.number("damage_factor", 0, 1);
        js.duration = s.number("duration", 0, 600);
        js.equipTime = s.number("ads_time", 0, 5);
        js.spindownTime = s.number("spindown_time", 0.05, 5);
        js.headFactor = s.number("head_factor", 0, 10);
        js.limbFactor = s.number("limb_factor", 0, 5);
        js.rangeFull = s.number("range_full", 0, 1000);
        js.rangeMin = s.number("range_min", 0, 2000);
        js.minDamageFactor = s.number("damage_min_factor", 0, 1);
        js.tracerEvery = s.integer("tracer_every", 0, 100);
        if (js.rangeMin < js.rangeFull) {
            errors.push_back(f + ": [ks_juggernaut] range_min must be >= range_full");
        }
        s.checkUnknown();
    }
    if (file.contains("ks_k9")) {
        Section s(file, f, "ks_k9", errors);
        K9KillstreakValues& k9 = w.killstreaks.k9;
        k9.kills = s.integer("kills", 1, 100);
        k9.count = s.integer("count", 1, 6);
        k9.duration = s.number("duration", 1, 180);
        k9.hp = s.number("hp", 10, 10000);
        k9.speed = s.number("speed", 1, 25);
        k9.lungeSpeed = s.number("lunge_speed", 1, 40);
        k9.biteDamage = s.number("bite_damage", 1, 10000);
        k9.biteRange = s.number("bite_range", 0.5, 10);
        k9.lungeRange = s.number("lunge_range", 0.5, 20);
        k9.biteCooldown = s.number("bite_cooldown", 0.1, 30);
        k9.searchRadius = s.number("search_radius", 5, 200);
        k9.enemyHitClose = s.number("enemy_hit_near", 0, 1);
        k9.enemyHitDistant = s.number("enemy_hit_far", 0, 1);
        k9.enemyRange = s.number("enemy_range", 1, 150);
        s.checkUnknown();
    }
    if (file.contains("ks_a10")) {
        Section s(file, f, "ks_a10", errors);
        A10StrafeValues& a10 = w.killstreaks.a10;
        a10.kills = s.integer("kills", 1, 100);
        a10.length = s.number("length", 6, 120);
        a10.width = s.number("width", 1, 30);
        a10.warningTime = s.number("warning_time", 0.2, 10);
        a10.strafeDuration = s.number("strafe_duration", 0.1, 10);
        a10.brrrtDelay = s.optNumber("brrrt_delay", 0.0, 5.0, 0.35f);
        a10.damagePerBurst = s.number("damage_per_burst", 1, 10000);
        a10.splashRadius = s.number("splash_radius", 0.5, 20);
        a10.shieldArmorFactor = s.optNumber("shield_armor_factor", 0.5, 5.0, 1.5f);
        a10.targetRange = s.optNumber("target_range", 10, 300, 140.0f);
        a10.playerDamageFactor = s.optNumber("player_damage_factor", 0, 1, 0.0f);
        s.checkUnknown();
    }
    // Equal kill counts are allowed (e.g. Sentry & Overdrive both require 18 kills in v4.0).
}

void readPlayer(const toml::table& file, PlayerValues& p, std::vector<std::string>& errors) {
    const std::string f = FILES[0];
    checkSections(file, f,
                  {"movement", "slide", "mantle", "body", "health", "armor", "knife", "ammo", "streaks",
                   "medals", "coop", "field_equipment", "killstreaks",
                   "field_medic", "field_special_mag", "field_adrenaline", "ks_jammer_pulse", "ks_napalm",
                   "ks_sentry", "ks_drones", "ks_juggernaut", "ks_k9", "ks_a10"},
                  errors);
    {
        Section s(file, f, "movement", errors);
        p.walkSpeed = s.number("walk_speed", 0.5, 30);
        p.sprintSpeed = s.number("sprint_speed", 0.5, 40);
        p.crouchSpeed = s.number("crouch_speed", 0.2, 30);
        p.adsSpeedFactor = s.number("ads_speed_factor", 0.1, 1.0);
        p.acceleration = s.number("acceleration", 1, 1000);
        p.deceleration = s.number("deceleration", 1, 1000);
        p.airControl = s.number("air_control", 0, 1000);
        p.jumpHeight = s.number("jump_height", 0.1, 10);
        p.gravity = s.number("gravity", 1, 100);
        s.checkUnknown();
    }
    {
        Section s(file, f, "slide", errors);
        p.slideMinSpeed = s.number("min_speed", 0.5, 40);
        p.slideStartSpeed = s.number("start_speed", 0.5, 60);
        p.slideBoostDuration = s.optNumber("boost_duration", 0.0, 0.5, 0.08f);
        p.slideFriction = s.number("friction", 0.1, 200);
        p.slideEndSpeed = s.number("end_speed", 0.1, 40);
        p.slideCooldown = s.number("cooldown", 0, 10);
        s.checkUnknown();
    }
    {
        Section s(file, f, "mantle", errors);
        p.mantleMinHeight = s.number("min_height", 0.2, 3);
        p.mantleMaxHeight = s.number("max_height", 0.3, 5);
        p.mantleReach = s.number("range", 0.1, 3);
        p.mantleDuration = s.number("duration", 0.05, 3);
        s.checkUnknown();
    }
    {
        Section s(file, f, "body", errors);
        p.radius = s.number("radius", 0.15, 1.0);
        p.standHeight = s.number("standing_height", 1.0, 2.5);
        p.crouchHeight = s.number("crouch_height", 0.75, 2.0);
        p.standEyeHeight = s.number("standing_eye_height", 0.8, 2.4);
        p.crouchEyeHeight = s.number("crouch_eye_height", 0.4, 2.0);
        p.crouchDuration = s.number("crouch_duration", 0.02, 2);
        s.checkUnknown();
    }
    {
        Section s(file, f, "health", errors);
        p.maxHealth = s.number("max", 1, 100000);
        p.regenDelay = s.number("regen_delay", 0, 600);
        p.regenPerSec = s.number("regen_per_second", 0, 100000);
        p.restartAfterDeath = s.number("respawn_delay", 0.2, 60);
        s.checkUnknown();
    }
    if (errors.empty()) {
        if (p.crouchHeight >= p.standHeight) errors.push_back(f + ": crouch_height must be less than standing_height.");
        if (p.crouchHeight < 2.0f * p.radius + 0.05f) errors.push_back(f + ": crouch_height must be greater than twice radius.");
        if (p.standEyeHeight >= p.standHeight) errors.push_back(f + ": standing_eye_height must be below standing_height.");
        if (p.crouchEyeHeight >= p.crouchHeight) errors.push_back(f + ": crouch_eye_height must be below crouch_height.");
        if (p.mantleMinHeight >= p.mantleMaxHeight) errors.push_back(f + ": climb min_height must be less than max_height.");
        if (p.slideEndSpeed >= p.slideStartSpeed) errors.push_back(f + ": slide end_speed must be less than start_speed.");
    }
}

// Parses optional `fire_modes = ["auto", "burst", "semi"]` array into an ordered list of unique mode IDs.
// Returns true if the key was present and yielded at least one valid mode.
bool readFireModes(const toml::table* table, Section& s,
                   std::array<std::uint8_t, MAX_FIRE_MODES>& outList, int& outCount) {
    if (!table || !table->contains("fire_modes")) return false;
    s.mark("fire_modes");
    const toml::array* arr = (*table)["fire_modes"].as_array();
    if (!arr || arr->empty()) {
        s.error("\"fire_modes\" must be a non-empty list of \"auto\", \"burst\", \"semi\".");
        return false;
    }
    int count = 0;
    std::array<std::uint8_t, MAX_FIRE_MODES> list = {FIRE_MODE_AUTO, FIRE_MODE_SEMI, FIRE_MODE_SEMI};
    for (const toml::node& node : *arr) {
        const std::optional<std::string> str = node.value<std::string>();
        if (!str) {
            s.error("Each entry in \"fire_modes\" must be a string (\"auto\", \"burst\", \"semi\").");
            continue;
        }
        int mode = -1;
        if (*str == "auto") mode = FIRE_MODE_AUTO;
        else if (*str == "burst") mode = FIRE_MODE_BURST;
        else if (*str == "semi") mode = FIRE_MODE_SEMI;
        else {
            s.error("Unknown fire mode \"" + *str + "\" (allowed: \"auto\", \"burst\", \"semi\").");
            continue;
        }
        bool duplicate = false;
        for (int i = 0; i < count; ++i) {
            if (static_cast<int>(list[static_cast<std::size_t>(i)]) == mode) {
                duplicate = true;
                break;
            }
        }
        if (duplicate) {
            s.error("Duplicate fire mode \"" + *str + "\" in \"fire_modes\".");
            continue;
        }
        if (count < MAX_FIRE_MODES) {
            list[static_cast<std::size_t>(count++)] = static_cast<std::uint8_t>(mode);
        }
    }
    if (count <= 0) return false;
    outList = list;
    outCount = count;
    return true;
}

// Reads a single weapon from weapons.toml (section named by weaponClass, e.g. [smg]).
void readOneWeapon(const toml::table& file, const std::string& f, WeaponClass weaponClass, WeaponValues& w,
                   std::vector<std::string>& errors) {
    const char* name = weaponId(weaponClass);
    Section s(file, f, name, errors);
    w.weaponClass = weaponClass;
    w.name = s.text("name");
    w.damage = s.number("damage", 0, 100000);
    w.headFactor = s.number("head_factor", 0, 100);
    w.bodyFactor = s.number("body_factor", 0, 100);
    w.limbFactor = s.number("limb_factor", 0, 100);
    w.rangeFull = s.number("range_full", 0, 10000);
    w.rangeMin = s.number("range_min", 0, 10000);
    w.minDamageFactor = s.number("damage_min_factor", 0, 1);
    w.fireRate = s.number("fire_rate", 10, 3000);
    w.magazine = s.integer("magazine", 1, 1000);
    w.reloadTime = s.number("reload_time", 0.05, 30);
    w.adsTime = s.number("ads_time", 0.02, 5);
    w.sprintToFire = s.number("sprint_to_fire", 0, 5);
    w.moveSpeedFactor = s.number("move_speed_factor", 0.1, 2);
    w.adsFov = s.number("ads_fov", 0.1, 1);
    w.adsSensitivity = s.number("ads_sensitivity", 0.05, 2);
    w.hipSpread = s.number("hip_spread", 0, 45);
    w.adsSpread = s.number("ads_spread", 0, 45);
    w.moveSpread = s.number("move_spread", 0, 45);
    w.airSpread = s.number("air_spread", 0, 45);
    w.recoilUp = s.number("recoil_up", 0, 20);
    w.recoilSide = s.number("recoil_side", 0, 20);
    w.recoilAdsFactor = s.number("recoil_ads_factor", 0, 5);
    w.recoilRecovery = s.number("recoil_recovery", 0.1, 100);
    w.recoilSpeed = s.number("recoil_speed", 1, 200);
    w.cameraKick = s.number("camera_kick", 0, 10);
    w.recoilPattern = s.pattern("recoil_pattern");
    w.weightKg = s.number("weight_kg", 0, 100);
    w.loudness = s.number("loudness", 0, 10);
    w.penetration = s.number("penetration", 0, 10);
    w.penetrationDamageFactor = s.number("penetration_damage_factor", 0, 1);
    w.drawTime = s.number("draw_time", 0.05, 5);
    w.reserveMags = s.integer("reserve_magazines", 0, 100);
    w.automatic = s.optBool("automatic", true);
    if (readFireModes(s.table(), s, w.fireModeList, w.fireModeCount)) {
        w.fireModes = w.fireModeCount > 1;
        w.automatic = w.hasFireMode(FIRE_MODE_AUTO);
    } else {
        w.setFixedFireMode(w.automatic ? FIRE_MODE_AUTO : FIRE_MODE_SEMI);
    }
    w.pellets = static_cast<int>(s.optNumber("pellets", 1, 64, 1.0f) + 0.5f);
    w.pelletSpread = s.optNumber("pellet_spread", 0, 45);
    w.pumpAction = s.optBool("pump");
    w.singleReload = s.optBool("single_reload");
    w.reloadEmpty = s.optNumber("reload_empty", 0, 10);

    const std::string baseOptic = s.optText("base_optic");
    if (baseOptic == "scope") w.optic = OpticKind::Scope;
    else if (baseOptic == "red_dot") w.optic = OpticKind::RedDot;
    else if (baseOptic == "holo") w.optic = OpticKind::Holo;
    else if (baseOptic == "thermal") w.optic = OpticKind::Thermal;
    else if (!baseOptic.empty()) s.error("Unknown base_optic \"" + baseOptic + "\".");
    w.zoom = s.optNumber("base_zoom", 0, 40);
    if (w.optic == OpticKind::Scope && w.zoom <= 0.0f) s.error("base_optic = \"scope\" requires base_zoom.");
    w.sway = s.optNumber("sway", 0, 10);
    w.enemyPenetration = static_cast<int>(s.optNumber("penetration_enemies", 0, 5) + 0.5f);
    w.enemyPenetrationFactor = s.optNumber("penetration_factor", 0, 1, 1.0f);

    w.isProjectile = s.optBool("projectile");
    w.openBolt = s.optBool("no_chamber");
    const std::string pEffect = s.optText("projectile_effect");
    if (pEffect.empty() || pEffect == "explosion") w.projectileEffect = ProjectileEffect::Explosion;
    else if (pEffect == "bolzen") w.projectileEffect = ProjectileEffect::Bolt;
    else if (pEffect == "explosive_bolt") w.projectileEffect = ProjectileEffect::ExplosiveBolt;
    else if (pEffect == "flash_bolt") w.projectileEffect = ProjectileEffect::FlashBolt;
    else if (pEffect == "smoke_bolt") w.projectileEffect = ProjectileEffect::SmokeBolt;
    else if (pEffect == "rakete") w.projectileEffect = ProjectileEffect::Rocket;
    else s.error("Unknown projectile_effect \"" + pEffect + "\".");
    w.projectileSpeed = s.optNumber("projectile_speed", 5, 300, 55.0f);
    w.projectileGravity = s.optNumber("projectile_gravity", 0, 100, 9.81f);
    w.explosionRadius = s.optNumber("explosion_radius", 0, 50, 0.0f);
    w.projectileFuse = s.optNumber("projectile_fuse", 0, 10, 0.0f);
    w.selfDamageFactor = s.optNumber("self_damage_factor", 0, 5, 0.6f);
    w.armoredDamageFactor = s.optNumber("armored_damage_factor", 0.1, 5.0, 1.0f);
    w.suppressor = s.optBool("base_silencer");
    if (w.suppressor) w.muzzleFlashFactor = 0.0f;
    w.totalWeight = w.weightKg;
    s.checkUnknown();
    if (w.rangeMin < w.rangeFull) {
        errors.push_back(f + ", [" + name + "]: range_min must not be less than range_full.");
    }
    if (w.pellets > 1 && w.pelletSpread <= 0.0f) {
        errors.push_back(f + ", [" + name + "]: Multiple pellets per shot require pellet_spread.");
    }
    if (w.isProjectile && (w.projectileEffect == ProjectileEffect::Explosion || w.projectileEffect == ProjectileEffect::Rocket) &&
        w.explosionRadius <= 0.0f) {
        errors.push_back(f + ", [" + name + "]: A projectile weapon requires explosion_radius > 0.");
    }
}

// Applies one entry of a "weapons" list, in order: "mg4", a group ("@all" or a category such as "@lmgs"),
// or a removal ("!mg4", "!@pistols"). Returns false for unknown names.
bool applyWeaponSelector(std::string token, std::vector<WeaponClass>& weapons) {
    const bool remove = !token.empty() && token.front() == '!';
    if (remove) token.erase(0, 1);
    const bool group = !token.empty() && token.front() == '@';
    if (group) token.erase(0, 1);
    bool known = false;
    for (int i = 0; i < WEAPON_COUNT; ++i) {
        const WeaponClass wc = static_cast<WeaponClass>(i);
        const bool match = group ? (token == "all" || token == categoryId(weaponCategory(wc))) : token == weaponId(wc);
        if (!match) continue;
        known = true;
        const auto it = std::find(weapons.begin(), weapons.end(), wc);
        if (remove && it != weapons.end()) weapons.erase(it);
        else if (!remove && it == weapons.end()) weapons.push_back(wc);
    }
    return known;
}

void readWeapons(const toml::table& file, Values& values, std::vector<std::string>& errors) {
    const std::string f = FILES[1];
    checkSections(file, f,
                  {
#define MILLY_WEAPON(name, id, ...) id,
#include "core/weapons.def"
#undef MILLY_WEAPON
                   "weight", "fire_modes", "underbarrel_grenade_launcher", "underbarrel_shotgun", "hand_grenade",
                   "frag_grenade", "flashbang", "smoke_grenade", "molotov", "c4", "claymore", "stim",
                   "emp_grenade", "cryo_grenade", "throwing_knife"},
                  errors);
    {
        Section g(file, f, "hand_grenade", errors);
        HandGrenadeValues& h = values.handGrenade;
        h.throwSpeed = g.number("throw_speed", 1, 100);
        h.throwLift = g.number("throw_lift", -45, 80);
        h.gravity = g.number("gravity", 0, 100);
        h.bounce = g.number("bounce", 0, 1);
        h.friction = g.number("friction", 0, 1);
        h.fuse = g.number("detonator", 0.2, 30);
        h.fragCount = g.integer("frag_count", 0, 20);
        h.tacticalCount = g.integer("tactical_count", 0, 20);
        g.checkUnknown();
    }
    {
        Section g(file, f, "frag_grenade", errors);
        values.frag.damage = g.number("damage", 0, 100000);
        values.frag.radius = g.number("radius", 0.5, 50);
        values.frag.selfDamageFactor = g.number("self_damage_factor", 0, 5);
        g.checkUnknown();
    }
    {
        Section g(file, f, "flashbang", errors);
        values.flash.radius = g.number("radius", 0.5, 100);
        values.flash.blindDuration = g.number("flash_duration", 0, 60);
        values.flash.playerDuration = g.number("player_duration", 0, 60);
        g.checkUnknown();
    }
    {
        Section g(file, f, "smoke_grenade", errors);
        values.smoke.radius = g.number("radius", 0.5, 50);
        values.smoke.duration = g.number("duration", 0.5, 600);
        values.smoke.buildup = g.number("buildup", 0.05, 30);
        g.checkUnknown();
    }
    if (file.contains("molotov")) {
        Section g(file, f, "molotov", errors);
        values.molotov.damagePerSec = g.number("damage_per_sec", 1, 10000);
        values.molotov.radius = g.number("radius", 0.5, 30);
        values.molotov.duration = g.number("duration", 0.5, 120);
        values.molotov.selfDamageFactor = g.number("self_damage_factor", 0, 5);
        values.molotov.impactDamage = g.number("impact_damage", 0, 10000);
        g.checkUnknown();
    }
    if (file.contains("c4")) {
        Section g(file, f, "c4", errors);
        values.c4.damage = g.number("damage", 1, 100000);
        values.c4.radius = g.number("radius", 0.5, 50);
        values.c4.throwSpeed = g.number("throw_speed", 1, 60);
        values.c4.maxActive = g.integer("max_active", 1, 8);
        values.c4.selfDamageFactor = g.number("self_damage_factor", 0, 5);
        values.c4.armorFactor = g.number("armor_factor", 0.1, 10);
        g.checkUnknown();
    }
    if (file.contains("claymore")) {
        Section g(file, f, "claymore", errors);
        values.claymore.damage = g.number("damage", 1, 100000);
        values.claymore.radius = g.number("radius", 0.5, 50);
        values.claymore.angleDeg = g.number("angle_deg", 5, 180);
        values.claymore.triggerRange = g.number("trigger_range", 0.5, 20);
        values.claymore.triggerDelay = g.number("trigger_delay", 0, 5);
        values.claymore.armTime = g.number("arm_time", 0, 10);
        values.claymore.maxActive = g.integer("max_active", 1, 8);
        values.claymore.selfDamageFactor = g.number("self_damage_factor", 0, 5);
        g.checkUnknown();
    }
    if (file.contains("stim")) {
        Section g(file, f, "stim", errors);
        values.stim.heal = g.number("heal", 1, 10000);
        values.stim.speedFactor = g.number("speed_factor", 1, 3);
        values.stim.speedDuration = g.number("speed_duration", 0.5, 60);
        values.stim.useDuration = g.number("use_duration", 0.05, 5);
        g.checkUnknown();
    }
    if (file.contains("emp_grenade")) {
        Section g(file, f, "emp_grenade", errors);
        values.empGrenade.radius = g.number("radius", 1.0, 50.0);
        values.empGrenade.stunDuration = g.number("stun_duration", 0.1, 15.0);
        values.empGrenade.disruptDuration = g.number("disrupt_duration", 0.5, 30.0);
        values.empGrenade.turretDamage = g.number("turret_damage", 0.0, 10000.0);
        values.empGrenade.droneDamage = g.number("drone_damage", 0.0, 10000.0);
        values.empGrenade.shieldOpenTime = g.number("shield_open_time", 0.2, 15.0);
        values.empGrenade.fuse = g.number("fuse", 0.2, 10.0);
        g.checkUnknown();
    }
    if (file.contains("cryo_grenade")) {
        Section g(file, f, "cryo_grenade", errors);
        values.cryoGrenade.radius = g.number("radius", 1.0, 50.0);
        values.cryoGrenade.slowDuration = g.number("slow_duration", 0.5, 30.0);
        values.cryoGrenade.speedFactor = g.number("speed_factor", 0.1, 1.0);
        values.cryoGrenade.accuracyFactor = g.number("accuracy_factor", 0.1, 1.0);
        values.cryoGrenade.fireRateFactor = g.number("fire_rate_factor", 0.1, 1.0);
        values.cryoGrenade.impactDamage = g.number("impact_damage", 0.0, 500.0);
        values.cryoGrenade.fuse = g.number("fuse", 0.2, 10.0);
        g.checkUnknown();
    }
    if (file.contains("throwing_knife")) {
        Section g(file, f, "throwing_knife", errors);
        values.throwingKnife.damage = g.number("damage", 10.0, 10000.0);
        values.throwingKnife.headFactor = g.number("head_factor", 1.0, 10.0);
        values.throwingKnife.unarmoredFactor = g.number("unarmored_factor", 0.1, 5.0);
        values.throwingKnife.armoredFactor = g.number("armored_factor", 0.1, 5.0);
        values.throwingKnife.speed = g.number("speed", 5.0, 120.0);
        values.throwingKnife.gravity = g.number("gravity", 0.0, 60.0);
        values.throwingKnife.maxStuck = g.integer("max_stuck", 1, 12);
        values.throwingKnife.lifetime = g.number("lifetime", 5.0, 300.0);
        values.throwingKnife.pickupRadius = g.number("pickup_radius", 0.5, 6.0);
        g.checkUnknown();
    }
    {
        Section g(file, f, "weight", errors);
        values.weight.adsTimePerKg = g.number("ads_time_per_kg", 0, 2);
        values.weight.sprintToFirePerKg = g.number("sprint_to_fire_per_kg", 0, 2);
        values.weight.moveSpeedPerKg = g.number("move_speed_per_kg", 0, 0.5);
        g.checkUnknown();
    }
    if (file.contains("fire_modes")) {
        Section g(file, f, "fire_modes", errors);
        FireModeValues& fm = values.fireModes;
        fm.burstRecoilFactor = g.number("burst_recoil_factor", 0.1, 2.0);
        fm.burstPauseFactor = g.number("burst_pause_factor", 1.0, 10.0);
        fm.semiRecoilFactor = g.number("semi_recoil_factor", 0.1, 2.0);
        fm.semiAdsSpreadFactor = g.number("semi_ads_spread_factor", 0.1, 2.0);
        g.checkUnknown();
    }
    {
        Section g(file, f, "underbarrel_grenade_launcher", errors);
        GrenadeLauncherValues& gl = values.grenadeLauncher;
        gl.damage = g.number("damage", 0, 100000);
        gl.radius = g.number("radius", 0.5, 50);
        gl.speed = g.number("speed", 5, 300);
        gl.gravity = g.number("gravity", 0, 100);
        gl.magazine = g.integer("magazine", 1, 100);
        gl.reloadTime = g.number("reload_time", 0.05, 30);
        gl.selfDamageFactor = g.number("self_damage_factor", 0, 5);
        gl.recoilUp = g.number("recoil_up", 0, 30);
        g.checkUnknown();
    }
    {
        Section g(file, f, "underbarrel_shotgun", errors);
        UnderbarrelShotgunValues& s = values.underbarrelShotgun;
        s.damage = g.number("damage", 0, 100000);
        s.pellets = g.integer("pellets", 1, 64);
        s.spread = g.number("spread", 0, 45);
        s.rangeFull = g.number("range_full", 0, 10000);
        s.rangeMin = g.number("range_min", 0, 10000);
        s.minDamageFactor = g.number("damage_min_factor", 0, 1);
        s.magazine = g.integer("magazine", 1, 100);
        s.reloadTime = g.number("reload_time", 0.05, 30);
        s.fireInterval = g.number("fire_interval", 0.05, 10);
        s.recoilUp = g.number("recoil_up", 0, 30);
        g.checkUnknown();
        if (errors.empty() && s.rangeMin < s.rangeFull) {
            errors.push_back(f + ", [underbarrel_shotgun]: range_min must not be less than range_full.");
        }
    }
    for (int i = 0; i < WEAPON_COUNT; ++i) {
        const WeaponClass wc = static_cast<WeaponClass>(i);
        if (wc == WeaponClass::Rpg && !file.contains("rpg")) {
            values.rpg.weaponClass = WeaponClass::Rpg;
            values.rpg.name = "RPG-7";
            continue;
        }
        if (wc == WeaponClass::Flamethrower && !file.contains("flamethrower")) {
            WeaponValues& fl = values.flamethrower;
            fl.weaponClass = WeaponClass::Flamethrower;
            fl.name = "M2 Flamethrower";
            fl.damage = 14.0f;
            fl.headFactor = 1.0f;
            fl.bodyFactor = 1.0f;
            fl.limbFactor = 0.95f;
            fl.rangeFull = 9.0f;
            fl.rangeMin = 16.0f;
            fl.minDamageFactor = 0.45f;
            fl.fireRate = 600.0f;
            fl.magazine = 100;
            fl.reloadTime = 3.2f;
            fl.adsTime = 0.36f;
            fl.sprintToFire = 0.30f;
            fl.moveSpeedFactor = 0.90f;
            fl.adsFov = 0.88f;
            fl.adsSensitivity = 0.85f;
            fl.hipSpread = 3.2f;
            fl.adsSpread = 1.8f;
            fl.moveSpread = 0.8f;
            fl.airSpread = 1.5f;
            fl.recoilUp = 0.25f;
            fl.recoilSide = 0.15f;
            fl.recoilAdsFactor = 0.75f;
            fl.recoilRecovery = 10.0f;
            fl.recoilSpeed = 18.0f;
            fl.cameraKick = 0.12f;
            fl.recoilPattern = {{0.12f, 0.0f}};
            fl.weightKg = 5.4f;
            fl.totalWeight = 5.4f;
            fl.loudness = 0.85f;
            fl.setFixedFireMode(FIRE_MODE_AUTO);
            fl.openBolt = true;
            fl.drawTime = 0.60f;
            fl.reserveMags = 3;
            fl.explosionRadius = 1.8f;
            fl.selfDamageFactor = 0.30f;
            fl.tracer = false;
            fl.unarmoredDamageFactor = 1.15f;
            fl.armoredDamageFactor = 0.90f;
            fl.burnDamagePerSec = 18.0f;
            fl.burnDuration = 4.0f;
            continue;
        }
        readOneWeapon(file, f, wc, values.baseWeapon(wc), errors);
    }
}

void readPart(Section& s, AttachmentValues& w) {
    const double REL_MIN = -0.95, REL_MAX = 5.0;
    w.name = s.text("name");
    const std::string slot = s.text("slot");
    if (const std::optional<Slot> sl = slotFromId(slot)) w.slot = *sl;
    else if (!slot.empty()) s.error("Unknown slot \"" + slot + "\".");
    w.description = s.optText("description");
    w.model = s.optText("model");
    w.weightKg = s.optNumber("weight_kg", -5, 20);

    w.damage = s.optNumber("damage", REL_MIN, 10.0);
    w.fireRate = s.optNumber("fire_rate", REL_MIN, REL_MAX);
    w.range = s.optNumber("range", REL_MIN, REL_MAX);
    w.recoilUp = s.optNumber("recoil_up", REL_MIN, REL_MAX);
    w.recoilSide = s.optNumber("recoil_side", REL_MIN, REL_MAX);
    w.cameraKick = s.optNumber("camera_kick", REL_MIN, REL_MAX);
    w.hipSpread = s.optNumber("hip_spread", REL_MIN, REL_MAX);
    w.adsSpread = s.optNumber("ads_spread", REL_MIN, REL_MAX);
    w.adsTime = s.optNumber("ads_time", REL_MIN, REL_MAX);
    w.sprintToFire = s.optNumber("sprint_to_fire", REL_MIN, REL_MAX);
    w.moveSpeed = s.optNumber("walk_speed", -0.5, 0.5);
    w.adsMoveSpeed = s.optNumber("ads_speed", -0.5, 1.0);
    w.slideSpeed = s.optNumber("slide_speed", -0.5, 1.0);
    w.reloadTime = s.optNumber("reload_time", REL_MIN, REL_MAX);
    w.magazine = s.optNumber("magazine", REL_MIN, 20);
    w.loudness = s.optNumber("loudness", -1, REL_MAX);
    w.muzzleFlash = s.optNumber("muzzle_flash", -1, REL_MAX);
    w.damageUnarmored = s.optNumber("damage_unarmored", REL_MIN, REL_MAX);
    w.damageArmored = s.optNumber("damage_armored", REL_MIN, REL_MAX);
    w.penetration = s.optNumber("penetration", -10, 10);
    w.zoom = s.optNumber("zoom", 1, 40);
    w.drawTime = s.optNumber("draw_time", REL_MIN, REL_MAX);
    w.pelletSpread = s.optNumber("pellet_spread", REL_MIN, REL_MAX);
    w.pellets = static_cast<int>(s.optNumber("pellets", 0, 64) + 0.5f);
    w.noPump = s.optBool("no_pump");
    w.fastShells = static_cast<int>(s.optNumber("fast_shells", 0, 100) + 0.5f);
    w.sway = s.optNumber("sway", REL_MIN, REL_MAX);
    w.helmetPenetration = s.optBool("helmet_penetration");
    w.explosionRadius = s.optNumber("explosion_radius", REL_MIN, REL_MAX);
    w.fixedExplosionRadius = s.optNumber("explosion_radius_fixed", 0, 50);
    w.projectileSpeed = s.optNumber("projectile_speed", REL_MIN, REL_MAX);
    w.projectileGravity = s.optNumber("projectile_gravity", REL_MIN, REL_MAX);
    w.projectileFuse = s.optNumber("projectile_fuse", 0, 10);
    w.noSingleReload = s.optBool("no_single_reload");
    w.semiAuto = s.optBool("semi_auto");
    w.akimbo = s.optBool("akimbo");
    w.doubleSalvo = s.optBool("double_salvo");
    const std::string pEffect = s.optText("projectile_effect");
    if (!pEffect.empty()) {
        w.hasProjectileEffect = true;
        if (pEffect == "explosion") w.projectileEffect = ProjectileEffect::Explosion;
        else if (pEffect == "bolzen") w.projectileEffect = ProjectileEffect::Bolt;
        else if (pEffect == "explosive_bolt") w.projectileEffect = ProjectileEffect::ExplosiveBolt;
        else if (pEffect == "flash_bolt") w.projectileEffect = ProjectileEffect::FlashBolt;
        else if (pEffect == "smoke_bolt") w.projectileEffect = ProjectileEffect::SmokeBolt;
        else if (pEffect == "rakete") w.projectileEffect = ProjectileEffect::Rocket;
        else s.error("Unknown projectile_effect \"" + pEffect + "\".");
    }

    const std::string optic = s.optText("optic");
    if (optic == "red_dot") w.optic = OpticKind::RedDot;
    else if (optic == "holo") w.optic = OpticKind::Holo;
    else if (optic == "scope") w.optic = OpticKind::Scope;
    else if (optic == "thermal") w.optic = OpticKind::Thermal;
    else if (!optic.empty()) s.error("Unknown optic \"" + optic + "\".");

    const std::string underbarrel = s.optText("underbarrel_weapon");
    if (underbarrel == "grenade_launcher") w.underbarrel = UnderbarrelKind::GrenadeLauncher;
    else if (underbarrel == "shotgun") w.underbarrel = UnderbarrelKind::Shotgun;
    else if (!underbarrel.empty()) s.error("Unknown underbarrel_weapon \"" + underbarrel + "\".");

    w.suppressor = s.optBool("silencer");
    w.removeSuppressor = s.optBool("remove_silencer");
    w.noTracer = !s.optBool("tracer", true);
    w.laser = s.optBool("laser");
    w.flashlight = s.optBool("flashlight");
    if (readFireModes(s.table(), s, w.fireModeList, w.fireModeCount)) {
        w.hasFireModeOverride = true;
    }
    w.bipodRecoil = s.optNumber("bipod_recoil", -1, 0);
    w.fastReload = s.optNumber("fast_reload", REL_MIN, 0);
    w.burstFireRate = s.optNumber("burst_fire_rate", REL_MIN, REL_MAX);
    w.burstCount = static_cast<int>(s.optNumber("burst_count", 0, 10) + 0.5f);
    w.forceBurst = s.optBool("force_burst");
    if (w.hasFireModeOverride) {
        w.fireModes = w.fireModeCount > 1 && !w.forceBurst;
        if (w.fireModeCount == 1 && w.fireModeList[0] == FIRE_MODE_SEMI) w.semiAuto = true;
    }
    w.headFactor = s.optNumber("head_factor", REL_MIN, REL_MAX);
    w.burnDamagePerSec = s.optNumber("burn_damage_per_second", 0, 100000);
    w.burnDuration = s.optNumber("burn_duration", 0, 60);
    w.fireZone = s.optBool("fire_zone");

    const std::string pattern = s.optText("pattern");
    if (!pattern.empty()) {
        struct PatternName {
            const char* id;
            CamoPattern value;
        };
        static constexpr PatternName PATTERNS[] = {
            {"woodland", CamoPattern::Woodland},
            {"stripes", CamoPattern::Tiger},
            {"pixel", CamoPattern::Digital},
            {"gold", CamoPattern::Gold},
            {"diamond", CamoPattern::Diamond},
            {"arctic", CamoPattern::Arctic},
            {"carbon", CamoPattern::Carbon},
            {"splinter", CamoPattern::Splinter},
            {"hex", CamoPattern::Hex},
            {"blood_tiger", CamoPattern::BloodTiger},
            {"hazard", CamoPattern::Hazard},
            {"topography", CamoPattern::Topography},
            {"prototype", CamoPattern::Prototype},
            {"viper", CamoPattern::Viper},
            {"marble", CamoPattern::Marble},
            {"wasteland", CamoPattern::Wasteland},
            {"splatter", CamoPattern::Splatter},
            {"chrome", CamoPattern::Chrome},
            {"copper", CamoPattern::Copper},
            {"damascus", CamoPattern::Damascus},
            {"titanium", CamoPattern::Titanium},
            {"obsidian", CamoPattern::Obsidian},
            {"ruby", CamoPattern::Ruby},
            {"emerald", CamoPattern::Emerald},
            {"magma", CamoPattern::Magma},
            {"plasma", CamoPattern::Plasma},
            {"circuit", CamoPattern::Circuit},
            {"lightning", CamoPattern::Lightning},
            {"datastream", CamoPattern::DataStream},
            {"galaxy", CamoPattern::Galaxy},
            {"mercury", CamoPattern::Mercury},
            {"biohazard", CamoPattern::Biohazard},
            {"hologram", CamoPattern::Hologram},
            {"dark_matter", CamoPattern::DarkMatter},
            {"overheated", CamoPattern::Overheated},
            {"streak_energy", CamoPattern::StreakEnergy},
            {"leopard", CamoPattern::Leopard},
            {"leopard_pink", CamoPattern::LeopardPink},
            {"multicam_arid", CamoPattern::MulticamArid},
            {"night_ops", CamoPattern::NightOps},
            {"sakura", CamoPattern::Sakura},
            {"crimson_carbon", CamoPattern::CrimsonCarbon},
            {"synthwave", CamoPattern::Synthwave},
            {"sapphire", CamoPattern::Sapphire},
            {"platinum", CamoPattern::Platinum},
            {"cobalt", CamoPattern::Cobalt},
            {"aurora", CamoPattern::Aurora},
            {"void_rift", CamoPattern::VoidRift},
            {"frostbite", CamoPattern::Frostbite},
            {"bloodlust", CamoPattern::Bloodlust},
        };
        bool found = false;
        for (const PatternName& m : PATTERNS) {
            if (pattern == m.id) {
                w.pattern = m.value;
                found = true;
                break;
            }
        }
        if (!found) s.error("Unknown pattern \"" + pattern + "\".");
    }

    const std::string category = s.optText("category");
    if (category == "tactical") w.skinCategory = SkinCategory::Tactical;
    else if (category == "design") w.skinCategory = SkinCategory::Design;
    else if (category == "metal") w.skinCategory = SkinCategory::Metallic;
    else if (category == "animated") w.skinCategory = SkinCategory::Animated;
    else if (category == "reactive") w.skinCategory = SkinCategory::Reactive;
    else if (!category.empty()) s.error("Unknown category \"" + category + "\".");

    const std::string colorStr = s.optText("color");
    if (!colorStr.empty()) {
        w.hasColor = parseColor(colorStr, &w.color);
        if (!w.hasColor) s.error("The color \"" + colorStr + "\" is unreadable. Example: \"#6B7A4F\".");
    }
    s.checkUnknown();

    if (w.optic != OpticKind::None && w.slot != Slot::Optic) s.error("An optic belongs in slot \"optic\".");
    if (w.underbarrel != UnderbarrelKind::None && w.slot != Slot::Underbarrel) {
        s.error("An underbarrel weapon belongs in slot \"underbarrel\".");
    }
    if (w.pattern != CamoPattern::None && w.slot != Slot::Cosmetic) s.error("A pattern belongs in slot \"cosmetic\" (camo).");
    if (!category.empty() && w.slot != Slot::Cosmetic) s.error("A category belongs in slot \"cosmetic\" (camo).");
    if (w.akimbo && w.slot != Slot::ConversionKit) s.error("Akimbo belongs in slot \"conversion\".");
    if (w.doubleSalvo && w.slot != Slot::ConversionKit) s.error("Double salvo belongs in slot \"conversion\".");
}

void readAttachments(const toml::table& file, std::vector<AttachmentValues>& list, std::vector<std::string>& errors) {
    const std::string f = FILES[3];
    struct Entry {
        std::uint32_t line = 0;
        std::string name;
    };
    std::vector<Entry> names;
    for (const auto& [key, val] : file) {
        if (!val.is_table()) {
            errors.push_back(f + ": \"" + std::string(key.str()) + "\" is outside a section.");
            continue;
        }
        names.push_back({static_cast<std::uint32_t>(val.source().begin.line), std::string(key.str())});
    }
    std::sort(names.begin(), names.end(), [](const Entry& a, const Entry& b) { return a.line < b.line; });

    for (const Entry& entry : names) {
        const toml::table& mainTab = *file[entry.name].as_table();
        const std::string loc = f + ", [" + entry.name + "]: ";

        std::vector<WeaponClass> weapons;
        const toml::array* weaponList = mainTab["weapons"].as_array();
        if (!weaponList || weaponList->empty()) {
            errors.push_back(loc + "The list \"weapons\" is missing (which weapons does this part fit?), e.g. weapons = [\"assault_rifle\"].");
            continue;
        }
        for (const toml::node& n : *weaponList) {
            const std::string token = n.value<std::string>().value_or("");
            if (!applyWeaponSelector(token, weapons)) {
                errors.push_back(loc + "Unknown entry \"" + token + "\" in \"weapons\".");
            }
        }
        if (weapons.empty()) {
            errors.push_back(loc + "The list \"weapons\" selects no weapon.");
            continue;
        }
        std::sort(weapons.begin(), weapons.end()); // table order, however the list was written
        for (const auto& [key, val] : mainTab) {
            if (!val.is_table()) continue;
            const std::optional<WeaponClass> wc = weaponFromId(std::string(key.str()));
            if (!wc) {
                errors.push_back(loc + "Unknown subsection \"" + std::string(key.str()) + "\".");
            } else if (std::find(weapons.begin(), weapons.end(), *wc) == weapons.end()) {
                errors.push_back(loc + "Subsection \"" + std::string(key.str()) +
                                 "\" belongs to a weapon not listed in \"weapons\".");
            }
        }

        for (WeaponClass wc : weapons) {
            toml::table merged;
            for (const auto& [key, val] : mainTab) {
                if (val.is_table() || key.str() == "weapons") continue;
                merged.insert_or_assign(key, val);
            }
            if (const toml::table* overrideTab = mainTab[weaponId(wc)].as_table()) {
                for (const auto& [key, val] : *overrideTab) {
                    if (key.str() == "slot" || key.str() == "weapons") {
                        errors.push_back(loc + "\"" + std::string(key.str()) +
                                         "\" cannot be overridden per weapon.");
                        continue;
                    }
                    merged.insert_or_assign(key, val);
                }
            }
            const bool hasWeapon = mainTab[weaponId(wc)].is_table();
            const std::string label = hasWeapon ? entry.name + "." + weaponId(wc) : entry.name;
            toml::table wrapper;
            wrapper.insert_or_assign(label, std::move(merged));
            Section s(wrapper, f, label, errors);
            AttachmentValues av;
            av.id = entry.name;
            av.weaponClass = wc;
            readPart(s, av);
            list.push_back(std::move(av));
        }
    }
}

void readWaves(const toml::table& file, Values& values, std::vector<std::string>& errors) {
    const std::string f = FILES[4];
    checkSections(file, f, {"waves", "barrel", "wave_risk", "special_waves", "mini_mission", "hardcore", "boss_wave"}, errors);
    {
        Section s(file, f, "waves", errors);
        WaveValues& w = values.waves;
        w.prepTime = s.number("prep_duration", 0, 600);
        w.intermission = s.number("break_duration", 0, 600);
        w.startEnemies = s.integer("enemies_start", 1, 1000);
        w.enemiesPerWave = s.integer("enemies_per_wave", 0, 1000);
        w.maxActive = s.integer("simultaneous", 1, 64);
        w.maxActiveLate = s.integer("simultaneous_late", 1, 64);
        w.lateFromWave = s.integer("late_from_wave", 1, 10000);
        w.rusherFromWave = s.integer("rusher_from_wave", 1, 10000);
        w.rusherRatio = s.number("rusher_share", 0, 1);
        w.armoredFromWave = s.integer("heavy_from_wave", 1, 10000);
        w.armoredEvery = s.integer("heavy_every", 1, 10000);
        w.juggernautFromWave = s.integer("juggernaut_from_wave", 1, 10000);
        w.juggernautEvery = s.integer("juggernaut_every", 1, 10000);
        w.juggernautMax = s.integer("juggernaut_max", 0, 64);
        w.infiltratorFromWave = s.integer("infiltrator_from_wave", 1, 10000);
        w.infiltratorEvery = s.integer("infiltrator_every", 1, 10000);
        w.infiltratorMax = s.integer("infiltrator_max", 0, 64);
        w.grenadierFromWave = s.integer("grenadier_from_wave", 1, 10000);
        w.grenadierEvery = s.integer("grenadier_every", 1, 10000);
        w.grenadierMax = s.integer("grenadier_max", 0, 64);
        w.sniperFromWave = s.integer("sniper_from_wave", 1, 10000);
        w.sniperEvery = s.integer("sniper_every", 1, 10000);
        w.sniperMax = s.integer("sniper_max", 0, 64);
        w.bomberFromWave = static_cast<int>(s.optNumber("bomber_from_wave", 1, 10000, 9999.0f) + 0.5f);
        w.bomberEvery = static_cast<int>(s.optNumber("bomber_every", 1, 10000, 3.0f) + 0.5f);
        w.bomberMax = static_cast<int>(s.optNumber("bomber_max", 0, 64, 0.0f) + 0.5f);
        w.shieldbearerFromWave = static_cast<int>(s.optNumber("shieldbearer_from_wave", 1, 10000, 9999.0f) + 0.5f);
        w.shieldbearerEvery = static_cast<int>(s.optNumber("shieldbearer_every", 1, 10000, 4.0f) + 0.5f);
        w.shieldbearerMax = static_cast<int>(s.optNumber("shieldbearer_max", 0, 64, 0.0f) + 0.5f);
        w.pyroFromWave = static_cast<int>(s.optNumber("pyro_from_wave", 1, 10000, 9999.0f) + 0.5f);
        w.pyroEvery = static_cast<int>(s.optNumber("pyro_every", 1, 10000, 5.0f) + 0.5f);
        w.pyroMax = static_cast<int>(s.optNumber("pyro_max", 0, 64, 0.0f) + 0.5f);
        w.phantomFromWave = static_cast<int>(s.optNumber("phantom_from_wave", 1, 10000, 9999.0f) + 0.5f);
        w.phantomEvery = static_cast<int>(s.optNumber("phantom_every", 1, 10000, 5.0f) + 0.5f);
        w.phantomMax = static_cast<int>(s.optNumber("phantom_max", 0, 64, 0.0f) + 0.5f);
        w.technicianFromWave = static_cast<int>(s.optNumber("technician_from_wave", 1, 10000, 9999.0f) + 0.5f);
        w.technicianEvery = static_cast<int>(s.optNumber("technician_every", 1, 10000, 5.0f) + 0.5f);
        w.technicianMax = static_cast<int>(s.optNumber("technician_max", 0, 64, 0.0f) + 0.5f);
        w.k9FromWave = static_cast<int>(s.optNumber("k9_from_wave", 1, 10000, 9999.0f) + 0.5f);
        w.k9Every = static_cast<int>(s.optNumber("k9_every", 1, 10000, 2.0f) + 0.5f);
        w.k9Max = static_cast<int>(s.optNumber("k9_max", 0, 64, 0.0f) + 0.5f);
        w.spawnInterval = s.number("spawn_distance", 0, 60);
        w.minSpawnDistance = s.number("min_distance", 0, 200);
        w.checkpointEvery = s.integer("checkpoint_every", 1, 10000);
        w.bonusXp = s.integer("bonus_xp", 0, 1000000);
        w.maxActiveEarlySolo = optInteger(s, "simultaneous_early_solo", 1, 64, 16);
        w.maxActiveEarlyCoop = optInteger(s, "simultaneous_early_coop", 1, 64, 20);
        w.maxActiveMidSolo = optInteger(s, "simultaneous_mid_solo", 1, 64, 28);
        w.maxActiveMidCoop = optInteger(s, "simultaneous_mid_coop", 1, 64, 36);
        w.midFromWave = optInteger(s, "mid_from_wave", 1, 10000, 3);
        w.maxActiveLateSolo = optInteger(s, "simultaneous_late_solo", 1, 64, 45);
        w.maxActiveLateCoop = optInteger(s, "simultaneous_late_coop", 1, 64, 56);
        w.squadBurstFromWave = optInteger(s, "squad_burst_from_wave", 1, 10000, 3);
        w.squadBurstMin = optInteger(s, "squad_burst_min", 1, 12, 2);
        w.squadBurstMax = optInteger(s, "squad_burst_max", 1, 12, 4);
        w.antiCampHoldSec = s.optNumber("anti_camp_hold_sec", 0.5, 60.0, 6.5f);
        w.antiCampDist = s.optNumber("anti_camp_dist", 5.0, 200.0, 32.0f);
        s.checkUnknown();
        if (errors.empty() && w.squadBurstMin > w.squadBurstMax) {
            errors.push_back(f + ", [waves]: squad_burst_min must not exceed squad_burst_max.");
        }
    }
    {
        Section s(file, f, "barrel", errors);
        values.barrel.health = s.number("health", 1, 100000);
        values.barrel.radius = s.number("radius", 0.5, 50);
        values.barrel.damage = s.number("damage", 0, 100000);
        values.barrel.chainDelay = s.number("chain_delay", 0, 10);
        s.checkUnknown();
    }
    if (file.contains("wave_risk")) {
        Section s(file, f, "wave_risk", errors);
        WaveRiskValues& r = values.waveRisk;
        r.fromWave = s.integer("from_wave", 0, 10000);
        r.everyWaves = s.integer("every_waves", 1, 10000);
        r.extraSpecialists = s.integer("specialists_extra", 0, 64);
        r.specialistsXpBonus = s.number("specialists_xp_bonus", 0, 5);
        r.aggressiveSpeedFactor = s.number("aggressive_speed_factor", 1, 3);
        r.aggressiveReactionFactor = s.number("aggressive_reaction_factor", 0.1, 1);
        r.aggressiveXpBonus = s.number("aggressive_xp_bonus", 0, 5);
        r.noRegenDamageFactor = s.number("no_regen_damage_factor", 1, 5);
        r.noRegenXpBonus = s.number("no_regen_xp_bonus", 0, 5);
        s.checkUnknown();
    }
    if (file.contains("special_waves")) {
        Section s(file, f, "special_waves", errors);
        SpecialWaveValues& sw = values.specialWaves;
        sw.fromWave = s.integer("from_wave", 1, 10000);
        sw.everyWaves = s.integer("every_waves", 1, 10000);
        sw.blackoutSightFactor = s.number("blackout_vision_factor", 0.1, 1);
        sw.blackoutXpBonus = s.number("blackout_xp_bonus", 0, 5);
        sw.ambushRusherRatio = s.number("ambush_rusher_share", 0, 1);
        sw.ambushSpawnFactor = s.number("ambush_spawn_factor", 0.2, 2);
        sw.ambushXpBonus = s.number("ambush_xp_bonus", 0, 5);
        sw.juggernautXpBonus = s.number("juggernaut_xp_bonus", 0, 5);
        s.checkUnknown();
    }
    if (file.contains("mini_mission")) {
        Section s(file, f, "mini_mission", errors);
        MiniContractValues& mc = values.miniContract;
        mc.fromWave = s.integer("from_wave", 1, 10000);
        mc.everyWaves = s.integer("every_waves", 1, 10000);
        mc.startDelaySec = s.number("start_after_sec", 0, 300);
        mc.duration = s.number("duration", 5, 600);
        mc.hvtHpFactor = s.number("hvt_hp_factor", 1, 10);
        mc.hvtXp = s.integer("hvt_xp", 0, 100000);
        mc.supplyCrateEnabled = s.optBool("supply_crate_enabled", false);
        mc.supplyHoldDuration = s.number("supply_hold_duration", 0.2, 30);
        mc.supplyXp = s.integer("supply_xp", 0, 100000);
        s.checkUnknown();
    }
    if (file.contains("hardcore")) {
        Section s(file, f, "hardcore", errors);
        HardcoreValues& hc = values.hardcore;
        hc.playerHpFactor = s.number("player_hp_factor", 0.1, 2);
        hc.playerArmorFactor = s.number("player_armor_factor", 0, 2);
        hc.playerDamageFactor = s.number("player_damage_factor", 0.5, 5);
        hc.enemyDamageFactor = s.number("enemy_damage_factor", 0.5, 5);
        hc.noRegen = s.optBool("regen_disabled", true);
        hc.xpBonus = s.number("xp_bonus", 0, 5);
        hc.friendlyFire = s.optBool("friendly_fire", true);
        hc.friendlyFireFactor = s.optNumber("friendly_fire_factor", 0.0, 2.0, 0.50f);
        s.checkUnknown();
    }
    if (file.contains("boss_wave")) {
        Section s(file, f, "boss_wave", errors);
        BossWaveValues& bw = values.bossWave;
        bw.fromWave = s.integer("from_wave", 1, 10000);
        bw.everyWaves = s.integer("every_waves", 1, 10000);
        bw.hpGrowthPerBoss = s.number("boss_hp_growth_per_boss", 0, 5);
        bw.coopHpFactorPerPlayer = s.number("coop_hp_factor_per_player", 0, 5);
        bw.coopShieldModuleFactorPerPlayer = s.number("coop_shield_module_factor_per_player", 0, 5);
        bw.coopReinforcePerPlayer = s.integer("coop_reinforcements_per_player", 0, 5);
        bw.reinforcePerSquad = s.integer("reinforcements_per_squad", 0, 20);
        bw.startDelay = s.number("start_delay", 0, 30);
        bw.coopOffenseTwoPlayerShare = s.optNumber("coop_offense_two_player_share", 0.01, 0.99, 0.43f);
        bw.coopOffenseCapPlayers = static_cast<int>(s.optNumber("coop_offense_cap_players", 2, 10, 6.0f) + 0.5f);
        bw.coopGunDamageMaxBonus = s.optNumber("coop_gun_damage_max_bonus", 0.0, 3.0, 0.45f);
        bw.coopGunHitMaxBonus = s.optNumber("coop_gun_hit_max_bonus", 0.0, 2.0, 0.30f);
        bw.coopGunMovePenaltyReductionMax = s.optNumber("coop_gun_move_penalty_reduction_max", 0.0, 0.95, 0.45f);
        bw.coopGunFireRateMaxBonus = s.optNumber("coop_gun_fire_rate_max_bonus", 0.0, 3.0, 0.35f);
        bw.coopGunBurstExtraMax = static_cast<int>(s.optNumber("coop_gun_burst_extra_max", 0, 20, 3.0f) + 0.5f);
        bw.coopGunPauseMaxReduction = s.optNumber("coop_gun_pause_max_reduction", 0.0, 0.85, 0.45f);
        bw.coopAbilityDamageMaxBonus = s.optNumber("coop_ability_damage_max_bonus", 0.0, 3.0, 0.65f);
        bw.coopAbilityCooldownMaxReduction = s.optNumber("coop_ability_cooldown_max_reduction", 0.0, 0.85, 0.35f);
        bw.coopGlobalPauseMaxReduction = s.optNumber("coop_global_pause_max_reduction", 0.0, 0.85, 0.50f);
        bw.coopTelegraphMaxReduction = s.optNumber("coop_telegraph_max_reduction", 0.0, 0.70, 0.25f);
        bw.coopRocketSpeedMaxBonus = s.optNumber("coop_rocket_speed_max_bonus", 0.0, 3.0, 0.45f);
        bw.coopMoveSpeedMaxBonus = s.optNumber("coop_move_speed_max_bonus", 0.0, 2.0, 0.22f);
        bw.coopTurnSpeedMaxBonus = s.optNumber("coop_turn_speed_max_bonus", 0.0, 3.0, 0.65f);
        bw.coopBodyguardPhase1Delay = s.optNumber("coop_bodyguard_phase1_delay", 0.0, 30.0, 4.5f);
        bw.coopBodyguardCapSmall = static_cast<int>(s.optNumber("coop_bodyguard_cap_small", 0, 10, 1.0f) + 0.5f);
        bw.coopBodyguardCapMedium = static_cast<int>(s.optNumber("coop_bodyguard_cap_medium", 0, 10, 2.0f) + 0.5f);
        bw.coopBodyguardCapLarge = static_cast<int>(s.optNumber("coop_bodyguard_cap_large", 0, 10, 3.0f) + 0.5f);
        s.checkUnknown();
    }
}

void readPerks(const toml::table& file, std::vector<PerkValues>& list, std::vector<std::string>& errors) {
    const std::string f = FILES[5];
    struct Entry {
        std::uint32_t line = 0;
        std::string name;
    };
    std::vector<Entry> names;
    for (const auto& [key, val] : file) {
        if (!val.is_table()) {
            errors.push_back(f + ": \"" + std::string(key.str()) + "\" is outside a section.");
            continue;
        }
        names.push_back({static_cast<std::uint32_t>(val.source().begin.line), std::string(key.str())});
    }
    std::sort(names.begin(), names.end(), [](const Entry& a, const Entry& b) { return a.line < b.line; });
    for (const Entry& e : names) {
        Section s(file, f, e.name, errors);
        PerkValues p;
        p.id = e.name;
        p.name = s.text("name");
        p.description = s.text("description");
        p.unlockLevel = s.integer("min_player_level", 1, 1000);
        p.slot = static_cast<int>(s.optNumber("slot", 0, PERK_SLOTS) + 0.5f);
        p.reloadTime = s.optNumber("reload_time", -0.95, 5);
        p.sprintToFire = s.optNumber("sprint_to_fire", -0.95, 5);
        p.plateInsert = s.optNumber("plate_insert", -0.95, 5);
        p.stepHearRange = s.optNumber("footstep_hearing_range", -1, 5);
        p.regenDelay = s.optNumber("regen_delay", -1, 5);
        p.lootChance = s.optNumber("loot_chance", -1, 20);
        p.reviveDuration = s.optNumber("pickup_duration", -0.95, 5);
        p.fragGrenades = static_cast<int>(s.optNumber("frag_grenades", 0, 20) + 0.5f);
        p.tacticalGrenades = static_cast<int>(s.optNumber("tactical_grenades", 0, 20) + 0.5f);
        p.vestPlates = static_cast<int>(s.optNumber("vest_plates", 0, 10) + 0.5f);
        p.reserveMags = static_cast<int>(s.optNumber("reserve_magazines", 0, 100) + 0.5f);
        p.reserveShotgunShells = static_cast<int>(s.optNumber("reserve_shells", 0, 1000) + 0.5f);
        p.thirdWeaponSlot = s.optBool("third_weapon_slot");
        p.sprintSpeed = s.optNumber("sprint_speed", -0.5, 2.0, 0.0f);
        p.slideSpeed = s.optNumber("slide_speed", -0.5, 2.0, 0.0f);
        p.adsMoveSpeed = s.optNumber("ads_move_speed", -0.5, 2.0, 0.0f);
        p.swapTime = s.optNumber("swap_time", -0.90, 2.0, 0.0f);
        p.throwTime = s.optNumber("throw_time", -0.90, 2.0, 0.0f);
        p.repairCost = s.optNumber("repair_cost", -0.90, 2.0, 0.0f);
        p.structureHp = s.optNumber("structure_hp", -0.5, 3.0, 0.0f);
        p.cashBonus = s.optNumber("cash_bonus", -0.5, 5.0, 0.0f);
        p.killstreakDiscount = optInteger(s, "killstreak_discount", 0, 10, 0);
        p.shopStreakDiscount = s.optNumber("shop_streak_discount", -0.80, 1.0, 0.0f);
        p.k9Hp = s.optNumber("k9_hp", -0.5, 5.0, 0.0f);
        p.k9Damage = s.optNumber("k9_damage", -0.5, 5.0, 0.0f);
        p.k9Speed = s.optNumber("k9_speed", -0.5, 2.0, 0.0f);
        p.explosiveDamage = s.optNumber("explosive_damage", -0.5, 5.0, 0.0f);
        p.killHeal = s.optNumber("kill_heal", 0.0, 200.0, 0.0f);
        p.headshotKillHeal = s.optNumber("headshot_kill_heal", 0.0, 200.0, 0.0f);
        p.explosiveResist = s.optNumber("explosive_resist", -0.90, 1.0, 0.0f);
        p.reserveSpecialWeapon.fill(-1);
        const toml::table* perkTab = file[e.name].as_table();
        if (perkTab && perkTab->contains("reserve_special")) {
            s.mark("reserve_special");
            const toml::node* node = (*perkTab)["reserve_special"].node();
            if (const toml::table* sub = node ? node->as_table() : nullptr) {
                std::string allowed;
                for (int wi = 0; wi < WEAPON_COUNT; ++wi) {
                    const WeaponClass wk = static_cast<WeaponClass>(wi);
                    if (isSpecialWeapon(wk)) {
                        if (!allowed.empty()) allowed += ", ";
                        allowed += weaponId(wk);
                    }
                }
                allowed += ", standard";
                for (const auto& [k, v] : *sub) {
                    const std::string keyStr(k.str());
                    const std::optional<std::int64_t> val = v.value<std::int64_t>();
                    if (!val || *val < 0 || *val > 200) {
                        errors.push_back(f + ", [" + e.name + ".reserve_special]: Value \"" + keyStr +
                                         "\" must be an integer between 0 and 200.");
                        continue;
                    }
                    if (keyStr == "standard") {
                        p.reserveSpecial = static_cast<int>(*val);
                        continue;
                    }
                    const std::optional<WeaponClass> weapon = weaponFromId(keyStr);
                    if (!weapon || !isSpecialWeapon(*weapon)) {
                        errors.push_back(f + ", [" + e.name + ".reserve_special]: Unknown special weapon \"" +
                                         keyStr + "\" (allowed: " + allowed + ").");
                        continue;
                    }
                    p.reserveSpecialWeapon[static_cast<std::size_t>(*weapon)] = static_cast<int>(*val);
                }
            } else {
                p.reserveSpecial = static_cast<int>(s.number("reserve_special", 0, 200) + 0.5f);
            }
        }
        s.checkUnknown();
        list.push_back(p);
    }
}

void readPvp(const toml::table& file, PvpValues& p, std::vector<std::string>& errors) {
    const std::string f = FILES[7];
    checkSections(file, f, {"general", "duel_1v1", "damage", "xp"}, errors);
    if (file.contains("general")) {
        Section s(file, f, "general", errors);
        p.maxHealth = s.number("max_health", 10, 500);
        p.autoHeal = s.optBool("auto_heal", false);
        p.armorEnabled = s.optBool("armor_enabled", false);
        p.killstreaksEnabled = s.optBool("killstreaks_enabled", false);
        p.fieldEnabled = s.optBool("field_enabled", false);
        p.lethalCount = s.integer("lethal_count", 0, 5);
        p.tacticalCount = s.integer("tactical_count", 0, 5);
        p.stimHeal = s.number("stim_heal", 0, 200);
        p.compassShotDuration = s.number("compass_shot_duration", 0, 10);
        p.nametagMaxDistance = s.number("nametag_max_distance", 5, 200);
        s.checkUnknown();
    }
    if (file.contains("duel_1v1")) {
        Section s(file, f, "duel_1v1", errors);
        p.roundsToWin = s.integer("rounds_to_win", 1, 25);
        p.freezeTime = s.number("freeze_time", 0.5, 15);
        p.roundTime = s.number("round_time", 10, 300);
        p.overtimeTime = s.number("overtime_time", 5, 120);
        p.captureTime = s.number("capture_time", 0.5, 30);
        p.roundEndTime = s.number("round_end_time", 0.5, 15);
        p.matchEndTime = s.number("match_end_time", 1.0, 30);
        p.mirrorSwapRounds = s.integer("mirror_swap_rounds", 1, 10);
        s.checkUnknown();
    }
    if (file.contains("damage")) {
        Section s(file, f, "damage", errors);
        p.globalFactor = s.number("global_factor", 0.1, 5.0);
        p.headFactorCap = s.number("head_factor_cap", 1.0, 5.0);
        p.limbFactor = s.number("limb_factor", 0.1, 2.0);
        p.sniperBodyDamage = s.number("sniper_body_damage", 10, 500);
        p.sniperLimbDamage = s.number("sniper_limb_damage", 10, 500);
        p.crossbowBodyDamage = s.number("crossbow_body_damage", 10, 500);
        p.crossbowLimbDamage = s.number("crossbow_limb_damage", 10, 500);
        p.shotgunPelletFactor = s.number("shotgun_pellet_factor", 0.1, 3.0);
        p.akimboDamageFactor = s.optNumber("akimbo_damage_factor", 0.1, 2.0, 0.75f);
        p.fragDamage = s.number("frag_damage", 10, 500);
        p.c4Damage = s.number("c4_damage", 10, 500);
        p.molotovDpsFactor = s.number("molotov_dps_factor", 0.1, 5.0);
        p.knifeFrontDamage = s.number("knife_front_damage", 10, 500);
        p.knifeBackstabDamage = s.number("knife_backstab_damage", 10, 500);
        p.knifeHeavyDamage = s.number("knife_heavy_damage", 10, 500);
        s.checkUnknown();
    }
    if (file.contains("xp")) {
        Section s(file, f, "xp", errors);
        p.killXp = s.integer("kill_xp", 0, 50000);
        p.headshotBonusXp = s.integer("headshot_bonus_xp", 0, 50000);
        p.roundWinXp = s.integer("round_win_xp", 0, 50000);
        p.matchWinXp = s.integer("match_win_xp", 0, 100000);
        s.checkUnknown();
    }
}

void readOverdrive(const toml::table& file, OverdriveValues& o, std::vector<std::string>& errors) {
    const std::string f = FILES[8];
    checkSections(file, f, {"general", "mutators", "events", "upgrades", "mystery_crate", "duels"}, errors);
    if (file.contains("general")) {
        Section s(file, f, "general", errors);
        o.fromWave = s.integer("from_wave", 1, 100);
        o.voteEveryWaves = s.integer("vote_every_waves", 1, 50);
        o.voteDuration = s.number("vote_duration", 2.0, 120.0);
        o.evacDuration = s.number("evac_duration", 5.0, 300.0);
        o.evacZoneRadius = s.number("evac_zone_radius", 2.0, 25.5);
        o.doubleMutatorFromWave = s.integer("double_mutator_from_wave", 1, 200);
        o.evacXpBase = s.integer("evac_xp_base", 0, 100000);
        o.evacXpStep = s.integer("evac_xp_step", 0, 100000);
        o.upgradeEveryWaves = s.integer("upgrade_every_waves", 1, 20);
        o.upgradePickDuration = s.number("upgrade_pick_duration", 3.0, 60.0);
        o.crateEveryMin = s.integer("crate_every_min", 1, 20);
        o.crateEveryMax = s.integer("crate_every_max", 1, 20);
        o.crateRouletteDuration = s.number("crate_roulette_duration", 0.5, 10.0);
        o.duelDuration = s.number("duel_duration", 5.0, 120.0);
        s.checkUnknown();
        if (errors.empty() && o.crateEveryMin > o.crateEveryMax) {
            errors.push_back(f + ", [general]: crate_every_min must not exceed crate_every_max.");
        }
    }
    if (file.contains("mutators")) {
        Section s(file, f, "mutators", errors);
        o.toxicFogHeight = s.number("toxic_fog_height", -5.0, 20.0);
        o.toxicFogGrace = s.number("toxic_fog_grace", 0.0, 30.0);
        o.toxicFogDps = s.number("toxic_fog_dps", 1.0, 500.0);
        o.rouletteInterval = s.number("roulette_interval", 3.0, 120.0);
        o.rouletteKills = s.integer("roulette_kills", 1, 50);
        o.chainRadius = s.number("chain_radius", 1.0, 25.0);
        o.chainDamage = s.number("chain_damage", 1.0, 2000.0);
        o.oneshotPlayerHits = s.integer("oneshot_player_hits", 1, 10);
        o.bloodlustDrainDps = s.number("bloodlust_drain_dps", 0.5, 200.0);
        o.bloodlustKillHealShare = s.number("bloodlust_kill_heal_share", 0.01, 1.0);
        o.bloodlustSpeedBonus = s.number("bloodlust_speed_bonus", 0.0, 2.0);
        o.bloodlustSpeedDuration = s.number("bloodlust_speed_duration", 0.5, 30.0);
        o.artilleryInterval = s.number("artillery_interval", 1.0, 30.0);
        o.artilleryWarning = s.number("artillery_warning", 0.3, 10.0);
        o.artilleryRadius = s.number("artillery_radius", 1.0, 25.0);
        o.artilleryDamage = s.number("artillery_damage", 1.0, 2000.0);
        s.checkUnknown();
    }
    if (file.contains("events")) {
        Section s(file, f, "events", errors);
        o.overchargeDuration = s.number("overcharge_duration", 3.0, 60.0);
        o.overchargeSpawnFactor = s.number("overcharge_spawn_factor", 1.0, 5.0);
        o.turboDuration = s.number("turbo_duration", 3.0, 60.0);
        o.turboSpeedFactor = s.number("turbo_speed_factor", 1.0, 3.0);
        o.miniDuration = s.number("mini_duration", 3.0, 60.0);
        o.miniCount = s.integer("mini_count", 1, 56);
        o.miniScale = s.number("mini_scale", 0.25, 1.0);
        o.miniSpeedFactor = s.number("mini_speed_factor", 1.0, 3.0);
        s.checkUnknown();
    }
    if (file.contains("upgrades")) {
        Section s(file, f, "upgrades", errors);
        o.multishotSpreadDeg = s.number("multishot_spread_deg", 0.0, 15.0);
        o.chainLightningRadius = s.number("chain_lightning_radius", 1.0, 30.0);
        o.chainLightningDmgT1 = s.number("chain_lightning_dmg_t1", 1.0, 2000.0);
        o.chainLightningDmgT2 = s.number("chain_lightning_dmg_t2", 1.0, 2000.0);
        o.chainLightningDmgT3 = s.number("chain_lightning_dmg_t3", 1.0, 2000.0);
        o.endlessRushWindow = s.number("endless_rush_window", 0.5, 20.0);
        o.endlessRushRofT1 = s.number("endless_rush_rof_t1", 0.01, 1.0);
        o.endlessRushRofT2 = s.number("endless_rush_rof_t2", 0.01, 1.0);
        o.endlessRushRofT3 = s.number("endless_rush_rof_t3", 0.01, 1.0);
        o.fireTrailDpsT1 = s.number("fire_trail_dps_t1", 1.0, 1000.0);
        o.fireTrailDpsT2 = s.number("fire_trail_dps_t2", 1.0, 1000.0);
        o.fireTrailDpsT3 = s.number("fire_trail_dps_t3", 1.0, 1000.0);
        o.fireTrailDurationT1 = s.number("fire_trail_duration_t1", 0.5, 20.0);
        o.fireTrailDurationT2 = s.number("fire_trail_duration_t2", 0.5, 20.0);
        o.fireTrailDurationT3 = s.number("fire_trail_duration_t3", 0.5, 20.0);
        o.emergencyNukeCooldown = s.number("emergency_nuke_cooldown", 0.5, 60.0);
        o.emergencyNukeRadiusT1 = s.number("emergency_nuke_radius_t1", 1.0, 30.0);
        o.emergencyNukeRadiusT2 = s.number("emergency_nuke_radius_t2", 1.0, 30.0);
        o.emergencyNukeRadiusT3 = s.number("emergency_nuke_radius_t3", 1.0, 30.0);
        o.emergencyNukeDmgT1 = s.number("emergency_nuke_dmg_t1", 1.0, 5000.0);
        o.emergencyNukeDmgT2 = s.number("emergency_nuke_dmg_t2", 1.0, 5000.0);
        o.emergencyNukeDmgT3 = s.number("emergency_nuke_dmg_t3", 1.0, 5000.0);
        o.kamikazeDmgT1 = s.number("kamikaze_dmg_t1", 1.0, 5000.0);
        o.kamikazeDmgT2 = s.number("kamikaze_dmg_t2", 1.0, 5000.0);
        o.kamikazeDmgT3 = s.number("kamikaze_dmg_t3", 1.0, 5000.0);
        o.vampireArmorT1 = s.number("vampire_armor_t1", 0.01, 1.0);
        o.vampireArmorT2 = s.number("vampire_armor_t2", 0.01, 1.0);
        o.vampireArmorT3 = s.number("vampire_armor_t3", 0.01, 1.0);
        o.clusterCountT1 = s.integer("cluster_count_t1", 1, 10);
        o.clusterCountT2 = s.integer("cluster_count_t2", 1, 10);
        o.clusterCountT3 = s.integer("cluster_count_t3", 1, 10);
        o.focusFireMultT1 = s.number("focus_fire_mult_t1", 1.0, 10.0);
        o.focusFireMultT2 = s.number("focus_fire_mult_t2", 1.0, 10.0);
        o.focusFireMultT3 = s.number("focus_fire_mult_t3", 1.0, 10.0);
        o.focusFireBlastDmg = s.number("focus_fire_blast_dmg", 1.0, 5000.0);
        o.medicNovaRadiusT1 = s.number("medic_nova_radius_t1", 1.0, 30.0);
        o.medicNovaRadiusT2 = s.number("medic_nova_radius_t2", 1.0, 30.0);
        o.medicNovaRadiusT3 = s.number("medic_nova_radius_t3", 1.0, 30.0);
        o.medicNovaDmgT1 = s.number("medic_nova_dmg_t1", 1.0, 5000.0);
        o.medicNovaDmgT2 = s.number("medic_nova_dmg_t2", 1.0, 5000.0);
        o.medicNovaDmgT3 = s.number("medic_nova_dmg_t3", 1.0, 5000.0);
        o.sacrificeRofT1 = s.number("sacrifice_rof_t1", 0.05, 3.0);
        o.sacrificeRofT2 = s.number("sacrifice_rof_t2", 0.05, 3.0);
        o.sacrificeRofT3 = s.number("sacrifice_rof_t3", 0.05, 3.0);
        s.checkUnknown();
    }
    if (file.contains("mystery_crate")) {
        Section s(file, f, "mystery_crate", errors);
        o.jackpotChance = s.number("jackpot_chance", 0.0, 1.0);
        o.godModeDuration = s.number("god_mode_duration", 2.0, 60.0);
        o.godModeSpeedFactor = s.number("god_mode_speed_factor", 1.0, 4.0);
        o.aggroDuration = s.number("aggro_duration", 2.0, 60.0);
        o.selfishFlashDuration = s.number("selfish_flash_duration", 0.1, 5.0);
        o.selfishHudDisruptDuration = s.number("selfish_hud_disrupt_duration", 2.0, 60.0);
        o.peaShooterDuration = s.number("pea_shooter_duration", 2.0, 60.0);
        o.clownBomberCount = s.integer("clown_bomber_count", 1, 20);
        o.clownMiniRusherCount = s.integer("clown_mini_rusher_count", 1, 30);
        s.checkUnknown();
    }
    if (file.contains("duels")) {
        Section s(file, f, "duels", errors);
        o.soloTargetMelee = s.integer("solo_target_melee", 1, 50);
        o.soloTargetHeadshot = s.integer("solo_target_headshot", 1, 50);
        o.soloTargetExplosive = s.integer("solo_target_explosive", 1, 50);
        o.soloTargetParkour = s.integer("solo_target_parkour", 1, 50);
        o.soloTargetUntouchable = s.integer("solo_target_untouchable", 1, 50);
        o.crownDamageBonus = s.number("crown_damage_bonus", 0.0, 2.0);
        o.crownRofBonus = s.number("crown_rof_bonus", 0.0, 2.0);
        o.vexModeDuration = s.number("vex_mode_duration", 5.0, 120.0);
        o.vexModeArmor = s.number("vex_mode_armor", 0.0, 5000.0);
        o.nukeWaveClearShare = s.number("nuke_wave_clear_share", 0.1, 1.0);
        o.nukeVexHpShare = s.number("nuke_vex_hp_share", 0.05, 1.0);
        s.checkUnknown();
    }
    o.loaded = true;
}

void readFortress(const toml::table& file, FortressValues& fv, std::vector<std::string>& errors) {
    const std::string f = FILES[9];
    checkSections(file, f, {"economy", "shop", "sectors", "horde", "structures"}, errors);
    if (file.contains("economy")) {
        Section s(file, f, "economy", errors);
        fv.startCash = s.integer("start_cash", 0, 100000);
        fv.killSoldier = s.integer("kill_soldier", 0, 50000);
        fv.killRusher = s.integer("kill_rusher", 0, 50000);
        fv.killArmored = s.integer("kill_armored", 0, 50000);
        fv.killSpecialist = s.integer("kill_specialist", 0, 50000);
        fv.killK9 = s.integer("kill_k9", 0, 50000);
        fv.killMiniboss = s.integer("kill_miniboss", 0, 100000);
        fv.killVex = s.integer("kill_vex", 0, 200000);
        fv.headshotBonus = s.integer("headshot_bonus", 0, 10000);
        fv.waveClearBase = s.integer("wave_clear_base", 0, 100000);
        fv.waveClearPerWave = s.integer("wave_clear_per_wave", 0, 50000);
        fv.hvtBonus = s.integer("hvt_bonus", 0, 100000);
        fv.turretKillCashScale = s.optNumber("turret_kill_cash_scale", 0.0, 2.0, 0.50f);
        fv.bleedoutPenaltyRatio = s.number("bleedout_penalty_ratio", 0.0, 1.0);
        fv.tacticalBreakWave = s.integer("tactical_break_wave", 1, 100);
        fv.tacticalBreakSec = s.number("tactical_break_sec", 5.0, 120.0);
        fv.readyCountdownSec = s.number("ready_countdown_sec", 1.0, 15.0);
        fv.sellRefundRatio = s.number("sell_refund_ratio", 0.0, 1.0);
        fv.repairCostRatio = s.number("repair_cost_ratio", 0.0, 2.0);
        fv.rebuildCooldownSec = s.number("rebuild_cooldown_sec", 0.5, 30.0);
        fv.loadoutDropDuration = s.number("loadout_drop_duration", 10.0, 600.0);
        fv.victoryWave = optInteger(s, "victory_wave", 1, 1000, 20);
        fv.victoryBonusXp = optInteger(s, "victory_bonus_xp", 0, 100000, 2500);
        s.checkUnknown();
    }
    if (file.contains("shop")) {
        Section s(file, f, "shop", errors);
        fv.loadoutDropCost = s.integer("loadout_drop_cost", 0, 100000);
        fv.overclockCost[0] = s.integer("overclock_lv1_cost", 0, 100000);
        fv.overclockCost[1] = s.integer("overclock_lv2_cost", 0, 100000);
        fv.overclockCost[2] = s.integer("overclock_lv3_cost", 0, 100000);
        fv.overclockDmg[0] = s.number("overclock_lv1_dmg", 1.0, 5.0);
        fv.overclockDmg[1] = s.number("overclock_lv2_dmg", 1.0, 5.0);
        fv.overclockDmg[2] = s.number("overclock_lv3_dmg", 1.0, 5.0);
        fv.overclockMag[0] = s.number("overclock_lv1_mag", 1.0, 4.0);
        fv.overclockMag[1] = s.number("overclock_lv2_mag", 1.0, 4.0);
        fv.overclockMag[2] = s.number("overclock_lv3_mag", 1.0, 4.0);
        fv.overclockReload[0] = s.number("overclock_lv1_reload", 0.2, 1.0);
        fv.overclockReload[1] = s.number("overclock_lv2_reload", 0.2, 1.0);
        fv.overclockReload[2] = s.number("overclock_lv3_reload", 0.2, 1.0);
        fv.k9Cost[0] = s.integer("k9_lv1_cost", 0, 100000);
        fv.k9Cost[1] = s.integer("k9_lv2_cost", 0, 100000);
        fv.k9Cost[2] = s.integer("k9_lv3_cost", 0, 100000);
        fv.k9Cost[3] = s.integer("k9_lv4_cost", 0, 100000);
        fv.k9Count[0] = s.integer("k9_lv1_count", 1, 6);
        fv.k9Count[1] = s.integer("k9_lv2_count", 1, 6);
        fv.k9Count[2] = s.integer("k9_lv3_count", 1, 6);
        fv.k9Count[3] = s.integer("k9_lv4_count", 1, 6);
        fv.k9Hp[0] = s.number("k9_lv1_hp", 10.0, 10000.0);
        fv.k9Hp[1] = s.number("k9_lv2_hp", 10.0, 10000.0);
        fv.k9Hp[2] = s.number("k9_lv3_hp", 10.0, 10000.0);
        fv.k9Hp[3] = s.number("k9_lv4_hp", 10.0, 10000.0);
        fv.k9Dmg[0] = s.number("k9_lv1_dmg", 1.0, 10000.0);
        fv.k9Dmg[1] = s.number("k9_lv2_dmg", 1.0, 10000.0);
        fv.k9Dmg[2] = s.number("k9_lv3_dmg", 1.0, 10000.0);
        fv.k9Dmg[3] = s.number("k9_lv4_dmg", 1.0, 10000.0);
        fv.ksUavCost = s.integer("ks_uav_cost", 0, 100000);
        fv.ksMortarCost = s.integer("ks_mortar_cost", 0, 100000);
        fv.ksA10Cost = s.integer("ks_a10_cost", 0, 100000);
        fv.ksNapalmCost = s.integer("ks_napalm_cost", 0, 100000);
        fv.ksJuggernautCost = s.integer("ks_juggernaut_cost", 0, 100000);
        fv.emergencyRepairCost = s.integer("emergency_repair_cost", 0, 100000);
        fv.overchargeNextWaveCost = s.integer("overcharge_next_wave_cost", 0, 100000);
        fv.overchargeDamageFactor = s.number("overcharge_damage_factor", 1.0, 3.0);
        fv.overchargeFireRateFactor = s.number("overcharge_fire_rate_factor", 1.0, 3.0);
        s.checkUnknown();
    }
    if (file.contains("sectors")) {
        Section s(file, f, "sectors", errors);
        if (const toml::table* secTbl = file["sectors"].as_table(); secTbl && secTbl->contains("unlock_waves")) {
            s.mark("unlock_waves");
            const toml::array* arr = (*secTbl)["unlock_waves"].as_array();
            if (!arr || arr->size() != FORTRESS_SECTOR_COUNT) {
                errors.push_back(f + ", [sectors]: \"unlock_waves\" must have 4 integer entries (e.g. [3, 8, 13, 18]).");
            } else {
                for (int i = 0; i < FORTRESS_SECTOR_COUNT; ++i) {
                    const std::optional<std::int64_t> wv = (*arr)[static_cast<std::size_t>(i)].value<std::int64_t>();
                    if (!wv || *wv < 1 || *wv > 1000) {
                        errors.push_back(f + ", [sectors]: \"unlock_waves\" entries must be integers in 1..1000.");
                    } else {
                        fv.sectorUnlockWaves[static_cast<std::size_t>(i)] = static_cast<int>(*wv);
                    }
                }
            }
        }
        fv.mainBaseHpMax = s.optNumber("main_base_hp_max", 100.0, 65000.0, 6000.0f);
        fv.baseHpMax = s.optNumber("base_hp_max", 100.0, 65000.0, 4000.0f);
        fv.baseWaveRegenFraction = s.optNumber("base_wave_regen_fraction", 0.0, 1.0, 0.12f);
        fv.baseFlawlessBonus = optInteger(s, "base_flawless_bonus", 0, 50000, 150);
        fv.sectorCosts[0] = optInteger(s, "cost_north", 0, 65000, 1200);
        fv.sectorCosts[1] = optInteger(s, "cost_west", 0, 65000, 2000);
        fv.sectorCosts[2] = optInteger(s, "cost_east", 0, 65000, 2500);
        fv.sectorCosts[3] = optInteger(s, "cost_south", 0, 65000, 3500);
        fv.sectorContributeStep = optInteger(s, "contribute_step", 1, 65000, 400);
        s.checkUnknown();
    }
    if (file.contains("horde")) {
        Section s(file, f, "horde", errors);
        fv.hordeStartEnemies = optInteger(s, "enemies_start", 1, 500, 18);
        fv.hordeEnemiesPerWave = optInteger(s, "enemies_per_wave", 0, 100, 6);
        fv.hordeCoopScalePerPlayer = s.optNumber("coop_enemy_scale_per_player", 0.0, 2.0, 0.35f);
        fv.hordeSpawnIntervalScale = s.optNumber("spawn_interval_scale", 0.2, 2.0, 0.70f);
        fv.hordeEnemyHpScale = s.optNumber("enemy_hp_scale", 0.1, 2.0, 0.65f);
        fv.hordeBossHpScale = s.optNumber("boss_hp_scale", 0.1, 2.0, 0.85f);
        fv.hordeEnemyBaseDmgScale = s.optNumber("enemy_base_dmg_scale", 0.1, 2.0, 0.65f);
        s.checkUnknown();
    }
    if (const toml::table* structs = file["structures"].as_table()) {
        for (const auto& [key, val] : *structs) {
            const std::string id(key.str());
            int foundIdx = -1;
            for (int k = 1; k <= STRUCTURE_KIND_COUNT; ++k) {
                if (id == structureId(static_cast<StructureKind>(k))) {
                    foundIdx = k - 1;
                    break;
                }
            }
            if (foundIdx < 0 || !val.is_table()) {
                errors.push_back(f + ": Unknown structure section [structures." + id + "].");
                continue;
            }
            Section s(*structs, f, id, errors);
            StructureValues& sv = fv.structures[static_cast<std::size_t>(foundIdx)];
            sv.costT1 = s.integer("cost_t1", 0, 100000);
            sv.costT2 = s.integer("cost_t2", 0, 100000);
            sv.costT3 = s.integer("cost_t3", 0, 100000);
            sv.costLv4 = optInteger(s, "cost_lv4", 0, 100000, sv.costT3 + std::max(100, sv.costT3 - sv.costT2));
            sv.costLv5 = optInteger(s, "cost_lv5", 0, 100000,
                                    static_cast<int>(std::lround(static_cast<double>(sv.costLv4) * 1.5)));
            sv.costLv6 = optInteger(s, "cost_lv6", 0, 100000,
                                    static_cast<int>(std::lround(static_cast<double>(sv.costLv5) * 1.45)));
            sv.hpT1 = s.number("hp_t1", 10.0, 65000.0);
            sv.hpT2 = s.number("hp_t2", 10.0, 65000.0);
            sv.hpT3 = s.number("hp_t3", 10.0, 65000.0);
            sv.damageT1 = s.number("damage_t1", 0.0, 50000.0);
            sv.damageT2 = s.number("damage_t2", 0.0, 50000.0);
            sv.damageT3 = s.number("damage_t3", 0.0, 50000.0);
            sv.fireRateT1 = s.number("fire_rate_t1", 0.0, 120.0);
            sv.fireRateT2 = s.number("fire_rate_t2", 0.0, 120.0);
            sv.fireRateT3 = s.number("fire_rate_t3", 0.0, 120.0);
            sv.range = s.number("range", 0.5, 250.0);
            sv.splashRadius = s.number("splash_radius", 0.0, 40.0);
            sv.branchAHpMult = s.number("branch_a_hp_mult", 0.2, 5.0);
            sv.branchADmgMult = s.number("branch_a_dmg_mult", 0.2, 5.0);
            sv.branchARofMult = s.number("branch_a_rof_mult", 0.2, 10.0);
            sv.branchASpecial = s.number("branch_a_special", 0.0, 1000.0);
            sv.branchBHpMult = s.number("branch_b_hp_mult", 0.2, 5.0);
            sv.branchBDmgMult = s.number("branch_b_dmg_mult", 0.2, 5.0);
            sv.branchBRofMult = s.number("branch_b_rof_mult", 0.2, 10.0);
            sv.branchBSpecial = s.number("branch_b_special", 0.0, 1000.0);
            s.checkUnknown();
        }
    }
    fv.loaded = true;
}

std::uint64_t computeChecksum(const std::string texts[FILE_COUNT]) {
    std::uint64_t h = 0xCBF29CE484222325ull;
    for (int i = 0; i < FILES_IN_CHECKSUM; ++i) {
        if (i == 5 && texts[i].empty()) continue; // without perks.toml
        for (char c : texts[i]) {
            if (c == '\r') continue; // normalize Windows and Linux line endings
            h ^= static_cast<unsigned char>(c);
            h *= 0x100000001B3ull;
        }
        h ^= 0xFFu;
        h *= 0x100000001B3ull;
    }
    return h;
}

std::string joinErrors(const std::vector<std::string>& errors) {
    std::string text;
    for (std::size_t i = 0; i < errors.size() && i < 6; ++i) {
        if (i > 0) text += "\n";
        text += errors[i];
    }
    if (errors.size() > 6) text += "\n... and " + std::to_string(errors.size() - 6) + " more";
    return text;
}

long long modTimestamp(const std::string& file) {
    std::error_code ec;
    const auto time = std::filesystem::last_write_time(file, ec);
    if (ec) return 0;
    return static_cast<long long>(time.time_since_epoch().count());
}

} // namespace

std::optional<Values> loadValuesFromText(const std::string& playerToml, const std::string& weaponsToml,
                                         const std::string& enemiesToml, const std::string& attachmentsToml,
                                         std::string* error, const std::string* wavesToml, const std::string* perksToml,
                                         const std::string* progressToml, const std::string* pvpToml,
                                         const std::string* overdriveToml, const std::string* fortressToml) {
    const std::string texts[FILE_COUNT] = {playerToml,
                                           weaponsToml,
                                           enemiesToml,
                                           attachmentsToml,
                                           wavesToml ? *wavesToml : std::string(),
                                           perksToml ? *perksToml : std::string(),
                                           progressToml ? *progressToml : std::string(),
                                           pvpToml ? *pvpToml : std::string(),
                                           overdriveToml ? *overdriveToml : std::string(),
                                           fortressToml ? *fortressToml : std::string()};
    Values values;
    std::vector<std::string> messages;
    for (int i = 0; i < FILE_COUNT; ++i) {
        if (i == 4 && !wavesToml) continue;
        if (i == 5 && !perksToml) continue;
        if (i == 6 && !progressToml) continue;
        if (i == 7 && !pvpToml) continue;
        if (i == 8 && !overdriveToml) continue;
        if (i == 9 && !fortressToml) continue;
        try {
            const toml::table file = toml::parse(texts[i]);
            if (i == 0) {
                readPlayer(file, values.player, messages);
                readEquipment(file, values, messages);
            }
            if (i == 1) readWeapons(file, values, messages);
            if (i == 2) values_internal::readEnemies(file, values, messages);
            if (i == 3) readAttachments(file, values.attachments, messages);
            if (i == 4) readWaves(file, values, messages);
            if (i == 5) readPerks(file, values.perks, messages);
            if (i == 6) values_internal::readProgress(file, values, messages);
            if (i == 7) readPvp(file, values.pvp, messages);
            if (i == 8) readOverdrive(file, values.overdrive, messages);
            if (i == 9) readFortress(file, values.fortress, messages);
        } catch (const toml::parse_error& e) {
            std::ostringstream text;
            text << FILES[i] << ", line " << e.source().begin.line << ": File is unreadable ("
                 << e.description() << ").";
            messages.push_back(text.str());
        }
    }
    if (!messages.empty()) {
        if (error) *error = joinErrors(messages);
        return std::nullopt;
    }
    values.checksum = computeChecksum(texts);
    return values;
}

std::optional<Values> loadValues(const std::string& dir, std::string* error) {
    std::string texts[FILE_COUNT];
    bool present[FILE_COUNT] = {};
    for (int i = 0; i < FILE_COUNT; ++i) {
        const std::string path = dir + "/" + FILES[i];
        std::ifstream in(path, std::ios::binary);
        if (!in) {
            if (i >= 5) continue; // perks, progress, pvp, overdrive, and fortress TOML files are optional
            if (error) *error = "Config file not found: " + path;
            return std::nullopt;
        }
        present[i] = true;
        std::ostringstream content;
        content << in.rdbuf();
        texts[i] = content.str();
    }
    return loadValuesFromText(texts[0], texts[1], texts[2], texts[3], error, &texts[4], present[5] ? &texts[5] : nullptr,
                              present[6] ? &texts[6] : nullptr, present[7] ? &texts[7] : nullptr,
                              present[8] ? &texts[8] : nullptr, present[9] ? &texts[9] : nullptr);
}

ValuesWatcher::ValuesWatcher(std::string dir) : dir_(std::move(dir)) {
    for (int i = 0; i < FILE_COUNT; ++i) timestamps_[i] = modTimestamp(dir_ + "/" + FILES[i]);
}

bool ValuesWatcher::changed() {
    bool diff = false;
    for (int i = 0; i < FILE_COUNT; ++i) {
        const long long ts = modTimestamp(dir_ + "/" + FILES[i]);
        if (ts != timestamps_[i]) {
            timestamps_[i] = ts;
            diff = true;
        }
    }
    return diff;
}

} // namespace milly
