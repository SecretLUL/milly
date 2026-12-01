// Liest alle Gegner- und KI-Werte aus config/enemies.toml (pro Gegner ein eigener Helfer).
#include "core/values_internal.h"

#include <algorithm>

namespace milly::werte_intern {

namespace {

void leseStuermer(const toml::table& datei, const std::string& d, StuermerWerte& s, std::vector<std::string>& fehler) {
    Abschnitt a(datei, d, "rushers", fehler);
    s.gesundheit = a.zahl("health", 1, 100000);
    s.laufTempo = a.zahl("walk_speed", 0, 20);
    s.rennTempo = a.zahl("run_speed", 0, 20);
    s.schaden = a.zahl("damage", 0, 100000);
    s.kugeln = a.ganzzahl("pellets", 1, 64);
    s.schussAbstand = a.zahl("shot_interval", 0.05, 30);
    s.reichweite = a.zahl("range", 1, 200);
    s.trefferNah = a.zahl("hit_near", 0, 1);
    s.trefferFern = a.zahl("hit_far", 0, 1);
    s.xpKill = a.ganzzahl("xp_kill", 0, 1000000);
    a.pruefeUnbekannte();
}

void leseGepanzerter(const toml::table& datei, const std::string& d, GepanzerterWerte& gp,
                     std::vector<std::string>& fehler) {
    Abschnitt a(datei, d, "heavy", fehler);
    gp.gesundheit = a.zahl("health", 1, 100000);
    gp.helm = a.zahl("helmet", 0, 100000);
    gp.panzerFaktor = a.zahl("armor_factor", 0.01, 1);
    gp.laufTempo = a.zahl("walk_speed", 0, 20);
    gp.schaden = a.zahl("damage", 0, 100000);
    gp.feuerrate = a.zahl("fire_rate", 10, 3000);
    gp.feuerstoss = a.ganzzahl("burst_count", 1, 200);
    gp.feuerstossPause = a.zahl("burst_pause", 0.05, 60);
    gp.trefferNah = a.zahl("hit_near", 0, 1);
    gp.trefferFern = a.zahl("hit_far", 0, 1);
    gp.kampfAbstand = a.zahl("combat_distance", 2, 200);
    gp.xpKill = a.ganzzahl("xp_kill", 0, 1000000);
    a.pruefeUnbekannte();
}

void leseJuggernaut(const toml::table& datei, const std::string& d, JuggernautWerte& j,
                    std::vector<std::string>& fehler) {
    Abschnitt a(datei, d, "juggernaut", fehler);
    j.gesundheit = a.zahl("health", 1, 100000);
    j.helm = a.zahl("helmet", 0, 100000);
    j.panzerFaktor = a.zahl("armor_factor", 0.01, 1);
    j.gliederFaktor = a.zahl("limb_factor", 0.01, 1);
    j.explosionFaktor = a.zahl("explosion_factor", 0.01, 1);
    j.laufTempo = a.zahl("walk_speed", 0, 20);
    j.drehTempo = a.zahl("turn_speed", 10, 2000);
    j.schaden = a.zahl("damage", 0, 100000);
    j.feuerrate = a.zahl("fire_rate", 10, 3000);
    j.feuerstoss = a.ganzzahl("burst_count", 1, 1000);
    j.anlauf = a.optZahl("charge_time", 0, 10, 0.70f);
    j.abkuehlen = a.zahl("cool_down", 0.05, 60);
    j.gurt = a.ganzzahl("belt_ammo", 1, 10000);
    j.nachladen = a.zahl("reload_time", 0.05, 60);
    j.trefferNah = a.zahl("hit_near", 0, 1);
    j.trefferFern = a.zahl("hit_far", 0, 1);
    j.reichweite = a.zahl("range", 1, 200);
    j.kampfAbstand = a.zahl("combat_distance", 2, 200);
    j.schrittHoerweite = a.zahl("footstep_hearing_range", 0, 500);
    j.xpKill = a.ganzzahl("xp_kill", 0, 1000000);
    a.pruefeUnbekannte();
}

void leseInfiltrator(const toml::table& datei, const std::string& d, InfiltratorWerte& in,
                     std::vector<std::string>& fehler) {
    Abschnitt a(datei, d, "infiltrator", fehler);
    in.gesundheit = a.zahl("health", 1, 100000);
    in.laufTempo = a.zahl("walk_speed", 0, 20);
    in.rennTempo = a.zahl("run_speed", 0, 20);
    in.schaden = a.zahl("damage", 0, 100000);
    in.feuerrate = a.zahl("fire_rate", 10, 3000);
    in.feuerstoss = a.ganzzahl("burst_count", 1, 200);
    in.feuerstossPause = a.zahl("burst_pause", 0.05, 60);
    in.reichweite = a.zahl("range", 4, 200);
    in.trefferNah = a.zahl("hit_near", 0, 1);
    in.trefferFern = a.zahl("hit_far", 0, 1);
    in.flankeAbstand = a.zahl("flank_distance", 0, 100);
    in.flankeBis = a.zahl("flank_max_time", 0, 200);
    in.messerSchaden = a.zahl("knife_damage", 0, 100000);
    in.messerRueckenSchaden = a.optZahl("knife_back_damage", 0, 100000, 115.0f);
    in.messerRueckenWinkel = a.optZahl("knife_back_angle", 5, 180, 75.0f);
    in.messerReichweite = a.zahl("knife_range", 0.5, 10);
    in.messerAusholen = a.zahl("knife_windup", 0.05, 5);
    in.messerPause = a.zahl("knife_cooldown", 0.05, 60);
    in.warnAbstand = a.zahl("warn_distance", 0, 100);
    in.rauchDauer = a.optZahl("smoke_duration", 0, 60, 7.0f);
    in.rauchRadius = a.optZahl("smoke_radius", 0.5, 20, 4.2f);
    in.hakenWeite = a.optZahl("zig_width", 0, 10, 2.6f);
    in.hakenTakt = a.optZahl("zig_interval", 0.15, 10, 0.75f);
    in.xpKill = a.ganzzahl("xp_kill", 0, 1000000);
    a.pruefeUnbekannte();
}

void leseGrenadier(const toml::table& datei, const std::string& d, GrenadierWerte& gr,
                   std::vector<std::string>& fehler) {
    Abschnitt a(datei, d, "grenadier", fehler);
    gr.gesundheit = a.zahl("health", 1, 100000);
    gr.laufTempo = a.zahl("walk_speed", 0, 20);
    gr.rennTempo = a.zahl("run_speed", 0, 20);
    gr.schaden = a.zahl("damage", 0, 100000);
    gr.radius = a.zahl("radius", 0.5, 50);
    gr.tempo = a.zahl("speed", 5, 300);
    gr.schwerkraft = a.zahl("gravity", 0.5, 100);
    gr.anlegen = a.zahl("aim_time", 0.05, 30);
    gr.pause = a.zahl("break_duration", 0.05, 600);
    gr.reichweiteMin = a.zahl("range_min", 0, 200);
    gr.reichweiteMax = a.zahl("reichweite_max", 1, 300);
    gr.streuung = a.zahl("spread", 0, 20);
    gr.ohneSichtBis = a.zahl("no_sight_max", 0, 600);
    gr.xpKill = a.ganzzahl("xp_kill", 0, 1000000);
    a.pruefeUnbekannte();
    if (fehler.empty() && gr.reichweiteMin >= gr.reichweiteMax) {
        fehler.push_back(d + ", [grenadier]: reichweite_min muss kleiner sein als reichweite_max.");
    }
}

void leseSniper(const toml::table& datei, const std::string& d, SniperWerte& sn, std::vector<std::string>& fehler) {
    Abschnitt a(datei, d, "sniper", fehler);
    sn.gesundheit = a.zahl("health", 1, 100000);
    sn.laufTempo = a.zahl("walk_speed", 0, 20);
    sn.rennTempo = a.zahl("run_speed", 0, 20);
    sn.sichtweite = a.zahl("sight_range", 5, 1000);
    sn.schaden = a.zahl("damage", 0, 100000);
    sn.zielzeit = a.zahl("ads_time", 0.1, 60);
    sn.eckHalt = a.optZahl("corner_hold", 0, 30, 2.5f);
    sn.repetieren = a.zahl("bolt_cycle", 0.1, 60);
    sn.trefferStill = a.zahl("hit_still", 0, 1);
    sn.trefferBewegung = a.zahl("hit_moving", 0, 1);
    sn.trefferSprint = a.zahl("hit_sprint", 0, 1);
    sn.fluchtAbstand = a.zahl("retreat_distance", 0, 200);
    sn.halteAbstand = a.zahl("hold_distance", 0, 200);
    sn.stellungswechsel = a.zahl("reposition_time", 0.5, 600);
    sn.durchschlagFaktor = a.optZahl("penetration_factor", 0, 1, 0.55f);
    sn.durchschlagDicke = a.optZahl("penetration_thickness", 0, 10, 1.65f);
    sn.xpKill = a.ganzzahl("xp_kill", 0, 1000000);
    a.pruefeUnbekannte();
}

void leseBomber(const toml::table& datei, const std::string& d, BomberWerte& bm, std::vector<std::string>& fehler) {
    if (!datei.contains("bomber")) return;
    Abschnitt a(datei, d, "bomber", fehler);
    bm.gesundheit = a.zahl("health", 1, 100000);
    bm.laufTempo = a.zahl("walk_speed", 0, 20);
    bm.rennTempo = a.zahl("run_speed", 0, 20);
    bm.schaden = a.zahl("damage", 0, 100000);
    bm.radius = a.zahl("radius", 0.5, 50);
    bm.todSchaden = a.optZahl("death_damage", 0, 100000, bm.schaden);
    bm.todRadius = a.optZahl("death_radius", 0.5, 50, std::max(bm.radius, 7.5f));
    bm.zuendAbstand = a.zahl("detonate_distance", 0.5, 20);
    bm.zuendZeit = a.zahl("fuse_time", 0.05, 10);
    bm.schreiAbstand = a.zahl("scream_range", 1, 200);
    bm.schreiPause = a.zahl("scream_interval", 0.2, 60);
    bm.xpKill = a.ganzzahl("xp_kill", 0, 1000000);
    a.pruefeUnbekannte();
}

void leseSchildtraeger(const toml::table& datei, const std::string& d, SchildtraegerWerte& st,
                       std::vector<std::string>& fehler) {
    if (!datei.contains("shieldbearers")) return;
    Abschnitt a(datei, d, "shieldbearers", fehler);
    st.gesundheit = a.zahl("health", 1, 100000);
    st.fenster = a.zahl("window", 1, 100000);
    st.laufTempo = a.zahl("walk_speed", 0, 20);
    st.drehTempo = a.zahl("turn_speed", 10, 2000);
    st.schildApFaktor = a.zahl("shield_ap_factor", 0, 1);
    st.explosionFaktor = a.zahl("explosion_factor", 0.01, 1);
    st.taumelExplosion = a.zahl("stagger_explosion", 0.1, 30);
    st.taumelBlend = a.zahl("stagger_flash", 0.1, 30);
    st.schaden = a.zahl("damage", 0, 100000);
    st.feuerrate = a.zahl("fire_rate", 10, 3000);
    st.feuerstoss = a.ganzzahl("burst_count", 1, 200);
    st.feuerstossPause = a.zahl("burst_pause", 0.05, 60);
    st.trefferNah = a.zahl("hit_near", 0, 1);
    st.trefferFern = a.zahl("hit_far", 0, 1);
    st.reichweite = a.zahl("range", 1, 200);
    st.kampfAbstand = a.zahl("combat_distance", 1, 200);
    st.xpKill = a.ganzzahl("xp_kill", 0, 1000000);
    a.pruefeUnbekannte();
}

void lesePyromane(const toml::table& datei, const std::string& d, PyromaneWerte& py, std::vector<std::string>& fehler) {
    if (!datei.contains("pyro")) return;
    Abschnitt a(datei, d, "pyro", fehler);
    py.gesundheit = a.zahl("health", 1, 100000);
    py.panzerFaktor = a.optZahl("armor_factor", 0.05, 1, py.panzerFaktor);
    py.explosionFaktor = a.optZahl("explosion_factor", 0.05, 1, py.explosionFaktor);
    py.laufTempo = a.zahl("walk_speed", 0, 20);
    py.rennTempo = a.zahl("run_speed", 0, 20);
    py.drehTempo = a.zahl("turn_speed", 10, 2000);
    py.flammeSchadenSek = a.zahl("flame_damage_sec", 0, 10000);
    py.flammeReichweite = a.zahl("flame_range", 1, 50);
    py.flammeWinkel = a.zahl("flame_angle", 2, 90);
    py.flammeDauer = a.zahl("flame_duration", 0.2, 30);
    py.flammePause = a.zahl("flame_cooldown", 0.1, 30);
    py.flammeFeldIntervall = a.zahl("flame_pool_interval", 0.1, 30);
    py.feuerfeldRadius = a.zahl("fire_pool_radius", 0.5, 20);
    py.feuerfeldDauer = a.zahl("fire_pool_duration", 0.5, 60);
    py.feuerfeldSchadenSek = a.zahl("fire_pool_damage_sec", 0, 1000);
    py.brandgranateAbstandMin = a.zahl("incendiary_range_min", 1, 200);
    py.brandgranateAbstandMax = a.zahl("incendiary_range_max", 2, 200);
    py.brandgranatePause = a.zahl("incendiary_cooldown", 0.5, 120);
    py.brandgranateTempo = a.zahl("incendiary_speed", 5, 100);
    py.tankHp = a.zahl("tank_hp", 1, 100000);
    py.tankExplosionSchaden = a.zahl("tank_explosion_damage", 0, 100000);
    py.tankUmgebungSchaden = a.zahl("tank_aoe_damage", 0, 100000);
    py.tankUmgebungRadius = a.zahl("tank_aoe_radius", 0.5, 50);
    py.tankTaumel = a.zahl("tank_stagger", 0, 30);
    py.reserveSchaden = a.zahl("reserve_damage", 0, 10000);
    py.reserveFeuerrate = a.zahl("reserve_fire_rate", 10, 3000);
    py.reserveFeuerstoss = a.ganzzahl("reserve_burst", 1, 200);
    py.reservePause = a.zahl("reserve_pause", 0.05, 60);
    py.reserveTrefferNah = a.zahl("reserve_hit_near", 0, 1);
    py.reserveTrefferFern = a.zahl("reserve_hit_far", 0, 1);
    py.reserveReichweite = a.zahl("reserve_range", 1, 200);
    py.xpKill = a.ganzzahl("xp_kill", 0, 1000000);
    a.pruefeUnbekannte();
}

void lesePhantom(const toml::table& datei, const std::string& d, PhantomWerte& ph, std::vector<std::string>& fehler) {
    if (!datei.contains("phantom")) return;
    Abschnitt a(datei, d, "phantom", fehler);
    ph.gesundheit = a.zahl("health", 1, 100000);
    ph.laufTempo = a.zahl("walk_speed", 0, 20);
    ph.rennTempo = a.zahl("run_speed", 0, 20);
    ph.drehTempo = a.zahl("turn_speed", 10, 2000);
    ph.hakenWeite = a.zahl("zig_width", 0, 15);
    ph.hakenTakt = a.zahl("zig_interval", 0.1, 10);
    ph.shurikenAnzahl = a.ganzzahl("shuriken_count", 1, 9);
    ph.shurikenSalveAbstand = a.zahl("shuriken_burst_interval", 0.03, 2.0);
    ph.shurikenStreuung = a.zahl("shuriken_spread", 0.0, 15.0);
    ph.shurikenSchaden = a.zahl("shuriken_damage", 0, 10000);
    ph.shurikenTempo = a.zahl("shuriken_speed", 5, 120);
    ph.shurikenSchwerkraft = a.zahl("shuriken_gravity", 0, 40);
    ph.shurikenPause = a.zahl("shuriken_cooldown", 0.1, 60);
    ph.shurikenReichweite = a.zahl("shuriken_range", 2, 200);
    ph.teleportAbklingzeit = a.zahl("teleport_cooldown", 0.5, 120);
    ph.teleportHinterAbstand = a.zahl("teleport_behind_distance", 0.8, 8);
    ph.rauchDauer = a.zahl("smoke_duration", 0.5, 60);
    ph.rauchRadius = a.zahl("smoke_radius", 0.5, 20);
    ph.betaebungDauer = a.zahl("betaebung_dauer", 0.05, 5);
    ph.katanaAusholen = a.zahl("katana_windup", 0.05, 5);
    ph.katanaDauer = a.zahl("katana_duration", 0.1, 5);
    ph.katanaSchaden = a.zahl("katana_damage", 0, 10000);
    ph.katanaReichweite = a.zahl("katana_range", 0.8, 10);
    ph.katanaPause = a.zahl("katana_cooldown", 0.1, 30);
    ph.xpKill = a.ganzzahl("xp_kill", 0, 1000000);
    a.pruefeUnbekannte();
}

void leseTechniker(const toml::table& datei, const std::string& d, TechnikerWerte& tk,
                   std::vector<std::string>& fehler) {
    if (!datei.contains("technician")) return;
    Abschnitt a(datei, d, "technician", fehler);
    tk.gesundheit = a.zahl("health", 1, 100000);
    tk.laufTempo = a.zahl("walk_speed", 0, 20);
    tk.rennTempo = a.zahl("run_speed", 0, 20);
    tk.drehTempo = a.zahl("turn_speed", 10, 2000);
    tk.kampfAbstand = a.zahl("combat_distance", 2, 100);
    tk.schaden = a.zahl("damage", 0, 10000);
    tk.feuerrate = a.zahl("fire_rate", 10, 3000);
    tk.feuerstoss = a.ganzzahl("burst_count", 1, 200);
    tk.feuerstossPause = a.zahl("burst_pause", 0.05, 60);
    tk.trefferNah = a.zahl("hit_near", 0, 1);
    tk.trefferFern = a.zahl("hit_far", 0, 1);
    tk.reichweite = a.zahl("range", 2, 200);
    tk.drohneHp = a.zahl("drone_hp", 1, 100000);
    tk.drohneSchutzFaktor = a.zahl("drone_shield_factor", 0.05, 1);
    tk.drohneRegenSek = a.zahl("drone_regen_sec", 0, 1000);
    tk.drohneExplosionSchaden = a.zahl("drone_explosion_damage", 0, 100000);
    tk.drohneExplosionRadius = a.zahl("drone_explosion_radius", 0.5, 30);
    tk.drohneTaumel = a.zahl("drone_stagger", 0, 30);
    tk.sentryMax = a.ganzzahl("sentry_max", 0, 8);
    tk.sentryHp = a.zahl("sentry_hp", 1, 100000);
    tk.sentryAufbauDauer = a.zahl("sentry_deploy_duration", 0.05, 10);
    tk.sentryAbklingzeit = a.zahl("sentry_cooldown", 0.5, 120);
    tk.sentrySchaden = a.zahl("sentry_damage", 0, 10000);
    tk.sentryFeuerrate = a.zahl("sentry_fire_rate", 10, 3000);
    tk.sentryReichweite = a.zahl("sentry_range", 2, 200);
    tk.sentryDrehTempo = a.zahl("sentry_turn_speed", 10, 2000);
    tk.sentryAnvisierZeit = a.zahl("sentry_lock_time", 0.05, 10);
    tk.sentryPrioFaktor = a.zahl("sentry_prio_factor", 0.1, 1);
    tk.sentryTrefferNah = a.zahl("sentry_hit_near", 0, 1);
    tk.sentryTrefferFern = a.zahl("sentry_hit_far", 0, 1);
    tk.empAbklingzeit = a.zahl("emp_cooldown", 0.5, 120);
    tk.empReichweiteMin = a.zahl("emp_range_min", 1, 200);
    tk.empReichweiteMax = a.zahl("emp_range_max", 2, 200);
    tk.empRadius = a.zahl("emp_radius", 0.5, 50);
    tk.empDauer = a.zahl("emp_duration", 0.2, 30);
    tk.empZuender = a.zahl("emp_fuse", 0.1, 15);
    tk.empSchaden = a.zahl("emp_damage", 0, 10000);
    tk.empPanzerSchaden = a.zahl("emp_armor_damage", 0, 10000);
    tk.empSchockDauer = a.zahl("emp_shock_duration", 0, 15);
    tk.empSchockTempoFaktor = a.zahl("emp_shock_speed_factor", 0.25, 1.0);
    tk.empSentryFaktor = a.zahl("emp_sentry_factor", 0.1, 1.0);
    tk.xpKill = a.ganzzahl("xp_kill", 0, 1000000);
    a.pruefeUnbekannte();
}

void leseKommandantVex(const toml::table& datei, const std::string& d, KommandantVexWerte& kv,
                       std::vector<std::string>& fehler) {
    if (!datei.contains("commander_vex")) return;
    Abschnitt a(datei, d, "commander_vex", fehler);
    kv.gesundheit = a.zahl("health", 500, 500000);
    kv.panzerFaktor = a.zahl("armor_factor", 0.05, 1);
    kv.gliederFaktor = a.zahl("limb_factor", 0.05, 1);
    kv.explosionFaktor = a.zahl("explosion_factor", 0.05, 1);
    kv.kopfFaktor = a.zahl("head_factor", 1.0, 5.0);
    kv.phase2Schwelle = a.zahl("phase2_threshold", 0.1, 0.95);
    kv.phase3Schwelle = a.zahl("phase3_threshold", 0.05, 0.90);
    kv.laufTempo = a.zahl("walk_speed", 0, 20);
    kv.phase2Tempo = a.zahl("phase2_speed", 0, 20);
    kv.phase3Tempo = a.zahl("phase3_speed", 0, 20);
    kv.drehTempo = a.zahl("turn_speed", 10, 2000);
    kv.sichtweite = a.zahl("sight_range", 5, 1000);
    kv.kampfAbstand = a.zahl("combat_distance", 2, 200);
    kv.landungDauer = a.zahl("landing_duration", 0.1, 15);
    kv.landungHoehe = a.zahl("landing_height", 1, 100);
    kv.landungRadius = a.zahl("landing_radius", 0.5, 50);
    kv.landungSchaden = a.zahl("landing_damage", 0, 10000);
    kv.schaden = a.zahl("damage", 0, 10000);
    kv.feuerrate = a.zahl("fire_rate", 10, 3000);
    kv.feuerstoss = a.ganzzahl("burst_count", 1, 200);
    kv.feuerstossPause = a.zahl("burst_pause", 0.05, 60);
    kv.trefferNah = a.zahl("hit_near", 0, 1);
    kv.trefferFern = a.zahl("hit_far", 0, 1);
    kv.reichweite = a.zahl("range", 2, 200);
    kv.laserVorlauf = a.zahl("laser_windup", 0.1, 10);
    kv.laserSchaden = a.zahl("laser_damage", 0, 10000);
    kv.laserAbklingzeit = a.zahl("laser_cooldown", 0.5, 120);
    kv.laserReichweite = a.zahl("laser_range", 2, 200);
    kv.moerserAbklingzeit = a.zahl("moerser_abklingzeit", 0.5, 120);
    kv.moerserAnzahl = a.ganzzahl("moerser_anzahl", 1, 12);
    kv.moerserVorlauf = a.zahl("moerser_vorlauf", 0.2, 15);
    kv.moerserRadius = a.zahl("mortar_radius", 0.5, 30);
    kv.moerserSchaden = a.zahl("mortar_damage", 0, 10000);
    kv.fackelAbklingzeit = a.zahl("flare_cooldown", 0.5, 120);
    kv.raketeVorlauf = a.zahl("rocket_windup", 0.1, 10);
    kv.raketeSchaden = a.zahl("rocket_damage", 0, 10000);
    kv.raketeRadius = a.zahl("rocket_radius", 0.5, 30);
    kv.raketeAbklingzeit = a.zahl("rocket_cooldown", 0.5, 120);
    kv.raketeAnzahl = a.ganzzahl("rocket_count", 1, 6);
    kv.schildMax = a.zahl("shield_max", 1, 100000);
    kv.schildRegenSek = a.zahl("shield_regen_sec", 0, 10000);
    kv.ueberladungAbklingzeit = a.zahl("overload_cooldown", 0.5, 120);
    kv.ueberladungSchockSchaden = a.zahl("overload_shock_damage", 0, 10000);
    kv.ueberladungRadius = a.zahl("overload_radius", 0.5, 50);
    kv.stromausfallDauer = a.zahl("blackout_duration", 1, 120);
    kv.stromausfallAbklingzeit = a.zahl("blackout_cooldown", 1, 120);
    kv.napalmAbklingzeit = a.zahl("napalm_cooldown", 0.5, 120);
    kv.napalmDauer = a.zahl("napalm_duration", 0.5, 60);
    kv.napalmDps = a.zahl("napalm_dps", 0, 1000);
    kv.napalmLaenge = a.zahl("napalm_length", 1, 50);
    kv.napalmBreite = a.zahl("napalm_width", 0.5, 20);
    kv.sprungAbklingzeit = a.zahl("jump_cooldown", 0.5, 120);
    kv.sprungDauer = a.zahl("jump_duration", 0.1, 10);
    kv.sprungSchaden = a.zahl("jump_damage", 0, 10000);
    kv.sprungRadius = a.zahl("jump_radius", 0.5, 50);
    kv.modulRaketenHp = a.zahl("module_rockets_hp", 1, 100000);
    kv.modulLinksHp = a.zahl("module_left_hp", 1, 100000);
    kv.modulRechtsHp = a.zahl("module_right_hp", 1, 100000);
    kv.modulPanzerungHp = a.zahl("module_armor_hp", 1, 100000);
    kv.modulBruchBonusSchaden = a.zahl("module_break_bonus_damage", 0, 100000);
    kv.modulTaumel = a.zahl("module_stagger", 0, 30);
    kv.leibwaechterHpFaktor = a.zahl("bodyguard_hp_factor", 0.1, 1.0);
    kv.overdriveCooldownFaktor = a.zahl("overdrive_cooldown_factor", 0.2, 1.0);
    kv.xpKill = a.ganzzahl("xp_kill", 0, 1000000);
    kv.xpKopfschuss = a.ganzzahl("xp_headshot", 0, 1000000);
    kv.teamBonusXp = a.ganzzahl("team_bonus_xp", 0, 1000000);
    kv.buffWellen = a.ganzzahl("buff_waves", 1, 10);
    kv.buffSchadenFaktor = a.zahl("buff_damage_factor", 1.0, 5.0);
    kv.buffTempoFaktor = a.zahl("buff_speed_factor", 1.0, 3.0);
    kv.buffFeuerrateFaktor = a.zahl("buff_fire_rate_factor", 1.0, 3.0);
    kv.buffNachladeFaktor = a.zahl("buff_reload_factor", 0.2, 1.0);
    a.pruefeUnbekannte();
    if (fehler.empty() && kv.phase3Schwelle >= kv.phase2Schwelle) {
        fehler.push_back(d + ", [kommandant_vex]: phase3_schwelle muss kleiner sein als phase2_schwelle.");
    }
}

void leseWahrnehmung(const toml::table& datei, const std::string& d, WahrnehmungWerte& w,
                     std::vector<std::string>& fehler) {
    Abschnitt a(datei, d, "perception", fehler);
    w.entdeckungNah = a.zahl("detect_near", 0, 30);
    w.entdeckungFern = a.zahl("detect_far", 0, 60);
    w.entdeckungGeduckt = a.zahl("detect_crouch", 0.1, 10);
    w.entdeckungStill = a.zahl("detect_still", 0.1, 10);
    w.laserFaktor = a.zahl("laser_factor", 0.1, 20);
    w.laserSichtwinkel = a.zahl("laser_fov", 1, 360);
    w.hoerweiteSchuss = a.zahl("hearing_shot", 0, 1000);
    w.hoerweiteSprint = a.zahl("hearing_sprint", 0, 1000);
    w.hoerweiteGehen = a.zahl("hearing_walk", 0, 1000);
    w.hoerweiteGeduckt = a.zahl("hearing_crouch", 0, 1000);
    w.hoerweiteExplosion = a.zahl("hearing_explosion", 0, 1000);
    w.suchradius = a.zahl("suchradius", 1, 200);
    w.kontaktNach = a.zahl("contact_delay", 1, 6000);
    w.lampeReichweite = a.zahl("light_range", 0, 100);
    w.lampeWinkel = a.zahl("light_angle", 0, 90);
    w.lampeMax = a.zahl("light_max", 0, 60);
    w.lampeTrefferFaktor = a.zahl("light_hit_factor", 0, 1);
    a.pruefeUnbekannte();
}

void leseVerhalten(const toml::table& datei, const std::string& d, VerhaltenWerte& v,
                   std::vector<std::string>& fehler) {
    Abschnitt a(datei, d, "behavior", fehler);
    v.deckungRadius = a.zahl("cover_radius", 1, 200);
    v.flankeChance = a.zahl("flank_chance", 0, 1);
    v.lugenMin = a.zahl("peek_min", 0.1, 60);
    v.lugenMax = a.zahl("peek_max", 0.1, 60);
    v.versteckenMin = a.zahl("hide_min", 0.1, 60);
    v.versteckenMax = a.zahl("hide_max", 0.1, 60);
    v.nachKontaktSuchen = a.zahl("search_after_contact", 0, 600);
    a.pruefeUnbekannte();
    if (fehler.empty() && (v.lugenMin > v.lugenMax || v.versteckenMin > v.versteckenMax)) {
        fehler.push_back(d + ", [verhalten]: Die Mindestzeit darf nicht größer sein als die Höchstzeit.");
    }
}

void leseGegnerGranate(const toml::table& datei, const std::string& d, GegnerGranatenWerte& gg,
                       std::vector<std::string>& fehler) {
    Abschnitt a(datei, d, "enemy_grenade", fehler);
    gg.schaden = a.zahl("damage", 0, 100000);
    gg.radius = a.zahl("radius", 0.5, 50);
    gg.zuender = a.zahl("detonator", 0.2, 30);
    gg.wurfMin = a.zahl("throw_min", 0, 200);
    gg.wurfMax = a.zahl("throw_max", 1, 200);
    gg.sperre = a.zahl("suppress_duration", 0, 6000);
    gg.abstandGlobal = a.zahl("global_cooldown", 0, 6000);
    gg.versteckt = a.zahl("hidden", 0, 600);
    a.pruefeUnbekannte();
}

void leseBeute(const toml::table& datei, const std::string& d, BeuteWerte& b, std::vector<std::string>& fehler) {
    Abschnitt a(datei, d, "loot", fehler);
    b.platteChance = a.zahl("plate_chance", 0, 1);
    b.magazinChance = a.zahl("ammo_chance", 0, 1);
    b.liegt = a.zahl("lying_down", 1, 6000);
    b.seltenChance = a.optZahl("rare_chance", 0, 1, 0.06f);
    b.epischChance = a.optZahl("epic_chance", 0, 1, 0.03f);
    b.legendaerChance = a.optZahl("legendary_chance", 0, 1, 0.012f);
    b.buffDauer = a.optZahl("buff_duration", 1, 600, 45.0f);
    b.schadenBuffFaktor = a.optZahl("damage_buff_factor", 1, 5, 1.25f);
    b.tempoBuffFaktor = a.optZahl("speed_buff_factor", 1, 3, 1.20f);
    b.nachladeBuffFaktor = a.optZahl("reload_buff_factor", 0.2, 1, 0.80f);
    a.pruefeUnbekannte();
}

void lesePuppe(const toml::table& datei, const std::string& d, PuppenWerte& pu, std::vector<std::string>& fehler) {
    Abschnitt p(datei, d, "dummy", fehler);
    pu.gesundheit = p.zahl("health", 1, 100000);
    pu.panzerFaktor = p.zahl("armor_factor", 0.01, 1);
    pu.wiederkehrNach = p.zahl("reappear_delay", 0.2, 600);
    p.pruefeUnbekannte();
}

void leseSoldat(const toml::table& datei, const std::string& d, SoldatWerte& g, std::vector<std::string>& fehler) {
    Abschnitt a(datei, d, "soldier", fehler);
    g.gesundheit = a.zahl("health", 1, 100000);
    g.laufTempo = a.zahl("walk_speed", 0, 20);
    g.rennTempo = a.zahl("run_speed", 0, 20);
    g.sichtweite = a.zahl("sight_range", 1, 1000);
    g.sichtwinkel = a.zahl("sight_angle", 1, 360);
    g.nahbereich = a.zahl("near_range", 0, 100);
    g.reaktionszeit = a.zahl("reaction_time", 0, 30);
    g.vergessenNach = a.zahl("forget_after", 0, 600);
    g.drehTempo = a.zahl("turn_speed", 10, 3600);
    g.schaden = a.zahl("damage", 0, 100000);
    g.feuerrate = a.zahl("fire_rate", 10, 3000);
    g.feuerstoss = a.ganzzahl("burst_count", 1, 100);
    g.feuerstossPause = a.zahl("burst_pause", 0.05, 60);
    g.trefferNah = a.zahl("hit_near", 0, 1);
    g.trefferFern = a.zahl("hit_far", 0, 1);
    g.trefferBewegung = a.zahl("hit_moving", 0, 1);
    g.anzahl = a.ganzzahl("count", 0, 40);
    g.wiederkehrNach = a.zahl("reappear_delay", 0.5, 600);
    g.xpKill = a.ganzzahl("xp_kill", 0, 1000000);
    g.xpKopfschuss = a.ganzzahl("xp_headshot", 0, 1000000);
    a.pruefeUnbekannte();
}

} // namespace

void leseGegner(const toml::table& datei, Werte& werte, std::vector<std::string>& fehler) {
    const std::string d = DATEIEN[2];
    pruefeAbschnitte(datei, d,
                     {"soldier", "dummy", "rushers", "heavy", "juggernaut", "infiltrator", "grenadier", "sniper",
                      "bomber", "shieldbearers", "pyro", "phantom", "technician", "commander_vex",
                      "perception", "behavior", "enemy_grenade", "loot"},
                     fehler);
    leseStuermer(datei, d, werte.stuermer, fehler);
    leseGepanzerter(datei, d, werte.gepanzerter, fehler);
    leseJuggernaut(datei, d, werte.juggernaut, fehler);
    leseInfiltrator(datei, d, werte.infiltrator, fehler);
    leseGrenadier(datei, d, werte.grenadier, fehler);
    leseSniper(datei, d, werte.sniper, fehler);
    leseBomber(datei, d, werte.bomber, fehler);
    leseSchildtraeger(datei, d, werte.schildtraeger, fehler);
    lesePyromane(datei, d, werte.pyromane, fehler);
    lesePhantom(datei, d, werte.phantom, fehler);
    leseTechniker(datei, d, werte.techniker, fehler);
    leseKommandantVex(datei, d, werte.kommandantVex, fehler);
    leseWahrnehmung(datei, d, werte.wahrnehmung, fehler);
    leseVerhalten(datei, d, werte.verhalten, fehler);
    leseGegnerGranate(datei, d, werte.gegnerGranate, fehler);
    leseBeute(datei, d, werte.beute, fehler);
    lesePuppe(datei, d, werte.puppe, fehler);
    leseSoldat(datei, d, werte.soldat, fehler);
}

} // namespace milly::werte_intern
