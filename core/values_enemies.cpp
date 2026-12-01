// Liest alle Gegner- und KI-Werte aus config/enemies.toml (pro Gegner ein eigener Helfer).
#include "core/values_internal.h"

#include <algorithm>

namespace milly::werte_intern {

namespace {

void leseStuermer(const toml::table& datei, const std::string& d, StuermerWerte& s, std::vector<std::string>& fehler) {
    Abschnitt a(datei, d, "stuermer", fehler);
    s.gesundheit = a.zahl("gesundheit", 1, 100000);
    s.laufTempo = a.zahl("lauf_tempo", 0, 20);
    s.rennTempo = a.zahl("renn_tempo", 0, 20);
    s.schaden = a.zahl("schaden", 0, 100000);
    s.kugeln = a.ganzzahl("kugeln", 1, 64);
    s.schussAbstand = a.zahl("schuss_abstand", 0.05, 30);
    s.reichweite = a.zahl("reichweite", 1, 200);
    s.trefferNah = a.zahl("treffer_nah", 0, 1);
    s.trefferFern = a.zahl("treffer_fern", 0, 1);
    s.xpKill = a.ganzzahl("xp_kill", 0, 1000000);
    a.pruefeUnbekannte();
}

void leseGepanzerter(const toml::table& datei, const std::string& d, GepanzerterWerte& gp,
                     std::vector<std::string>& fehler) {
    Abschnitt a(datei, d, "gepanzerter", fehler);
    gp.gesundheit = a.zahl("gesundheit", 1, 100000);
    gp.helm = a.zahl("helm", 0, 100000);
    gp.panzerFaktor = a.zahl("panzer_faktor", 0.01, 1);
    gp.laufTempo = a.zahl("lauf_tempo", 0, 20);
    gp.schaden = a.zahl("schaden", 0, 100000);
    gp.feuerrate = a.zahl("feuerrate", 10, 3000);
    gp.feuerstoss = a.ganzzahl("feuerstoss", 1, 200);
    gp.feuerstossPause = a.zahl("feuerstoss_pause", 0.05, 60);
    gp.trefferNah = a.zahl("treffer_nah", 0, 1);
    gp.trefferFern = a.zahl("treffer_fern", 0, 1);
    gp.kampfAbstand = a.zahl("kampf_abstand", 2, 200);
    gp.xpKill = a.ganzzahl("xp_kill", 0, 1000000);
    a.pruefeUnbekannte();
}

void leseJuggernaut(const toml::table& datei, const std::string& d, JuggernautWerte& j,
                    std::vector<std::string>& fehler) {
    Abschnitt a(datei, d, "juggernaut", fehler);
    j.gesundheit = a.zahl("gesundheit", 1, 100000);
    j.helm = a.zahl("helm", 0, 100000);
    j.panzerFaktor = a.zahl("panzer_faktor", 0.01, 1);
    j.gliederFaktor = a.zahl("glieder_faktor", 0.01, 1);
    j.explosionFaktor = a.zahl("explosion_faktor", 0.01, 1);
    j.laufTempo = a.zahl("lauf_tempo", 0, 20);
    j.drehTempo = a.zahl("dreh_tempo", 10, 2000);
    j.schaden = a.zahl("schaden", 0, 100000);
    j.feuerrate = a.zahl("feuerrate", 10, 3000);
    j.feuerstoss = a.ganzzahl("feuerstoss", 1, 1000);
    j.anlauf = a.optZahl("anlauf", 0, 10, 0.70f);
    j.abkuehlen = a.zahl("abkuehlen", 0.05, 60);
    j.gurt = a.ganzzahl("gurt", 1, 10000);
    j.nachladen = a.zahl("nachladen", 0.05, 60);
    j.trefferNah = a.zahl("treffer_nah", 0, 1);
    j.trefferFern = a.zahl("treffer_fern", 0, 1);
    j.reichweite = a.zahl("reichweite", 1, 200);
    j.kampfAbstand = a.zahl("kampf_abstand", 2, 200);
    j.schrittHoerweite = a.zahl("schritt_hoerweite", 0, 500);
    j.xpKill = a.ganzzahl("xp_kill", 0, 1000000);
    a.pruefeUnbekannte();
}

void leseInfiltrator(const toml::table& datei, const std::string& d, InfiltratorWerte& in,
                     std::vector<std::string>& fehler) {
    Abschnitt a(datei, d, "infiltrator", fehler);
    in.gesundheit = a.zahl("gesundheit", 1, 100000);
    in.laufTempo = a.zahl("lauf_tempo", 0, 20);
    in.rennTempo = a.zahl("renn_tempo", 0, 20);
    in.schaden = a.zahl("schaden", 0, 100000);
    in.feuerrate = a.zahl("feuerrate", 10, 3000);
    in.feuerstoss = a.ganzzahl("feuerstoss", 1, 200);
    in.feuerstossPause = a.zahl("feuerstoss_pause", 0.05, 60);
    in.reichweite = a.zahl("reichweite", 4, 200);
    in.trefferNah = a.zahl("treffer_nah", 0, 1);
    in.trefferFern = a.zahl("treffer_fern", 0, 1);
    in.flankeAbstand = a.zahl("flanke_abstand", 0, 100);
    in.flankeBis = a.zahl("flanke_bis", 0, 200);
    in.messerSchaden = a.zahl("messer_schaden", 0, 100000);
    in.messerRueckenSchaden = a.optZahl("messer_ruecken_schaden", 0, 100000, 115.0f);
    in.messerRueckenWinkel = a.optZahl("messer_ruecken_winkel", 5, 180, 75.0f);
    in.messerReichweite = a.zahl("messer_reichweite", 0.5, 10);
    in.messerAusholen = a.zahl("messer_ausholen", 0.05, 5);
    in.messerPause = a.zahl("messer_pause", 0.05, 60);
    in.warnAbstand = a.zahl("warn_abstand", 0, 100);
    in.rauchDauer = a.optZahl("rauch_dauer", 0, 60, 7.0f);
    in.rauchRadius = a.optZahl("rauch_radius", 0.5, 20, 4.2f);
    in.hakenWeite = a.optZahl("haken_weite", 0, 10, 2.6f);
    in.hakenTakt = a.optZahl("haken_takt", 0.15, 10, 0.75f);
    in.xpKill = a.ganzzahl("xp_kill", 0, 1000000);
    a.pruefeUnbekannte();
}

void leseGrenadier(const toml::table& datei, const std::string& d, GrenadierWerte& gr,
                   std::vector<std::string>& fehler) {
    Abschnitt a(datei, d, "grenadier", fehler);
    gr.gesundheit = a.zahl("gesundheit", 1, 100000);
    gr.laufTempo = a.zahl("lauf_tempo", 0, 20);
    gr.rennTempo = a.zahl("renn_tempo", 0, 20);
    gr.schaden = a.zahl("schaden", 0, 100000);
    gr.radius = a.zahl("radius", 0.5, 50);
    gr.tempo = a.zahl("tempo", 5, 300);
    gr.schwerkraft = a.zahl("schwerkraft", 0.5, 100);
    gr.anlegen = a.zahl("anlegen", 0.05, 30);
    gr.pause = a.zahl("pause", 0.05, 600);
    gr.reichweiteMin = a.zahl("reichweite_min", 0, 200);
    gr.reichweiteMax = a.zahl("reichweite_max", 1, 300);
    gr.streuung = a.zahl("streuung", 0, 20);
    gr.ohneSichtBis = a.zahl("ohne_sicht_bis", 0, 600);
    gr.xpKill = a.ganzzahl("xp_kill", 0, 1000000);
    a.pruefeUnbekannte();
    if (fehler.empty() && gr.reichweiteMin >= gr.reichweiteMax) {
        fehler.push_back(d + ", [grenadier]: reichweite_min muss kleiner sein als reichweite_max.");
    }
}

void leseSniper(const toml::table& datei, const std::string& d, SniperWerte& sn, std::vector<std::string>& fehler) {
    Abschnitt a(datei, d, "sniper", fehler);
    sn.gesundheit = a.zahl("gesundheit", 1, 100000);
    sn.laufTempo = a.zahl("lauf_tempo", 0, 20);
    sn.rennTempo = a.zahl("renn_tempo", 0, 20);
    sn.sichtweite = a.zahl("sichtweite", 5, 1000);
    sn.schaden = a.zahl("schaden", 0, 100000);
    sn.zielzeit = a.zahl("zielzeit", 0.1, 60);
    sn.eckHalt = a.optZahl("eck_halt", 0, 30, 2.5f);
    sn.repetieren = a.zahl("repetieren", 0.1, 60);
    sn.trefferStill = a.zahl("treffer_still", 0, 1);
    sn.trefferBewegung = a.zahl("treffer_bewegung", 0, 1);
    sn.trefferSprint = a.zahl("treffer_sprint", 0, 1);
    sn.fluchtAbstand = a.zahl("flucht_abstand", 0, 200);
    sn.halteAbstand = a.zahl("halte_abstand", 0, 200);
    sn.stellungswechsel = a.zahl("stellungswechsel", 0.5, 600);
    sn.durchschlagFaktor = a.optZahl("durchschlag_faktor", 0, 1, 0.55f);
    sn.durchschlagDicke = a.optZahl("durchschlag_dicke", 0, 10, 1.65f);
    sn.xpKill = a.ganzzahl("xp_kill", 0, 1000000);
    a.pruefeUnbekannte();
}

void leseBomber(const toml::table& datei, const std::string& d, BomberWerte& bm, std::vector<std::string>& fehler) {
    if (!datei.contains("bomber")) return;
    Abschnitt a(datei, d, "bomber", fehler);
    bm.gesundheit = a.zahl("gesundheit", 1, 100000);
    bm.laufTempo = a.zahl("lauf_tempo", 0, 20);
    bm.rennTempo = a.zahl("renn_tempo", 0, 20);
    bm.schaden = a.zahl("schaden", 0, 100000);
    bm.radius = a.zahl("radius", 0.5, 50);
    bm.todSchaden = a.optZahl("tod_schaden", 0, 100000, bm.schaden);
    bm.todRadius = a.optZahl("tod_radius", 0.5, 50, std::max(bm.radius, 7.5f));
    bm.zuendAbstand = a.zahl("zuend_abstand", 0.5, 20);
    bm.zuendZeit = a.zahl("zuend_zeit", 0.05, 10);
    bm.schreiAbstand = a.zahl("schrei_abstand", 1, 200);
    bm.schreiPause = a.zahl("schrei_pause", 0.2, 60);
    bm.xpKill = a.ganzzahl("xp_kill", 0, 1000000);
    a.pruefeUnbekannte();
}

void leseSchildtraeger(const toml::table& datei, const std::string& d, SchildtraegerWerte& st,
                       std::vector<std::string>& fehler) {
    if (!datei.contains("schildtraeger")) return;
    Abschnitt a(datei, d, "schildtraeger", fehler);
    st.gesundheit = a.zahl("gesundheit", 1, 100000);
    st.fenster = a.zahl("fenster", 1, 100000);
    st.laufTempo = a.zahl("lauf_tempo", 0, 20);
    st.drehTempo = a.zahl("dreh_tempo", 10, 2000);
    st.schildApFaktor = a.zahl("schild_ap_faktor", 0, 1);
    st.explosionFaktor = a.zahl("explosion_faktor", 0.01, 1);
    st.taumelExplosion = a.zahl("taumel_explosion", 0.1, 30);
    st.taumelBlend = a.zahl("taumel_blend", 0.1, 30);
    st.schaden = a.zahl("schaden", 0, 100000);
    st.feuerrate = a.zahl("feuerrate", 10, 3000);
    st.feuerstoss = a.ganzzahl("feuerstoss", 1, 200);
    st.feuerstossPause = a.zahl("feuerstoss_pause", 0.05, 60);
    st.trefferNah = a.zahl("treffer_nah", 0, 1);
    st.trefferFern = a.zahl("treffer_fern", 0, 1);
    st.reichweite = a.zahl("reichweite", 1, 200);
    st.kampfAbstand = a.zahl("kampf_abstand", 1, 200);
    st.xpKill = a.ganzzahl("xp_kill", 0, 1000000);
    a.pruefeUnbekannte();
}

void lesePyromane(const toml::table& datei, const std::string& d, PyromaneWerte& py, std::vector<std::string>& fehler) {
    if (!datei.contains("pyromane")) return;
    Abschnitt a(datei, d, "pyromane", fehler);
    py.gesundheit = a.zahl("gesundheit", 1, 100000);
    py.panzerFaktor = a.optZahl("panzer_faktor", 0.05, 1, py.panzerFaktor);
    py.explosionFaktor = a.optZahl("explosion_faktor", 0.05, 1, py.explosionFaktor);
    py.laufTempo = a.zahl("lauf_tempo", 0, 20);
    py.rennTempo = a.zahl("renn_tempo", 0, 20);
    py.drehTempo = a.zahl("dreh_tempo", 10, 2000);
    py.flammeSchadenSek = a.zahl("flamme_schaden_sek", 0, 10000);
    py.flammeReichweite = a.zahl("flamme_reichweite", 1, 50);
    py.flammeWinkel = a.zahl("flamme_winkel", 2, 90);
    py.flammeDauer = a.zahl("flamme_dauer", 0.2, 30);
    py.flammePause = a.zahl("flamme_pause", 0.1, 30);
    py.flammeFeldIntervall = a.zahl("flamme_feld_intervall", 0.1, 30);
    py.feuerfeldRadius = a.zahl("feuerfeld_radius", 0.5, 20);
    py.feuerfeldDauer = a.zahl("feuerfeld_dauer", 0.5, 60);
    py.feuerfeldSchadenSek = a.zahl("feuerfeld_schaden_sek", 0, 1000);
    py.brandgranateAbstandMin = a.zahl("brandgranate_abstand_min", 1, 200);
    py.brandgranateAbstandMax = a.zahl("brandgranate_abstand_max", 2, 200);
    py.brandgranatePause = a.zahl("brandgranate_pause", 0.5, 120);
    py.brandgranateTempo = a.zahl("brandgranate_tempo", 5, 100);
    py.tankHp = a.zahl("tank_hp", 1, 100000);
    py.tankExplosionSchaden = a.zahl("tank_explosion_schaden", 0, 100000);
    py.tankUmgebungSchaden = a.zahl("tank_umgebung_schaden", 0, 100000);
    py.tankUmgebungRadius = a.zahl("tank_umgebung_radius", 0.5, 50);
    py.tankTaumel = a.zahl("tank_taumel", 0, 30);
    py.reserveSchaden = a.zahl("reserve_schaden", 0, 10000);
    py.reserveFeuerrate = a.zahl("reserve_feuerrate", 10, 3000);
    py.reserveFeuerstoss = a.ganzzahl("reserve_feuerstoss", 1, 200);
    py.reservePause = a.zahl("reserve_pause", 0.05, 60);
    py.reserveTrefferNah = a.zahl("reserve_treffer_nah", 0, 1);
    py.reserveTrefferFern = a.zahl("reserve_treffer_fern", 0, 1);
    py.reserveReichweite = a.zahl("reserve_reichweite", 1, 200);
    py.xpKill = a.ganzzahl("xp_kill", 0, 1000000);
    a.pruefeUnbekannte();
}

void lesePhantom(const toml::table& datei, const std::string& d, PhantomWerte& ph, std::vector<std::string>& fehler) {
    if (!datei.contains("phantom")) return;
    Abschnitt a(datei, d, "phantom", fehler);
    ph.gesundheit = a.zahl("gesundheit", 1, 100000);
    ph.laufTempo = a.zahl("lauf_tempo", 0, 20);
    ph.rennTempo = a.zahl("renn_tempo", 0, 20);
    ph.drehTempo = a.zahl("dreh_tempo", 10, 2000);
    ph.hakenWeite = a.zahl("haken_weite", 0, 15);
    ph.hakenTakt = a.zahl("haken_takt", 0.1, 10);
    ph.shurikenAnzahl = a.ganzzahl("shuriken_anzahl", 1, 9);
    ph.shurikenSalveAbstand = a.zahl("shuriken_salve_abstand", 0.03, 2.0);
    ph.shurikenStreuung = a.zahl("shuriken_streuung", 0.0, 15.0);
    ph.shurikenSchaden = a.zahl("shuriken_schaden", 0, 10000);
    ph.shurikenTempo = a.zahl("shuriken_tempo", 5, 120);
    ph.shurikenSchwerkraft = a.zahl("shuriken_schwerkraft", 0, 40);
    ph.shurikenPause = a.zahl("shuriken_pause", 0.1, 60);
    ph.shurikenReichweite = a.zahl("shuriken_reichweite", 2, 200);
    ph.teleportAbklingzeit = a.zahl("teleport_abklingzeit", 0.5, 120);
    ph.teleportHinterAbstand = a.zahl("teleport_hinter_abstand", 0.8, 8);
    ph.rauchDauer = a.zahl("rauch_dauer", 0.5, 60);
    ph.rauchRadius = a.zahl("rauch_radius", 0.5, 20);
    ph.betaebungDauer = a.zahl("betaebung_dauer", 0.05, 5);
    ph.katanaAusholen = a.zahl("katana_ausholen", 0.05, 5);
    ph.katanaDauer = a.zahl("katana_dauer", 0.1, 5);
    ph.katanaSchaden = a.zahl("katana_schaden", 0, 10000);
    ph.katanaReichweite = a.zahl("katana_reichweite", 0.8, 10);
    ph.katanaPause = a.zahl("katana_pause", 0.1, 30);
    ph.xpKill = a.ganzzahl("xp_kill", 0, 1000000);
    a.pruefeUnbekannte();
}

void leseTechniker(const toml::table& datei, const std::string& d, TechnikerWerte& tk,
                   std::vector<std::string>& fehler) {
    if (!datei.contains("techniker")) return;
    Abschnitt a(datei, d, "techniker", fehler);
    tk.gesundheit = a.zahl("gesundheit", 1, 100000);
    tk.laufTempo = a.zahl("lauf_tempo", 0, 20);
    tk.rennTempo = a.zahl("renn_tempo", 0, 20);
    tk.drehTempo = a.zahl("dreh_tempo", 10, 2000);
    tk.kampfAbstand = a.zahl("kampf_abstand", 2, 100);
    tk.schaden = a.zahl("schaden", 0, 10000);
    tk.feuerrate = a.zahl("feuerrate", 10, 3000);
    tk.feuerstoss = a.ganzzahl("feuerstoss", 1, 200);
    tk.feuerstossPause = a.zahl("feuerstoss_pause", 0.05, 60);
    tk.trefferNah = a.zahl("treffer_nah", 0, 1);
    tk.trefferFern = a.zahl("treffer_fern", 0, 1);
    tk.reichweite = a.zahl("reichweite", 2, 200);
    tk.drohneHp = a.zahl("drohne_hp", 1, 100000);
    tk.drohneSchutzFaktor = a.zahl("drohne_schutz_faktor", 0.05, 1);
    tk.drohneRegenSek = a.zahl("drohne_regen_sek", 0, 1000);
    tk.drohneExplosionSchaden = a.zahl("drohne_explosion_schaden", 0, 100000);
    tk.drohneExplosionRadius = a.zahl("drohne_explosion_radius", 0.5, 30);
    tk.drohneTaumel = a.zahl("drohne_taumel", 0, 30);
    tk.sentryMax = a.ganzzahl("sentry_max", 0, 8);
    tk.sentryHp = a.zahl("sentry_hp", 1, 100000);
    tk.sentryAufbauDauer = a.zahl("sentry_aufbau_dauer", 0.05, 10);
    tk.sentryAbklingzeit = a.zahl("sentry_abklingzeit", 0.5, 120);
    tk.sentrySchaden = a.zahl("sentry_schaden", 0, 10000);
    tk.sentryFeuerrate = a.zahl("sentry_feuerrate", 10, 3000);
    tk.sentryReichweite = a.zahl("sentry_reichweite", 2, 200);
    tk.sentryDrehTempo = a.zahl("sentry_dreh_tempo", 10, 2000);
    tk.sentryAnvisierZeit = a.zahl("sentry_anvisier_zeit", 0.05, 10);
    tk.sentryPrioFaktor = a.zahl("sentry_prio_faktor", 0.1, 1);
    tk.sentryTrefferNah = a.zahl("sentry_treffer_nah", 0, 1);
    tk.sentryTrefferFern = a.zahl("sentry_treffer_fern", 0, 1);
    tk.empAbklingzeit = a.zahl("emp_abklingzeit", 0.5, 120);
    tk.empReichweiteMin = a.zahl("emp_reichweite_min", 1, 200);
    tk.empReichweiteMax = a.zahl("emp_reichweite_max", 2, 200);
    tk.empRadius = a.zahl("emp_radius", 0.5, 50);
    tk.empDauer = a.zahl("emp_dauer", 0.2, 30);
    tk.empZuender = a.zahl("emp_zuender", 0.1, 15);
    tk.empSchaden = a.zahl("emp_schaden", 0, 10000);
    tk.empPanzerSchaden = a.zahl("emp_panzer_schaden", 0, 10000);
    tk.empSchockDauer = a.zahl("emp_schock_dauer", 0, 15);
    tk.empSchockTempoFaktor = a.zahl("emp_schock_tempo_faktor", 0.25, 1.0);
    tk.empSentryFaktor = a.zahl("emp_sentry_faktor", 0.1, 1.0);
    tk.xpKill = a.ganzzahl("xp_kill", 0, 1000000);
    a.pruefeUnbekannte();
}

void leseKommandantVex(const toml::table& datei, const std::string& d, KommandantVexWerte& kv,
                       std::vector<std::string>& fehler) {
    if (!datei.contains("kommandant_vex")) return;
    Abschnitt a(datei, d, "kommandant_vex", fehler);
    kv.gesundheit = a.zahl("gesundheit", 500, 500000);
    kv.panzerFaktor = a.zahl("panzer_faktor", 0.05, 1);
    kv.gliederFaktor = a.zahl("glieder_faktor", 0.05, 1);
    kv.explosionFaktor = a.zahl("explosion_faktor", 0.05, 1);
    kv.kopfFaktor = a.zahl("kopf_faktor", 1.0, 5.0);
    kv.phase2Schwelle = a.zahl("phase2_schwelle", 0.1, 0.95);
    kv.phase3Schwelle = a.zahl("phase3_schwelle", 0.05, 0.90);
    kv.laufTempo = a.zahl("lauf_tempo", 0, 20);
    kv.phase2Tempo = a.zahl("phase2_tempo", 0, 20);
    kv.phase3Tempo = a.zahl("phase3_tempo", 0, 20);
    kv.drehTempo = a.zahl("dreh_tempo", 10, 2000);
    kv.sichtweite = a.zahl("sichtweite", 5, 1000);
    kv.kampfAbstand = a.zahl("kampf_abstand", 2, 200);
    kv.landungDauer = a.zahl("landung_dauer", 0.1, 15);
    kv.landungHoehe = a.zahl("landung_hoehe", 1, 100);
    kv.landungRadius = a.zahl("landung_radius", 0.5, 50);
    kv.landungSchaden = a.zahl("landung_schaden", 0, 10000);
    kv.schaden = a.zahl("schaden", 0, 10000);
    kv.feuerrate = a.zahl("feuerrate", 10, 3000);
    kv.feuerstoss = a.ganzzahl("feuerstoss", 1, 200);
    kv.feuerstossPause = a.zahl("feuerstoss_pause", 0.05, 60);
    kv.trefferNah = a.zahl("treffer_nah", 0, 1);
    kv.trefferFern = a.zahl("treffer_fern", 0, 1);
    kv.reichweite = a.zahl("reichweite", 2, 200);
    kv.laserVorlauf = a.zahl("laser_vorlauf", 0.1, 10);
    kv.laserSchaden = a.zahl("laser_schaden", 0, 10000);
    kv.laserAbklingzeit = a.zahl("laser_abklingzeit", 0.5, 120);
    kv.laserReichweite = a.zahl("laser_reichweite", 2, 200);
    kv.moerserAbklingzeit = a.zahl("moerser_abklingzeit", 0.5, 120);
    kv.moerserAnzahl = a.ganzzahl("moerser_anzahl", 1, 12);
    kv.moerserVorlauf = a.zahl("moerser_vorlauf", 0.2, 15);
    kv.moerserRadius = a.zahl("moerser_radius", 0.5, 30);
    kv.moerserSchaden = a.zahl("moerser_schaden", 0, 10000);
    kv.fackelAbklingzeit = a.zahl("fackel_abklingzeit", 0.5, 120);
    kv.raketeVorlauf = a.zahl("rakete_vorlauf", 0.1, 10);
    kv.raketeSchaden = a.zahl("rakete_schaden", 0, 10000);
    kv.raketeRadius = a.zahl("rakete_radius", 0.5, 30);
    kv.raketeAbklingzeit = a.zahl("rakete_abklingzeit", 0.5, 120);
    kv.raketeAnzahl = a.ganzzahl("rakete_anzahl", 1, 6);
    kv.schildMax = a.zahl("schild_max", 1, 100000);
    kv.schildRegenSek = a.zahl("schild_regen_sek", 0, 10000);
    kv.ueberladungAbklingzeit = a.zahl("ueberladung_abklingzeit", 0.5, 120);
    kv.ueberladungSchockSchaden = a.zahl("ueberladung_schock_schaden", 0, 10000);
    kv.ueberladungRadius = a.zahl("ueberladung_radius", 0.5, 50);
    kv.stromausfallDauer = a.zahl("stromausfall_dauer", 1, 120);
    kv.stromausfallAbklingzeit = a.zahl("stromausfall_abklingzeit", 1, 120);
    kv.napalmAbklingzeit = a.zahl("napalm_abklingzeit", 0.5, 120);
    kv.napalmDauer = a.zahl("napalm_dauer", 0.5, 60);
    kv.napalmDps = a.zahl("napalm_dps", 0, 1000);
    kv.napalmLaenge = a.zahl("napalm_laenge", 1, 50);
    kv.napalmBreite = a.zahl("napalm_breite", 0.5, 20);
    kv.sprungAbklingzeit = a.zahl("sprung_abklingzeit", 0.5, 120);
    kv.sprungDauer = a.zahl("sprung_dauer", 0.1, 10);
    kv.sprungSchaden = a.zahl("sprung_schaden", 0, 10000);
    kv.sprungRadius = a.zahl("sprung_radius", 0.5, 50);
    kv.modulRaketenHp = a.zahl("modul_raketen_hp", 1, 100000);
    kv.modulLinksHp = a.zahl("modul_links_hp", 1, 100000);
    kv.modulRechtsHp = a.zahl("modul_rechts_hp", 1, 100000);
    kv.modulPanzerungHp = a.zahl("modul_panzerung_hp", 1, 100000);
    kv.modulBruchBonusSchaden = a.zahl("modul_bruch_bonus_schaden", 0, 100000);
    kv.modulTaumel = a.zahl("modul_taumel", 0, 30);
    kv.leibwaechterHpFaktor = a.zahl("leibwaechter_hp_faktor", 0.1, 1.0);
    kv.overdriveCooldownFaktor = a.zahl("overdrive_cooldown_faktor", 0.2, 1.0);
    kv.xpKill = a.ganzzahl("xp_kill", 0, 1000000);
    kv.xpKopfschuss = a.ganzzahl("xp_kopfschuss", 0, 1000000);
    kv.teamBonusXp = a.ganzzahl("team_bonus_xp", 0, 1000000);
    kv.buffWellen = a.ganzzahl("buff_wellen", 1, 10);
    kv.buffSchadenFaktor = a.zahl("buff_schaden_faktor", 1.0, 5.0);
    kv.buffTempoFaktor = a.zahl("buff_tempo_faktor", 1.0, 3.0);
    kv.buffFeuerrateFaktor = a.zahl("buff_feuerrate_faktor", 1.0, 3.0);
    kv.buffNachladeFaktor = a.zahl("buff_nachlade_faktor", 0.2, 1.0);
    a.pruefeUnbekannte();
    if (fehler.empty() && kv.phase3Schwelle >= kv.phase2Schwelle) {
        fehler.push_back(d + ", [kommandant_vex]: phase3_schwelle muss kleiner sein als phase2_schwelle.");
    }
}

void leseWahrnehmung(const toml::table& datei, const std::string& d, WahrnehmungWerte& w,
                     std::vector<std::string>& fehler) {
    Abschnitt a(datei, d, "wahrnehmung", fehler);
    w.entdeckungNah = a.zahl("entdeckung_nah", 0, 30);
    w.entdeckungFern = a.zahl("entdeckung_fern", 0, 60);
    w.entdeckungGeduckt = a.zahl("entdeckung_geduckt", 0.1, 10);
    w.entdeckungStill = a.zahl("entdeckung_still", 0.1, 10);
    w.laserFaktor = a.zahl("laser_faktor", 0.1, 20);
    w.laserSichtwinkel = a.zahl("laser_sichtwinkel", 1, 360);
    w.hoerweiteSchuss = a.zahl("hoerweite_schuss", 0, 1000);
    w.hoerweiteSprint = a.zahl("hoerweite_sprint", 0, 1000);
    w.hoerweiteGehen = a.zahl("hoerweite_gehen", 0, 1000);
    w.hoerweiteGeduckt = a.zahl("hoerweite_geduckt", 0, 1000);
    w.hoerweiteExplosion = a.zahl("hoerweite_explosion", 0, 1000);
    w.suchradius = a.zahl("suchradius", 1, 200);
    w.kontaktNach = a.zahl("kontakt_nach", 1, 6000);
    w.lampeReichweite = a.zahl("lampe_reichweite", 0, 100);
    w.lampeWinkel = a.zahl("lampe_winkel", 0, 90);
    w.lampeMax = a.zahl("lampe_max", 0, 60);
    w.lampeTrefferFaktor = a.zahl("lampe_treffer_faktor", 0, 1);
    a.pruefeUnbekannte();
}

void leseVerhalten(const toml::table& datei, const std::string& d, VerhaltenWerte& v,
                   std::vector<std::string>& fehler) {
    Abschnitt a(datei, d, "verhalten", fehler);
    v.deckungRadius = a.zahl("deckung_radius", 1, 200);
    v.flankeChance = a.zahl("flanke_chance", 0, 1);
    v.lugenMin = a.zahl("lugen_min", 0.1, 60);
    v.lugenMax = a.zahl("lugen_max", 0.1, 60);
    v.versteckenMin = a.zahl("verstecken_min", 0.1, 60);
    v.versteckenMax = a.zahl("verstecken_max", 0.1, 60);
    v.nachKontaktSuchen = a.zahl("nach_kontakt_suchen", 0, 600);
    a.pruefeUnbekannte();
    if (fehler.empty() && (v.lugenMin > v.lugenMax || v.versteckenMin > v.versteckenMax)) {
        fehler.push_back(d + ", [verhalten]: Die Mindestzeit darf nicht größer sein als die Höchstzeit.");
    }
}

void leseGegnerGranate(const toml::table& datei, const std::string& d, GegnerGranatenWerte& gg,
                       std::vector<std::string>& fehler) {
    Abschnitt a(datei, d, "gegner_granate", fehler);
    gg.schaden = a.zahl("schaden", 0, 100000);
    gg.radius = a.zahl("radius", 0.5, 50);
    gg.zuender = a.zahl("zuender", 0.2, 30);
    gg.wurfMin = a.zahl("wurf_min", 0, 200);
    gg.wurfMax = a.zahl("wurf_max", 1, 200);
    gg.sperre = a.zahl("sperre", 0, 6000);
    gg.abstandGlobal = a.zahl("abstand_global", 0, 6000);
    gg.versteckt = a.zahl("versteckt", 0, 600);
    a.pruefeUnbekannte();
}

void leseBeute(const toml::table& datei, const std::string& d, BeuteWerte& b, std::vector<std::string>& fehler) {
    Abschnitt a(datei, d, "beute", fehler);
    b.platteChance = a.zahl("platte_chance", 0, 1);
    b.magazinChance = a.zahl("magazin_chance", 0, 1);
    b.liegt = a.zahl("liegt", 1, 6000);
    b.seltenChance = a.optZahl("selten_chance", 0, 1, 0.06f);
    b.epischChance = a.optZahl("episch_chance", 0, 1, 0.03f);
    b.legendaerChance = a.optZahl("legendaer_chance", 0, 1, 0.012f);
    b.buffDauer = a.optZahl("buff_dauer", 1, 600, 45.0f);
    b.schadenBuffFaktor = a.optZahl("schaden_buff_faktor", 1, 5, 1.25f);
    b.tempoBuffFaktor = a.optZahl("tempo_buff_faktor", 1, 3, 1.20f);
    b.nachladeBuffFaktor = a.optZahl("nachlade_buff_faktor", 0.2, 1, 0.80f);
    a.pruefeUnbekannte();
}

void lesePuppe(const toml::table& datei, const std::string& d, PuppenWerte& pu, std::vector<std::string>& fehler) {
    Abschnitt p(datei, d, "puppe", fehler);
    pu.gesundheit = p.zahl("gesundheit", 1, 100000);
    pu.panzerFaktor = p.zahl("panzer_faktor", 0.01, 1);
    pu.wiederkehrNach = p.zahl("wiederkehr_nach", 0.2, 600);
    p.pruefeUnbekannte();
}

void leseSoldat(const toml::table& datei, const std::string& d, SoldatWerte& g, std::vector<std::string>& fehler) {
    Abschnitt a(datei, d, "soldat", fehler);
    g.gesundheit = a.zahl("gesundheit", 1, 100000);
    g.laufTempo = a.zahl("lauf_tempo", 0, 20);
    g.rennTempo = a.zahl("renn_tempo", 0, 20);
    g.sichtweite = a.zahl("sichtweite", 1, 1000);
    g.sichtwinkel = a.zahl("sichtwinkel", 1, 360);
    g.nahbereich = a.zahl("nahbereich", 0, 100);
    g.reaktionszeit = a.zahl("reaktionszeit", 0, 30);
    g.vergessenNach = a.zahl("vergessen_nach", 0, 600);
    g.drehTempo = a.zahl("dreh_tempo", 10, 3600);
    g.schaden = a.zahl("schaden", 0, 100000);
    g.feuerrate = a.zahl("feuerrate", 10, 3000);
    g.feuerstoss = a.ganzzahl("feuerstoss", 1, 100);
    g.feuerstossPause = a.zahl("feuerstoss_pause", 0.05, 60);
    g.trefferNah = a.zahl("treffer_nah", 0, 1);
    g.trefferFern = a.zahl("treffer_fern", 0, 1);
    g.trefferBewegung = a.zahl("treffer_bewegung", 0, 1);
    g.anzahl = a.ganzzahl("anzahl", 0, 40);
    g.wiederkehrNach = a.zahl("wiederkehr_nach", 0.5, 600);
    g.xpKill = a.ganzzahl("xp_kill", 0, 1000000);
    g.xpKopfschuss = a.ganzzahl("xp_kopfschuss", 0, 1000000);
    a.pruefeUnbekannte();
}

} // namespace

void leseGegner(const toml::table& datei, Werte& werte, std::vector<std::string>& fehler) {
    const std::string d = DATEIEN[2];
    pruefeAbschnitte(datei, d,
                     {"soldat", "puppe", "stuermer", "gepanzerter", "juggernaut", "infiltrator", "grenadier", "sniper",
                      "bomber", "schildtraeger", "pyromane", "phantom", "techniker", "kommandant_vex",
                      "wahrnehmung", "verhalten", "gegner_granate", "beute"},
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
