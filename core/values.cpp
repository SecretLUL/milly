#include "core/values_internal.h"

#include "core/game_state.h" // Medaillen-Kennungen für player.toml [medaillen]

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>

namespace milly {

namespace {

using werte_intern::Abschnitt;
using werte_intern::DATEI_ANZAHL;
using werte_intern::DATEIEN;
using werte_intern::DATEIEN_IN_PRUEFSUMME;
using werte_intern::leseFarbe;
using werte_intern::pruefeAbschnitte;

void leseAusruestung(const toml::table& datei, Werte& w, std::vector<std::string>& fehler) {
    const std::string d = DATEIEN[0];
    {
        Abschnitt a(datei, d, "armor", fehler);
        w.panzer.platten = a.ganzzahl("plates", 0, 10);
        w.panzer.punkteProPlatte = a.zahl("points_per_plate", 1, 10000);
        w.panzer.ersatzStart = a.ganzzahl("reserve_start", 0, 100);
        w.panzer.ersatzMax = a.ganzzahl("reserve_max", 0, 100);
        w.panzer.einsetzenDauer = a.zahl("insert_duration", 0.05, 30);
        a.pruefeUnbekannte();
        if (fehler.empty() && w.panzer.ersatzStart > w.panzer.ersatzMax) {
            fehler.push_back(d + ", [panzerung]: ersatz_start darf nicht größer sein als ersatz_max.");
        }
    }
    {
        Abschnitt a(datei, d, "knife", fehler);
        w.messer.schaden = a.zahl("damage", 0, 100000);
        w.messer.reichweite = a.zahl("range", 0.5, 10);
        w.messer.ausfallReichweite = a.zahl("lunge_range", 0.5, 10);
        w.messer.dauer = a.zahl("duration", 0.1, 5);
        w.messer.trefferNach = a.zahl("hit_delay", 0.0, 5);
        w.messer.rueckseiteWinkel = a.zahl("backstab_angle", 0, 180);
        w.messer.ausgeruestetTempoFaktor = a.optZahl("equipped_speed_factor", 0.5, 2.5, 1.15f);
        w.messer.ausgeruestetRutschFaktor = a.optZahl("equipped_slide_factor", 0.5, 2.5, 1.08f);
        w.messer.ziehen = a.optZahl("draw_time", 0.05, 3.0, 0.28f);
        w.messer.schnellDauer = a.optZahl("quick_duration", 0.1, 5.0, 0.34f);
        w.messer.schnellTrefferNach = a.optZahl("quick_hit_delay", 0.0, 5.0, 0.11f);
        w.messer.schnellSchaden = a.optZahl("quick_damage", 0, 100000, 110.0f);
        w.messer.schnellReichweite = a.optZahl("quick_range", 0.5, 10.0, 2.3f);
        w.messer.schwerDauer = a.optZahl("heavy_duration", 0.1, 5.0, 0.56f);
        w.messer.schwerTrefferNach = a.optZahl("heavy_hit_delay", 0.0, 5.0, 0.17f);
        w.messer.schwerSchaden = a.optZahl("heavy_damage", 0, 100000, 180.0f);
        w.messer.schwerReichweite = a.optZahl("heavy_range", 0.5, 10.0, 3.1f);
        a.pruefeUnbekannte();
        if (fehler.empty() && w.messer.trefferNach >= w.messer.dauer) {
            fehler.push_back(d + ", [messer]: treffer_nach muss kleiner sein als dauer.");
        }
        if (fehler.empty() && w.messer.schnellTrefferNach >= w.messer.schnellDauer) {
            fehler.push_back(d + ", [messer]: schnell_treffer_nach muss kleiner sein als schnell_dauer.");
        }
        if (fehler.empty() && w.messer.schwerTrefferNach >= w.messer.schwerDauer) {
            fehler.push_back(d + ", [messer]: schwer_treffer_nach muss kleiner sein als schwer_dauer.");
        }
    }
    {
        Abschnitt a(datei, d, "ammo", fehler);
        w.munition.granatwerferReserve = a.ganzzahl("grenade_launcher_reserve", 0, 1000);
        w.munition.schrotReserve = a.ganzzahl("buckshot_reserve", 0, 1000);
        a.pruefeUnbekannte();
    }
    // M5a: Serien und Medaillen.
    {
        Abschnitt a(datei, d, "streaks", fehler);
        w.serien.fenster = a.zahl("window", 0.1, 30);
        w.serien.xpDoppel = a.ganzzahl("xp_double", 0, 100000);
        w.serien.xpDreifach = a.ganzzahl("xp_triple", 0, 100000);
        w.serien.xpVierfach = a.ganzzahl("xp_quad", 0, 100000);
        w.serien.xpRampage = a.ganzzahl("xp_rampage", 0, 100000);
        w.serien.xpUnaufhaltsam = a.ganzzahl("xp_unstoppable", 0, 100000);
        a.pruefeUnbekannte();
    }
    {
        static_assert(MEDAILLEN_ANZAHL == 33, "MedaillenWerte::xp Groesse pruefen");
        Abschnitt a(datei, d, "medals", fehler);
        w.medaillen.weitschussAb = a.zahl("long_shot_min", 1, 1000);
        w.medaillen.messersSchneideUnter = a.zahl("knife_edge_max", 1, 1000);
        w.medaillen.blitzschussBis = a.optZahl("snapshot_max", 0.05, 10, 0.65f);
        w.medaillen.schnellzieherBis = a.optZahl("quick_draw_max", 0.1, 15, 2.0f);
        w.medaillen.entschaerftUnter = a.optZahl("defused_max", 0.5, 50, 5.0f);
        w.medaillen.todVonObenAb = a.optZahl("death_from_above_min", 0.5, 50, 3.0f);
        w.medaillen.parkourBis = a.optZahl("parkour_max", 0.1, 15, 2.5f);
        w.medaillen.feuertaufeFenster = a.optZahl("firebug_window", 0.5, 30, 4.0f);
        w.medaillen.nachtjaegerKills = a.ganzzahl("night_hunter_kills", 1, 100);
        for (int m = 0; m < MEDAILLEN_ANZAHL; ++m) {
            const std::string schluessel = std::string("xp_") + medaillenKennung(static_cast<Medaille>(m));
            w.medaillen.xp[static_cast<std::size_t>(m)] = a.ganzzahl(schluessel.c_str(), 0, 100000);
        }
        a.pruefeUnbekannte();
    }
    if (datei.contains("coop")) {
        Abschnitt a(datei, d, "coop", fehler);
        KoopWerte& kp = w.koop;
        kp.aufhebSchutzDauer = a.zahl("revive_shield_duration", 0, 30);
        kp.aufhebSchutzFaktor = a.zahl("revive_shield_factor", 0, 1);
        kp.assistMinSchadenAnteil = a.zahl("assist_min_damage_share", 0.01, 1);
        kp.assistXp = a.ganzzahl("assist_xp", 0, 100000);
        kp.retterFenster = a.zahl("savior_window", 0.1, 30);
        kp.retterXp = a.ganzzahl("savior_xp", 0, 100000);
        kp.sanitaeterXp = a.ganzzahl("medic_xp", 0, 100000);
        a.pruefeUnbekannte();
    }
    if (datei.contains("field_equipment")) {
        Abschnitt a(datei, d, "field_equipment", fehler);
        FeldAusruestungWerte& fa = w.feld;
        fa.cooldownMunition = a.zahl("cooldown_ammo", 1, 600);
        fa.cooldownPlatten = a.zahl("cooldown_plates", 1, 600);
        fa.cooldownSanitaeter = a.optZahl("cooldown_medic", 1, 600, 80.0f);
        fa.cooldownSpezialMagazin = a.optZahl("cooldown_special_mag", 1, 600, 60.0f);
        fa.cooldownAdrenalin = a.optZahl("cooldown_adrenaline", 1, 900, 150.0f);
        fa.killBonus = a.zahl("kill_bonus", 0, 60);
        fa.aufhebenBonus = a.zahl("revive_bonus", 0, 60);
        fa.startLadung = a.zahl("start_charge", 0, 1);
        fa.dauer = a.zahl("duration", 5, 600);
        fa.ladungen = a.ganzzahl("charges", 1, 20);
        fa.reichweite = a.zahl("range", 0.5, 10);
        fa.plattenBonus = a.ganzzahl("plates_bonus", 0, 10);
        a.pruefeUnbekannte();
    }
    if (datei.contains("killstreaks")) {
        Abschnitt a(datei, d, "killstreaks", fehler);
        KillstreakWerte& ks = w.killstreaks;
        ks.uavKills = a.ganzzahl("uav_kills", 1, 100);
        ks.uavDauer = a.zahl("uav_duration", 2, 120);
        ks.moerserKills = a.ganzzahl("mortar_kills", 1, 100);
        ks.moerserSalven = a.ganzzahl("mortar_salvos", 1, 20);
        ks.moerserDauer = a.zahl("mortar_duration", 0.5, 30);
        ks.moerserVorwarnung = a.zahl("mortar_warning", 0.2, 10);
        ks.moerserStreuung = a.zahl("mortar_spread", 0.5, 40);
        ks.moerserSchaden = a.zahl("mortar_damage", 1, 10000);
        ks.moerserRadius = a.zahl("mortar_radius", 0.5, 30);
        ks.overdriveKills = a.ganzzahl("overdrive_kills", 1, 100);
        ks.overdriveDauer = a.zahl("overdrive_duration", 2, 120);
        ks.overdriveSchadenFaktor = a.zahl("overdrive_damage_factor", 1, 5);
        ks.overdriveTempoFaktor = a.zahl("overdrive_speed_factor", 1, 3);
        ks.overdriveFeuerrateFaktor = a.optZahl("overdrive_fire_rate_factor", 1, 3, 1.25f);
        a.pruefeUnbekannte();
    }
    // --- Grundgerüst 29.11.2026: je Feature ein eigener Abschnitt (fehlt einer, gelten die Standardwerte aus values.h) ---
    // Gruppe „feld“
    if (datei.contains("field_medic")) {
        Abschnitt a(datei, d, "field_medic", fehler);
        SanitaeterWerte& sw = w.sanitaeter;
        sw.radius = a.zahl("radius", 0.5, 30);
        sw.dauer = a.zahl("duration", 1, 300);
        sw.heilungProSek = a.zahl("heal_per_sec", 0, 1000);
        sw.aufhebenFaktor = a.zahl("revive_factor", 0.05, 1);
        sw.stationHp = a.zahl("station_hp", 0, 100000);
        sw.explosionSchaden = a.optZahl("explosion_damage", 0, 100000, 160.0f);
        a.pruefeUnbekannte();
    }
    if (datei.contains("field_special_mag")) {
        Abschnitt a(datei, d, "field_special_mag", fehler);
        SpezialMagazinWerte& sm = w.spezialMagazin;
        sm.schadenFaktor = a.zahl("damage_factor", 1, 5);
        sm.helmDurchschlag = a.zahl("helmet_penetration", 0, 1);
        sm.panzerDurchschlag = a.zahl("armor_penetration", 0, 1);
        sm.magazine = a.ganzzahl("magazine", 1, 10);
        a.pruefeUnbekannte();
    }
    if (datei.contains("field_adrenaline")) {
        Abschnitt a(datei, d, "field_adrenaline", fehler);
        AdrenalinWerte& ad = w.adrenalin;
        ad.hpAnteil = a.zahl("hp_share", 0.05, 1);
        ad.unverwundbar = a.zahl("invulnerable", 0, 10);
        ad.aufstehDauer = a.zahl("self_revive_duration", 0, 5);
        a.pruefeUnbekannte();
    }
    // Gruppe „luftschlag“
    if (datei.contains("ks_jammer_pulse")) {
        Abschnitt a(datei, d, "ks_jammer_pulse", fehler);
        StoerImpulsWerte& si = w.killstreaks.stoerImpuls;
        si.kills = a.ganzzahl("kills", 1, 100);
        si.vorwarnung = a.zahl("warning_time", 0, 10);
        si.stunDauer = a.zahl("stun_duration", 0, 10);
        si.debuffDauer = a.zahl("debuff_duration", 0, 120);
        si.genauigkeitFaktor = a.zahl("accuracy_factor", 0, 1);
        si.tempoFaktor = a.zahl("speed_factor", 0.1, 1);
        si.bossFaktor = a.zahl("boss_factor", 0, 1);
        a.pruefeUnbekannte();
    }
    if (datei.contains("ks_napalm")) {
        Abschnitt a(datei, d, "ks_napalm", fehler);
        NapalmWerte& na = w.killstreaks.napalm;
        na.kills = a.ganzzahl("kills", 1, 100);
        na.laenge = a.zahl("length", 2, 80);
        na.breite = a.zahl("width", 1, 30);
        na.dauer = a.zahl("duration", 1, 60);
        na.schadenProSek = a.zahl("damage_per_sec", 0, 5000);
        na.vorwarnung = a.zahl("warning_time", 0, 10);
        na.zielReichweite = a.zahl("ziel_reichweite", 5, 300);
        na.spielerSchadenFaktor = a.zahl("player_damage_factor", 0, 1);
        a.pruefeUnbekannte();
    }
    // Gruppe „geschuetz“
    if (datei.contains("ks_sentry")) {
        Abschnitt a(datei, d, "ks_sentry", fehler);
        SpielerSentryWerte& se = w.killstreaks.sentry;
        se.kills = a.ganzzahl("kills", 1, 100);
        se.dauer = a.zahl("duration", 1, 600);
        se.schuss = a.ganzzahl("ammo", 1, 5000);
        se.schaden = a.zahl("damage", 0, 10000);
        se.feuerrate = a.zahl("fire_rate", 1, 6000);
        se.reichweite = a.zahl("range", 1, 200);
        se.schwenkTempo = a.zahl("turn_speed", 1, 3600);
        se.streuung = a.zahl("spread", 0, 30);
        se.hp = a.zahl("hp", 1, 100000);
        se.aufbauZeit = a.zahl("deploy_time", 0, 10);
        se.aufstellAbstand = a.zahl("deploy_distance", 0.8, 3);
        se.gegnerTrefferNah = a.zahl("enemy_hit_near", 0, 1);
        se.gegnerTrefferFern = a.zahl("enemy_hit_far", 0, 1);
        se.gegnerReichweite = a.zahl("enemy_range", 0, 200);
        a.pruefeUnbekannte();
    }
    if (datei.contains("ks_drones")) {
        Abschnitt a(datei, d, "ks_drones", fehler);
        JaegerDrohnenWerte& dr = w.killstreaks.drohnen;
        dr.kills = a.ganzzahl("kills", 1, 100);
        dr.anzahl = a.ganzzahl("count", 1, 3); // höchstens 3 (Netz-Obergrenze MAX_JAEGER_DROHNEN je Spieler)
        dr.tempo = a.zahl("speed", 1, 80);
        dr.sprengRadius = a.zahl("blast_radius", 0.5, 30);
        dr.sprengSchaden = a.zahl("blast_damage", 0, 100000);
        dr.lebensdauer = a.zahl("lifetime", 1, 120);
        dr.startAbstand = a.zahl("start_abstand", 0, 5);
        dr.suchRadius = a.zahl("search_radius", 1, 300);
        dr.flugHoehe = a.zahl("flight_height", 0.6, 2.0);
        dr.zuenderAbstand = a.zahl("zuender_abstand", 0.3, 5);
        dr.prioSniper = a.zahl("prio_sniper", 0, 100);
        dr.prioGrenadier = a.zahl("prio_grenadier", 0, 100);
        dr.prioHvt = a.zahl("prio_hvt", 0, 100);
        dr.prioBoss = a.zahl("prio_boss", 0, 100);
        dr.prioGruppe = a.zahl("prio_group", 0, 100);
        a.pruefeUnbekannte();
    }
    // Gruppe „juggernaut“
    if (datei.contains("ks_juggernaut")) {
        Abschnitt a(datei, d, "ks_juggernaut", fehler);
        JuggernautAnzugWerte& ja = w.killstreaks.juggernaut;
        ja.kills = a.ganzzahl("kills", 1, 100);
        ja.munition = a.ganzzahl("ammo", 1, 5000);
        ja.schaden = a.zahl("damage", 0, 10000);
        ja.feuerrate = a.zahl("fire_rate", 1, 6000);
        ja.anlaufZeit = a.zahl("spinup_time", 0, 5);
        ja.streuung = a.zahl("spread", 0, 30);
        ja.bonusPanzerung = a.zahl("bonus_armor", 0, 100000);
        ja.tempoFaktor = a.zahl("speed_factor", 0.1, 2);
        ja.schadenFaktor = a.zahl("damage_factor", 0, 1);
        ja.dauer = a.zahl("duration", 0, 600);
        // Welle 2 (Gruppe „juggernaut“)
        ja.anlegeZeit = a.zahl("ads_time", 0, 5);
        ja.auslaufZeit = a.zahl("spindown_time", 0.05, 5);
        ja.kopfFaktor = a.zahl("head_factor", 0, 10);
        ja.gliederFaktor = a.zahl("limb_factor", 0, 5);
        ja.reichweiteVoll = a.zahl("range_full", 0, 1000);
        ja.reichweiteMin = a.zahl("range_min", 0, 2000);
        ja.schadenMinFaktor = a.zahl("damage_min_factor", 0, 1);
        ja.leuchtspurJede = a.ganzzahl("tracer_every", 0, 100);
        if (ja.reichweiteMin < ja.reichweiteVoll) {
            fehler.push_back(d + ": [ks_juggernaut] reichweite_min muss >= reichweite_voll sein");
        }
        a.pruefeUnbekannte();
    }
    // Gleichstände bei den Kill-Zahlen machen zwei Plätze gleichzeitig bereit; das ist erlaubt, aber nie gewollt.
    {
        std::array<int, KILLSTREAK_ANZAHL> kills{};
        for (int i = 0; i < KILLSTREAK_ANZAHL; ++i) kills[static_cast<std::size_t>(i)] = killstreakKills(w.killstreaks, static_cast<KillstreakArt>(i));
        for (int i = 0; i < KILLSTREAK_ANZAHL; ++i) {
            for (int j = i + 1; j < KILLSTREAK_ANZAHL; ++j) {
                if (kills[static_cast<std::size_t>(i)] == kills[static_cast<std::size_t>(j)]) {
                    fehler.push_back(d + ": Killserien \"" + killstreakKennung(static_cast<KillstreakArt>(i)) + "\" und \"" +
                                     killstreakKennung(static_cast<KillstreakArt>(j)) + "\" brauchen gleich viele Kills (" +
                                     std::to_string(kills[static_cast<std::size_t>(i)]) + ")");
                }
            }
        }
    }
}

void leseSpieler(const toml::table& datei, SpielerWerte& s, std::vector<std::string>& fehler) {
    const std::string d = DATEIEN[0];
    pruefeAbschnitte(datei, d,
                     {"movement", "slide", "mantle", "body", "health", "armor", "knife", "ammo", "streaks",
                      "medals", "coop", "field_equipment", "killstreaks",
                      // Grundgerüst 29.11.2026: je Feature ein eigener Abschnitt
                      "field_medic", "field_special_mag", "field_adrenaline", "ks_jammer_pulse", "ks_napalm",
                      "ks_sentry", "ks_drones", "ks_juggernaut"},
                     fehler);
    {
        Abschnitt a(datei, d, "movement", fehler);
        s.laufTempo = a.zahl("walk_speed", 0.5, 30);
        s.sprintTempo = a.zahl("sprint_speed", 0.5, 40);
        s.duckTempo = a.zahl("crouch_speed", 0.2, 30);
        s.zielTempoFaktor = a.zahl("ads_speed_factor", 0.1, 1.0);
        s.beschleunigung = a.zahl("acceleration", 1, 1000);
        s.bremsen = a.zahl("deceleration", 1, 1000);
        s.luftSteuerung = a.zahl("air_control", 0, 1000);
        s.sprungHoehe = a.zahl("jump_height", 0.1, 10);
        s.schwerkraft = a.zahl("gravity", 1, 100);
        a.pruefeUnbekannte();
    }
    {
        Abschnitt a(datei, d, "slide", fehler);
        s.rutschMindestTempo = a.zahl("min_speed", 0.5, 40);
        s.rutschStartTempo = a.zahl("start_speed", 0.5, 60);
        s.rutschReibung = a.zahl("friction", 0.1, 200);
        s.rutschEndeTempo = a.zahl("end_speed", 0.1, 40);
        s.rutschAbklingzeit = a.zahl("cooldown", 0, 10);
        a.pruefeUnbekannte();
    }
    {
        Abschnitt a(datei, d, "mantle", fehler);
        s.kletterMinHoehe = a.zahl("min_height", 0.2, 3);
        s.kletterMaxHoehe = a.zahl("max_height", 0.3, 5);
        s.kletterReichweite = a.zahl("range", 0.1, 3);
        s.kletterDauer = a.zahl("duration", 0.05, 3);
        a.pruefeUnbekannte();
    }
    {
        Abschnitt a(datei, d, "body", fehler);
        s.radius = a.zahl("radius", 0.15, 1.0);
        s.hoeheStehend = a.zahl("standing_height", 1.0, 2.5);
        s.hoeheGeduckt = a.zahl("crouch_height", 0.75, 2.0);
        s.augenhoeheStehend = a.zahl("standing_eye_height", 0.8, 2.4);
        s.augenhoeheGeduckt = a.zahl("crouch_eye_height", 0.4, 2.0);
        s.duckDauer = a.zahl("crouch_duration", 0.02, 2);
        a.pruefeUnbekannte();
    }
    {
        Abschnitt a(datei, d, "health", fehler);
        s.gesundheitMax = a.zahl("max", 1, 100000);
        s.regenerationVerzoegerung = a.zahl("regen_delay", 0, 600);
        s.regenerationProSekunde = a.zahl("regen_per_second", 0, 100000);
        s.neustartNachTod = a.zahl("respawn_delay", 0.2, 60);
        a.pruefeUnbekannte();
    }
    // Zusammenhänge, die sonst zu seltsamem Verhalten führen würden.
    if (fehler.empty()) {
        if (s.hoeheGeduckt >= s.hoeheStehend) fehler.push_back(d + ": hoehe_geduckt muss kleiner sein als hoehe_stehend.");
        if (s.hoeheGeduckt < 2.0f * s.radius + 0.05f) fehler.push_back(d + ": hoehe_geduckt muss größer sein als zweimal radius.");
        if (s.augenhoeheStehend >= s.hoeheStehend) fehler.push_back(d + ": augenhoehe_stehend muss unter hoehe_stehend liegen.");
        if (s.augenhoeheGeduckt >= s.hoeheGeduckt) fehler.push_back(d + ": augenhoehe_geduckt muss unter hoehe_geduckt liegen.");
        if (s.kletterMinHoehe >= s.kletterMaxHoehe) fehler.push_back(d + ": Beim Klettern muss min_hoehe kleiner sein als max_hoehe.");
        if (s.rutschEndeTempo >= s.rutschStartTempo) fehler.push_back(d + ": Beim Rutschen muss ende_tempo kleiner sein als start_tempo.");
    }
}

// Liest eine Waffe aus weapons.toml (Abschnitt nach Waffenklasse, z. B. [mp]).
void leseEineWaffe(const toml::table& datei, const std::string& d, WaffenKlasse klasse, WaffenWerte& w,
                   std::vector<std::string>& fehler) {
    const char* name = waffenKennung(klasse);
    Abschnitt a(datei, d, name, fehler);
    w.klasse = klasse;
    w.name = a.text("name");
    w.schaden = a.zahl("damage", 0, 100000);
    w.kopfFaktor = a.zahl("head_factor", 0, 100);
    w.koerperFaktor = a.zahl("body_factor", 0, 100);
    w.gliederFaktor = a.zahl("limb_factor", 0, 100);
    w.reichweiteVoll = a.zahl("range_full", 0, 10000);
    w.reichweiteMin = a.zahl("range_min", 0, 10000);
    w.schadenMinFaktor = a.zahl("damage_min_factor", 0, 1);
    w.feuerrate = a.zahl("fire_rate", 10, 3000);
    w.magazin = a.ganzzahl("magazine", 1, 1000);
    w.nachladezeit = a.zahl("reload_time", 0.05, 30);
    w.zielzeit = a.zahl("ads_time", 0.02, 5);
    w.sprintZuSchuss = a.zahl("sprint_to_fire", 0, 5);
    w.laufTempoFaktor = a.zahl("move_speed_factor", 0.1, 2);
    w.zielSichtfeld = a.zahl("ads_fov", 0.1, 1);
    w.zielEmpfindlichkeit = a.zahl("ads_sensitivity", 0.05, 2);
    w.streuungHuefte = a.zahl("hip_spread", 0, 45);
    w.streuungZiel = a.zahl("ads_spread", 0, 45);
    w.streuungBewegung = a.zahl("move_spread", 0, 45);
    w.streuungLuft = a.zahl("air_spread", 0, 45);
    w.rueckstossHoch = a.zahl("recoil_up", 0, 20);
    w.rueckstossSeite = a.zahl("recoil_side", 0, 20);
    w.rueckstossZielFaktor = a.zahl("recoil_ads_factor", 0, 5);
    w.rueckstossErholung = a.zahl("recoil_recovery", 0.1, 100);
    w.rueckstossTempo = a.zahl("recoil_speed", 1, 200);
    w.kameraRuck = a.zahl("camera_kick", 0, 10);
    w.rueckstossMuster = a.muster("recoil_pattern");
    w.gewichtKg = a.zahl("weight_kg", 0, 100);
    w.lautstaerke = a.zahl("loudness", 0, 10);
    w.durchschlag = a.zahl("penetration", 0, 10);
    w.durchschlagSchadenFaktor = a.zahl("durchschlag_schaden_faktor", 0, 1);
    // M4
    w.ziehen = a.zahl("draw_time", 0.05, 5);
    w.reserveMagazine = a.ganzzahl("reserve_magazines", 0, 100);
    w.automatisch = a.optSchalter("automatic", true);
    w.kugeln = static_cast<int>(a.optZahl("pellets", 1, 64, 1.0f) + 0.5f);
    w.schrotStreuung = a.optZahl("pellet_spread", 0, 45);
    w.pumpe = a.optSchalter("pump");
    w.einzelnNachladen = a.optSchalter("single_reload");
    w.nachladenLeer = a.optZahl("reload_empty", 0, 10);
    // Sniper-Einschub: fest eingebaute Optik (die L115A3 hat ein Zielfernrohr statt Kimme und Korn), Wackeln im
    // Visier, Durchschuss durch Gegner.
    const std::string grundOptik = a.optText("base_optic");
    if (grundOptik == "scope") w.optik = OptikArt::Zielfernrohr;
    else if (grundOptik == "red_dot") w.optik = OptikArt::Rotpunkt;
    else if (grundOptik == "holo") w.optik = OptikArt::Holo;
    else if (grundOptik == "thermal") w.optik = OptikArt::Waermebild;
    else if (!grundOptik.empty()) a.fehler("Unbekannte grund_optik \"" + grundOptik + "\". Es gibt: rotpunkt, holo, zielfernrohr, waermebild.");
    w.zoom = a.optZahl("base_zoom", 0, 40);
    if (w.optik == OptikArt::Zielfernrohr && w.zoom <= 0.0f) a.fehler("Zu grund_optik = \"scope\" gehört grund_zoom.");
    w.wackeln = a.optZahl("sway", 0, 10);
    w.durchschussGegner = static_cast<int>(a.optZahl("penetration_enemies", 0, 5) + 0.5f);
    w.durchschussFaktor = a.optZahl("penetration_factor", 0, 1, 1.0f);
    // Projektilwaffen (M32 GL, Taktische Armbrust): Granate oder Bolzen fliegt im Bogen.
    w.projektil = a.optSchalter("projectile");
    w.ohneKammer = a.optSchalter("no_chamber");
    const std::string pWirkung = a.optText("projectile_effect");
    if (pWirkung.empty() || pWirkung == "explosion") w.projektilWirkung = ProjektilWirkung::Explosion;
    else if (pWirkung == "bolzen") w.projektilWirkung = ProjektilWirkung::Bolzen;
    else if (pWirkung == "explosive_bolt") w.projektilWirkung = ProjektilWirkung::Sprengbolzen;
    else if (pWirkung == "flash_bolt") w.projektilWirkung = ProjektilWirkung::Blendbolzen;
    else if (pWirkung == "smoke_bolt") w.projektilWirkung = ProjektilWirkung::Rauchbolzen;
    else if (pWirkung == "rakete") w.projektilWirkung = ProjektilWirkung::Rakete;
    else a.fehler("Unbekannte projektil_wirkung \"" + pWirkung + "\". Es gibt: explosion, bolzen, sprengbolzen, blendbolzen, rauchbolzen, rakete.");
    w.projektilTempo = a.optZahl("projectile_speed", 5, 300, 55.0f);
    w.projektilSchwerkraft = a.optZahl("projectile_gravity", 0, 100, 9.81f);
    w.explosionsRadius = a.optZahl("explosion_radius", 0, 50, 0.0f);
    w.projektilZuender = a.optZahl("projectile_fuse", 0, 10, 0.0f);
    w.eigenschadenFaktor = a.optZahl("self_damage_factor", 0, 5, 0.6f);
    // Serienmäßiger Panzer-Durchschlag (z. B. P90 5,7x28 mm).
    w.schadenGepanzertFaktor = a.optZahl("armored_damage_factor", 0.1, 5.0, 1.0f);
    // Fest verbauter Schalldämpfer / lautlose Waffe (z. B. AS VAL, Taktische Armbrust): kein Mündungsfeuer.
    w.schalldaempfer = a.optSchalter("base_silencer");
    if (w.schalldaempfer) w.muendungsfeuerFaktor = 0.0f;
    w.gewichtGesamt = w.gewichtKg;
    a.pruefeUnbekannte();
    if (w.reichweiteMin < w.reichweiteVoll) {
        fehler.push_back(d + ", [" + name + "]: reichweite_min darf nicht kleiner sein als reichweite_voll.");
    }
    if (w.kugeln > 1 && w.schrotStreuung <= 0.0f) {
        fehler.push_back(d + ", [" + name + "]: Mit mehreren Kugeln pro Schuss braucht es schrot_streuung.");
    }
    if (w.projektil && (w.projektilWirkung == ProjektilWirkung::Explosion || w.projektilWirkung == ProjektilWirkung::Rakete) &&
        w.explosionsRadius <= 0.0f) {
        fehler.push_back(d + ", [" + name + "]: Eine Projektilwaffe braucht explosions_radius > 0.");
    }
}

void leseWaffen(const toml::table& datei, Werte& werte, std::vector<std::string>& fehler) {
    const std::string d = DATEIEN[1];
    pruefeAbschnitte(datei, d,
                     {"assault_rifle", "smg", "shotgun", "pistol", "sniper_rifle", "lmg", "grenade_launcher", "dmr",
                      "assault_rifle_silenced", "deagle", "revolver", "aa12", "p90", "vector", "crossbow", "rpg",
                      "flamethrower",
                      "weight", "underbarrel_grenade_launcher", "underbarrel_shotgun", "hand_grenade",
                      "frag_grenade", "flashbang", "smoke_grenade", "molotov", "c4", "claymore", "stim"},
                     fehler);
    {
        Abschnitt g(datei, d, "hand_grenade", fehler);
        HandgranatenWerte& h = werte.handgranate;
        h.wurfTempo = g.zahl("throw_speed", 1, 100);
        h.wurfAnheben = g.zahl("throw_lift", -45, 80);
        h.schwerkraft = g.zahl("gravity", 0, 100);
        h.abprall = g.zahl("bounce", 0, 1);
        h.reibung = g.zahl("friction", 0, 1);
        h.zuender = g.zahl("detonator", 0.2, 30);
        h.splitterAnzahl = g.ganzzahl("frag_count", 0, 20);
        h.taktischAnzahl = g.ganzzahl("tactical_count", 0, 20);
        g.pruefeUnbekannte();
    }
    {
        Abschnitt g(datei, d, "frag_grenade", fehler);
        werte.splitter.schaden = g.zahl("damage", 0, 100000);
        werte.splitter.radius = g.zahl("radius", 0.5, 50);
        werte.splitter.eigenschadenFaktor = g.zahl("self_damage_factor", 0, 5);
        g.pruefeUnbekannte();
    }
    {
        Abschnitt g(datei, d, "flashbang", fehler);
        werte.blend.radius = g.zahl("radius", 0.5, 100);
        werte.blend.blindDauer = g.zahl("flash_duration", 0, 60);
        werte.blend.spielerDauer = g.zahl("player_duration", 0, 60);
        g.pruefeUnbekannte();
    }
    {
        Abschnitt g(datei, d, "smoke_grenade", fehler);
        werte.rauch.radius = g.zahl("radius", 0.5, 50);
        werte.rauch.dauer = g.zahl("duration", 0.5, 600);
        werte.rauch.aufbau = g.zahl("aufbau", 0.05, 30);
        g.pruefeUnbekannte();
    }
    if (datei.contains("molotov")) {
        Abschnitt g(datei, d, "molotov", fehler);
        werte.molotov.schadenProSek = g.zahl("damage_per_sec", 1, 10000);
        werte.molotov.radius = g.zahl("radius", 0.5, 30);
        werte.molotov.dauer = g.zahl("duration", 0.5, 120);
        werte.molotov.eigenschadenFaktor = g.zahl("self_damage_factor", 0, 5);
        werte.molotov.aufprallSchaden = g.zahl("impact_damage", 0, 10000);
        g.pruefeUnbekannte();
    }
    if (datei.contains("c4")) {
        Abschnitt g(datei, d, "c4", fehler);
        werte.c4.schaden = g.zahl("damage", 1, 100000);
        werte.c4.radius = g.zahl("radius", 0.5, 50);
        werte.c4.wurfTempo = g.zahl("throw_speed", 1, 60);
        werte.c4.maxAktiv = g.ganzzahl("max_active", 1, 8);
        werte.c4.eigenschadenFaktor = g.zahl("self_damage_factor", 0, 5);
        werte.c4.panzerFaktor = g.zahl("armor_factor", 0.1, 10);
        g.pruefeUnbekannte();
    }
    if (datei.contains("claymore")) {
        Abschnitt g(datei, d, "claymore", fehler);
        werte.claymore.schaden = g.zahl("damage", 1, 100000);
        werte.claymore.radius = g.zahl("radius", 0.5, 50);
        werte.claymore.winkelGrad = g.zahl("angle_deg", 5, 180);
        werte.claymore.ausloeseReichweite = g.zahl("trigger_range", 0.5, 20);
        werte.claymore.ausloeseZeit = g.zahl("trigger_delay", 0, 5);
        werte.claymore.armZeit = g.zahl("arm_time", 0, 10);
        werte.claymore.maxAktiv = g.ganzzahl("max_active", 1, 8);
        werte.claymore.eigenschadenFaktor = g.zahl("self_damage_factor", 0, 5);
        g.pruefeUnbekannte();
    }
    if (datei.contains("stim")) {
        Abschnitt g(datei, d, "stim", fehler);
        werte.stim.heilung = g.zahl("heal", 1, 10000);
        werte.stim.speedFaktor = g.zahl("speed_factor", 1, 3);
        werte.stim.speedDauer = g.zahl("speed_duration", 0.5, 60);
        werte.stim.anwendungDauer = g.zahl("use_duration", 0.05, 5);
        g.pruefeUnbekannte();
    }
    {
        Abschnitt g(datei, d, "weight", fehler);
        werte.gewicht.zielzeitProKg = g.zahl("ads_time_per_kg", 0, 2);
        werte.gewicht.sprintZuSchussProKg = g.zahl("sprint_to_fire_per_kg", 0, 2);
        werte.gewicht.laufTempoProKg = g.zahl("move_speed_per_kg", 0, 0.5);
        g.pruefeUnbekannte();
    }
    {
        Abschnitt g(datei, d, "underbarrel_grenade_launcher", fehler);
        GranatwerferWerte& gw = werte.granatwerfer;
        gw.schaden = g.zahl("damage", 0, 100000);
        gw.radius = g.zahl("radius", 0.5, 50);
        gw.tempo = g.zahl("speed", 5, 300);
        gw.schwerkraft = g.zahl("gravity", 0, 100);
        gw.magazin = g.ganzzahl("magazine", 1, 100);
        gw.nachladezeit = g.zahl("reload_time", 0.05, 30);
        gw.eigenschadenFaktor = g.zahl("self_damage_factor", 0, 5);
        gw.rueckstossHoch = g.zahl("recoil_up", 0, 30);
        g.pruefeUnbekannte();
    }
    {
        Abschnitt g(datei, d, "underbarrel_shotgun", fehler);
        SchrotWerte& s = werte.schrot;
        s.schaden = g.zahl("damage", 0, 100000);
        s.kugeln = g.ganzzahl("pellets", 1, 64);
        s.streuung = g.zahl("spread", 0, 45);
        s.reichweiteVoll = g.zahl("range_full", 0, 10000);
        s.reichweiteMin = g.zahl("range_min", 0, 10000);
        s.schadenMinFaktor = g.zahl("damage_min_factor", 0, 1);
        s.magazin = g.ganzzahl("magazine", 1, 100);
        s.nachladezeit = g.zahl("reload_time", 0.05, 30);
        s.feuerabstand = g.zahl("fire_interval", 0.05, 10);
        s.rueckstossHoch = g.zahl("recoil_up", 0, 30);
        g.pruefeUnbekannte();
        if (fehler.empty() && s.reichweiteMin < s.reichweiteVoll) {
            fehler.push_back(d + ", [unterlauf_schrotflinte]: reichweite_min darf nicht kleiner sein als reichweite_voll.");
        }
    }
    for (int i = 0; i < WAFFEN_ANZAHL; ++i) {
        const WaffenKlasse klasse = static_cast<WaffenKlasse>(i);
        if (klasse == WaffenKlasse::Rpg && !datei.contains("rpg")) {
            werte.rpg.klasse = WaffenKlasse::Rpg;
            werte.rpg.name = "RPG-7";
            continue;
        }
        if (klasse == WaffenKlasse::Flammenwerfer && !datei.contains("flamethrower")) {
            WaffenWerte& fl = werte.flammenwerfer;
            fl.klasse = WaffenKlasse::Flammenwerfer;
            fl.name = "M2 Flammenwerfer";
            fl.schaden = 14.0f;
            fl.kopfFaktor = 1.0f;
            fl.koerperFaktor = 1.0f;
            fl.gliederFaktor = 0.95f;
            fl.reichweiteVoll = 9.0f;
            fl.reichweiteMin = 16.0f;
            fl.schadenMinFaktor = 0.45f;
            fl.feuerrate = 600.0f;
            fl.magazin = 100;
            fl.nachladezeit = 3.2f;
            fl.zielzeit = 0.36f;
            fl.sprintZuSchuss = 0.30f;
            fl.laufTempoFaktor = 0.90f;
            fl.zielSichtfeld = 0.88f;
            fl.zielEmpfindlichkeit = 0.85f;
            fl.streuungHuefte = 3.2f;
            fl.streuungZiel = 1.8f;
            fl.streuungBewegung = 0.8f;
            fl.streuungLuft = 1.5f;
            fl.rueckstossHoch = 0.25f;
            fl.rueckstossSeite = 0.15f;
            fl.rueckstossZielFaktor = 0.75f;
            fl.rueckstossErholung = 10.0f;
            fl.rueckstossTempo = 18.0f;
            fl.kameraRuck = 0.12f;
            fl.rueckstossMuster = {{0.12f, 0.0f}};
            fl.gewichtKg = 5.4f;
            fl.gewichtGesamt = 5.4f;
            fl.lautstaerke = 0.85f;
            fl.automatisch = true;
            fl.ohneKammer = true;
            fl.ziehen = 0.60f;
            fl.reserveMagazine = 3;
            fl.explosionsRadius = 1.8f;
            fl.eigenschadenFaktor = 0.30f;
            fl.leuchtspur = false;
            fl.schadenUngepanzertFaktor = 1.15f;
            fl.schadenGepanzertFaktor = 0.90f;
            fl.brandSchadenProSekunde = 18.0f;
            fl.brandDauer = 4.0f;
            continue;
        }
        leseEineWaffe(datei, d, klasse, werte.grundwaffe(klasse), fehler);
    }
}


// Liest die Werte eines Teils aus einer Tabelle (der Abschnitt, bei Bedarf
// schon mit den Abweichungen für eine Waffe zusammengeführt).
void leseTeil(Abschnitt& a, AttachmentWerte& w) {
    const double REL_MIN = -0.95, REL_MAX = 5.0;
    w.name = a.text("name");
    const std::string slot = a.text("slot");
    if (const std::optional<Slot> s = slotAusKennung(slot)) w.slot = *s;
    else if (!slot.empty()) a.fehler("Unbekannter Slot \"" + slot + "\".");
    w.beschreibung = a.optText("description");
    w.modell = a.optText("model");
    w.gewichtKg = a.optZahl("weight_kg", -5, 20);

    w.schaden = a.optZahl("damage", REL_MIN, 10.0);
    w.feuerrate = a.optZahl("fire_rate", REL_MIN, REL_MAX);
    w.reichweite = a.optZahl("range", REL_MIN, REL_MAX);
    w.rueckstossHoch = a.optZahl("recoil_up", REL_MIN, REL_MAX);
    w.rueckstossSeite = a.optZahl("recoil_side", REL_MIN, REL_MAX);
    w.streuungHuefte = a.optZahl("hip_spread", REL_MIN, REL_MAX);
    w.streuungZiel = a.optZahl("ads_spread", REL_MIN, REL_MAX);
    w.zielzeit = a.optZahl("ads_time", REL_MIN, REL_MAX);
    w.sprintZuSchuss = a.optZahl("sprint_to_fire", REL_MIN, REL_MAX);
    w.laufTempo = a.optZahl("walk_speed", -0.5, 0.5);
    w.zielTempo = a.optZahl("ads_speed", -0.5, 1.0);
    w.rutschTempo = a.optZahl("slide_speed", -0.5, 1.0);
    w.nachladezeit = a.optZahl("reload_time", REL_MIN, REL_MAX);
    w.magazin = a.optZahl("magazine", REL_MIN, 20);
    w.lautstaerke = a.optZahl("loudness", -1, REL_MAX);
    w.muendungsfeuer = a.optZahl("muzzle_flash", -1, REL_MAX);
    w.schadenUngepanzert = a.optZahl("damage_unarmored", REL_MIN, REL_MAX);
    w.schadenGepanzert = a.optZahl("damage_armored", REL_MIN, REL_MAX);
    w.durchschlag = a.optZahl("penetration", -10, 10);
    w.zoom = a.optZahl("zoom", 1, 40);
    w.ziehen = a.optZahl("draw_time", REL_MIN, REL_MAX);
    w.schrotStreuung = a.optZahl("pellet_spread", REL_MIN, REL_MAX);
    w.kugeln = static_cast<int>(a.optZahl("pellets", 0, 64) + 0.5f);
    w.ohnePumpe = a.optSchalter("no_pump");
    w.schnellePatronen = static_cast<int>(a.optZahl("fast_shells", 0, 100) + 0.5f);
    w.wackeln = a.optZahl("sway", REL_MIN, REL_MAX);
    w.helmDurchschlag = a.optSchalter("helmet_penetration");
    w.explosionsRadius = a.optZahl("explosion_radius", REL_MIN, REL_MAX);
    w.explosionsRadiusFest = a.optZahl("explosion_radius_fixed", 0, 50);
    w.projektilTempo = a.optZahl("projectile_speed", REL_MIN, REL_MAX);
    w.projektilZuender = a.optZahl("projectile_fuse", 0, 10);
    w.keinEinzelnNachladen = a.optSchalter("no_single_reload");
    const std::string pWirkung = a.optText("projectile_effect");
    if (!pWirkung.empty()) {
        w.hatProjektilWirkung = true;
        if (pWirkung == "explosion") w.projektilWirkung = ProjektilWirkung::Explosion;
        else if (pWirkung == "bolzen") w.projektilWirkung = ProjektilWirkung::Bolzen;
        else if (pWirkung == "explosive_bolt") w.projektilWirkung = ProjektilWirkung::Sprengbolzen;
        else if (pWirkung == "flash_bolt") w.projektilWirkung = ProjektilWirkung::Blendbolzen;
        else if (pWirkung == "smoke_bolt") w.projektilWirkung = ProjektilWirkung::Rauchbolzen;
        else if (pWirkung == "rakete") w.projektilWirkung = ProjektilWirkung::Rakete;
        else a.fehler("Unbekannte projektil_wirkung \"" + pWirkung + "\". Es gibt: explosion, bolzen, sprengbolzen, blendbolzen, rauchbolzen, rakete.");
    }

    const std::string optik = a.optText("optic");
    if (optik == "red_dot") w.optik = OptikArt::Rotpunkt;
    else if (optik == "holo") w.optik = OptikArt::Holo;
    else if (optik == "scope") w.optik = OptikArt::Zielfernrohr;
    else if (optik == "thermal") w.optik = OptikArt::Waermebild;
    else if (!optik.empty()) a.fehler("Unbekannte Optik \"" + optik + "\". Es gibt: rotpunkt, holo, zielfernrohr, waermebild.");

    const std::string unterlauf = a.optText("underbarrel_weapon");
    if (unterlauf == "grenade_launcher") w.unterlauf = UnterlaufArt::Granatwerfer;
    else if (unterlauf == "shotgun") w.unterlauf = UnterlaufArt::Schrotflinte;
    else if (!unterlauf.empty()) a.fehler("Unbekannte Unterlauf-Waffe \"" + unterlauf + "\". Es gibt: granatwerfer, schrotflinte.");

    w.schalldaempfer = a.optSchalter("silencer");
    w.leuchtspurAus = !a.optSchalter("tracer", true);
    w.laser = a.optSchalter("laser");
    w.lampe = a.optSchalter("flashlight");
    w.feuermodi = a.optSchalter("fire_modes");
    w.zweibeinRueckstoss = a.optZahl("bipod_recoil", -1, 0);
    w.schnellesNachladen = a.optZahl("fast_reload", REL_MIN, 0);
    w.feuerstossFeuerrate = a.optZahl("burst_fire_rate", REL_MIN, REL_MAX);
    w.brandSchadenProSekunde = a.optZahl("burn_damage_per_second", 0, 100000);
    w.brandDauer = a.optZahl("burn_duration", 0, 60);

    const std::string muster = a.optText("pattern");
    if (!muster.empty()) {
        struct MusterName {
            const char* kennung;
            TarnMuster wert;
        };
        static constexpr MusterName MUSTER[] = {
            {"woodland", TarnMuster::Flecken},
            {"stripes", TarnMuster::Streifen},
            {"pixel", TarnMuster::Pixel},
            {"gold", TarnMuster::Gold},
            {"diamond", TarnMuster::Diamant},
            {"arctic", TarnMuster::Arktis},
            {"carbon", TarnMuster::Carbon},
            {"splinter", TarnMuster::Splitter},
            {"hex", TarnMuster::Wabe},
            {"blood_tiger", TarnMuster::BlutTiger},
            {"hazard", TarnMuster::Warnung},
            {"topography", TarnMuster::Topografie},
            {"prototype", TarnMuster::Prototyp},
            {"viper", TarnMuster::Viper},
            {"marble", TarnMuster::Marmor},
            {"wasteland", TarnMuster::Endzeit},
            {"splatter", TarnMuster::Splatter},
            {"chrome", TarnMuster::Chrom},
            {"copper", TarnMuster::Kupfer},
            {"damascus", TarnMuster::Damast},
            {"titanium", TarnMuster::Titan},
            {"obsidian", TarnMuster::Obsidian},
            {"ruby", TarnMuster::Rubin},
            {"emerald", TarnMuster::Smaragd},
            {"magma", TarnMuster::Magma},
            {"plasma", TarnMuster::Plasma},
            {"circuit", TarnMuster::Platine},
            {"lightning", TarnMuster::Blitz},
            {"datastream", TarnMuster::Datenstrom},
            {"galaxy", TarnMuster::Galaxie},
            {"mercury", TarnMuster::Quecksilber},
            {"biohazard", TarnMuster::Biohazard},
            {"hologram", TarnMuster::Hologramm},
            {"dark_matter", TarnMuster::DunkleMaterie},
            {"overheated", TarnMuster::Ueberhitzt},
            {"streak_energy", TarnMuster::SerienEnergie},
            {"leopard", TarnMuster::Leopard},
            {"leopard_pink", TarnMuster::LeopardPink},
        };
        bool gefunden = false;
        for (const MusterName& m : MUSTER) {
            if (muster == m.kennung) {
                w.muster = m.wert;
                gefunden = true;
                break;
            }
        }
        if (!gefunden) a.fehler("Unbekanntes Muster \"" + muster + "\".");
    }

    const std::string kategorie = a.optText("category");
    if (kategorie == "tactical") w.skinKategorie = SkinKategorie::Taktik;
    else if (kategorie == "design") w.skinKategorie = SkinKategorie::Design;
    else if (kategorie == "metal") w.skinKategorie = SkinKategorie::Metall;
    else if (kategorie == "animated") w.skinKategorie = SkinKategorie::Animiert;
    else if (kategorie == "reactive") w.skinKategorie = SkinKategorie::Reaktiv;
    else if (!kategorie.empty()) a.fehler("Unbekannte Kategorie \"" + kategorie + "\". Es gibt: taktik, design, metall, animiert, reaktiv.");

    const std::string farbe = a.optText("color");
    if (!farbe.empty()) {
        w.hatFarbe = leseFarbe(farbe, &w.farbe);
        if (!w.hatFarbe) a.fehler("Die Farbe \"" + farbe + "\" ist nicht lesbar. Beispiel: \"#6B7A4F\".");
    }
    a.pruefeUnbekannte();

    if (w.optik != OptikArt::Keine && w.slot != Slot::Optik) a.fehler("Eine Optik gehört in den Slot \"optic\".");
    if (w.unterlauf != UnterlaufArt::Keine && w.slot != Slot::Unterlauf) {
        a.fehler("Eine Unterlauf-Waffe gehört in den Slot \"underbarrel\".");
    }
    if (w.muster != TarnMuster::Keins && w.slot != Slot::Kosmetik) a.fehler("Ein Muster gehört in den Slot \"cosmetic\" (Tarnmuster).");
    if (!kategorie.empty() && w.slot != Slot::Kosmetik) a.fehler("Eine Kategorie gehört in den Slot \"cosmetic\" (Tarnmuster).");
}

// attachments.toml: Jeder Abschnitt ist ein Attachment. Neue Abschnitte sind
// neue Attachments; dafür muss am Programm nichts geändert werden.
// Seit M4 steht in jedem Teil, an welche Waffen es passt (waffen = [...]). Ein
// Unterabschnitt mit dem Namen einer Waffe (z. B. [magazin_erweitert.mp])
// ändert einzelne Werte nur für diese Waffe.
void leseAttachments(const toml::table& datei, std::vector<AttachmentWerte>& liste, std::vector<std::string>& fehler) {
    const std::string d = DATEIEN[3];
    // In der Reihenfolge der Datei (toml++ sortiert sonst nach Namen).
    struct Eintrag {
        std::uint32_t zeile = 0;
        std::string name;
    };
    std::vector<Eintrag> namen;
    for (const auto& [schluessel, wert] : datei) {
        if (!wert.is_table()) {
            fehler.push_back(d + ": \"" + std::string(schluessel.str()) + "\" steht außerhalb eines Abschnitts.");
            continue;
        }
        namen.push_back({static_cast<std::uint32_t>(wert.source().begin.line), std::string(schluessel.str())});
    }
    std::sort(namen.begin(), namen.end(), [](const Eintrag& a, const Eintrag& b) { return a.zeile < b.zeile; });

    for (const Eintrag& eintrag : namen) {
        const toml::table& haupt = *datei[eintrag.name].as_table();
        const std::string ort = d + ", [" + eintrag.name + "]: ";

        // An welche Waffen passt das Teil?
        std::vector<WaffenKlasse> waffen;
        const toml::array* waffenListe = haupt["weapons"].as_array();
        if (!waffenListe || waffenListe->empty()) {
            fehler.push_back(ort + "Die Liste \"waffen\" fehlt (an welche Waffen passt das Teil?), z. B. waffen = [\"assault_rifle\"].");
            continue;
        }
        for (const toml::node& n : *waffenListe) {
            const std::optional<std::string> kennung = n.value<std::string>();
            const std::optional<WaffenKlasse> klasse = kennung ? waffeAusKennung(*kennung) : std::nullopt;
            if (!klasse) {
                fehler.push_back(ort + "Unbekannte Waffe in \"waffen\". Es gibt: sturmgewehr, mp, schrotflinte, pistole, scharfschuetze, lmg, granatwerfer.");
                continue;
            }
            if (std::find(waffen.begin(), waffen.end(), *klasse) == waffen.end()) waffen.push_back(*klasse);
        }
        // Unterabschnitte dürfen nur Waffen dieses Teils betreffen.
        for (const auto& [schluessel, wert] : haupt) {
            if (!wert.is_table()) continue;
            const std::optional<WaffenKlasse> klasse = waffeAusKennung(std::string(schluessel.str()));
            if (!klasse) {
                fehler.push_back(ort + "Unbekannter Unterabschnitt \"" + std::string(schluessel.str()) + "\".");
            } else if (std::find(waffen.begin(), waffen.end(), *klasse) == waffen.end()) {
                fehler.push_back(ort + "Der Unterabschnitt \"" + std::string(schluessel.str()) +
                                 "\" gehört zu einer Waffe, die nicht in \"waffen\" steht.");
            }
        }

        // Für jede Waffe: Grundwerte plus Abweichungen dieser Waffe.
        for (WaffenKlasse klasse : waffen) {
            toml::table zusammen;
            for (const auto& [schluessel, wert] : haupt) {
                if (wert.is_table() || schluessel.str() == "weapons") continue;
                zusammen.insert_or_assign(schluessel, wert);
            }
            if (const toml::table* abweichung = haupt[waffenKennung(klasse)].as_table()) {
                for (const auto& [schluessel, wert] : *abweichung) {
                    if (schluessel.str() == "slot" || schluessel.str() == "weapons") {
                        fehler.push_back(ort + "\"" + std::string(schluessel.str()) +
                                         "\" darf nicht pro Waffe geändert werden.");
                        continue;
                    }
                    zusammen.insert_or_assign(schluessel, wert);
                }
            }
            // Fehlermeldungen nennen bei Abweichungen auch die Waffe, z. B. [magazin_erweitert.mp].
            const bool mitWaffe = haupt[waffenKennung(klasse)].is_table();
            const std::string bezeichnung = mitWaffe ? eintrag.name + "." + waffenKennung(klasse) : eintrag.name;
            toml::table huelle;
            huelle.insert_or_assign(bezeichnung, std::move(zusammen));
            Abschnitt a(huelle, d, bezeichnung, fehler);
            AttachmentWerte w;
            w.id = eintrag.name;
            w.klasse = klasse;
            leseTeil(a, w);
            liste.push_back(std::move(w));
        }
    }
}

void leseWellen(const toml::table& datei, Werte& werte, std::vector<std::string>& fehler) {
    const std::string d = DATEIEN[4];
    pruefeAbschnitte(datei, d, {"waves", "barrel", "wave_risk", "special_waves", "mini_mission", "hardcore", "boss_wave"}, fehler);
    {
        Abschnitt a(datei, d, "waves", fehler);
        WellenWerte& w = werte.wellen;
        w.vorbereitung = a.zahl("prep_duration", 0, 600);
        w.pause = a.zahl("break_duration", 0, 600);
        w.gegnerStart = a.ganzzahl("enemies_start", 1, 1000);
        w.gegnerProWelle = a.ganzzahl("enemies_per_wave", 0, 1000);
        w.gleichzeitig = a.ganzzahl("simultaneous", 1, 64);
        w.gleichzeitigSpaet = a.ganzzahl("simultaneous_late", 1, 64);
        w.spaetAbWelle = a.ganzzahl("late_from_wave", 1, 10000);
        w.stuermerAbWelle = a.ganzzahl("rusher_from_wave", 1, 10000);
        w.stuermerAnteil = a.zahl("rusher_share", 0, 1);
        w.gepanzerteAbWelle = a.ganzzahl("heavy_from_wave", 1, 10000);
        w.gepanzerteAlle = a.ganzzahl("heavy_every", 1, 10000);
        w.juggernautAbWelle = a.ganzzahl("juggernaut_from_wave", 1, 10000);
        w.juggernautAlle = a.ganzzahl("juggernaut_every", 1, 10000);
        w.juggernautMax = a.ganzzahl("juggernaut_max", 0, 64);
        w.infiltratorAbWelle = a.ganzzahl("infiltrator_from_wave", 1, 10000);
        w.infiltratorAlle = a.ganzzahl("infiltrator_every", 1, 10000);
        w.infiltratorMax = a.ganzzahl("infiltrator_max", 0, 64);
        w.grenadierAbWelle = a.ganzzahl("grenadier_from_wave", 1, 10000);
        w.grenadierAlle = a.ganzzahl("grenadier_every", 1, 10000);
        w.grenadierMax = a.ganzzahl("grenadier_max", 0, 64);
        w.sniperAbWelle = a.ganzzahl("sniper_from_wave", 1, 10000);
        w.sniperAlle = a.ganzzahl("sniper_every", 1, 10000);
        w.sniperMax = a.ganzzahl("sniper_max", 0, 64);
        w.bomberAbWelle = static_cast<int>(a.optZahl("bomber_from_wave", 1, 10000, 9999.0f) + 0.5f);
        w.bomberAlle = static_cast<int>(a.optZahl("bomber_every", 1, 10000, 3.0f) + 0.5f);
        w.bomberMax = static_cast<int>(a.optZahl("bomber_max", 0, 64, 0.0f) + 0.5f);
        w.schildtraegerAbWelle = static_cast<int>(a.optZahl("shieldbearer_from_wave", 1, 10000, 9999.0f) + 0.5f);
        w.schildtraegerAlle = static_cast<int>(a.optZahl("shieldbearer_every", 1, 10000, 4.0f) + 0.5f);
        w.schildtraegerMax = static_cast<int>(a.optZahl("shieldbearer_max", 0, 64, 0.0f) + 0.5f);
        w.pyromaneAbWelle = static_cast<int>(a.optZahl("pyro_from_wave", 1, 10000, 9999.0f) + 0.5f);
        w.pyromaneAlle = static_cast<int>(a.optZahl("pyro_every", 1, 10000, 5.0f) + 0.5f);
        w.pyromaneMax = static_cast<int>(a.optZahl("pyro_max", 0, 64, 0.0f) + 0.5f);
        w.phantomAbWelle = static_cast<int>(a.optZahl("phantom_from_wave", 1, 10000, 9999.0f) + 0.5f);
        w.phantomAlle = static_cast<int>(a.optZahl("phantom_every", 1, 10000, 5.0f) + 0.5f);
        w.phantomMax = static_cast<int>(a.optZahl("phantom_max", 0, 64, 0.0f) + 0.5f);
        w.technikerAbWelle = static_cast<int>(a.optZahl("technician_from_wave", 1, 10000, 9999.0f) + 0.5f);
        w.technikerAlle = static_cast<int>(a.optZahl("technician_every", 1, 10000, 5.0f) + 0.5f);
        w.technikerMax = static_cast<int>(a.optZahl("technician_max", 0, 64, 0.0f) + 0.5f);
        w.erscheinenAbstand = a.zahl("spawn_distance", 0, 60);
        w.mindestabstand = a.zahl("min_distance", 0, 200);
        w.zwischenzielAlle = a.ganzzahl("checkpoint_every", 1, 10000);
        w.bonusXp = a.ganzzahl("bonus_xp", 0, 1000000);
        a.pruefeUnbekannte();
    }
    {
        Abschnitt a(datei, d, "barrel", fehler);
        werte.fass.gesundheit = a.zahl("health", 1, 100000);
        werte.fass.radius = a.zahl("radius", 0.5, 50);
        werte.fass.schaden = a.zahl("damage", 0, 100000);
        werte.fass.kettenVerzoegerung = a.zahl("chain_delay", 0, 10);
        a.pruefeUnbekannte();
    }
    if (datei.contains("wave_risk")) {
        Abschnitt a(datei, d, "wave_risk", fehler);
        WellenRisikoWerte& r = werte.wellenRisiko;
        r.abWelle = a.ganzzahl("from_wave", 0, 10000);
        r.alleWellen = a.ganzzahl("every_waves", 1, 10000);
        r.spezialistenExtra = a.ganzzahl("specialists_extra", 0, 64);
        r.spezialistenXpBonus = a.zahl("specialists_xp_bonus", 0, 5);
        r.aggressivTempoFaktor = a.zahl("aggressive_speed_factor", 1, 3);
        r.aggressivReaktionFaktor = a.zahl("aggressive_reaction_factor", 0.1, 1);
        r.aggressivXpBonus = a.zahl("aggressive_xp_bonus", 0, 5);
        r.ohneRegenSchadenFaktor = a.zahl("no_regen_damage_factor", 1, 5);
        r.ohneRegenXpBonus = a.zahl("no_regen_xp_bonus", 0, 5);
        a.pruefeUnbekannte();
    }
    if (datei.contains("special_waves")) {
        Abschnitt a(datei, d, "special_waves", fehler);
        SpezialWellenWerte& sw = werte.spezialWellen;
        sw.abWelle = a.ganzzahl("from_wave", 1, 10000);
        sw.alleWellen = a.ganzzahl("every_waves", 1, 10000);
        sw.stromausfallSichtFaktor = a.zahl("blackout_vision_factor", 0.1, 1);
        sw.stromausfallXpBonus = a.zahl("blackout_xp_bonus", 0, 5);
        sw.ueberfallStuermerAnteil = a.zahl("ambush_rusher_share", 0, 1);
        sw.ueberfallSpawnFaktor = a.zahl("ambush_spawn_factor", 0.2, 2);
        sw.ueberfallXpBonus = a.zahl("ambush_xp_bonus", 0, 5);
        sw.juggernautXpBonus = a.zahl("juggernaut_xp_bonus", 0, 5);
        a.pruefeUnbekannte();
    }
    if (datei.contains("mini_mission")) {
        Abschnitt a(datei, d, "mini_mission", fehler);
        MiniAuftragWerte& ma = werte.miniAuftrag;
        ma.abWelle = a.ganzzahl("from_wave", 1, 10000);
        ma.alleWellen = a.ganzzahl("every_waves", 1, 10000);
        ma.startNachSek = a.zahl("start_after_sec", 0, 300);
        ma.dauer = a.zahl("duration", 5, 600);
        ma.hvtHpFaktor = a.zahl("hvt_hp_factor", 1, 10);
        ma.hvtXp = a.ganzzahl("hvt_xp", 0, 100000);
        ma.nachschubHalteDauer = a.zahl("supply_hold_duration", 0.2, 30);
        ma.nachschubXp = a.ganzzahl("supply_xp", 0, 100000);
        a.pruefeUnbekannte();
    }
    if (datei.contains("hardcore")) {
        Abschnitt a(datei, d, "hardcore", fehler);
        HardcoreWerte& hc = werte.hardcore;
        hc.spielerHpFaktor = a.zahl("player_hp_factor", 0.1, 2);
        hc.spielerPanzerFaktor = a.zahl("player_armor_factor", 0, 2);
        hc.spielerSchadenFaktor = a.zahl("player_damage_factor", 0.5, 5);
        hc.gegnerSchadenFaktor = a.zahl("enemy_damage_factor", 0.5, 5);
        hc.regenerationAus = a.optSchalter("regen_disabled", true);
        hc.xpBonus = a.zahl("xp_bonus", 0, 5);
        hc.friendlyFire = a.optSchalter("friendly_fire", true);
        hc.friendlyFireFaktor = a.optZahl("friendly_fire_factor", 0.0, 2.0, 0.50f);
        a.pruefeUnbekannte();
    }
    if (datei.contains("boss_wave")) {
        Abschnitt a(datei, d, "boss_wave", fehler);
        BossWelleWerte& bw = werte.bossWelle;
        bw.abWelle = a.ganzzahl("from_wave", 1, 10000);
        bw.alleWellen = a.ganzzahl("every_waves", 1, 10000);
        bw.bossHpZuwachsProBoss = a.zahl("boss_hp_growth_per_boss", 0, 5);
        bw.koopHpFaktorProSpieler = a.zahl("coop_hp_factor_per_player", 0, 5);
        bw.koopSchildModulFaktorProSpieler = a.zahl("coop_shield_module_factor_per_player", 0, 5);
        bw.koopVerstaerkungProSpieler = a.ganzzahl("coop_reinforcements_per_player", 0, 5);
        bw.verstaerkungProSquad = a.ganzzahl("reinforcements_per_squad", 0, 20);
        bw.startVerzoegerung = a.zahl("start_delay", 0, 30);
        a.pruefeUnbekannte();
    }
}


// --- perks.toml (M4b) -----------------------------------------------------------
void lesePerks(const toml::table& datei, std::vector<PerkWerte>& liste, std::vector<std::string>& fehler) {
    const std::string d = DATEIEN[5];
    struct Eintrag {
        std::uint32_t zeile = 0;
        std::string name;
    };
    std::vector<Eintrag> namen;
    for (const auto& [schluessel, wert] : datei) {
        if (!wert.is_table()) {
            fehler.push_back(d + ": \"" + std::string(schluessel.str()) + "\" steht außerhalb eines Abschnitts.");
            continue;
        }
        namen.push_back({static_cast<std::uint32_t>(wert.source().begin.line), std::string(schluessel.str())});
    }
    std::sort(namen.begin(), namen.end(), [](const Eintrag& a, const Eintrag& b) { return a.zeile < b.zeile; });
    for (const Eintrag& e : namen) {
        Abschnitt a(datei, d, e.name, fehler);
        PerkWerte p;
        p.id = e.name;
        p.name = a.text("name");
        p.beschreibung = a.text("description");
        p.abSpielerlevel = a.ganzzahl("min_player_level", 1, 1000);
        p.platz = static_cast<int>(a.optZahl("slot", 0, PERK_PLAETZE) + 0.5f);
        p.nachladezeit = a.optZahl("reload_time", -0.95, 5);
        p.sprintZuSchuss = a.optZahl("sprint_to_fire", -0.95, 5);
        p.platteEinsetzen = a.optZahl("plate_insert", -0.95, 5);
        p.schrittHoerweite = a.optZahl("footstep_hearing_range", -1, 5);
        p.regenerationVerzoegerung = a.optZahl("regen_delay", -1, 5);
        p.beuteChance = a.optZahl("loot_chance", -1, 20);
        p.aufhebenDauer = a.optZahl("pickup_duration", -0.95, 5);
        p.splitterGranaten = static_cast<int>(a.optZahl("frag_grenades", 0, 20) + 0.5f);
        p.taktischeGranaten = static_cast<int>(a.optZahl("tactical_grenades", 0, 20) + 0.5f);
        p.westenPlatten = static_cast<int>(a.optZahl("westen_platten", 0, 10) + 0.5f);
        p.reserveMagazine = static_cast<int>(a.optZahl("reserve_magazines", 0, 100) + 0.5f);
        p.reservePatronenSchrot = static_cast<int>(a.optZahl("reserve_shells", 0, 1000) + 0.5f);
        p.dritterWaffenplatz = a.optSchalter("third_weapon_slot");
        p.reserveSpezialWaffe.fill(-1);
        const toml::table* perkTab = datei[e.name].as_table();
        if (perkTab && perkTab->contains("reserve_special")) {
            a.markiere("reserve_special");
            const toml::node* knoten = (*perkTab)["reserve_special"].node();
            if (const toml::table* unter = knoten ? knoten->as_table() : nullptr) {
                std::string erlaubte;
                for (int wi = 0; wi < WAFFEN_ANZAHL; ++wi) {
                    const WaffenKlasse wk = static_cast<WaffenKlasse>(wi);
                    if (istSpezial(wk)) {
                        if (!erlaubte.empty()) erlaubte += ", ";
                        erlaubte += waffenKennung(wk);
                    }
                }
                erlaubte += ", standard";
                for (const auto& [k, v] : *unter) {
                    const std::string schluessel(k.str());
                    const std::optional<std::int64_t> wert = v.value<std::int64_t>();
                    if (!wert || *wert < 0 || *wert > 200) {
                        fehler.push_back(d + ", [" + e.name + ".reserve_spezial]: Der Wert \"" + schluessel +
                                         "\" muss eine ganze Zahl zwischen 0 und 200 sein.");
                        continue;
                    }
                    if (schluessel == "standard") {
                        p.reserveSpezial = static_cast<int>(*wert);
                        continue;
                    }
                    const std::optional<WaffenKlasse> waffe = waffeAusKennung(schluessel);
                    if (!waffe || !istSpezial(*waffe)) {
                        fehler.push_back(d + ", [" + e.name + ".reserve_spezial]: Unbekannte Spezialwaffe \"" +
                                         schluessel + "\" (erlaubt: " + erlaubte + ").");
                        continue;
                    }
                    p.reserveSpezialWaffe[static_cast<std::size_t>(*waffe)] = static_cast<int>(*wert);
                }
            } else {
                p.reserveSpezial = static_cast<int>(a.zahl("reserve_special", 0, 200) + 0.5f);
            }
        }
        a.pruefeUnbekannte();
        liste.push_back(p);
    }
}


std::uint64_t berechnePruefsumme(const std::string texte[DATEI_ANZAHL]) {
    std::uint64_t h = 0xCBF29CE484222325ull;
    for (int i = 0; i < DATEIEN_IN_PRUEFSUMME; ++i) {
        if (i == 5 && texte[i].empty()) continue; // ohne perks.toml wie vor M4b
        for (char c : texte[i]) {
            if (c == '\r') continue; // Windows- und Linux-Zeilenenden gleich behandeln
            h ^= static_cast<unsigned char>(c);
            h *= 0x100000001B3ull;
        }
        h ^= 0xFFu;
        h *= 0x100000001B3ull;
    }
    return h;
}

std::string verbinde(const std::vector<std::string>& fehler) {
    std::string text;
    for (std::size_t i = 0; i < fehler.size() && i < 6; ++i) {
        if (i > 0) text += "\n";
        text += fehler[i];
    }
    if (fehler.size() > 6) text += "\n... und " + std::to_string(fehler.size() - 6) + " weitere";
    return text;
}

long long aenderungsStempel(const std::string& datei) {
    std::error_code ec;
    const auto zeit = std::filesystem::last_write_time(datei, ec);
    if (ec) return 0;
    return static_cast<long long>(zeit.time_since_epoch().count());
}

} // namespace


std::optional<Werte> ladeWerteAusText(const std::string& spielerToml, const std::string& waffenToml,
                                      const std::string& gegnerToml, const std::string& attachmentsToml,
                                      std::string* fehler, const std::string* wellenToml, const std::string* perksToml,
                                      const std::string* fortschrittToml) {
    const std::string texte[DATEI_ANZAHL] = {spielerToml,
                                             waffenToml,
                                             gegnerToml,
                                             attachmentsToml,
                                             wellenToml ? *wellenToml : std::string(),
                                             perksToml ? *perksToml : std::string(),
                                             fortschrittToml ? *fortschrittToml : std::string()};
    Werte werte;
    std::vector<std::string> meldungen;
    for (int i = 0; i < DATEI_ANZAHL; ++i) {
        if (i == 4 && !wellenToml) continue;
        if (i == 5 && !perksToml) continue;
        if (i == 6 && !fortschrittToml) continue;
        try {
            const toml::table datei = toml::parse(texte[i]);
            if (i == 0) {
                leseSpieler(datei, werte.spieler, meldungen);
                leseAusruestung(datei, werte, meldungen);
            }
            if (i == 1) leseWaffen(datei, werte, meldungen);
            if (i == 2) werte_intern::leseGegner(datei, werte, meldungen);
            if (i == 3) leseAttachments(datei, werte.attachments, meldungen);
            if (i == 4) leseWellen(datei, werte, meldungen);
            if (i == 5) lesePerks(datei, werte.perks, meldungen);
            if (i == 6) werte_intern::leseFortschritt(datei, werte, meldungen);
        } catch (const toml::parse_error& e) {
            std::ostringstream text;
            text << DATEIEN[i] << ", Zeile " << e.source().begin.line << ": Die Datei ist nicht lesbar ("
                 << e.description() << ").";
            meldungen.push_back(text.str());
        }
    }
    if (!meldungen.empty()) {
        if (fehler) *fehler = verbinde(meldungen);
        return std::nullopt;
    }
    werte.pruefsumme = berechnePruefsumme(texte);
    return werte;
}

std::optional<Werte> ladeWerte(const std::string& ordner, std::string* fehler) {
    std::string texte[DATEI_ANZAHL];
    bool da[DATEI_ANZAHL] = {};
    for (int i = 0; i < DATEI_ANZAHL; ++i) {
        const std::string pfad = ordner + "/" + DATEIEN[i];
        std::ifstream ein(pfad, std::ios::binary);
        if (!ein) {
            if (i >= 5) continue; // perks.toml und progress.toml dürfen fehlen (keine Perks, alles frei)
            if (fehler) *fehler = "Werte-Datei nicht gefunden: " + pfad;
            return std::nullopt;
        }
        da[i] = true;
        std::ostringstream inhalt;
        inhalt << ein.rdbuf();
        texte[i] = inhalt.str();
    }
    return ladeWerteAusText(texte[0], texte[1], texte[2], texte[3], fehler, &texte[4], da[5] ? &texte[5] : nullptr,
                            da[6] ? &texte[6] : nullptr);
}


WerteWaechter::WerteWaechter(std::string ordner) : ordner_(std::move(ordner)) {
    for (int i = 0; i < DATEI_ANZAHL; ++i) stempel_[i] = aenderungsStempel(ordner_ + "/" + DATEIEN[i]);
}

bool WerteWaechter::geaendert() {
    bool anders = false;
    for (int i = 0; i < DATEI_ANZAHL; ++i) {
        const long long stempel = aenderungsStempel(ordner_ + "/" + DATEIEN[i]);
        if (stempel != stempel_[i]) {
            stempel_[i] = stempel;
            anders = true;
        }
    }
    return anders;
}

} // namespace milly
