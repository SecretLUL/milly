// Reads all enemy and AI values from config/enemies.toml (one helper per enemy type).
#include "core/values_internal.h"

#include <algorithm>

namespace milly::values_internal {

namespace {

void readRusher(const toml::table& file, const std::string& f, RusherValues& r, std::vector<std::string>& errors) {
    Section s(file, f, "rusher", errors);
    r.health = s.number("health", 1, 100000);
    r.walkSpeed = s.number("walk_speed", 0, 20);
    r.runSpeed = s.number("run_speed", 0, 20);
    r.damage = s.number("damage", 0, 100000);
    r.pellets = s.integer("pellets", 1, 64);
    r.fireInterval = s.number("shot_interval", 0.05, 30);
    r.range = s.number("range", 1, 200);
    r.hitClose = s.number("hit_near", 0, 1);
    r.hitDistant = s.number("hit_far", 0, 1);
    r.xpKill = s.integer("xp_kill", 0, 1000000);
    s.checkUnknown();
}

void readArmored(const toml::table& file, const std::string& f, ArmoredValues& a,
                 std::vector<std::string>& errors) {
    Section s(file, f, "heavy", errors);
    a.health = s.number("health", 1, 100000);
    a.helmet = s.number("helmet", 0, 100000);
    a.armorFactor = s.number("armor_factor", 0.01, 1);
    a.walkSpeed = s.number("walk_speed", 0, 20);
    a.damage = s.number("damage", 0, 100000);
    a.fireRate = s.number("fire_rate", 10, 3000);
    a.burstCount = s.integer("burst_count", 1, 200);
    a.burstPause = s.number("burst_pause", 0.05, 60);
    a.hitClose = s.number("hit_near", 0, 1);
    a.hitDistant = s.number("hit_far", 0, 1);
    a.combatDistance = s.number("combat_distance", 2, 200);
    a.xpKill = s.integer("xp_kill", 0, 1000000);
    s.checkUnknown();
}

void readJuggernaut(const toml::table& file, const std::string& f, JuggernautValues& j,
                    std::vector<std::string>& errors) {
    Section s(file, f, "juggernaut", errors);
    j.health = s.number("health", 1, 100000);
    j.helmet = s.number("helmet", 0, 100000);
    j.armorFactor = s.number("armor_factor", 0.01, 1);
    j.limbFactor = s.number("limb_factor", 0.01, 1);
    j.explosionFactor = s.number("explosion_factor", 0.01, 1);
    j.walkSpeed = s.number("walk_speed", 0, 20);
    j.turnSpeed = s.number("turn_speed", 10, 2000);
    j.damage = s.number("damage", 0, 100000);
    j.fireRate = s.number("fire_rate", 10, 3000);
    j.burstCount = s.integer("burst_count", 1, 1000);
    j.spinup = s.optNumber("charge_time", 0, 10, 0.70f);
    j.cooldown = s.number("cool_down", 0.05, 60);
    j.belt = s.integer("belt_ammo", 1, 10000);
    j.reload = s.number("reload_time", 0.05, 60);
    j.hitClose = s.number("hit_near", 0, 1);
    j.hitDistant = s.number("hit_far", 0, 1);
    j.range = s.number("range", 1, 200);
    j.combatDistance = s.number("combat_distance", 2, 200);
    j.stepHearRange = s.number("footstep_hearing_range", 0, 500);
    j.xpKill = s.integer("xp_kill", 0, 1000000);
    s.checkUnknown();
}

void readInfiltrator(const toml::table& file, const std::string& f, InfiltratorValues& in,
                     std::vector<std::string>& errors) {
    Section s(file, f, "infiltrator", errors);
    in.health = s.number("health", 1, 100000);
    in.walkSpeed = s.number("walk_speed", 0, 20);
    in.runSpeed = s.number("run_speed", 0, 20);
    in.damage = s.number("damage", 0, 100000);
    in.fireRate = s.number("fire_rate", 10, 3000);
    in.burstCount = s.integer("burst_count", 1, 200);
    in.burstPause = s.number("burst_pause", 0.05, 60);
    in.range = s.number("range", 4, 200);
    in.hitClose = s.number("hit_near", 0, 1);
    in.hitDistant = s.number("hit_far", 0, 1);
    in.flankDistance = s.number("flank_distance", 0, 100);
    in.flankMaxTime = s.number("flank_max_time", 0, 200);
    in.knifeDamage = s.number("knife_damage", 0, 100000);
    in.knifeBackstabDamage = s.optNumber("knife_back_damage", 0, 100000, 115.0f);
    in.knifeBackstabAngle = s.optNumber("knife_back_angle", 5, 180, 75.0f);
    in.knifeRange = s.number("knife_range", 0.5, 10);
    in.knifeWindup = s.number("knife_windup", 0.05, 5);
    in.knifePause = s.number("knife_cooldown", 0.05, 60);
    in.warnDistance = s.number("warn_distance", 0, 100);
    in.smokeDuration = s.optNumber("smoke_duration", 0, 60, 0.0f);
    in.smokeRadius = s.optNumber("smoke_radius", 0.5, 20, 4.2f);
    in.zigzagWidth = s.optNumber("zig_width", 0, 10, 2.6f);
    in.zigzagInterval = s.optNumber("zig_interval", 0.15, 10, 0.75f);
    in.xpKill = s.integer("xp_kill", 0, 1000000);
    s.checkUnknown();
}

void readGrenadier(const toml::table& file, const std::string& f, GrenadierValues& gr,
                   std::vector<std::string>& errors) {
    Section s(file, f, "grenadier", errors);
    gr.health = s.number("health", 1, 100000);
    gr.walkSpeed = s.number("walk_speed", 0, 20);
    gr.runSpeed = s.number("run_speed", 0, 20);
    gr.damage = s.number("damage", 0, 100000);
    gr.radius = s.number("radius", 0.5, 50);
    gr.speed = s.number("speed", 5, 300);
    gr.gravity = s.number("gravity", 0.5, 100);
    gr.aimTime = s.number("aim_time", 0.05, 30);
    gr.pause = s.number("break_duration", 0.05, 600);
    gr.rangeMin = s.number("range_min", 0, 200);
    gr.rangeMax = s.number("range_max", 1, 300);
    gr.spread = s.number("spread", 0, 20);
    gr.noSightMaxTime = s.number("no_sight_max", 0, 600);
    gr.xpKill = s.integer("xp_kill", 0, 1000000);
    s.checkUnknown();
    if (errors.empty() && gr.rangeMin >= gr.rangeMax) {
        errors.push_back(f + ", [grenadier]: range_min must be smaller than range_max.");
    }
}

void readSniper(const toml::table& file, const std::string& f, SniperValues& sn, std::vector<std::string>& errors) {
    Section s(file, f, "sniper", errors);
    sn.health = s.number("health", 1, 100000);
    sn.walkSpeed = s.number("walk_speed", 0, 20);
    sn.runSpeed = s.number("run_speed", 0, 20);
    sn.sightRange = s.number("sight_range", 5, 1000);
    sn.damage = s.number("damage", 0, 100000);
    sn.aimTime = s.number("ads_time", 0.1, 60);
    sn.cornerHold = s.optNumber("corner_hold", 0, 30, 2.5f);
    sn.boltTime = s.number("bolt_cycle", 0.1, 60);
    sn.hitStill = s.number("hit_still", 0, 1);
    sn.hitMoving = s.number("hit_moving", 0, 1);
    sn.hitSprinting = s.number("hit_sprint", 0, 1);
    sn.fleeDistance = s.number("retreat_distance", 0, 200);
    sn.holdDistance = s.number("hold_distance", 0, 200);
    sn.repositionTime = s.number("reposition_time", 0.5, 600);
    sn.penetrationFactor = s.optNumber("penetration_factor", 0, 1, 0.55f);
    sn.penetrationThickness = s.optNumber("penetration_thickness", 0, 10, 1.65f);
    sn.xpKill = s.integer("xp_kill", 0, 1000000);
    s.checkUnknown();
}

void readBomber(const toml::table& file, const std::string& f, BomberValues& bm, std::vector<std::string>& errors) {
    if (!file.contains("bomber")) return;
    Section s(file, f, "bomber", errors);
    bm.health = s.number("health", 1, 100000);
    bm.walkSpeed = s.number("walk_speed", 0, 20);
    bm.runSpeed = s.number("run_speed", 0, 20);
    bm.damage = s.number("damage", 0, 100000);
    bm.radius = s.number("radius", 0.5, 50);
    bm.deathDamage = s.optNumber("death_damage", 0, 100000, bm.damage);
    bm.deathRadius = s.optNumber("death_radius", 0.5, 50, std::max(bm.radius, 7.5f));
    bm.detonateDistance = s.number("detonate_distance", 0.5, 20);
    bm.detonateTime = s.number("fuse_time", 0.05, 10);
    bm.screamDistance = s.number("scream_range", 1, 200);
    bm.screamPause = s.number("scream_interval", 0.2, 60);
    bm.xpKill = s.integer("xp_kill", 0, 1000000);
    s.checkUnknown();
}

void readShieldbearer(const toml::table& file, const std::string& f, ShieldbearerValues& sb,
                      std::vector<std::string>& errors) {
    if (!file.contains("shieldbearer")) return;
    Section s(file, f, "shieldbearer", errors);
    sb.health = s.number("health", 1, 100000);
    sb.windowHp = s.number("window", 1, 100000);
    sb.walkSpeed = s.number("walk_speed", 0, 20);
    sb.turnSpeed = s.number("turn_speed", 10, 2000);
    sb.shieldApFactor = s.number("shield_ap_factor", 0, 1);
    sb.explosionFactor = s.number("explosion_factor", 0.01, 1);
    sb.staggerExplosion = s.number("stagger_explosion", 0.1, 30);
    sb.staggerFlash = s.number("stagger_flash", 0.1, 30);
    sb.damage = s.number("damage", 0, 100000);
    sb.fireRate = s.number("fire_rate", 10, 3000);
    sb.burstCount = s.integer("burst_count", 1, 200);
    sb.burstPause = s.number("burst_pause", 0.05, 60);
    sb.hitClose = s.number("hit_near", 0, 1);
    sb.hitDistant = s.number("hit_far", 0, 1);
    sb.range = s.number("range", 1, 200);
    sb.combatDistance = s.number("combat_distance", 1, 200);
    sb.xpKill = s.integer("xp_kill", 0, 1000000);
    s.checkUnknown();
}

void readPyro(const toml::table& file, const std::string& f, PyroValues& py, std::vector<std::string>& errors) {
    if (!file.contains("pyro")) return;
    Section s(file, f, "pyro", errors);
    py.health = s.number("health", 1, 100000);
    py.armorFactor = s.optNumber("armor_factor", 0.05, 1, py.armorFactor);
    py.explosionFactor = s.optNumber("explosion_factor", 0.05, 1, py.explosionFactor);
    py.walkSpeed = s.number("walk_speed", 0, 20);
    py.runSpeed = s.number("run_speed", 0, 20);
    py.turnSpeed = s.number("turn_speed", 10, 2000);
    py.flameDamagePerSec = s.number("flame_damage_sec", 0, 10000);
    py.flameRange = s.number("flame_range", 1, 50);
    py.flameAngle = s.number("flame_angle", 2, 90);
    py.flameDuration = s.number("flame_duration", 0.2, 30);
    py.flamePause = s.number("flame_cooldown", 0.1, 30);
    py.flameFieldInterval = s.number("flame_pool_interval", 0.1, 30);
    py.fireFieldRadius = s.number("fire_pool_radius", 0.5, 20);
    py.fireFieldDuration = s.number("fire_pool_duration", 0.5, 60);
    py.fireFieldDamagePerSec = s.number("fire_pool_damage_sec", 0, 1000);
    py.incendiaryDistMin = s.number("incendiary_range_min", 1, 200);
    py.incendiaryDistMax = s.number("incendiary_range_max", 2, 200);
    py.incendiaryPause = s.number("incendiary_cooldown", 0.5, 120);
    py.incendiarySpeed = s.number("incendiary_speed", 5, 100);
    py.tankHp = s.number("tank_hp", 1, 100000);
    py.tankExplosionDamage = s.number("tank_explosion_damage", 0, 100000);
    py.tankSplashDamage = s.number("tank_aoe_damage", 0, 100000);
    py.tankSplashRadius = s.number("tank_aoe_radius", 0.5, 50);
    py.tankStagger = s.number("tank_stagger", 0, 30);
    py.backupDamage = s.number("reserve_damage", 0, 10000);
    py.backupFireRate = s.number("reserve_fire_rate", 10, 3000);
    py.backupBurst = s.integer("reserve_burst", 1, 200);
    py.backupPause = s.number("reserve_pause", 0.05, 60);
    py.backupHitClose = s.number("reserve_hit_near", 0, 1);
    py.backupHitDistant = s.number("reserve_hit_far", 0, 1);
    py.backupRange = s.number("reserve_range", 1, 200);
    py.xpKill = s.integer("xp_kill", 0, 1000000);
    s.checkUnknown();
}

void readPhantom(const toml::table& file, const std::string& f, PhantomValues& ph, std::vector<std::string>& errors) {
    if (!file.contains("phantom")) return;
    Section s(file, f, "phantom", errors);
    ph.health = s.number("health", 1, 100000);
    ph.walkSpeed = s.number("walk_speed", 0, 20);
    ph.runSpeed = s.number("run_speed", 0, 20);
    ph.turnSpeed = s.number("turn_speed", 10, 2000);
    ph.zigzagWidth = s.number("zig_width", 0, 15);
    ph.zigzagInterval = s.number("zig_interval", 0.1, 10);
    ph.shurikenCount = s.integer("shuriken_count", 1, 9);
    ph.shurikenBurstInterval = s.number("shuriken_burst_interval", 0.03, 2.0);
    ph.shurikenSpread = s.number("shuriken_spread", 0.0, 15.0);
    ph.shurikenDamage = s.number("shuriken_damage", 0, 10000);
    ph.shurikenSpeed = s.number("shuriken_speed", 5, 120);
    ph.shurikenGravity = s.number("shuriken_gravity", 0, 40);
    ph.shurikenPause = s.number("shuriken_cooldown", 0.1, 60);
    ph.shurikenRange = s.number("shuriken_range", 2, 200);
    ph.teleportCooldown = s.number("teleport_cooldown", 0.5, 120);
    ph.teleportBehindDist = s.number("teleport_behind_distance", 0.8, 8);
    ph.smokeDuration = s.number("smoke_duration", 0.5, 60);
    ph.smokeRadius = s.number("smoke_radius", 0.5, 20);
    ph.stunDuration = s.number("stun_duration", 0.05, 5);
    ph.katanaWindup = s.number("katana_windup", 0.05, 5);
    ph.katanaDuration = s.number("katana_duration", 0.1, 5);
    ph.katanaDamage = s.number("katana_damage", 0, 10000);
    ph.katanaRange = s.number("katana_range", 0.8, 10);
    ph.katanaPause = s.number("katana_cooldown", 0.1, 30);
    ph.xpKill = s.integer("xp_kill", 0, 1000000);
    s.checkUnknown();
}

void readTechnician(const toml::table& file, const std::string& f, TechnicianValues& tk,
                    std::vector<std::string>& errors) {
    if (!file.contains("technician")) return;
    Section s(file, f, "technician", errors);
    tk.health = s.number("health", 1, 100000);
    tk.walkSpeed = s.number("walk_speed", 0, 20);
    tk.runSpeed = s.number("run_speed", 0, 20);
    tk.turnSpeed = s.number("turn_speed", 10, 2000);
    tk.combatDistance = s.number("combat_distance", 2, 100);
    tk.damage = s.number("damage", 0, 10000);
    tk.fireRate = s.number("fire_rate", 10, 3000);
    tk.burstCount = s.integer("burst_count", 1, 200);
    tk.burstPause = s.number("burst_pause", 0.05, 60);
    tk.hitClose = s.number("hit_near", 0, 1);
    tk.hitDistant = s.number("hit_far", 0, 1);
    tk.range = s.number("range", 2, 200);
    tk.droneHp = s.number("drone_hp", 1, 100000);
    tk.droneShieldFactor = s.number("drone_shield_factor", 0.05, 1);
    tk.droneRegenPerSec = s.number("drone_regen_sec", 0, 1000);
    tk.droneExplosionDamage = s.number("drone_explosion_damage", 0, 100000);
    tk.droneExplosionRadius = s.number("drone_explosion_radius", 0.5, 30);
    tk.droneStagger = s.number("drone_stagger", 0, 30);
    tk.sentryMax = s.integer("sentry_max", 0, 8);
    tk.sentryHp = s.number("sentry_hp", 1, 100000);
    tk.sentryDeployDuration = s.number("sentry_deploy_duration", 0.05, 10);
    tk.sentryCooldown = s.number("sentry_cooldown", 0.5, 120);
    tk.sentryDamage = s.number("sentry_damage", 0, 10000);
    tk.sentryFireRate = s.number("sentry_fire_rate", 10, 3000);
    tk.sentryRange = s.number("sentry_range", 2, 200);
    tk.sentryTurnSpeed = s.number("sentry_turn_speed", 10, 2000);
    tk.sentryLockTime = s.number("sentry_lock_time", 0.05, 10);
    tk.sentryPrioFactor = s.number("sentry_prio_factor", 0.1, 1);
    tk.sentryHitClose = s.number("sentry_hit_near", 0, 1);
    tk.sentryHitDistant = s.number("sentry_hit_far", 0, 1);
    tk.empCooldown = s.number("emp_cooldown", 0.5, 120);
    tk.empRangeMin = s.number("emp_range_min", 1, 200);
    tk.empRangeMax = s.number("emp_range_max", 2, 200);
    tk.empRadius = s.number("emp_radius", 0.5, 50);
    tk.empDuration = s.number("emp_duration", 0.2, 30);
    tk.empFuse = s.number("emp_fuse", 0.1, 15);
    tk.empDamage = s.number("emp_damage", 0, 10000);
    tk.empArmorDamage = s.number("emp_armor_damage", 0, 10000);
    tk.empShockDuration = s.number("emp_shock_duration", 0, 15);
    tk.empShockSpeedFactor = s.number("emp_shock_speed_factor", 0.25, 1.0);
    tk.empSentryFactor = s.number("emp_sentry_factor", 0.1, 1.0);
    tk.xpKill = s.integer("xp_kill", 0, 1000000);
    s.checkUnknown();
}

void readCommanderVex(const toml::table& file, const std::string& f, CommanderVexValues& cv,
                      std::vector<std::string>& errors) {
    if (!file.contains("commander_vex")) return;
    Section s(file, f, "commander_vex", errors);
    cv.health = s.number("health", 500, 500000);
    cv.armorFactor = s.number("armor_factor", 0.05, 1);
    cv.limbFactor = s.number("limb_factor", 0.05, 1);
    cv.explosionFactor = s.number("explosion_factor", 0.05, 1);
    cv.headFactor = s.number("head_factor", 1.0, 5.0);
    cv.phase2Threshold = s.number("phase2_threshold", 0.1, 0.95);
    cv.phase3Threshold = s.number("phase3_threshold", 0.05, 0.90);
    cv.walkSpeed = s.number("walk_speed", 0, 20);
    cv.phase2Speed = s.number("phase2_speed", 0, 20);
    cv.phase3Speed = s.number("phase3_speed", 0, 20);
    cv.turnSpeed = s.number("turn_speed", 10, 2000);
    cv.sightRange = s.number("sight_range", 5, 1000);
    cv.combatDistance = s.number("combat_distance", 2, 200);
    cv.landingDuration = s.number("landing_duration", 0.1, 15);
    cv.landingHeight = s.number("landing_height", 1, 100);
    cv.landingRadius = s.number("landing_radius", 0.5, 50);
    cv.landingDamage = s.number("landing_damage", 0, 10000);
    cv.damage = s.number("damage", 0, 10000);
    cv.fireRate = s.number("fire_rate", 10, 3000);
    cv.burstCount = s.integer("burst_count", 1, 200);
    cv.burstPause = s.number("burst_pause", 0.05, 60);
    cv.hitClose = s.number("hit_near", 0, 1);
    cv.hitDistant = s.number("hit_far", 0, 1);
    cv.range = s.number("range", 2, 200);
    cv.laserCharge = s.number("laser_windup", 0.1, 10);
    cv.laserDamage = s.number("laser_damage", 0, 10000);
    cv.laserCooldown = s.number("laser_cooldown", 0.5, 120);
    cv.laserRange = s.number("laser_range", 2, 200);
    cv.mortarCooldown = s.number("mortar_cooldown", 0.5, 120);
    cv.mortarCount = s.integer("mortar_count", 1, 12);
    cv.mortarWarning = s.number("mortar_windup", 0.2, 15);
    cv.mortarRadius = s.number("mortar_radius", 0.5, 30);
    cv.mortarDamage = s.number("mortar_damage", 0, 10000);
    cv.flareCooldown = s.number("flare_cooldown", 0.5, 120);
    cv.rocketCharge = s.number("rocket_windup", 0.1, 10);
    cv.rocketDamage = s.number("rocket_damage", 0, 10000);
    cv.rocketRadius = s.number("rocket_radius", 0.5, 30);
    cv.rocketCooldown = s.number("rocket_cooldown", 0.5, 120);
    cv.rocketCount = s.integer("rocket_count", 1, 6);
    cv.shieldMax = s.number("shield_max", 1, 100000);
    cv.shieldRegenPerSec = s.number("shield_regen_sec", 0, 10000);
    cv.overloadCooldown = s.number("overload_cooldown", 0.5, 120);
    cv.overloadShockDamage = s.number("overload_shock_damage", 0, 10000);
    cv.overloadRadius = s.number("overload_radius", 0.5, 50);
    cv.blackoutDuration = s.number("blackout_duration", 1, 120);
    cv.blackoutCooldown = s.number("blackout_cooldown", 1, 120);
    cv.napalmCooldown = s.number("napalm_cooldown", 0.5, 120);
    cv.napalmDuration = s.number("napalm_duration", 0.5, 60);
    cv.napalmDps = s.number("napalm_dps", 0, 1000);
    cv.napalmLength = s.number("napalm_length", 1, 50);
    cv.napalmWidth = s.number("napalm_width", 0.5, 20);
    cv.jumpCooldown = s.number("jump_cooldown", 0.5, 120);
    cv.jumpDuration = s.number("jump_duration", 0.1, 10);
    cv.jumpDamage = s.number("jump_damage", 0, 10000);
    cv.jumpRadius = s.number("jump_radius", 0.5, 50);
    cv.moduleRocketsHp = s.number("module_rockets_hp", 1, 100000);
    cv.moduleLeftHp = s.number("module_left_hp", 1, 100000);
    cv.moduleRightHp = s.number("module_right_hp", 1, 100000);
    cv.moduleArmorHp = s.number("module_armor_hp", 1, 100000);
    cv.moduleBreakBonusDamage = s.number("module_break_bonus_damage", 0, 100000);
    cv.moduleStagger = s.number("module_stagger", 0, 30);
    cv.bodyguardHpFactor = s.number("bodyguard_hp_factor", 0.1, 1.0);
    cv.overdriveCooldownFactor = s.number("overdrive_cooldown_factor", 0.2, 1.0);
    cv.xpKill = s.integer("xp_kill", 0, 1000000);
    cv.xpHeadshot = s.integer("xp_headshot", 0, 1000000);
    cv.teamBonusXp = s.integer("team_bonus_xp", 0, 1000000);
    cv.buffWaves = s.integer("buff_waves", 1, 10);
    cv.buffDamageFactor = s.number("buff_damage_factor", 1.0, 5.0);
    cv.buffSpeedFactor = s.number("buff_speed_factor", 1.0, 3.0);
    cv.buffFireRateFactor = s.number("buff_fire_rate_factor", 1.0, 3.0);
    cv.buffReloadFactor = s.number("buff_reload_factor", 0.2, 1.0);
    s.checkUnknown();
    if (errors.empty() && cv.phase3Threshold >= cv.phase2Threshold) {
        errors.push_back(f + ", [commander_vex]: phase3_threshold must be smaller than phase2_threshold.");
    }
}

void readK9(const toml::table& file, const std::string& f, K9Values& k, std::vector<std::string>& errors) {
    if (!file.contains("k9")) return;
    Section s(file, f, "k9", errors);
    k.health = s.number("health", 1, 100000);
    k.walkSpeed = s.number("walk_speed", 0, 25);
    k.runSpeed = s.number("run_speed", 0, 25);
    k.turnSpeed = s.number("turn_speed", 10, 3600);
    k.biteDamage = s.number("bite_damage", 0, 10000);
    k.biteRange = s.number("bite_range", 0.5, 10);
    k.lungeRange = s.number("lunge_range", 0.5, 20);
    k.lungeSpeed = s.number("lunge_speed", 0, 40);
    k.lungeDuration = s.number("lunge_duration", 0.05, 5);
    k.biteCooldown = s.number("bite_cooldown", 0.1, 30);
    k.zigzagWidth = s.number("zig_width", 0, 15);
    k.zigzagInterval = s.number("zig_interval", 0.1, 10);
    k.barkRange = s.number("bark_range", 1, 200);
    k.barkInterval = s.number("bark_interval", 0.3, 60);
    k.xpKill = s.integer("xp_kill", 0, 1000000);
    s.checkUnknown();
}

void readPerception(const toml::table& file, const std::string& f, PerceptionValues& w,
                    std::vector<std::string>& errors) {
    Section s(file, f, "perception", errors);
    w.detectClose = s.number("detect_near", 0, 30);
    w.detectDistant = s.number("detect_far", 0, 60);
    w.detectCrouched = s.number("detect_crouch", 0.1, 10);
    w.detectStill = s.number("detect_still", 0.1, 10);
    w.laserFactor = s.number("laser_factor", 0.1, 20);
    w.laserViewAngle = s.number("laser_fov", 1, 360);
    w.hearRangeShot = s.number("hearing_shot", 0, 1000);
    w.hearRangeSprint = s.number("hearing_sprint", 0, 1000);
    w.hearRangeWalk = s.number("hearing_walk", 0, 1000);
    w.hearRangeCrouch = s.number("hearing_crouch", 0, 1000);
    w.hearRangeExplosion = s.number("hearing_explosion", 0, 1000);
    w.searchRadius = s.number("search_radius", 1, 200);
    w.contactDelay = s.number("contact_delay", 1, 6000);
    w.flashlightRange = s.number("light_range", 0, 100);
    w.flashlightAngle = s.number("light_angle", 0, 90);
    w.flashlightMax = s.number("light_max", 0, 60);
    w.flashlightHitFactor = s.number("light_hit_factor", 0, 1);
    s.checkUnknown();
}

void readBehavior(const toml::table& file, const std::string& f, BehaviorValues& v,
                  std::vector<std::string>& errors) {
    Section s(file, f, "behavior", errors);
    v.coverRadius = s.number("cover_radius", 1, 200);
    v.flankChance = s.number("flank_chance", 0, 1);
    v.peekMin = s.number("peek_min", 0.1, 60);
    v.peekMax = s.number("peek_max", 0.1, 60);
    v.hideMin = s.number("hide_min", 0.1, 60);
    v.hideMax = s.number("hide_max", 0.1, 60);
    v.searchAfterContact = s.number("search_after_contact", 0, 600);
    s.checkUnknown();
    if (errors.empty() && (v.peekMin > v.peekMax || v.hideMin > v.hideMax)) {
        errors.push_back(f + ", [behavior]: Minimum duration must not exceed maximum duration.");
    }
}

void readEnemyGrenade(const toml::table& file, const std::string& f, EnemyGrenadeValues& eg,
                      std::vector<std::string>& errors) {
    Section s(file, f, "enemy_grenade", errors);
    eg.damage = s.number("damage", 0, 100000);
    eg.radius = s.number("radius", 0.5, 50);
    eg.fuse = s.number("detonator", 0.2, 30);
    eg.throwMin = s.number("throw_min", 0, 200);
    eg.throwMax = s.number("throw_max", 1, 200);
    eg.cooldown = s.number("suppress_duration", 0, 6000);
    eg.globalInterval = s.number("global_cooldown", 0, 6000);
    eg.hiddenDelay = s.number("hidden", 0, 600);
    s.checkUnknown();
}

void readLoot(const toml::table& file, const std::string& f, LootValues& l, std::vector<std::string>& errors) {
    Section s(file, f, "loot", errors);
    l.plateChance = s.number("plate_chance", 0, 1);
    l.magChance = s.number("ammo_chance", 0, 1);
    l.lifetime = s.number("lying_down", 1, 6000);
    l.rareChance = s.optNumber("rare_chance", 0, 1, 0.06f);
    l.epicChance = s.optNumber("epic_chance", 0, 1, 0.03f);
    l.legendaryChance = s.optNumber("legendary_chance", 0, 1, 0.012f);
    l.buffDuration = s.optNumber("buff_duration", 1, 600, 45.0f);
    l.damageBuffFactor = s.optNumber("damage_buff_factor", 1, 5, 1.25f);
    l.speedBuffFactor = s.optNumber("speed_buff_factor", 1, 3, 1.20f);
    l.reloadBuffFactor = s.optNumber("reload_buff_factor", 0.2, 1, 0.80f);
    s.checkUnknown();
}

void readDummy(const toml::table& file, const std::string& f, DummyValues& d, std::vector<std::string>& errors) {
    Section s(file, f, "dummy", errors);
    d.health = s.number("health", 1, 100000);
    d.armorFactor = s.number("armor_factor", 0.01, 1);
    d.respawnDelay = s.number("reappear_delay", 0.2, 600);
    s.checkUnknown();
}

void readSoldier(const toml::table& file, const std::string& f, SoldierValues& g, std::vector<std::string>& errors) {
    Section s(file, f, "soldier", errors);
    g.health = s.number("health", 1, 100000);
    g.walkSpeed = s.number("walk_speed", 0, 20);
    g.runSpeed = s.number("run_speed", 0, 20);
    g.sightRange = s.number("sight_range", 1, 1000);
    g.sightAngle = s.number("sight_angle", 1, 360);
    g.closeRange = s.number("near_range", 0, 100);
    g.reactionTime = s.number("reaction_time", 0, 30);
    g.forgetDelay = s.number("forget_after", 0, 600);
    g.turnSpeed = s.number("turn_speed", 10, 3600);
    g.damage = s.number("damage", 0, 100000);
    g.fireRate = s.number("fire_rate", 10, 3000);
    g.burstCount = s.integer("burst_count", 1, 100);
    g.burstPause = s.number("burst_pause", 0.05, 60);
    g.hitClose = s.number("hit_near", 0, 1);
    g.hitDistant = s.number("hit_far", 0, 1);
    g.hitMoving = s.number("hit_moving", 0, 1);
    g.count = s.integer("count", 0, 40);
    g.respawnDelay = s.number("reappear_delay", 0.5, 600);
    g.xpKill = s.integer("xp_kill", 0, 1000000);
    g.xpHeadshot = s.integer("xp_headshot", 0, 1000000);
    s.checkUnknown();
}

} // namespace

void readEnemies(const toml::table& file, Values& values, std::vector<std::string>& errors) {
    const std::string f = FILES[2];
    checkSections(file, f,
                  {"soldier", "dummy", "rusher", "heavy", "juggernaut", "infiltrator", "grenadier", "sniper",
                   "bomber", "shieldbearer", "pyro", "phantom", "technician", "commander_vex", "k9",
                   "perception", "behavior", "enemy_grenade", "loot"},
                  errors);
    readRusher(file, f, values.rusher, errors);
    readArmored(file, f, values.armored, errors);
    readJuggernaut(file, f, values.juggernaut, errors);
    readInfiltrator(file, f, values.infiltrator, errors);
    readGrenadier(file, f, values.grenadier, errors);
    readSniper(file, f, values.sniperEnemy, errors);
    readBomber(file, f, values.bomber, errors);
    readShieldbearer(file, f, values.shieldbearer, errors);
    readPyro(file, f, values.pyro, errors);
    readPhantom(file, f, values.phantom, errors);
    readTechnician(file, f, values.technician, errors);
    readCommanderVex(file, f, values.commanderVex, errors);
    readK9(file, f, values.k9, errors);
    readPerception(file, f, values.perception, errors);
    readBehavior(file, f, values.behavior, errors);
    readEnemyGrenade(file, f, values.enemyGrenade, errors);
    readLoot(file, f, values.loot, errors);
    readDummy(file, f, values.dummy, errors);
    readSoldier(file, f, values.soldier, errors);
}

} // namespace milly::values_internal
