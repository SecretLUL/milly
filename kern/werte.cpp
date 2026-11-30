#include "kern/werte.h"

#include "kern/spielzustand.h" // Medaillen- und Gegner-Kennungen für das Spieler-Profil

#include <toml++/toml.hpp>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <system_error>

namespace milly {

namespace {

constexpr int DATEI_ANZAHL = 7;
const char* const DATEIEN[DATEI_ANZAHL] = {"spieler.toml", "waffen.toml",     "gegner.toml",     "attachments.toml",
                                           "wellen.toml",  "perks.toml",      "fortschritt.toml"};
// fortschritt.toml (Level-Kurven, Freischaltungen, Aufgaben) ändert nichts am Ablauf einer
// Runde und zählt deshalb nicht zur Prüfsumme: Feintunen der XP macht keine Aufnahme ungültig.
constexpr int DATEIEN_IN_PRUEFSUMME = 6;

struct SlotName {
    Slot slot;
    const char* kennung;
    const char* titel;
};
const SlotName SLOTS[SLOT_ANZAHL] = {
    {Slot::Optik, "optik", "Optik"},
    {Slot::Muendung, "muendung", "Mündung"},
    {Slot::Lauf, "lauf", "Lauf"},
    {Slot::Unterlauf, "unterlauf", "Unterlauf"},
    {Slot::Magazin, "magazin", "Magazin"},
    {Slot::Munition, "munition", "Munition"},
    {Slot::Schaft, "schaft", "Schaft"},
    {Slot::Griff, "griff", "Griff"},
    {Slot::Seitenschiene, "seitenschiene", "Seitenschiene"},
    {Slot::Abzug, "abzug", "Abzug"},
    {Slot::UmbauKit, "umbau_kit", "Umbau-Kit"},
    {Slot::Kosmetik, "kosmetik", "Tarnmuster"},
    {Slot::Anhaenger, "anhaenger", "Anhänger"},
};

// Liest Werte aus einem Abschnitt und merkt sich, welche Namen benutzt wurden.
// So fallen Tippfehler auf: Ein Name, den das Spiel nicht kennt, ist ein Fehler.
class Abschnitt {
public:
    Abschnitt(const toml::table& datei, const std::string& dateiName, const std::string& name,
              std::vector<std::string>& fehler)
        : dateiName_(dateiName), name_(name), fehler_(fehler) {
        tabelle_ = datei[name].as_table();
        if (!tabelle_) melde("Der Abschnitt [" + name + "] fehlt.");
    }

    float zahl(const char* schluessel, double min, double max) {
        gelesen_.insert(schluessel);
        if (!tabelle_) return 0.0f;
        const std::optional<double> wert = (*tabelle_)[schluessel].value<double>();
        if (!wert) {
            melde(std::string("Der Wert \"") + schluessel + "\" fehlt oder ist keine Zahl.");
            return 0.0f;
        }
        if (*wert < min || *wert > max) {
            std::ostringstream text;
            text << "Der Wert \"" << schluessel << "\" = " << *wert << " liegt außerhalb des erlaubten Bereichs ("
                 << min << " bis " << max << ").";
            melde(text.str());
        }
        return static_cast<float>(*wert);
    }

    int ganzzahl(const char* schluessel, int min, int max) {
        return static_cast<int>(zahl(schluessel, min, max) + 0.5f);
    }

    std::string text(const char* schluessel) {
        gelesen_.insert(schluessel);
        if (!tabelle_) return {};
        const std::optional<std::string> wert = (*tabelle_)[schluessel].value<std::string>();
        if (!wert || wert->empty()) {
            melde(std::string("Der Text \"") + schluessel + "\" fehlt.");
            return {};
        }
        return *wert;
    }

    // Wie zahl(), aber der Wert darf fehlen (dann gilt der Standard).
    float optZahl(const char* schluessel, double min, double max, float standard = 0.0f) {
        gelesen_.insert(schluessel);
        if (!tabelle_ || !tabelle_->contains(schluessel)) return standard;
        return zahl(schluessel, min, max);
    }

    bool optSchalter(const char* schluessel, bool standard = false) {
        gelesen_.insert(schluessel);
        if (!tabelle_ || !tabelle_->contains(schluessel)) return standard;
        const std::optional<bool> wert = (*tabelle_)[schluessel].value<bool>();
        if (!wert) {
            melde(std::string("Der Wert \"") + schluessel + "\" muss true oder false sein.");
            return standard;
        }
        return *wert;
    }

    std::string optText(const char* schluessel) {
        gelesen_.insert(schluessel);
        if (!tabelle_ || !tabelle_->contains(schluessel)) return {};
        const std::optional<std::string> wert = (*tabelle_)[schluessel].value<std::string>();
        if (!wert) {
            melde(std::string("Der Wert \"") + schluessel + "\" muss ein Text in Anführungszeichen sein.");
            return {};
        }
        return *wert;
    }

    void fehler(const std::string& text) { melde(text); }
    // Diesen Namen als bekannt merken (wenn ihn eine eigene Funktion liest).
    void markiere(const char* schluessel) { gelesen_.insert(schluessel); }

    std::vector<RueckstossSchritt> muster(const char* schluessel) {
        gelesen_.insert(schluessel);
        std::vector<RueckstossSchritt> ergebnis;
        if (!tabelle_) return ergebnis;
        const toml::array* liste = (*tabelle_)[schluessel].as_array();
        if (!liste || liste->empty()) {
            melde(std::string("Die Liste \"") + schluessel + "\" fehlt oder ist leer.");
            return ergebnis;
        }
        for (const toml::node& eintrag : *liste) {
            const toml::array* paar = eintrag.as_array();
            std::optional<double> seite, hoch;
            if (paar && paar->size() == 2) {
                seite = (*paar)[0].value<double>();
                hoch = (*paar)[1].value<double>();
            }
            if (!seite || !hoch) {
                melde(std::string("In der Liste \"") + schluessel +
                      "\" muss jeder Eintrag aus zwei Zahlen bestehen: [seitlich, hoch].");
                return {};
            }
            ergebnis.push_back({static_cast<float>(*seite), static_cast<float>(*hoch)});
        }
        return ergebnis;
    }

    // Meldet alle Namen in der Datei, die das Spiel nicht kennt.
    void pruefeUnbekannte() {
        if (!tabelle_) return;
        for (const auto& [schluessel, wert] : *tabelle_) {
            (void)wert;
            const std::string name(schluessel.str());
            if (!gelesen_.count(name)) {
                melde("Unbekannter Name \"" + name + "\". Vielleicht ein Tippfehler?");
            }
        }
    }

private:
    void melde(const std::string& text) { fehler_.push_back(dateiName_ + ", [" + name_ + "]: " + text); }

    const toml::table* tabelle_ = nullptr;
    std::string dateiName_;
    std::string name_;
    std::vector<std::string>& fehler_;
    std::set<std::string> gelesen_;
};

// Meldet Abschnitte in einer Datei, die das Spiel nicht kennt.
void pruefeAbschnitte(const toml::table& datei, const std::string& dateiName,
                      std::initializer_list<const char*> bekannte, std::vector<std::string>& fehler) {
    for (const auto& [schluessel, wert] : datei) {
        (void)wert;
        const std::string name(schluessel.str());
        bool bekannt = false;
        for (const char* b : bekannte) bekannt = bekannt || name == b;
        if (!bekannt) fehler.push_back(dateiName + ": Unbekannter Abschnitt [" + name + "].");
    }
}

void leseAusruestung(const toml::table& datei, Werte& w, std::vector<std::string>& fehler) {
    const std::string d = DATEIEN[0];
    {
        Abschnitt a(datei, d, "panzerung", fehler);
        w.panzer.platten = a.ganzzahl("platten", 0, 10);
        w.panzer.punkteProPlatte = a.zahl("punkte_pro_platte", 1, 10000);
        w.panzer.ersatzStart = a.ganzzahl("ersatz_start", 0, 100);
        w.panzer.ersatzMax = a.ganzzahl("ersatz_max", 0, 100);
        w.panzer.einsetzenDauer = a.zahl("einsetzen_dauer", 0.05, 30);
        a.pruefeUnbekannte();
        if (fehler.empty() && w.panzer.ersatzStart > w.panzer.ersatzMax) {
            fehler.push_back(d + ", [panzerung]: ersatz_start darf nicht größer sein als ersatz_max.");
        }
    }
    {
        Abschnitt a(datei, d, "messer", fehler);
        w.messer.schaden = a.zahl("schaden", 0, 100000);
        w.messer.reichweite = a.zahl("reichweite", 0.5, 10);
        w.messer.ausfallReichweite = a.zahl("ausfall_reichweite", 0.5, 10);
        w.messer.dauer = a.zahl("dauer", 0.1, 5);
        w.messer.trefferNach = a.zahl("treffer_nach", 0.0, 5);
        w.messer.rueckseiteWinkel = a.zahl("rueckseite_winkel", 0, 180);
        w.messer.ausgeruestetTempoFaktor = a.optZahl("ausgeruestet_tempo_faktor", 0.5, 2.5, 1.15f);
        w.messer.ausgeruestetRutschFaktor = a.optZahl("ausgeruestet_rutsch_faktor", 0.5, 2.5, 1.08f);
        w.messer.ziehen = a.optZahl("ziehen", 0.05, 3.0, 0.28f);
        w.messer.schnellDauer = a.optZahl("schnell_dauer", 0.1, 5.0, 0.34f);
        w.messer.schnellTrefferNach = a.optZahl("schnell_treffer_nach", 0.0, 5.0, 0.11f);
        w.messer.schnellSchaden = a.optZahl("schnell_schaden", 0, 100000, 110.0f);
        w.messer.schnellReichweite = a.optZahl("schnell_reichweite", 0.5, 10.0, 2.3f);
        w.messer.schwerDauer = a.optZahl("schwer_dauer", 0.1, 5.0, 0.56f);
        w.messer.schwerTrefferNach = a.optZahl("schwer_treffer_nach", 0.0, 5.0, 0.17f);
        w.messer.schwerSchaden = a.optZahl("schwer_schaden", 0, 100000, 180.0f);
        w.messer.schwerReichweite = a.optZahl("schwer_reichweite", 0.5, 10.0, 3.1f);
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
        Abschnitt a(datei, d, "munition", fehler);
        w.munition.granatwerferReserve = a.ganzzahl("granatwerfer_reserve", 0, 1000);
        w.munition.schrotReserve = a.ganzzahl("schrot_reserve", 0, 1000);
        a.pruefeUnbekannte();
    }
    // M5a: Serien und Medaillen.
    {
        Abschnitt a(datei, d, "serien", fehler);
        w.serien.fenster = a.zahl("fenster", 0.1, 30);
        w.serien.xpDoppel = a.ganzzahl("xp_doppel", 0, 100000);
        w.serien.xpDreifach = a.ganzzahl("xp_dreifach", 0, 100000);
        w.serien.xpVierfach = a.ganzzahl("xp_vierfach", 0, 100000);
        w.serien.xpRampage = a.ganzzahl("xp_rampage", 0, 100000);
        w.serien.xpUnaufhaltsam = a.ganzzahl("xp_unaufhaltsam", 0, 100000);
        a.pruefeUnbekannte();
    }
    {
        static_assert(MEDAILLEN_ANZAHL == 33, "MedaillenWerte::xp Groesse pruefen");
        Abschnitt a(datei, d, "medaillen", fehler);
        w.medaillen.weitschussAb = a.zahl("weitschuss_ab", 1, 1000);
        w.medaillen.messersSchneideUnter = a.zahl("messers_schneide_unter", 1, 1000);
        w.medaillen.blitzschussBis = a.optZahl("blitzschuss_bis", 0.05, 10, 0.65f);
        w.medaillen.schnellzieherBis = a.optZahl("schnellzieher_bis", 0.1, 15, 2.0f);
        w.medaillen.entschaerftUnter = a.optZahl("entschaerft_unter", 0.5, 50, 5.0f);
        w.medaillen.todVonObenAb = a.optZahl("tod_von_oben_ab", 0.5, 50, 3.0f);
        w.medaillen.parkourBis = a.optZahl("parkour_bis", 0.1, 15, 2.5f);
        w.medaillen.feuertaufeFenster = a.optZahl("feuerteufel_fenster", 0.5, 30, 4.0f);
        w.medaillen.nachtjaegerKills = a.ganzzahl("nachtjaeger_kills", 1, 100);
        for (int m = 0; m < MEDAILLEN_ANZAHL; ++m) {
            const std::string schluessel = std::string("xp_") + medaillenKennung(static_cast<Medaille>(m));
            w.medaillen.xp[static_cast<std::size_t>(m)] = a.ganzzahl(schluessel.c_str(), 0, 100000);
        }
        a.pruefeUnbekannte();
    }
    if (datei.contains("koop")) {
        Abschnitt a(datei, d, "koop", fehler);
        KoopWerte& kp = w.koop;
        kp.aufhebSchutzDauer = a.zahl("aufheb_schutz_dauer", 0, 30);
        kp.aufhebSchutzFaktor = a.zahl("aufheb_schutz_faktor", 0, 1);
        kp.assistMinSchadenAnteil = a.zahl("assist_min_schaden_anteil", 0.01, 1);
        kp.assistXp = a.ganzzahl("assist_xp", 0, 100000);
        kp.retterFenster = a.zahl("retter_fenster", 0.1, 30);
        kp.retterXp = a.ganzzahl("retter_xp", 0, 100000);
        kp.sanitaeterXp = a.ganzzahl("sanitaeter_xp", 0, 100000);
        a.pruefeUnbekannte();
    }
    if (datei.contains("feld_ausruestung")) {
        Abschnitt a(datei, d, "feld_ausruestung", fehler);
        FeldAusruestungWerte& fa = w.feld;
        fa.cooldownMunition = a.zahl("cooldown_munition", 1, 600);
        fa.cooldownPlatten = a.zahl("cooldown_platten", 1, 600);
        fa.cooldownSanitaeter = a.optZahl("cooldown_sanitaeter", 1, 600, 80.0f);
        fa.cooldownSpezialMagazin = a.optZahl("cooldown_spezialmagazin", 1, 600, 60.0f);
        fa.cooldownAdrenalin = a.optZahl("cooldown_adrenalin", 1, 900, 150.0f);
        fa.killBonus = a.zahl("kill_bonus", 0, 60);
        fa.aufhebenBonus = a.zahl("aufheben_bonus", 0, 60);
        fa.startLadung = a.zahl("start_ladung", 0, 1);
        fa.dauer = a.zahl("dauer", 5, 600);
        fa.ladungen = a.ganzzahl("ladungen", 1, 20);
        fa.reichweite = a.zahl("reichweite", 0.5, 10);
        fa.plattenBonus = a.ganzzahl("platten_bonus", 0, 10);
        a.pruefeUnbekannte();
    }
    if (datei.contains("killstreaks")) {
        Abschnitt a(datei, d, "killstreaks", fehler);
        KillstreakWerte& ks = w.killstreaks;
        ks.uavKills = a.ganzzahl("uav_kills", 1, 100);
        ks.uavDauer = a.zahl("uav_dauer", 2, 120);
        ks.moerserKills = a.ganzzahl("moerser_kills", 1, 100);
        ks.moerserSalven = a.ganzzahl("moerser_salven", 1, 20);
        ks.moerserDauer = a.zahl("moerser_dauer", 0.5, 30);
        ks.moerserVorwarnung = a.zahl("moerser_vorwarnung", 0.2, 10);
        ks.moerserStreuung = a.zahl("moerser_streuung", 0.5, 40);
        ks.moerserSchaden = a.zahl("moerser_schaden", 1, 10000);
        ks.moerserRadius = a.zahl("moerser_radius", 0.5, 30);
        ks.overdriveKills = a.ganzzahl("overdrive_kills", 1, 100);
        ks.overdriveDauer = a.zahl("overdrive_dauer", 2, 120);
        ks.overdriveSchadenFaktor = a.zahl("overdrive_schaden_faktor", 1, 5);
        ks.overdriveTempoFaktor = a.zahl("overdrive_tempo_faktor", 1, 3);
        ks.overdriveFeuerrateFaktor = a.optZahl("overdrive_feuerrate_faktor", 1, 3, 1.25f);
        a.pruefeUnbekannte();
    }
    // --- Grundgerüst 29.11.2026: je Feature ein eigener Abschnitt (fehlt einer, gelten die Standardwerte aus werte.h) ---
    // Gruppe „feld“
    if (datei.contains("feld_sanitaeter")) {
        Abschnitt a(datei, d, "feld_sanitaeter", fehler);
        SanitaeterWerte& sw = w.sanitaeter;
        sw.radius = a.zahl("radius", 0.5, 30);
        sw.dauer = a.zahl("dauer", 1, 300);
        sw.heilungProSek = a.zahl("heilung_pro_sek", 0, 1000);
        sw.aufhebenFaktor = a.zahl("aufheben_faktor", 0.05, 1);
        sw.stationHp = a.zahl("station_hp", 0, 100000);
        sw.explosionSchaden = a.optZahl("explosion_schaden", 0, 100000, 160.0f);
        a.pruefeUnbekannte();
    }
    if (datei.contains("feld_spezialmagazin")) {
        Abschnitt a(datei, d, "feld_spezialmagazin", fehler);
        SpezialMagazinWerte& sm = w.spezialMagazin;
        sm.schadenFaktor = a.zahl("schaden_faktor", 1, 5);
        sm.helmDurchschlag = a.zahl("helm_durchschlag", 0, 1);
        sm.panzerDurchschlag = a.zahl("panzer_durchschlag", 0, 1);
        sm.magazine = a.ganzzahl("magazine", 1, 10);
        a.pruefeUnbekannte();
    }
    if (datei.contains("feld_adrenalin")) {
        Abschnitt a(datei, d, "feld_adrenalin", fehler);
        AdrenalinWerte& ad = w.adrenalin;
        ad.hpAnteil = a.zahl("hp_anteil", 0.05, 1);
        ad.unverwundbar = a.zahl("unverwundbar", 0, 10);
        ad.aufstehDauer = a.zahl("aufsteh_dauer", 0, 5);
        a.pruefeUnbekannte();
    }
    // Gruppe „luftschlag“
    if (datei.contains("ks_stoerimpuls")) {
        Abschnitt a(datei, d, "ks_stoerimpuls", fehler);
        StoerImpulsWerte& si = w.killstreaks.stoerImpuls;
        si.kills = a.ganzzahl("kills", 1, 100);
        si.vorwarnung = a.zahl("vorwarnung", 0, 10);
        si.stunDauer = a.zahl("stun_dauer", 0, 10);
        si.debuffDauer = a.zahl("debuff_dauer", 0, 120);
        si.genauigkeitFaktor = a.zahl("genauigkeit_faktor", 0, 1);
        si.tempoFaktor = a.zahl("tempo_faktor", 0.1, 1);
        si.bossFaktor = a.zahl("boss_faktor", 0, 1);
        a.pruefeUnbekannte();
    }
    if (datei.contains("ks_napalm")) {
        Abschnitt a(datei, d, "ks_napalm", fehler);
        NapalmWerte& na = w.killstreaks.napalm;
        na.kills = a.ganzzahl("kills", 1, 100);
        na.laenge = a.zahl("laenge", 2, 80);
        na.breite = a.zahl("breite", 1, 30);
        na.dauer = a.zahl("dauer", 1, 60);
        na.schadenProSek = a.zahl("schaden_pro_sek", 0, 5000);
        na.vorwarnung = a.zahl("vorwarnung", 0, 10);
        na.zielReichweite = a.zahl("ziel_reichweite", 5, 300);
        na.spielerSchadenFaktor = a.zahl("spieler_schaden_faktor", 0, 1);
        a.pruefeUnbekannte();
    }
    // Gruppe „geschuetz“
    if (datei.contains("ks_sentry")) {
        Abschnitt a(datei, d, "ks_sentry", fehler);
        SpielerSentryWerte& se = w.killstreaks.sentry;
        se.kills = a.ganzzahl("kills", 1, 100);
        se.dauer = a.zahl("dauer", 1, 600);
        se.schuss = a.ganzzahl("schuss", 1, 5000);
        se.schaden = a.zahl("schaden", 0, 10000);
        se.feuerrate = a.zahl("feuerrate", 1, 6000);
        se.reichweite = a.zahl("reichweite", 1, 200);
        se.schwenkTempo = a.zahl("schwenk_tempo", 1, 3600);
        se.streuung = a.zahl("streuung", 0, 30);
        se.hp = a.zahl("hp", 1, 100000);
        se.aufbauZeit = a.zahl("aufbau_zeit", 0, 10);
        se.aufstellAbstand = a.zahl("aufstell_abstand", 0.8, 3);
        se.gegnerTrefferNah = a.zahl("gegner_treffer_nah", 0, 1);
        se.gegnerTrefferFern = a.zahl("gegner_treffer_fern", 0, 1);
        se.gegnerReichweite = a.zahl("gegner_reichweite", 0, 200);
        a.pruefeUnbekannte();
    }
    if (datei.contains("ks_drohnen")) {
        Abschnitt a(datei, d, "ks_drohnen", fehler);
        JaegerDrohnenWerte& dr = w.killstreaks.drohnen;
        dr.kills = a.ganzzahl("kills", 1, 100);
        dr.anzahl = a.ganzzahl("anzahl", 1, 3); // höchstens 3 (Netz-Obergrenze MAX_JAEGER_DROHNEN je Spieler)
        dr.tempo = a.zahl("tempo", 1, 80);
        dr.sprengRadius = a.zahl("spreng_radius", 0.5, 30);
        dr.sprengSchaden = a.zahl("spreng_schaden", 0, 100000);
        dr.lebensdauer = a.zahl("lebensdauer", 1, 120);
        dr.startAbstand = a.zahl("start_abstand", 0, 5);
        dr.suchRadius = a.zahl("such_radius", 1, 300);
        dr.flugHoehe = a.zahl("flug_hoehe", 0.6, 2.0);
        dr.zuenderAbstand = a.zahl("zuender_abstand", 0.3, 5);
        dr.prioSniper = a.zahl("prio_sniper", 0, 100);
        dr.prioGrenadier = a.zahl("prio_grenadier", 0, 100);
        dr.prioHvt = a.zahl("prio_hvt", 0, 100);
        dr.prioBoss = a.zahl("prio_boss", 0, 100);
        dr.prioGruppe = a.zahl("prio_gruppe", 0, 100);
        a.pruefeUnbekannte();
    }
    // Gruppe „juggernaut“
    if (datei.contains("ks_juggernaut")) {
        Abschnitt a(datei, d, "ks_juggernaut", fehler);
        JuggernautAnzugWerte& ja = w.killstreaks.juggernaut;
        ja.kills = a.ganzzahl("kills", 1, 100);
        ja.munition = a.ganzzahl("munition", 1, 5000);
        ja.schaden = a.zahl("schaden", 0, 10000);
        ja.feuerrate = a.zahl("feuerrate", 1, 6000);
        ja.anlaufZeit = a.zahl("anlauf_zeit", 0, 5);
        ja.streuung = a.zahl("streuung", 0, 30);
        ja.bonusPanzerung = a.zahl("bonus_panzerung", 0, 100000);
        ja.tempoFaktor = a.zahl("tempo_faktor", 0.1, 2);
        ja.schadenFaktor = a.zahl("schaden_faktor", 0, 1);
        ja.dauer = a.zahl("dauer", 0, 600);
        // Welle 2 (Gruppe „juggernaut“)
        ja.anlegeZeit = a.zahl("anlege_zeit", 0, 5);
        ja.auslaufZeit = a.zahl("auslauf_zeit", 0.05, 5);
        ja.kopfFaktor = a.zahl("kopf_faktor", 0, 10);
        ja.gliederFaktor = a.zahl("glieder_faktor", 0, 5);
        ja.reichweiteVoll = a.zahl("reichweite_voll", 0, 1000);
        ja.reichweiteMin = a.zahl("reichweite_min", 0, 2000);
        ja.schadenMinFaktor = a.zahl("schaden_min_faktor", 0, 1);
        ja.leuchtspurJede = a.ganzzahl("leuchtspur_jede", 0, 100);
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
                     {"bewegung", "rutschen", "klettern", "koerper", "gesundheit", "panzerung", "messer", "munition", "serien",
                      "medaillen", "koop", "feld_ausruestung", "killstreaks",
                      // Grundgerüst 29.11.2026: je Feature ein eigener Abschnitt
                      "feld_sanitaeter", "feld_spezialmagazin", "feld_adrenalin", "ks_stoerimpuls", "ks_napalm",
                      "ks_sentry", "ks_drohnen", "ks_juggernaut"},
                     fehler);
    {
        Abschnitt a(datei, d, "bewegung", fehler);
        s.laufTempo = a.zahl("lauf_tempo", 0.5, 30);
        s.sprintTempo = a.zahl("sprint_tempo", 0.5, 40);
        s.duckTempo = a.zahl("duck_tempo", 0.2, 30);
        s.zielTempoFaktor = a.zahl("ziel_tempo_faktor", 0.1, 1.0);
        s.beschleunigung = a.zahl("beschleunigung", 1, 1000);
        s.bremsen = a.zahl("bremsen", 1, 1000);
        s.luftSteuerung = a.zahl("luft_steuerung", 0, 1000);
        s.sprungHoehe = a.zahl("sprung_hoehe", 0.1, 10);
        s.schwerkraft = a.zahl("schwerkraft", 1, 100);
        a.pruefeUnbekannte();
    }
    {
        Abschnitt a(datei, d, "rutschen", fehler);
        s.rutschMindestTempo = a.zahl("mindest_tempo", 0.5, 40);
        s.rutschStartTempo = a.zahl("start_tempo", 0.5, 60);
        s.rutschReibung = a.zahl("reibung", 0.1, 200);
        s.rutschEndeTempo = a.zahl("ende_tempo", 0.1, 40);
        s.rutschAbklingzeit = a.zahl("abklingzeit", 0, 10);
        a.pruefeUnbekannte();
    }
    {
        Abschnitt a(datei, d, "klettern", fehler);
        s.kletterMinHoehe = a.zahl("min_hoehe", 0.2, 3);
        s.kletterMaxHoehe = a.zahl("max_hoehe", 0.3, 5);
        s.kletterReichweite = a.zahl("reichweite", 0.1, 3);
        s.kletterDauer = a.zahl("dauer", 0.05, 3);
        a.pruefeUnbekannte();
    }
    {
        Abschnitt a(datei, d, "koerper", fehler);
        s.radius = a.zahl("radius", 0.15, 1.0);
        s.hoeheStehend = a.zahl("hoehe_stehend", 1.0, 2.5);
        s.hoeheGeduckt = a.zahl("hoehe_geduckt", 0.75, 2.0);
        s.augenhoeheStehend = a.zahl("augenhoehe_stehend", 0.8, 2.4);
        s.augenhoeheGeduckt = a.zahl("augenhoehe_geduckt", 0.4, 2.0);
        s.duckDauer = a.zahl("duck_dauer", 0.02, 2);
        a.pruefeUnbekannte();
    }
    {
        Abschnitt a(datei, d, "gesundheit", fehler);
        s.gesundheitMax = a.zahl("maximum", 1, 100000);
        s.regenerationVerzoegerung = a.zahl("regeneration_verzoegerung", 0, 600);
        s.regenerationProSekunde = a.zahl("regeneration_pro_sekunde", 0, 100000);
        s.neustartNachTod = a.zahl("neustart_nach_tod", 0.2, 60);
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

// Liest eine Waffe aus waffen.toml (Abschnitt nach Waffenklasse, z. B. [mp]).
void leseEineWaffe(const toml::table& datei, const std::string& d, WaffenKlasse klasse, WaffenWerte& w,
                   std::vector<std::string>& fehler) {
    const char* name = waffenKennung(klasse);
    Abschnitt a(datei, d, name, fehler);
    w.klasse = klasse;
    w.name = a.text("name");
    w.schaden = a.zahl("schaden", 0, 100000);
    w.kopfFaktor = a.zahl("kopf_faktor", 0, 100);
    w.koerperFaktor = a.zahl("koerper_faktor", 0, 100);
    w.gliederFaktor = a.zahl("glieder_faktor", 0, 100);
    w.reichweiteVoll = a.zahl("reichweite_voll", 0, 10000);
    w.reichweiteMin = a.zahl("reichweite_min", 0, 10000);
    w.schadenMinFaktor = a.zahl("schaden_min_faktor", 0, 1);
    w.feuerrate = a.zahl("feuerrate", 10, 3000);
    w.magazin = a.ganzzahl("magazin", 1, 1000);
    w.nachladezeit = a.zahl("nachladezeit", 0.05, 30);
    w.zielzeit = a.zahl("zielzeit", 0.02, 5);
    w.sprintZuSchuss = a.zahl("sprint_zu_schuss", 0, 5);
    w.laufTempoFaktor = a.zahl("lauf_tempo_faktor", 0.1, 2);
    w.zielSichtfeld = a.zahl("ziel_sichtfeld", 0.1, 1);
    w.zielEmpfindlichkeit = a.zahl("ziel_empfindlichkeit", 0.05, 2);
    w.streuungHuefte = a.zahl("streuung_huefte", 0, 45);
    w.streuungZiel = a.zahl("streuung_ziel", 0, 45);
    w.streuungBewegung = a.zahl("streuung_bewegung", 0, 45);
    w.streuungLuft = a.zahl("streuung_luft", 0, 45);
    w.rueckstossHoch = a.zahl("rueckstoss_hoch", 0, 20);
    w.rueckstossSeite = a.zahl("rueckstoss_seite", 0, 20);
    w.rueckstossZielFaktor = a.zahl("rueckstoss_ziel_faktor", 0, 5);
    w.rueckstossErholung = a.zahl("rueckstoss_erholung", 0.1, 100);
    w.rueckstossTempo = a.zahl("rueckstoss_tempo", 1, 200);
    w.kameraRuck = a.zahl("kamera_ruck", 0, 10);
    w.rueckstossMuster = a.muster("rueckstoss_muster");
    w.gewichtKg = a.zahl("gewicht_kg", 0, 100);
    w.lautstaerke = a.zahl("lautstaerke", 0, 10);
    w.durchschlag = a.zahl("durchschlag", 0, 10);
    w.durchschlagSchadenFaktor = a.zahl("durchschlag_schaden_faktor", 0, 1);
    // M4
    w.ziehen = a.zahl("ziehen", 0.05, 5);
    w.reserveMagazine = a.ganzzahl("reserve_magazine", 0, 100);
    w.automatisch = a.optSchalter("automatisch", true);
    w.kugeln = static_cast<int>(a.optZahl("kugeln", 1, 64, 1.0f) + 0.5f);
    w.schrotStreuung = a.optZahl("schrot_streuung", 0, 45);
    w.pumpe = a.optSchalter("pumpe");
    w.einzelnNachladen = a.optSchalter("einzeln_nachladen");
    w.nachladenLeer = a.optZahl("nachladen_leer", 0, 10);
    // Sniper-Einschub: fest eingebaute Optik (die L115A3 hat ein Zielfernrohr statt Kimme und Korn), Wackeln im
    // Visier, Durchschuss durch Gegner.
    const std::string grundOptik = a.optText("grund_optik");
    if (grundOptik == "zielfernrohr") w.optik = OptikArt::Zielfernrohr;
    else if (grundOptik == "rotpunkt") w.optik = OptikArt::Rotpunkt;
    else if (grundOptik == "holo") w.optik = OptikArt::Holo;
    else if (grundOptik == "waermebild") w.optik = OptikArt::Waermebild;
    else if (!grundOptik.empty()) a.fehler("Unbekannte grund_optik \"" + grundOptik + "\". Es gibt: rotpunkt, holo, zielfernrohr, waermebild.");
    w.zoom = a.optZahl("grund_zoom", 0, 40);
    if (w.optik == OptikArt::Zielfernrohr && w.zoom <= 0.0f) a.fehler("Zu grund_optik = \"zielfernrohr\" gehört grund_zoom.");
    w.wackeln = a.optZahl("wackeln", 0, 10);
    w.durchschussGegner = static_cast<int>(a.optZahl("durchschuss_gegner", 0, 5) + 0.5f);
    w.durchschussFaktor = a.optZahl("durchschuss_faktor", 0, 1, 1.0f);
    // Projektilwaffen (M32 GL, Taktische Armbrust): Granate oder Bolzen fliegt im Bogen.
    w.projektil = a.optSchalter("projektil");
    w.ohneKammer = a.optSchalter("ohne_kammer");
    const std::string pWirkung = a.optText("projektil_wirkung");
    if (pWirkung.empty() || pWirkung == "explosion") w.projektilWirkung = ProjektilWirkung::Explosion;
    else if (pWirkung == "bolzen") w.projektilWirkung = ProjektilWirkung::Bolzen;
    else if (pWirkung == "sprengbolzen") w.projektilWirkung = ProjektilWirkung::Sprengbolzen;
    else if (pWirkung == "blendbolzen") w.projektilWirkung = ProjektilWirkung::Blendbolzen;
    else if (pWirkung == "rauchbolzen") w.projektilWirkung = ProjektilWirkung::Rauchbolzen;
    else if (pWirkung == "rakete") w.projektilWirkung = ProjektilWirkung::Rakete;
    else a.fehler("Unbekannte projektil_wirkung \"" + pWirkung + "\". Es gibt: explosion, bolzen, sprengbolzen, blendbolzen, rauchbolzen, rakete.");
    w.projektilTempo = a.optZahl("projektil_tempo", 5, 300, 55.0f);
    w.projektilSchwerkraft = a.optZahl("projektil_schwerkraft", 0, 100, 9.81f);
    w.explosionsRadius = a.optZahl("explosions_radius", 0, 50, 0.0f);
    w.projektilZuender = a.optZahl("projektil_zuender", 0, 10, 0.0f);
    w.eigenschadenFaktor = a.optZahl("eigenschaden_faktor", 0, 5, 0.6f);
    // Serienmäßiger Panzer-Durchschlag (z. B. P90 5,7x28 mm).
    w.schadenGepanzertFaktor = a.optZahl("schaden_gepanzert_faktor", 0.1, 5.0, 1.0f);
    // Fest verbauter Schalldämpfer / lautlose Waffe (z. B. AS VAL, Taktische Armbrust): kein Mündungsfeuer.
    w.schalldaempfer = a.optSchalter("grund_schalldaempfer");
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
                     {"sturmgewehr", "mp", "schrotflinte", "pistole", "scharfschuetze", "lmg", "granatwerfer", "dmr",
                      "sturmgewehr_leise", "deagle", "revolver", "aa12", "p90", "vector", "armbrust", "rpg",
                      "flammenwerfer",
                      "gewicht", "unterlauf_granatwerfer", "unterlauf_schrotflinte", "handgranate",
                      "splittergranate", "blendgranate", "rauchgranate", "molotov", "c4", "claymore", "stim"},
                     fehler);
    {
        Abschnitt g(datei, d, "handgranate", fehler);
        HandgranatenWerte& h = werte.handgranate;
        h.wurfTempo = g.zahl("wurf_tempo", 1, 100);
        h.wurfAnheben = g.zahl("wurf_anheben", -45, 80);
        h.schwerkraft = g.zahl("schwerkraft", 0, 100);
        h.abprall = g.zahl("abprall", 0, 1);
        h.reibung = g.zahl("reibung", 0, 1);
        h.zuender = g.zahl("zuender", 0.2, 30);
        h.splitterAnzahl = g.ganzzahl("splitter_anzahl", 0, 20);
        h.taktischAnzahl = g.ganzzahl("taktisch_anzahl", 0, 20);
        g.pruefeUnbekannte();
    }
    {
        Abschnitt g(datei, d, "splittergranate", fehler);
        werte.splitter.schaden = g.zahl("schaden", 0, 100000);
        werte.splitter.radius = g.zahl("radius", 0.5, 50);
        werte.splitter.eigenschadenFaktor = g.zahl("eigenschaden_faktor", 0, 5);
        g.pruefeUnbekannte();
    }
    {
        Abschnitt g(datei, d, "blendgranate", fehler);
        werte.blend.radius = g.zahl("radius", 0.5, 100);
        werte.blend.blindDauer = g.zahl("blind_dauer", 0, 60);
        werte.blend.spielerDauer = g.zahl("spieler_dauer", 0, 60);
        g.pruefeUnbekannte();
    }
    {
        Abschnitt g(datei, d, "rauchgranate", fehler);
        werte.rauch.radius = g.zahl("radius", 0.5, 50);
        werte.rauch.dauer = g.zahl("dauer", 0.5, 600);
        werte.rauch.aufbau = g.zahl("aufbau", 0.05, 30);
        g.pruefeUnbekannte();
    }
    if (datei.contains("molotov")) {
        Abschnitt g(datei, d, "molotov", fehler);
        werte.molotov.schadenProSek = g.zahl("schaden_pro_sek", 1, 10000);
        werte.molotov.radius = g.zahl("radius", 0.5, 30);
        werte.molotov.dauer = g.zahl("dauer", 0.5, 120);
        werte.molotov.eigenschadenFaktor = g.zahl("eigenschaden_faktor", 0, 5);
        werte.molotov.aufprallSchaden = g.zahl("aufprall_schaden", 0, 10000);
        g.pruefeUnbekannte();
    }
    if (datei.contains("c4")) {
        Abschnitt g(datei, d, "c4", fehler);
        werte.c4.schaden = g.zahl("schaden", 1, 100000);
        werte.c4.radius = g.zahl("radius", 0.5, 50);
        werte.c4.wurfTempo = g.zahl("wurf_tempo", 1, 60);
        werte.c4.maxAktiv = g.ganzzahl("max_aktiv", 1, 8);
        werte.c4.eigenschadenFaktor = g.zahl("eigenschaden_faktor", 0, 5);
        werte.c4.panzerFaktor = g.zahl("panzer_faktor", 0.1, 10);
        g.pruefeUnbekannte();
    }
    if (datei.contains("claymore")) {
        Abschnitt g(datei, d, "claymore", fehler);
        werte.claymore.schaden = g.zahl("schaden", 1, 100000);
        werte.claymore.radius = g.zahl("radius", 0.5, 50);
        werte.claymore.winkelGrad = g.zahl("winkel_grad", 5, 180);
        werte.claymore.ausloeseReichweite = g.zahl("ausloese_reichweite", 0.5, 20);
        werte.claymore.ausloeseZeit = g.zahl("ausloese_zeit", 0, 5);
        werte.claymore.armZeit = g.zahl("arm_zeit", 0, 10);
        werte.claymore.maxAktiv = g.ganzzahl("max_aktiv", 1, 8);
        werte.claymore.eigenschadenFaktor = g.zahl("eigenschaden_faktor", 0, 5);
        g.pruefeUnbekannte();
    }
    if (datei.contains("stim")) {
        Abschnitt g(datei, d, "stim", fehler);
        werte.stim.heilung = g.zahl("heilung", 1, 10000);
        werte.stim.speedFaktor = g.zahl("speed_faktor", 1, 3);
        werte.stim.speedDauer = g.zahl("speed_dauer", 0.5, 60);
        werte.stim.anwendungDauer = g.zahl("anwendung_dauer", 0.05, 5);
        g.pruefeUnbekannte();
    }
    {
        Abschnitt g(datei, d, "gewicht", fehler);
        werte.gewicht.zielzeitProKg = g.zahl("zielzeit_pro_kg", 0, 2);
        werte.gewicht.sprintZuSchussProKg = g.zahl("sprint_zu_schuss_pro_kg", 0, 2);
        werte.gewicht.laufTempoProKg = g.zahl("lauf_tempo_pro_kg", 0, 0.5);
        g.pruefeUnbekannte();
    }
    {
        Abschnitt g(datei, d, "unterlauf_granatwerfer", fehler);
        GranatwerferWerte& gw = werte.granatwerfer;
        gw.schaden = g.zahl("schaden", 0, 100000);
        gw.radius = g.zahl("radius", 0.5, 50);
        gw.tempo = g.zahl("tempo", 5, 300);
        gw.schwerkraft = g.zahl("schwerkraft", 0, 100);
        gw.magazin = g.ganzzahl("magazin", 1, 100);
        gw.nachladezeit = g.zahl("nachladezeit", 0.05, 30);
        gw.eigenschadenFaktor = g.zahl("eigenschaden_faktor", 0, 5);
        gw.rueckstossHoch = g.zahl("rueckstoss_hoch", 0, 30);
        g.pruefeUnbekannte();
    }
    {
        Abschnitt g(datei, d, "unterlauf_schrotflinte", fehler);
        SchrotWerte& s = werte.schrot;
        s.schaden = g.zahl("schaden", 0, 100000);
        s.kugeln = g.ganzzahl("kugeln", 1, 64);
        s.streuung = g.zahl("streuung", 0, 45);
        s.reichweiteVoll = g.zahl("reichweite_voll", 0, 10000);
        s.reichweiteMin = g.zahl("reichweite_min", 0, 10000);
        s.schadenMinFaktor = g.zahl("schaden_min_faktor", 0, 1);
        s.magazin = g.ganzzahl("magazin", 1, 100);
        s.nachladezeit = g.zahl("nachladezeit", 0.05, 30);
        s.feuerabstand = g.zahl("feuerabstand", 0.05, 10);
        s.rueckstossHoch = g.zahl("rueckstoss_hoch", 0, 30);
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
        if (klasse == WaffenKlasse::Flammenwerfer && !datei.contains("flammenwerfer")) {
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

void leseGegner(const toml::table& datei, Werte& werte, std::vector<std::string>& fehler) {
    const std::string d = DATEIEN[2];
    SoldatWerte& g = werte.soldat;
    pruefeAbschnitte(datei, d,
                     {"soldat", "puppe", "stuermer", "gepanzerter", "juggernaut", "infiltrator", "grenadier", "sniper",
                      "bomber", "schildtraeger", "pyromane", "phantom", "techniker", "kommandant_vex",
                      "wahrnehmung", "verhalten", "gegner_granate", "beute"},
                     fehler);
    {
        Abschnitt a(datei, d, "stuermer", fehler);
        StuermerWerte& s = werte.stuermer;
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
    {
        Abschnitt a(datei, d, "gepanzerter", fehler);
        GepanzerterWerte& gp = werte.gepanzerter;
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
    {
        Abschnitt a(datei, d, "juggernaut", fehler);
        JuggernautWerte& j = werte.juggernaut;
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
    {
        Abschnitt a(datei, d, "infiltrator", fehler);
        InfiltratorWerte& in = werte.infiltrator;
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
    {
        Abschnitt a(datei, d, "grenadier", fehler);
        GrenadierWerte& gr = werte.grenadier;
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
    {
        Abschnitt a(datei, d, "sniper", fehler);
        SniperWerte& sn = werte.sniper;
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
    if (datei.contains("bomber")) {
        Abschnitt a(datei, d, "bomber", fehler);
        BomberWerte& bm = werte.bomber;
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
    if (datei.contains("schildtraeger")) {
        Abschnitt a(datei, d, "schildtraeger", fehler);
        SchildtraegerWerte& st = werte.schildtraeger;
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
    if (datei.contains("pyromane")) {
        Abschnitt a(datei, d, "pyromane", fehler);
        PyromaneWerte& py = werte.pyromane;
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
    if (datei.contains("phantom")) {
        Abschnitt a(datei, d, "phantom", fehler);
        PhantomWerte& ph = werte.phantom;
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
    if (datei.contains("techniker")) {
        Abschnitt a(datei, d, "techniker", fehler);
        TechnikerWerte& tk = werte.techniker;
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
    if (datei.contains("kommandant_vex")) {
        Abschnitt a(datei, d, "kommandant_vex", fehler);
        KommandantVexWerte& kv = werte.kommandantVex;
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
    {
        Abschnitt a(datei, d, "wahrnehmung", fehler);
        WahrnehmungWerte& w = werte.wahrnehmung;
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
    {
        Abschnitt a(datei, d, "verhalten", fehler);
        VerhaltenWerte& v = werte.verhalten;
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
    {
        Abschnitt a(datei, d, "gegner_granate", fehler);
        GegnerGranatenWerte& gg = werte.gegnerGranate;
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
    {
        Abschnitt a(datei, d, "beute", fehler);
        werte.beute.platteChance = a.zahl("platte_chance", 0, 1);
        werte.beute.magazinChance = a.zahl("magazin_chance", 0, 1);
        werte.beute.liegt = a.zahl("liegt", 1, 6000);
        werte.beute.seltenChance = a.optZahl("selten_chance", 0, 1, 0.06f);
        werte.beute.epischChance = a.optZahl("episch_chance", 0, 1, 0.03f);
        werte.beute.legendaerChance = a.optZahl("legendaer_chance", 0, 1, 0.012f);
        werte.beute.buffDauer = a.optZahl("buff_dauer", 1, 600, 45.0f);
        werte.beute.schadenBuffFaktor = a.optZahl("schaden_buff_faktor", 1, 5, 1.25f);
        werte.beute.tempoBuffFaktor = a.optZahl("tempo_buff_faktor", 1, 3, 1.20f);
        werte.beute.nachladeBuffFaktor = a.optZahl("nachlade_buff_faktor", 0.2, 1, 0.80f);
        a.pruefeUnbekannte();
    }
    {
        Abschnitt p(datei, d, "puppe", fehler);
        werte.puppe.gesundheit = p.zahl("gesundheit", 1, 100000);
        werte.puppe.panzerFaktor = p.zahl("panzer_faktor", 0.01, 1);
        werte.puppe.wiederkehrNach = p.zahl("wiederkehr_nach", 0.2, 600);
        p.pruefeUnbekannte();
    }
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

// Liest eine Farbe wie "#6B7A4F".
bool leseFarbe(const std::string& text, std::uint32_t* farbe) {
    if (text.size() != 7 || text[0] != '#') return false;
    std::uint32_t wert = 0;
    for (std::size_t i = 1; i < 7; ++i) {
        const char c = text[i];
        std::uint32_t ziffer = 0;
        if (c >= '0' && c <= '9') ziffer = static_cast<std::uint32_t>(c - '0');
        else if (c >= 'a' && c <= 'f') ziffer = static_cast<std::uint32_t>(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') ziffer = static_cast<std::uint32_t>(c - 'A' + 10);
        else return false;
        wert = wert * 16 + ziffer;
    }
    *farbe = wert;
    return true;
}

// Liest die Werte eines Teils aus einer Tabelle (der Abschnitt, bei Bedarf
// schon mit den Abweichungen für eine Waffe zusammengeführt).
void leseTeil(Abschnitt& a, AttachmentWerte& w) {
    const double REL_MIN = -0.95, REL_MAX = 5.0;
    w.name = a.text("name");
    const std::string slot = a.text("slot");
    if (const std::optional<Slot> s = slotAusKennung(slot)) w.slot = *s;
    else if (!slot.empty()) a.fehler("Unbekannter Slot \"" + slot + "\".");
    w.beschreibung = a.optText("beschreibung");
    w.modell = a.optText("modell");
    w.gewichtKg = a.optZahl("gewicht_kg", -5, 20);

    w.schaden = a.optZahl("schaden", REL_MIN, 10.0);
    w.feuerrate = a.optZahl("feuerrate", REL_MIN, REL_MAX);
    w.reichweite = a.optZahl("reichweite", REL_MIN, REL_MAX);
    w.rueckstossHoch = a.optZahl("rueckstoss_hoch", REL_MIN, REL_MAX);
    w.rueckstossSeite = a.optZahl("rueckstoss_seite", REL_MIN, REL_MAX);
    w.streuungHuefte = a.optZahl("streuung_huefte", REL_MIN, REL_MAX);
    w.streuungZiel = a.optZahl("streuung_ziel", REL_MIN, REL_MAX);
    w.zielzeit = a.optZahl("zielzeit", REL_MIN, REL_MAX);
    w.sprintZuSchuss = a.optZahl("sprint_zu_schuss", REL_MIN, REL_MAX);
    w.laufTempo = a.optZahl("lauf_tempo", -0.5, 0.5);
    w.zielTempo = a.optZahl("ziel_tempo", -0.5, 1.0);
    w.rutschTempo = a.optZahl("rutsch_tempo", -0.5, 1.0);
    w.nachladezeit = a.optZahl("nachladezeit", REL_MIN, REL_MAX);
    w.magazin = a.optZahl("magazin", REL_MIN, 20);
    w.lautstaerke = a.optZahl("lautstaerke", -1, REL_MAX);
    w.muendungsfeuer = a.optZahl("muendungsfeuer", -1, REL_MAX);
    w.schadenUngepanzert = a.optZahl("schaden_ungepanzert", REL_MIN, REL_MAX);
    w.schadenGepanzert = a.optZahl("schaden_gepanzert", REL_MIN, REL_MAX);
    w.durchschlag = a.optZahl("durchschlag", -10, 10);
    w.zoom = a.optZahl("zoom", 1, 40);
    w.ziehen = a.optZahl("ziehen", REL_MIN, REL_MAX);
    w.schrotStreuung = a.optZahl("schrot_streuung", REL_MIN, REL_MAX);
    w.kugeln = static_cast<int>(a.optZahl("kugeln", 0, 64) + 0.5f);
    w.ohnePumpe = a.optSchalter("ohne_pumpe");
    w.schnellePatronen = static_cast<int>(a.optZahl("schnelle_patronen", 0, 100) + 0.5f);
    w.wackeln = a.optZahl("wackeln", REL_MIN, REL_MAX);
    w.helmDurchschlag = a.optSchalter("helm_durchschlag");
    w.explosionsRadius = a.optZahl("explosions_radius", REL_MIN, REL_MAX);
    w.explosionsRadiusFest = a.optZahl("explosions_radius_fest", 0, 50);
    w.projektilTempo = a.optZahl("projektil_tempo", REL_MIN, REL_MAX);
    w.projektilZuender = a.optZahl("projektil_zuender", 0, 10);
    w.keinEinzelnNachladen = a.optSchalter("kein_einzeln_nachladen");
    const std::string pWirkung = a.optText("projektil_wirkung");
    if (!pWirkung.empty()) {
        w.hatProjektilWirkung = true;
        if (pWirkung == "explosion") w.projektilWirkung = ProjektilWirkung::Explosion;
        else if (pWirkung == "bolzen") w.projektilWirkung = ProjektilWirkung::Bolzen;
        else if (pWirkung == "sprengbolzen") w.projektilWirkung = ProjektilWirkung::Sprengbolzen;
        else if (pWirkung == "blendbolzen") w.projektilWirkung = ProjektilWirkung::Blendbolzen;
        else if (pWirkung == "rauchbolzen") w.projektilWirkung = ProjektilWirkung::Rauchbolzen;
        else if (pWirkung == "rakete") w.projektilWirkung = ProjektilWirkung::Rakete;
        else a.fehler("Unbekannte projektil_wirkung \"" + pWirkung + "\". Es gibt: explosion, bolzen, sprengbolzen, blendbolzen, rauchbolzen, rakete.");
    }

    const std::string optik = a.optText("optik");
    if (optik == "rotpunkt") w.optik = OptikArt::Rotpunkt;
    else if (optik == "holo") w.optik = OptikArt::Holo;
    else if (optik == "zielfernrohr") w.optik = OptikArt::Zielfernrohr;
    else if (optik == "waermebild") w.optik = OptikArt::Waermebild;
    else if (!optik.empty()) a.fehler("Unbekannte Optik \"" + optik + "\". Es gibt: rotpunkt, holo, zielfernrohr, waermebild.");

    const std::string unterlauf = a.optText("unterlauf_waffe");
    if (unterlauf == "granatwerfer") w.unterlauf = UnterlaufArt::Granatwerfer;
    else if (unterlauf == "schrotflinte") w.unterlauf = UnterlaufArt::Schrotflinte;
    else if (!unterlauf.empty()) a.fehler("Unbekannte Unterlauf-Waffe \"" + unterlauf + "\". Es gibt: granatwerfer, schrotflinte.");

    w.schalldaempfer = a.optSchalter("schalldaempfer");
    w.leuchtspurAus = !a.optSchalter("leuchtspur", true);
    w.laser = a.optSchalter("laser");
    w.lampe = a.optSchalter("lampe");
    w.feuermodi = a.optSchalter("feuermodi");
    w.zweibeinRueckstoss = a.optZahl("zweibein_rueckstoss", -1, 0);
    w.schnellesNachladen = a.optZahl("schnelles_nachladen", REL_MIN, 0);
    w.feuerstossFeuerrate = a.optZahl("feuerstoss_feuerrate", REL_MIN, REL_MAX);
    w.brandSchadenProSekunde = a.optZahl("brand_schaden_pro_sekunde", 0, 100000);
    w.brandDauer = a.optZahl("brand_dauer", 0, 60);

    const std::string muster = a.optText("muster");
    if (!muster.empty()) {
        struct MusterName {
            const char* kennung;
            TarnMuster wert;
        };
        static constexpr MusterName MUSTER[] = {
            {"flecken", TarnMuster::Flecken},
            {"streifen", TarnMuster::Streifen},
            {"pixel", TarnMuster::Pixel},
            {"gold", TarnMuster::Gold},
            {"diamant", TarnMuster::Diamant},
            {"arktis", TarnMuster::Arktis},
            {"carbon", TarnMuster::Carbon},
            {"splitter", TarnMuster::Splitter},
            {"wabe", TarnMuster::Wabe},
            {"bluttiger", TarnMuster::BlutTiger},
            {"warnung", TarnMuster::Warnung},
            {"topografie", TarnMuster::Topografie},
            {"prototyp", TarnMuster::Prototyp},
            {"viper", TarnMuster::Viper},
            {"marmor", TarnMuster::Marmor},
            {"endzeit", TarnMuster::Endzeit},
            {"splatter", TarnMuster::Splatter},
            {"chrom", TarnMuster::Chrom},
            {"kupfer", TarnMuster::Kupfer},
            {"damast", TarnMuster::Damast},
            {"titan", TarnMuster::Titan},
            {"obsidian", TarnMuster::Obsidian},
            {"rubin", TarnMuster::Rubin},
            {"smaragd", TarnMuster::Smaragd},
            {"magma", TarnMuster::Magma},
            {"plasma", TarnMuster::Plasma},
            {"platine", TarnMuster::Platine},
            {"blitz", TarnMuster::Blitz},
            {"datenstrom", TarnMuster::Datenstrom},
            {"galaxie", TarnMuster::Galaxie},
            {"quecksilber", TarnMuster::Quecksilber},
            {"biohazard", TarnMuster::Biohazard},
            {"hologramm", TarnMuster::Hologramm},
            {"dunkle_materie", TarnMuster::DunkleMaterie},
            {"ueberhitzt", TarnMuster::Ueberhitzt},
            {"serien_energie", TarnMuster::SerienEnergie},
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

    const std::string kategorie = a.optText("kategorie");
    if (kategorie == "taktik") w.skinKategorie = SkinKategorie::Taktik;
    else if (kategorie == "design") w.skinKategorie = SkinKategorie::Design;
    else if (kategorie == "metall") w.skinKategorie = SkinKategorie::Metall;
    else if (kategorie == "animiert") w.skinKategorie = SkinKategorie::Animiert;
    else if (kategorie == "reaktiv") w.skinKategorie = SkinKategorie::Reaktiv;
    else if (!kategorie.empty()) a.fehler("Unbekannte Kategorie \"" + kategorie + "\". Es gibt: taktik, design, metall, animiert, reaktiv.");

    const std::string farbe = a.optText("farbe");
    if (!farbe.empty()) {
        w.hatFarbe = leseFarbe(farbe, &w.farbe);
        if (!w.hatFarbe) a.fehler("Die Farbe \"" + farbe + "\" ist nicht lesbar. Beispiel: \"#6B7A4F\".");
    }
    a.pruefeUnbekannte();

    if (w.optik != OptikArt::Keine && w.slot != Slot::Optik) a.fehler("Eine Optik gehört in den Slot \"optik\".");
    if (w.unterlauf != UnterlaufArt::Keine && w.slot != Slot::Unterlauf) {
        a.fehler("Eine Unterlauf-Waffe gehört in den Slot \"unterlauf\".");
    }
    if (w.muster != TarnMuster::Keins && w.slot != Slot::Kosmetik) a.fehler("Ein Muster gehört in den Slot \"kosmetik\" (Tarnmuster).");
    if (!kategorie.empty() && w.slot != Slot::Kosmetik) a.fehler("Eine Kategorie gehört in den Slot \"kosmetik\" (Tarnmuster).");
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
        const toml::array* waffenListe = haupt["waffen"].as_array();
        if (!waffenListe || waffenListe->empty()) {
            fehler.push_back(ort + "Die Liste \"waffen\" fehlt (an welche Waffen passt das Teil?), z. B. waffen = [\"sturmgewehr\"].");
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
                if (wert.is_table() || schluessel.str() == "waffen") continue;
                zusammen.insert_or_assign(schluessel, wert);
            }
            if (const toml::table* abweichung = haupt[waffenKennung(klasse)].as_table()) {
                for (const auto& [schluessel, wert] : *abweichung) {
                    if (schluessel.str() == "slot" || schluessel.str() == "waffen") {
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
    pruefeAbschnitte(datei, d, {"wellen", "fass", "wellen_risiko", "spezial_wellen", "mini_auftrag", "hardcore", "boss_welle"}, fehler);
    {
        Abschnitt a(datei, d, "wellen", fehler);
        WellenWerte& w = werte.wellen;
        w.vorbereitung = a.zahl("vorbereitung", 0, 600);
        w.pause = a.zahl("pause", 0, 600);
        w.gegnerStart = a.ganzzahl("gegner_start", 1, 1000);
        w.gegnerProWelle = a.ganzzahl("gegner_pro_welle", 0, 1000);
        w.gleichzeitig = a.ganzzahl("gleichzeitig", 1, 64);
        w.gleichzeitigSpaet = a.ganzzahl("gleichzeitig_spaet", 1, 64);
        w.spaetAbWelle = a.ganzzahl("spaet_ab_welle", 1, 10000);
        w.stuermerAbWelle = a.ganzzahl("stuermer_ab_welle", 1, 10000);
        w.stuermerAnteil = a.zahl("stuermer_anteil", 0, 1);
        w.gepanzerteAbWelle = a.ganzzahl("gepanzerte_ab_welle", 1, 10000);
        w.gepanzerteAlle = a.ganzzahl("gepanzerte_alle", 1, 10000);
        w.juggernautAbWelle = a.ganzzahl("juggernaut_ab_welle", 1, 10000);
        w.juggernautAlle = a.ganzzahl("juggernaut_alle", 1, 10000);
        w.juggernautMax = a.ganzzahl("juggernaut_max", 0, 64);
        w.infiltratorAbWelle = a.ganzzahl("infiltrator_ab_welle", 1, 10000);
        w.infiltratorAlle = a.ganzzahl("infiltrator_alle", 1, 10000);
        w.infiltratorMax = a.ganzzahl("infiltrator_max", 0, 64);
        w.grenadierAbWelle = a.ganzzahl("grenadier_ab_welle", 1, 10000);
        w.grenadierAlle = a.ganzzahl("grenadier_alle", 1, 10000);
        w.grenadierMax = a.ganzzahl("grenadier_max", 0, 64);
        w.sniperAbWelle = a.ganzzahl("sniper_ab_welle", 1, 10000);
        w.sniperAlle = a.ganzzahl("sniper_alle", 1, 10000);
        w.sniperMax = a.ganzzahl("sniper_max", 0, 64);
        w.bomberAbWelle = static_cast<int>(a.optZahl("bomber_ab_welle", 1, 10000, 9999.0f) + 0.5f);
        w.bomberAlle = static_cast<int>(a.optZahl("bomber_alle", 1, 10000, 3.0f) + 0.5f);
        w.bomberMax = static_cast<int>(a.optZahl("bomber_max", 0, 64, 0.0f) + 0.5f);
        w.schildtraegerAbWelle = static_cast<int>(a.optZahl("schildtraeger_ab_welle", 1, 10000, 9999.0f) + 0.5f);
        w.schildtraegerAlle = static_cast<int>(a.optZahl("schildtraeger_alle", 1, 10000, 4.0f) + 0.5f);
        w.schildtraegerMax = static_cast<int>(a.optZahl("schildtraeger_max", 0, 64, 0.0f) + 0.5f);
        w.pyromaneAbWelle = static_cast<int>(a.optZahl("pyromane_ab_welle", 1, 10000, 9999.0f) + 0.5f);
        w.pyromaneAlle = static_cast<int>(a.optZahl("pyromane_alle", 1, 10000, 5.0f) + 0.5f);
        w.pyromaneMax = static_cast<int>(a.optZahl("pyromane_max", 0, 64, 0.0f) + 0.5f);
        w.phantomAbWelle = static_cast<int>(a.optZahl("phantom_ab_welle", 1, 10000, 9999.0f) + 0.5f);
        w.phantomAlle = static_cast<int>(a.optZahl("phantom_alle", 1, 10000, 5.0f) + 0.5f);
        w.phantomMax = static_cast<int>(a.optZahl("phantom_max", 0, 64, 0.0f) + 0.5f);
        w.technikerAbWelle = static_cast<int>(a.optZahl("techniker_ab_welle", 1, 10000, 9999.0f) + 0.5f);
        w.technikerAlle = static_cast<int>(a.optZahl("techniker_alle", 1, 10000, 5.0f) + 0.5f);
        w.technikerMax = static_cast<int>(a.optZahl("techniker_max", 0, 64, 0.0f) + 0.5f);
        w.erscheinenAbstand = a.zahl("erscheinen_abstand", 0, 60);
        w.mindestabstand = a.zahl("mindestabstand", 0, 200);
        w.zwischenzielAlle = a.ganzzahl("zwischenziel_alle", 1, 10000);
        w.bonusXp = a.ganzzahl("bonus_xp", 0, 1000000);
        a.pruefeUnbekannte();
    }
    {
        Abschnitt a(datei, d, "fass", fehler);
        werte.fass.gesundheit = a.zahl("gesundheit", 1, 100000);
        werte.fass.radius = a.zahl("radius", 0.5, 50);
        werte.fass.schaden = a.zahl("schaden", 0, 100000);
        werte.fass.kettenVerzoegerung = a.zahl("ketten_verzoegerung", 0, 10);
        a.pruefeUnbekannte();
    }
    if (datei.contains("wellen_risiko")) {
        Abschnitt a(datei, d, "wellen_risiko", fehler);
        WellenRisikoWerte& r = werte.wellenRisiko;
        r.abWelle = a.ganzzahl("ab_welle", 0, 10000);
        r.alleWellen = a.ganzzahl("alle_wellen", 1, 10000);
        r.spezialistenExtra = a.ganzzahl("spezialisten_extra", 0, 64);
        r.spezialistenXpBonus = a.zahl("spezialisten_xp_bonus", 0, 5);
        r.aggressivTempoFaktor = a.zahl("aggressiv_tempo_faktor", 1, 3);
        r.aggressivReaktionFaktor = a.zahl("aggressiv_reaktion_faktor", 0.1, 1);
        r.aggressivXpBonus = a.zahl("aggressiv_xp_bonus", 0, 5);
        r.ohneRegenSchadenFaktor = a.zahl("ohne_regen_schaden_faktor", 1, 5);
        r.ohneRegenXpBonus = a.zahl("ohne_regen_xp_bonus", 0, 5);
        a.pruefeUnbekannte();
    }
    if (datei.contains("spezial_wellen")) {
        Abschnitt a(datei, d, "spezial_wellen", fehler);
        SpezialWellenWerte& sw = werte.spezialWellen;
        sw.abWelle = a.ganzzahl("ab_welle", 1, 10000);
        sw.alleWellen = a.ganzzahl("alle_wellen", 1, 10000);
        sw.stromausfallSichtFaktor = a.zahl("stromausfall_sicht_faktor", 0.1, 1);
        sw.stromausfallXpBonus = a.zahl("stromausfall_xp_bonus", 0, 5);
        sw.ueberfallStuermerAnteil = a.zahl("ueberfall_stuermer_anteil", 0, 1);
        sw.ueberfallSpawnFaktor = a.zahl("ueberfall_spawn_faktor", 0.2, 2);
        sw.ueberfallXpBonus = a.zahl("ueberfall_xp_bonus", 0, 5);
        sw.juggernautXpBonus = a.zahl("juggernaut_xp_bonus", 0, 5);
        a.pruefeUnbekannte();
    }
    if (datei.contains("mini_auftrag")) {
        Abschnitt a(datei, d, "mini_auftrag", fehler);
        MiniAuftragWerte& ma = werte.miniAuftrag;
        ma.abWelle = a.ganzzahl("ab_welle", 1, 10000);
        ma.alleWellen = a.ganzzahl("alle_wellen", 1, 10000);
        ma.startNachSek = a.zahl("start_nach_sek", 0, 300);
        ma.dauer = a.zahl("dauer", 5, 600);
        ma.hvtHpFaktor = a.zahl("hvt_hp_faktor", 1, 10);
        ma.hvtXp = a.ganzzahl("hvt_xp", 0, 100000);
        ma.nachschubHalteDauer = a.zahl("nachschub_halte_dauer", 0.2, 30);
        ma.nachschubXp = a.ganzzahl("nachschub_xp", 0, 100000);
        a.pruefeUnbekannte();
    }
    if (datei.contains("hardcore")) {
        Abschnitt a(datei, d, "hardcore", fehler);
        HardcoreWerte& hc = werte.hardcore;
        hc.spielerHpFaktor = a.zahl("spieler_hp_faktor", 0.1, 2);
        hc.spielerPanzerFaktor = a.zahl("spieler_panzer_faktor", 0, 2);
        hc.spielerSchadenFaktor = a.zahl("spieler_schaden_faktor", 0.5, 5);
        hc.gegnerSchadenFaktor = a.zahl("gegner_schaden_faktor", 0.5, 5);
        hc.regenerationAus = a.optSchalter("regeneration_aus", true);
        hc.xpBonus = a.zahl("xp_bonus", 0, 5);
        hc.friendlyFire = a.optSchalter("friendly_fire", true);
        hc.friendlyFireFaktor = a.optZahl("friendly_fire_faktor", 0.0, 2.0, 0.50f);
        a.pruefeUnbekannte();
    }
    if (datei.contains("boss_welle")) {
        Abschnitt a(datei, d, "boss_welle", fehler);
        BossWelleWerte& bw = werte.bossWelle;
        bw.abWelle = a.ganzzahl("ab_welle", 1, 10000);
        bw.alleWellen = a.ganzzahl("alle_wellen", 1, 10000);
        bw.bossHpZuwachsProBoss = a.zahl("boss_hp_zuwachs_pro_boss", 0, 5);
        bw.koopHpFaktorProSpieler = a.zahl("koop_hp_faktor_pro_spieler", 0, 5);
        bw.koopSchildModulFaktorProSpieler = a.zahl("koop_schild_modul_faktor_pro_spieler", 0, 5);
        bw.koopVerstaerkungProSpieler = a.ganzzahl("koop_verstaerkung_pro_spieler", 0, 5);
        bw.verstaerkungProSquad = a.ganzzahl("verstaerkung_pro_squad", 0, 20);
        bw.startVerzoegerung = a.zahl("start_verzoegerung", 0, 30);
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
        p.beschreibung = a.text("beschreibung");
        p.abSpielerlevel = a.ganzzahl("ab_spielerlevel", 1, 1000);
        p.platz = static_cast<int>(a.optZahl("platz", 0, PERK_PLAETZE) + 0.5f);
        p.nachladezeit = a.optZahl("nachladezeit", -0.95, 5);
        p.sprintZuSchuss = a.optZahl("sprint_zu_schuss", -0.95, 5);
        p.platteEinsetzen = a.optZahl("platte_einsetzen", -0.95, 5);
        p.schrittHoerweite = a.optZahl("schritt_hoerweite", -1, 5);
        p.regenerationVerzoegerung = a.optZahl("regeneration_verzoegerung", -1, 5);
        p.beuteChance = a.optZahl("beute_chance", -1, 20);
        p.aufhebenDauer = a.optZahl("aufheben_dauer", -0.95, 5);
        p.splitterGranaten = static_cast<int>(a.optZahl("splitter_granaten", 0, 20) + 0.5f);
        p.taktischeGranaten = static_cast<int>(a.optZahl("taktische_granaten", 0, 20) + 0.5f);
        p.westenPlatten = static_cast<int>(a.optZahl("westen_platten", 0, 10) + 0.5f);
        p.reserveMagazine = static_cast<int>(a.optZahl("reserve_magazine", 0, 100) + 0.5f);
        p.reservePatronenSchrot = static_cast<int>(a.optZahl("reserve_patronen_schrot", 0, 1000) + 0.5f);
        p.dritterWaffenplatz = a.optSchalter("dritter_waffenplatz");
        p.reserveSpezialWaffe.fill(-1);
        const toml::table* perkTab = datei[e.name].as_table();
        if (perkTab && perkTab->contains("reserve_spezial")) {
            a.markiere("reserve_spezial");
            const toml::node* knoten = (*perkTab)["reserve_spezial"].node();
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
                p.reserveSpezial = static_cast<int>(a.zahl("reserve_spezial", 0, 200) + 0.5f);
            }
        }
        a.pruefeUnbekannte();
        liste.push_back(p);
    }
}

// --- fortschritt.toml (M4b) -------------------------------------------------------
// Liest eine Liste ganzer Zahlen, die streng wachsen muss (XP-Kurve).
std::vector<int> leseKurve(const toml::table* t, const std::string& ort, const char* schluessel,
                           std::vector<std::string>& fehler) {
    std::vector<int> kurve;
    const toml::array* liste = t ? (*t)[schluessel].as_array() : nullptr;
    if (!liste || liste->empty()) {
        fehler.push_back(ort + "Die Liste \"" + schluessel + "\" fehlt oder ist leer.");
        return kurve;
    }
    for (const toml::node& n : *liste) {
        const std::optional<std::int64_t> wert = n.value<std::int64_t>();
        if (!wert || *wert <= 0 || *wert > 1000000000) {
            fehler.push_back(ort + "In \"" + schluessel + "\" stehen nur ganze Zahlen über 0.");
            return {};
        }
        if (!kurve.empty() && *wert <= kurve.back()) {
            fehler.push_back(ort + "Die Zahlen in \"" + schluessel + "\" müssen von Level zu Level größer werden.");
            return {};
        }
        kurve.push_back(static_cast<int>(*wert));
    }
    return kurve;
}

std::vector<AufgabenVorlage> leseVorrat(const toml::table& datei, const char* name, std::vector<std::string>& fehler) {
    const std::string d = DATEIEN[6];
    std::vector<AufgabenVorlage> vorrat;
    const toml::array* liste = datei[name].as_array();
    if (!liste) {
        fehler.push_back(d + ": Die Aufgaben [[" + name + "]] fehlen.");
        return vorrat;
    }
    int nummer = 0;
    for (const toml::node& n : *liste) {
        ++nummer;
        const std::string ort = d + ", [[" + name + "]] Nummer " + std::to_string(nummer) + ": ";
        const toml::table* t = n.as_table();
        if (!t) {
            fehler.push_back(ort + "kein Abschnitt.");
            continue;
        }
        AufgabenVorlage v;
        const std::optional<std::string> art = (*t)["aufgabe"].value<std::string>();
        const std::optional<AufgabenArt> a = art ? aufgabeAusKennung(*art) : std::nullopt;
        if (!a) {
            fehler.push_back(ort + "\"aufgabe\" fehlt oder ist unbekannt. Es gibt: kills, kills_waffe, kopfschuesse, messer, "
                                   "granaten, faesser, gepanzerte, stuermer, welle.");
            continue;
        }
        v.art = *a;
        const std::optional<std::int64_t> anzahl = (*t)["anzahl"].value<std::int64_t>();
        if (!anzahl || *anzahl < 1 || *anzahl > 100000) {
            fehler.push_back(ort + "\"anzahl\" fehlt oder liegt nicht zwischen 1 und 100000.");
            continue;
        }
        v.anzahl = static_cast<int>(*anzahl);
        if (const std::optional<std::int64_t> xp = (*t)["xp"].value<std::int64_t>()) v.xp = static_cast<int>(*xp);
        if (v.art == AufgabenArt::KillsWaffe) {
            const std::optional<std::string> waffe = (*t)["waffe"].value<std::string>();
            const std::optional<WaffenKlasse> k = waffe ? waffeAusKennung(*waffe) : std::nullopt;
            if (!k) {
                fehler.push_back(ort + "Bei kills_waffe fehlt \"waffe\" (sturmgewehr, mp, schrotflinte, pistole, scharfschuetze).");
                continue;
            }
            v.waffe = static_cast<int>(*k);
        }
        for (const auto& [schluessel, wert] : *t) {
            (void)wert;
            const std::string s(schluessel.str());
            if (s != "aufgabe" && s != "anzahl" && s != "xp" && s != "waffe") {
                fehler.push_back(ort + "Unbekannter Name \"" + s + "\". Vielleicht ein Tippfehler?");
            }
        }
        vorrat.push_back(v);
    }
    return vorrat;
}

void leseFortschritt(const toml::table& datei, Werte& werte, std::vector<std::string>& fehler) {
    const std::string d = DATEIEN[6];
    FortschrittWerte& f = werte.fortschritt;
    f.geladen = true;
    pruefeAbschnitte(datei, d, {"spielerlevel", "waffenlevel", "freischaltung", "anhaenger", "skins_spielerlevel",
                                "tarnmuster", "trophaeen", "profil", "aufgaben", "taeglich", "woechentlich"},
                     fehler);
    {
        Abschnitt a(datei, d, "spielerlevel", fehler);
        f.spielerXp = leseKurve(datei["spielerlevel"].as_table(), d + ", [spielerlevel]: ", "xp", fehler);
        a.markiere("xp"); // die Liste prüft leseKurve
        f.waffeAbLevel.fill(1);
        f.waffeAbLevel[static_cast<int>(WaffenKlasse::Mp)] = a.ganzzahl("mp", 1, 1000);
        f.waffeAbLevel[static_cast<int>(WaffenKlasse::Schrotflinte)] = a.ganzzahl("schrotflinte", 1, 1000);
        // Sniper-Einschub (Ammar, 22.11.2026: sofort frei). Fehlt der Eintrag, ist die Waffe von Anfang an frei.
        f.waffeAbLevel[static_cast<int>(WaffenKlasse::Scharfschuetze)] =
            static_cast<int>(a.optZahl("scharfschuetze", 1, 1000, 1.0f) + 0.5f);
        f.waffeAbLevel[static_cast<int>(WaffenKlasse::Lmg)] =
            static_cast<int>(a.optZahl("lmg", 1, 1000, 1.0f) + 0.5f);
        f.waffeAbLevel[static_cast<int>(WaffenKlasse::Granatwerfer)] =
            static_cast<int>(a.optZahl("granatwerfer", 1, 1000, 1.0f) + 0.5f);
        f.waffeAbLevel[static_cast<int>(WaffenKlasse::Dmr)] =
            static_cast<int>(a.optZahl("dmr", 1, 1000, 1.0f) + 0.5f);
        f.waffeAbLevel[static_cast<int>(WaffenKlasse::SturmgewehrLeise)] =
            static_cast<int>(a.optZahl("sturmgewehr_leise", 1, 1000, 1.0f) + 0.5f);
        // --- waffen-dev: 6 neue Waffen ---
        f.waffeAbLevel[static_cast<int>(WaffenKlasse::Deagle)] =
            static_cast<int>(a.optZahl("deagle", 1, 1000, 1.0f) + 0.5f);
        f.waffeAbLevel[static_cast<int>(WaffenKlasse::Revolver)] =
            static_cast<int>(a.optZahl("revolver", 1, 1000, 1.0f) + 0.5f);
        f.waffeAbLevel[static_cast<int>(WaffenKlasse::Aa12)] =
            static_cast<int>(a.optZahl("aa12", 1, 1000, 1.0f) + 0.5f);
        f.waffeAbLevel[static_cast<int>(WaffenKlasse::P90)] =
            static_cast<int>(a.optZahl("p90", 1, 1000, 1.0f) + 0.5f);
        f.waffeAbLevel[static_cast<int>(WaffenKlasse::Vector)] =
            static_cast<int>(a.optZahl("vector", 1, 1000, 1.0f) + 0.5f);
        f.waffeAbLevel[static_cast<int>(WaffenKlasse::Armbrust)] =
            static_cast<int>(a.optZahl("armbrust", 1, 1000, 1.0f) + 0.5f);
        f.waffeAbLevel[static_cast<int>(WaffenKlasse::Rpg)] =
            static_cast<int>(a.optZahl("rpg", 1, 1000, 15.0f) + 0.5f);
        f.waffeAbLevel[static_cast<int>(WaffenKlasse::Flammenwerfer)] =
            static_cast<int>(a.optZahl("flammenwerfer", 1, 1000, 16.0f) + 0.5f);
        f.rauchAbLevel = a.ganzzahl("rauchgranate", 1, 1000);
        f.toedlichAbLevel = {1,
                             static_cast<int>(a.optZahl("molotov", 1, 1000, 4.0f) + 0.5f),
                             static_cast<int>(a.optZahl("c4", 1, 1000, 8.0f) + 0.5f),
                             static_cast<int>(a.optZahl("claymore", 1, 1000, 12.0f) + 0.5f)};
        f.taktikAbLevel = {1, f.rauchAbLevel, static_cast<int>(a.optZahl("stim", 1, 1000, 7.0f) + 0.5f)};
        f.feldAbLevel = {1, static_cast<int>(a.optZahl("plattenkiste", 1, 1000, 9.0f) + 0.5f),
                         static_cast<int>(a.optZahl("sanitaeter_station", 1, 1000, 11.0f) + 0.5f),
                         static_cast<int>(a.optZahl("spezial_magazin", 1, 1000, 15.0f) + 0.5f),
                         static_cast<int>(a.optZahl("notfall_adrenalin", 1, 1000, 19.0f) + 0.5f)};
        // Grundgerüst 29.11.2026: Killserien ab Spielerlevel (UAV, Mörserschlag, Kampf-Overdrive von Anfang an).
        f.killstreakAbLevel = {1, 1, 1,
                               static_cast<int>(a.optZahl("stoer_impuls", 1, 1000, 5.0f) + 0.5f),
                               static_cast<int>(a.optZahl("sentry", 1, 1000, 10.0f) + 0.5f),
                               static_cast<int>(a.optZahl("jaeger_drohnen", 1, 1000, 13.0f) + 0.5f),
                               static_cast<int>(a.optZahl("napalm", 1, 1000, 17.0f) + 0.5f),
                               static_cast<int>(a.optZahl("juggernaut_anzug", 1, 1000, 20.0f) + 0.5f)};
        f.perkPlatzAbLevel = {1, a.ganzzahl("perk_platz_2", 1, 1000), a.ganzzahl("perk_platz_3", 1, 1000)};
        a.pruefeUnbekannte();
    }
    {
        Abschnitt a(datei, d, "waffenlevel", fehler);
        f.waffenXp = leseKurve(datei["waffenlevel"].as_table(), d + ", [waffenlevel]: ", "xp", fehler);
        a.markiere("xp");
        a.pruefeUnbekannte();
    }
    // [freischaltung.waffe]: level_N = ["teil", ...]
    if (const toml::table* frei = datei["freischaltung"].as_table()) {
        for (const auto& [schluessel, wert] : *frei) {
            const std::string waffe(schluessel.str());
            const std::optional<WaffenKlasse> k = waffeAusKennung(waffe);
            const toml::table* t = wert.as_table();
            if (!k || !t) {
                fehler.push_back(d + ": Unbekannter Abschnitt [freischaltung." + waffe + "].");
                continue;
            }
            auto& liste = f.teilAbLevel[static_cast<std::size_t>(*k)];
            for (const auto& [lschluessel, lwert] : *t) {
                const std::string name(lschluessel.str());
                const std::string ort = d + ", [freischaltung." + waffe + "] " + name + ": ";
                const int level = name.rfind("level_", 0) == 0 ? std::atoi(name.c_str() + 6) : 0;
                const toml::array* teile = lwert.as_array();
                if (level < 1 || !teile) {
                    fehler.push_back(ort + "Erwartet wird z. B. level_3 = [\"holo\", \"griffband\"].");
                    continue;
                }
                for (const toml::node& n : *teile) {
                    const std::optional<std::string> id = n.value<std::string>();
                    if (!id) continue;
                    bool gibt = false;
                    for (const AttachmentWerte& at : werte.attachments) gibt = gibt || (at.id == *id && at.klasse == *k);
                    if (!gibt) {
                        fehler.push_back(ort + "Das Teil \"" + *id + "\" gibt es an dieser Waffe nicht.");
                        continue;
                    }
                    for (const auto& [vorhanden, l] : liste) {
                        (void)l;
                        if (vorhanden == *id) fehler.push_back(ort + "Das Teil \"" + *id + "\" steht zweimal in der Liste.");
                    }
                    liste.push_back({*id, level});
                }
            }
        }
    } else {
        fehler.push_back(d + ": Die Abschnitte [freischaltung.<waffe>] fehlen.");
    }
    if (const toml::table* t = datei["anhaenger"].as_table()) {
        for (const auto& [schluessel, wert] : *t) {
            const std::string id(schluessel.str());
            bool gibt = false;
            for (const AttachmentWerte& at : werte.attachments) gibt = gibt || (at.id == id && at.slot == Slot::Anhaenger);
            const std::optional<std::int64_t> level = wert.value<std::int64_t>();
            if (!gibt) {
                fehler.push_back(d + ", [anhaenger]: Den Anhänger \"" + id + "\" gibt es nicht in attachments.toml.");
            } else if (!level || *level < 1 || *level > 1000) {
                fehler.push_back(d + ", [anhaenger]: Bei \"" + id + "\" steht das Spielerlevel (eine ganze Zahl ab 1).");
            } else {
                f.anhaengerAbLevel.push_back({id, static_cast<int>(*level)});
            }
        }
        std::stable_sort(f.anhaengerAbLevel.begin(), f.anhaengerAbLevel.end(),
                         [](const auto& a, const auto& b) { return a.second < b.second; });
    }
    if (const toml::table* t = datei["skins_spielerlevel"].as_table()) {
        for (const auto& [schluessel, wert] : *t) {
            const std::string id(schluessel.str());
            bool gibt = false;
            for (const AttachmentWerte& at : werte.attachments) gibt = gibt || (at.id == id && at.slot == Slot::Kosmetik);
            const std::optional<std::int64_t> level = wert.value<std::int64_t>();
            if (!gibt) {
                fehler.push_back(d + ", [skins_spielerlevel]: Das Tarnmuster \"" + id + "\" gibt es nicht in attachments.toml.");
            } else if (!level || *level < 1 || *level > 1000) {
                fehler.push_back(d + ", [skins_spielerlevel]: Bei \"" + id + "\" steht das Spielerlevel (eine ganze Zahl ab 1).");
            } else {
                f.skinAbLevel.push_back({id, static_cast<int>(*level)});
            }
        }
        std::stable_sort(f.skinAbLevel.begin(), f.skinAbLevel.end(),
                         [](const auto& a, const auto& b) { return a.second < b.second; });
    }
    if (const toml::table* tarn = datei["tarnmuster"].as_table()) {
        // In der Reihenfolge der Datei (toml++ sortiert sonst nach Namen).
        std::vector<std::pair<std::uint32_t, std::string>> reihe;
        for (const auto& [schluessel, wert] : *tarn) {
            reihe.push_back({static_cast<std::uint32_t>(wert.source().begin.line), std::string(schluessel.str())});
        }
        std::sort(reihe.begin(), reihe.end());
        for (const auto& [zeile, id] : reihe) {
            (void)zeile;
            const toml::node& wert = *tarn->get(id);
            const std::string ort = d + ", [tarnmuster." + id + "]: ";
            const toml::table* t = wert.as_table();
            bool gibt = false;
            for (const AttachmentWerte& at : werte.attachments) gibt = gibt || (at.id == id && at.slot == Slot::Kosmetik);
            if (!t || !gibt) {
                fehler.push_back(ort + "Dieses Tarnmuster gibt es nicht in attachments.toml (Slot kosmetik).");
                continue;
            }
            TarnAufgabe ta;
            ta.teil = id;
            const std::string art = (*t)["aufgabe"].value_or(std::string());
            auto istTarnAufgabeArt = [](AufgabenArt aa) {
                switch (aa) {
                case AufgabenArt::Kills:
                case AufgabenArt::Kopfschuesse:
                case AufgabenArt::Gepanzerte:
                case AufgabenArt::Stuermer:
                case AufgabenArt::Spezialisten:
                case AufgabenArt::Infiltrator:
                case AufgabenArt::Grenadier:
                case AufgabenArt::Sniper:
                case AufgabenArt::Juggernaut:
                case AufgabenArt::Serie:
                case AufgabenArt::InBewegung: return true;
                default: return false;
                }
            };
            if (art == "gold_alle") {
                ta.goldAlle = true;
            } else if (const std::optional<AufgabenArt> aa = aufgabeAusKennung(art); aa && istTarnAufgabeArt(*aa)) {
                ta.art = *aa;
                ta.anzahl = static_cast<int>((*t)["anzahl"].value_or(std::int64_t{0}));
                if (ta.anzahl < 1) fehler.push_back(ort + "\"anzahl\" fehlt oder ist kleiner als 1.");
            } else {
                fehler.push_back(ort + "\"aufgabe\" ist unbekannt für ein Tarnmuster.");
                continue;
            }
            if (const toml::array* nach = (*t)["nach"].as_array()) {
                for (const toml::node& n : *nach) {
                    if (const std::optional<std::string> v = n.value<std::string>()) ta.nach.push_back(*v);
                }
            }
            if (ta.goldAlle && ta.nach.empty()) {
                fehler.push_back(ort + "Bei gold_alle steht in \"nach\" mindestens ein Muster, das alle Waffen brauchen.");
            }
            for (const auto& [k2, w2] : *t) {
                (void)w2;
                const std::string s(k2.str());
                if (s != "aufgabe" && s != "anzahl" && s != "nach") fehler.push_back(ort + "Unbekannter Name \"" + s + "\".");
            }
            f.tarnmuster.push_back(ta);
        }
    }
    if (const toml::table* troph = datei["trophaeen"].as_table()) {
        std::vector<std::pair<std::uint32_t, std::string>> reihe;
        for (const auto& [schluessel, wert] : *troph) {
            reihe.push_back({static_cast<std::uint32_t>(wert.source().begin.line), std::string(schluessel.str())});
        }
        std::sort(reihe.begin(), reihe.end());
        for (const auto& [zeile, id] : reihe) {
            (void)zeile;
            const toml::table* t = troph->get(id)->as_table();
            const std::string ort = d + ", [trophaeen." + id + "]: ";
            bool gibt = false;
            for (const AttachmentWerte& at : werte.attachments) gibt = gibt || (at.id == id && at.slot == Slot::Anhaenger);
            if (!t || !gibt) {
                fehler.push_back(ort + "Diesen Trophäen-Anhänger gibt es nicht in attachments.toml (Slot anhaenger).");
                continue;
            }
            TrophaeenAufgabe ta;
            ta.teil = id;
            const std::string art = (*t)["aufgabe"].value_or(std::string());
            const std::optional<AufgabenArt> aa = aufgabeAusKennung(art);
            if (!aa) {
                fehler.push_back(ort + "\"aufgabe\" fehlt oder ist unbekannt.");
                continue;
            }
            ta.art = *aa;
            ta.anzahl = static_cast<int>((*t)["anzahl"].value_or(std::int64_t{0}));
            if (ta.anzahl < 1) fehler.push_back(ort + "\"anzahl\" fehlt oder ist kleiner als 1.");
            for (const auto& [k2, w2] : *t) {
                (void)w2;
                const std::string s(k2.str());
                if (s != "aufgabe" && s != "anzahl") fehler.push_back(ort + "Unbekannter Name \"" + s + "\".");
            }
            f.trophaeen.push_back(ta);
        }
    }
    // [profil.<id>]: Spieler-Profil (Skins, Accessoires, Profilbilder, Banner). Fehlt der Abschnitt ganz, gibt es
    // nur das Standard-Aussehen.
    if (const toml::table* profil = datei["profil"].as_table()) {
        std::vector<std::pair<std::uint32_t, std::string>> reihe;
        for (const auto& [schluessel, wert] : *profil) {
            reihe.push_back({static_cast<std::uint32_t>(wert.source().begin.line), std::string(schluessel.str())});
        }
        std::sort(reihe.begin(), reihe.end());
        for (const auto& [zeile, id] : reihe) {
            (void)zeile;
            const std::string ort = d + ", [profil." + id + "]: ";
            const toml::table* t = profil->get(id)->as_table();
            if (!t) {
                fehler.push_back(ort + "Erwartet wird ein Abschnitt mit art, nr, name und bedingung.");
                continue;
            }
            // Die id steht später in bauten.toml in einer Zeile ohne Anführungszeichen-Schutz: nur a-z, 0-9 und _.
            bool idGut = !id.empty() && id.size() <= 40;
            for (const char c : id) idGut = idGut && ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_');
            if (!idGut) {
                fehler.push_back(ort + "Der Name darf nur a-z, 0-9 und _ enthalten (höchstens 40 Zeichen).");
                continue;
            }
            ProfilTeilWerte p;
            p.id = id;
            const std::optional<ProfilArt> art = profilArtAusKennung((*t)["art"].value_or(std::string()));
            if (!art) {
                fehler.push_back(ort + "\"art\" fehlt oder ist unbekannt (skin, accessoire, bild, banner).");
                continue;
            }
            p.art = *art;
            p.nr = static_cast<int>((*t)["nr"].value_or(std::int64_t{0}));
            if (p.nr < 1 || p.nr > 255) fehler.push_back(ort + "\"nr\" fehlt oder liegt nicht zwischen 1 und 255.");
            for (const ProfilTeilWerte& vorhanden : f.profilTeile) {
                if (vorhanden.art == p.art && vorhanden.nr == p.nr) {
                    fehler.push_back(ort + "Die Nummer " + std::to_string(p.nr) + " hat schon \"" + vorhanden.id + "\".");
                }
            }
            p.name = (*t)["name"].value_or(std::string());
            if (p.name.empty()) fehler.push_back(ort + "\"name\" fehlt.");
            const std::string slot = (*t)["slot"].value_or(std::string());
            if (p.art == ProfilArt::Accessoire) {
                const std::optional<ProfilSlot> s = profilSlotAusKennung(slot);
                if (!s) fehler.push_back(ort + "\"slot\" fehlt oder ist unbekannt (kopf, gesicht, ruecken).");
                else p.slot = *s;
            } else if (!slot.empty()) {
                fehler.push_back(ort + "\"slot\" gibt es nur bei Accessoires.");
            }
            const std::optional<ProfilBedingung> bed = profilBedingungAusKennung((*t)["bedingung"].value_or(std::string()));
            if (!bed) {
                fehler.push_back(ort + "\"bedingung\" fehlt oder ist unbekannt.");
                continue;
            }
            p.bedingung = *bed;
            p.anzahl = static_cast<int>((*t)["anzahl"].value_or(std::int64_t{0}));
            if (p.bedingung == ProfilBedingung::Frei) {
                p.anzahl = 0;
            } else if (p.anzahl < 1 || p.anzahl > 100000000) {
                fehler.push_back(ort + "\"anzahl\" fehlt oder ist kleiner als 1.");
            }
            const std::string gegner = (*t)["gegner"].value_or(std::string());
            if (p.bedingung == ProfilBedingung::BossSieg) {
                p.gegner = bossAusKennung(gegner);
                if (p.gegner < 0) {
                    fehler.push_back(ort + "\"gegner\" fehlt oder ist kein Boss (juggernaut, pyromane, phantom, techniker, vex).");
                }
            } else if (!gegner.empty()) {
                fehler.push_back(ort + "\"gegner\" gibt es nur bei bedingung = \"boss_sieg\".");
            }
            const std::string medaille = (*t)["medaille"].value_or(std::string());
            if (p.bedingung == ProfilBedingung::Medaille) {
                for (int m = 0; m < MEDAILLEN_ANZAHL; ++m) {
                    if (medaille == medaillenKennung(static_cast<Medaille>(m))) p.medaille = m;
                }
                if (p.medaille < 0) fehler.push_back(ort + "\"medaille\" fehlt oder ist unbekannt.");
            } else if (!medaille.empty()) {
                fehler.push_back(ort + "\"medaille\" gibt es nur bei bedingung = \"medaille\".");
            }
            // Hinweise für die Darstellung.
            p.symbol = (*t)["symbol"].value_or(std::string());
            p.datei = (*t)["datei"].value_or(std::string());
            p.muster = (*t)["muster"].value_or(std::string());
            if (!p.muster.empty()) {
                bool gibt = false;
                for (const AttachmentWerte& at : werte.attachments) gibt = gibt || (at.id == p.muster && at.slot == Slot::Kosmetik);
                if (p.art != ProfilArt::Banner) fehler.push_back(ort + "\"muster\" gibt es nur bei Bannern.");
                else if (!gibt) fehler.push_back(ort + "Das Tarnmuster \"" + p.muster + "\" gibt es nicht in attachments.toml.");
            }
            if (p.art == ProfilArt::Bild && p.symbol.empty() == p.datei.empty()) {
                fehler.push_back(ort + "Ein Bild braucht genau eins von \"symbol\" oder \"datei\".");
            }
            if (p.art != ProfilArt::Bild && (!p.symbol.empty() || !p.datei.empty())) {
                fehler.push_back(ort + "\"symbol\" und \"datei\" gibt es nur bei Bildern.");
            }
            for (const char c : p.datei) {
                if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.')) {
                    fehler.push_back(ort + "\"datei\" darf nur a-z, 0-9, _ und . enthalten (liegt in assets/profil).");
                    break;
                }
            }
            auto farbeVon = [&](const char* name, std::uint32_t* ziel) {
                const std::string text = (*t)[name].value_or(std::string());
                if (!text.empty() && !leseFarbe(text, ziel)) {
                    fehler.push_back(ort + "Die Farbe \"" + text + "\" bei \"" + name + "\" ist nicht lesbar. Beispiel: \"#6B7A4F\".");
                }
            };
            farbeVon("farbe", &p.farbe);
            farbeVon("grund", &p.grund);
            farbeVon("band", &p.band);
            if (p.art != ProfilArt::Skin && !(*t)["band"].value_or(std::string()).empty()) {
                fehler.push_back(ort + "\"band\" gibt es nur bei Skins.");
            }
            // Weibliche Figur (nur Aussehen; die Trefferzonen bleiben gleich) und ihre Haarfarbe.
            const std::string figur = (*t)["figur"].value_or(std::string());
            if (figur == "weiblich") p.weiblich = true;
            else if (!figur.empty() && figur != "maennlich") fehler.push_back(ort + "\"figur\" ist unbekannt (maennlich, weiblich).");
            if (p.art != ProfilArt::Skin && !figur.empty()) fehler.push_back(ort + "\"figur\" gibt es nur bei Skins.");
            farbeVon("haar", &p.haar);
            if (!p.weiblich && !(*t)["haar"].value_or(std::string()).empty()) {
                fehler.push_back(ort + "\"haar\" gibt es nur bei Skins mit figur = \"weiblich\".");
            }
            const std::string rahmen = (*t)["rahmen"].value_or(std::string("grau"));
            if (rahmen == "grau") p.rahmen = ProfilRahmen::Grau;
            else if (rahmen == "bronze") p.rahmen = ProfilRahmen::Bronze;
            else if (rahmen == "silber") p.rahmen = ProfilRahmen::Silber;
            else if (rahmen == "gold") p.rahmen = ProfilRahmen::Gold;
            else fehler.push_back(ort + "\"rahmen\" ist unbekannt (grau, bronze, silber, gold).");
            p.ersetztHelm = (*t)["ersetzt_helm"].value_or(false);
            if (p.ersetztHelm && !(p.art == ProfilArt::Accessoire && p.slot == ProfilSlot::Kopf)) {
                fehler.push_back(ort + "\"ersetzt_helm\" gibt es nur bei Accessoires im Slot kopf.");
            }
            if (const toml::array* palette = (*t)["palette"].as_array()) {
                if (p.art != ProfilArt::Skin) fehler.push_back(ort + "\"palette\" gibt es nur bei Skins.");
                for (const toml::node& n : *palette) {
                    std::uint32_t farbe = 0;
                    const std::string text = n.value_or(std::string());
                    if (!leseFarbe(text, &farbe)) {
                        fehler.push_back(ort + "Die Farbe \"" + text + "\" in \"palette\" ist nicht lesbar.");
                        break;
                    }
                    p.palette.push_back(farbe);
                }
                if (p.palette.size() > 16) fehler.push_back(ort + "\"palette\" hat höchstens 16 Farben.");
            }
            for (const auto& [k2, w2] : *t) {
                (void)w2;
                const std::string s(k2.str());
                static const char* const BEKANNT[] = {"art", "nr", "name", "slot", "bedingung", "anzahl", "gegner",
                                                      "medaille", "symbol", "datei", "muster", "farbe", "grund",
                                                      "rahmen", "ersetzt_helm", "palette", "band", "figur", "haar"};
                bool bekannt = false;
                for (const char* b : BEKANNT) bekannt = bekannt || s == b;
                if (!bekannt) fehler.push_back(ort + "Unbekannter Name \"" + s + "\".");
            }
            f.profilTeile.push_back(std::move(p));
        }
    }
    {
        Abschnitt a(datei, d, "aufgaben", fehler);
        f.taeglichAnzahl = a.ganzzahl("taeglich_anzahl", 0, 10);
        f.woechentlichAnzahl = a.ganzzahl("woechentlich_anzahl", 0, 10);
        f.taeglichXp = a.ganzzahl("taeglich_xp", 0, 10000000);
        f.woechentlichXp = a.ganzzahl("woechentlich_xp", 0, 10000000);
        a.pruefeUnbekannte();
    }
    f.taeglich = leseVorrat(datei, "taeglich", fehler);
    f.woechentlich = leseVorrat(datei, "woechentlich", fehler);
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

const char* slotKennung(Slot slot) {
    return SLOTS[static_cast<int>(slot)].kennung;
}

const char* slotTitel(Slot slot) {
    return SLOTS[static_cast<int>(slot)].titel;
}

const char* waffenKennung(WaffenKlasse klasse) {
    switch (klasse) {
    case WaffenKlasse::Sturmgewehr: return "sturmgewehr";
    case WaffenKlasse::Mp: return "mp";
    case WaffenKlasse::Schrotflinte: return "schrotflinte";
    case WaffenKlasse::Pistole: return "pistole";
    case WaffenKlasse::Scharfschuetze: return "scharfschuetze";
    case WaffenKlasse::Lmg: return "lmg";
    case WaffenKlasse::Granatwerfer: return "granatwerfer";
    case WaffenKlasse::Dmr: return "dmr";
    case WaffenKlasse::SturmgewehrLeise: return "sturmgewehr_leise";
    case WaffenKlasse::Deagle: return "deagle";
    case WaffenKlasse::Revolver: return "revolver";
    case WaffenKlasse::Aa12: return "aa12";
    case WaffenKlasse::P90: return "p90";
    case WaffenKlasse::Vector: return "vector";
    case WaffenKlasse::Armbrust: return "armbrust";
    case WaffenKlasse::Rpg: return "rpg";
    case WaffenKlasse::Flammenwerfer: return "flammenwerfer";
    }
    return "sturmgewehr";
}

WaffenKategorie waffenKategorie(WaffenKlasse klasse) {
    switch (klasse) {
    case WaffenKlasse::Sturmgewehr: return WaffenKategorie::Sturmgewehre;
    case WaffenKlasse::Mp: return WaffenKategorie::Maschinenpistolen;
    case WaffenKlasse::Schrotflinte: return WaffenKategorie::Schrotflinten;
    case WaffenKlasse::Scharfschuetze: return WaffenKategorie::Scharfschuetzengewehre;
    case WaffenKlasse::Lmg: return WaffenKategorie::Lmgs;
    case WaffenKlasse::Pistole: return WaffenKategorie::Pistolen;
    case WaffenKlasse::Granatwerfer: return WaffenKategorie::Spezialwaffen;
    case WaffenKlasse::Dmr: return WaffenKategorie::Dmr;
    case WaffenKlasse::SturmgewehrLeise: return WaffenKategorie::Sturmgewehre;
    case WaffenKlasse::Deagle: return WaffenKategorie::Pistolen;
    case WaffenKlasse::Revolver: return WaffenKategorie::Pistolen;
    case WaffenKlasse::Aa12: return WaffenKategorie::Schrotflinten;
    case WaffenKlasse::P90: return WaffenKategorie::Maschinenpistolen;
    case WaffenKlasse::Vector: return WaffenKategorie::Maschinenpistolen;
    case WaffenKlasse::Armbrust: return WaffenKategorie::Spezialwaffen;
    case WaffenKlasse::Rpg: return WaffenKategorie::Spezialwaffen;
    case WaffenKlasse::Flammenwerfer: return WaffenKategorie::Spezialwaffen;
    }
    return WaffenKategorie::Sturmgewehre;
}

const char* kategorieKennung(WaffenKategorie kategorie) {
    switch (kategorie) {
    case WaffenKategorie::Sturmgewehre: return "sturmgewehre";
    case WaffenKategorie::Maschinenpistolen: return "maschinenpistolen";
    case WaffenKategorie::Schrotflinten: return "schrotflinten";
    case WaffenKategorie::Dmr: return "dmrs";
    case WaffenKategorie::Scharfschuetzengewehre: return "scharfschuetzengewehre";
    case WaffenKategorie::Lmgs: return "lmgs";
    case WaffenKategorie::Pistolen: return "pistolen";
    case WaffenKategorie::Spezialwaffen: return "spezialwaffen";
    }
    return "sturmgewehre";
}

const char* kategorieName(WaffenKategorie kategorie) {
    switch (kategorie) {
    case WaffenKategorie::Sturmgewehre: return "Sturmgewehre";
    case WaffenKategorie::Maschinenpistolen: return "Maschinenpistolen";
    case WaffenKategorie::Schrotflinten: return "Schrotflinten";
    case WaffenKategorie::Dmr: return "DMRs";
    case WaffenKategorie::Scharfschuetzengewehre: return "Scharfschützengewehre";
    case WaffenKategorie::Lmgs: return "LMGs";
    case WaffenKategorie::Pistolen: return "Pistolen";
    case WaffenKategorie::Spezialwaffen: return "Spezialwaffen";
    }
    return "";
}

const char* kategorieKurzName(WaffenKategorie kategorie) {
    switch (kategorie) {
    case WaffenKategorie::Sturmgewehre: return "AR";
    case WaffenKategorie::Maschinenpistolen: return "SMG";
    case WaffenKategorie::Schrotflinten: return "SCHROT";
    case WaffenKategorie::Dmr: return "DMR";
    case WaffenKategorie::Scharfschuetzengewehre: return "SNIPER";
    case WaffenKategorie::Lmgs: return "LMG";
    case WaffenKategorie::Pistolen: return "PISTOLE";
    case WaffenKategorie::Spezialwaffen: return "SPEZIAL";
    }
    return "AR";
}

std::optional<WaffenKlasse> waffeAusKennung(const std::string& kennung) {
    for (int i = 0; i < WAFFEN_ANZAHL; ++i) {
        if (kennung == waffenKennung(static_cast<WaffenKlasse>(i))) return static_cast<WaffenKlasse>(i);
    }
    return std::nullopt;
}

const WaffenWerte& Werte::grundwaffe(WaffenKlasse klasse) const {
    switch (klasse) {
    case WaffenKlasse::Sturmgewehr: return sturmgewehr;
    case WaffenKlasse::Mp: return mp;
    case WaffenKlasse::Schrotflinte: return schrotflinte;
    case WaffenKlasse::Pistole: return pistole;
    case WaffenKlasse::Scharfschuetze: return scharfschuetze;
    case WaffenKlasse::Lmg: return lmg;
    case WaffenKlasse::Granatwerfer: return granatwerferWaffe;
    case WaffenKlasse::Dmr: return dmr;
    case WaffenKlasse::SturmgewehrLeise: return sturmgewehrLeise;
    case WaffenKlasse::Deagle: return deagle;
    case WaffenKlasse::Revolver: return revolver;
    case WaffenKlasse::Aa12: return aa12;
    case WaffenKlasse::P90: return p90;
    case WaffenKlasse::Vector: return vector;
    case WaffenKlasse::Armbrust: return armbrust;
    case WaffenKlasse::Rpg: return rpg;
    case WaffenKlasse::Flammenwerfer: return flammenwerfer;
    }
    return sturmgewehr;
}

WaffenWerte& Werte::grundwaffe(WaffenKlasse klasse) {
    return const_cast<WaffenWerte&>(static_cast<const Werte&>(*this).grundwaffe(klasse));
}

std::optional<Slot> slotAusKennung(const std::string& kennung) {
    for (const SlotName& s : SLOTS) {
        if (kennung == s.kennung) return s.slot;
    }
    return std::nullopt;
}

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
            if (i == 2) leseGegner(datei, werte, meldungen);
            if (i == 3) leseAttachments(datei, werte.attachments, meldungen);
            if (i == 4) leseWellen(datei, werte, meldungen);
            if (i == 5) lesePerks(datei, werte.perks, meldungen);
            if (i == 6) leseFortschritt(datei, werte, meldungen);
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
            if (i >= 5) continue; // perks.toml und fortschritt.toml dürfen fehlen (keine Perks, alles frei)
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

const char* perkPlatzName(int platz) {
    switch (platz) {
    case 0: return "Tempo";
    case 1: return "Ausrüstung";
    case 2: return "Überleben";
    }
    return "";
}

const PerkWerte* findePerk(const Werte& werte, const std::string& id) {
    if (id.empty()) return nullptr;
    for (const PerkWerte& p : werte.perks) {
        if (p.id == id) return &p;
    }
    return nullptr;
}

const char* skinKategorieKennung(SkinKategorie k) {
    switch (k) {
    case SkinKategorie::Taktik: return "taktik";
    case SkinKategorie::Design: return "design";
    case SkinKategorie::Metall: return "metall";
    case SkinKategorie::Animiert: return "animiert";
    case SkinKategorie::Reaktiv: return "reaktiv";
    }
    return "taktik";
}

const char* skinKategorieName(SkinKategorie k) {
    switch (k) {
    case SkinKategorie::Taktik: return "Taktik";
    case SkinKategorie::Design: return "Design";
    case SkinKategorie::Metall: return "Metall & Kristall";
    case SkinKategorie::Animiert: return "Animiert";
    case SkinKategorie::Reaktiv: return "Reaktiv";
    }
    return "Taktik";
}

namespace {
struct AufgabenName {
    AufgabenArt art;
    const char* kennung;
};
const AufgabenName AUFGABEN[] = {
    {AufgabenArt::Kills, "kills"},
    {AufgabenArt::KillsWaffe, "kills_waffe"},
    {AufgabenArt::Kopfschuesse, "kopfschuesse"},
    {AufgabenArt::Messer, "messer"},
    {AufgabenArt::Granaten, "granaten"},
    {AufgabenArt::Faesser, "faesser"},
    {AufgabenArt::Gepanzerte, "gepanzerte"},
    {AufgabenArt::Stuermer, "stuermer"},
    {AufgabenArt::Welle, "welle"},
    {AufgabenArt::Spezialisten, "spezialisten"},
    {AufgabenArt::Infiltrator, "infiltrator"},
    {AufgabenArt::Grenadier, "grenadier"},
    {AufgabenArt::Sniper, "sniper"},
    {AufgabenArt::Juggernaut, "juggernaut"},
    {AufgabenArt::Serie, "serie"},
    {AufgabenArt::InBewegung, "in_bewegung"},
    {AufgabenArt::Bomber, "bomber"},
    {AufgabenArt::Schildtraeger, "schildtraeger"},
    {AufgabenArt::HardcoreWelle, "hardcore_welle"},
};
} // namespace

const char* toedlichKennung(ToedlichArt art) {
    switch (art) {
    case ToedlichArt::Splitter: return "splitter";
    case ToedlichArt::Molotov: return "molotov";
    case ToedlichArt::C4: return "c4";
    case ToedlichArt::Claymore: return "claymore";
    }
    return "splitter";
}

std::optional<ToedlichArt> toedlichAusKennung(const std::string& kennung) {
    for (int i = 0; i < TOEDLICH_ANZAHL; ++i) {
        const ToedlichArt a = static_cast<ToedlichArt>(i);
        if (kennung == toedlichKennung(a)) return a;
    }
    return std::nullopt;
}

const char* taktikKennung(TaktikArt art) {
    switch (art) {
    case TaktikArt::Blend: return "blend";
    case TaktikArt::Rauch: return "rauch";
    case TaktikArt::Stim: return "stim";
    }
    return "blend";
}

std::optional<TaktikArt> taktikAusKennung(const std::string& kennung) {
    for (int i = 0; i < TAKTIK_ANZAHL; ++i) {
        const TaktikArt a = static_cast<TaktikArt>(i);
        if (kennung == taktikKennung(a)) return a;
    }
    return std::nullopt;
}

const char* feldKennung(FeldAusruestungArt art) {
    switch (art) {
    case FeldAusruestungArt::Munitionskiste: return "munition";
    case FeldAusruestungArt::Plattenkiste: return "platten";
    case FeldAusruestungArt::SanitaeterStation: return "sanitaeter_station";
    case FeldAusruestungArt::SpezialMagazin: return "spezial_magazin";
    case FeldAusruestungArt::NotfallAdrenalin: return "notfall_adrenalin";
    }
    return "munition";
}

FeldInfo feldInfo(FeldAusruestungArt art) {
    switch (art) {
    case FeldAusruestungArt::Munitionskiste:
        return {art, "munition", "feld_munition", "ausruestung.munition_kurz", "Munition", "ausruestung.munition_lang",
                "Munitionskiste", "ausruestung.munition_info",
                "Stellt eine Kiste auf, die Munition und Granaten für das Team auffüllt."};
    case FeldAusruestungArt::Plattenkiste:
        return {art, "platten", "feld_platten", "ausruestung.platten_kurz", "Platten", "ausruestung.platten_lang",
                "Plattenkiste", "ausruestung.platten_info",
                "Stellt eine Kiste auf, die Reserve-Panzerplatten für das Team liefert."};
    case FeldAusruestungArt::SanitaeterStation:
        return {art, "sanitaeter_station", "feld_sanitaeter", "ausruestung.sanitaeter_kurz", "Sanitäter",
                "ausruestung.sanitaeter_lang", "Sanitäter-Station", "ausruestung.sanitaeter_info",
                "Koffer mit grünem Heil-Ring: heilt im Ring und beschleunigt das Aufheben."};
    case FeldAusruestungArt::SpezialMagazin:
        return {art, "spezial_magazin", "feld_spezialmagazin", "ausruestung.spezialmagazin_kurz", "Spezial-Mag.",
                "ausruestung.spezialmagazin_lang", "Spezial-Magazin", "ausruestung.spezialmagazin_info",
                "Lädt sofort panzerbrechende Munition: mehr Schaden, voller Helm- und Panzerdurchschlag."};
    case FeldAusruestungArt::NotfallAdrenalin:
        return {art, "notfall_adrenalin", "feld_adrenalin", "ausruestung.adrenalin_kurz", "Adrenalin",
                "ausruestung.adrenalin_lang", "Notfall-Adrenalin", "ausruestung.adrenalin_info",
                "Bei voller Ladung stehst du einmal selbst wieder auf, wenn du fällst – auch im Solo."};
    }
    return feldInfo(FeldAusruestungArt::Munitionskiste);
}

std::optional<FeldAusruestungArt> feldAusKennung(const std::string& kennung) {
    for (int i = 0; i < FELD_ANZAHL; ++i) {
        const FeldAusruestungArt a = static_cast<FeldAusruestungArt>(i);
        if (kennung == feldKennung(a)) return a;
    }
    return std::nullopt;
}

const char* killstreakKennung(KillstreakArt art) {
    switch (art) {
    case KillstreakArt::Uav: return "uav";
    case KillstreakArt::Moerserschlag: return "moerser";
    case KillstreakArt::Overdrive: return "overdrive";
    case KillstreakArt::StoerImpuls: return "stoer_impuls";
    case KillstreakArt::SpielerSentry: return "sentry";
    case KillstreakArt::JaegerDrohnen: return "jaeger_drohnen";
    case KillstreakArt::Napalm: return "napalm";
    case KillstreakArt::JuggernautAnzug: return "juggernaut_anzug";
    }
    return "uav";
}

std::optional<KillstreakArt> killstreakAusKennung(const std::string& kennung) {
    for (int i = 0; i < KILLSTREAK_ANZAHL; ++i) {
        const KillstreakArt a = static_cast<KillstreakArt>(i);
        if (kennung == killstreakKennung(a)) return a;
    }
    if (kennung == "moerserschlag") return KillstreakArt::Moerserschlag;
    return std::nullopt;
}

KillstreakInfo killstreakInfo(KillstreakArt art) {
    switch (art) {
    case KillstreakArt::Uav:
        return {KillstreakArt::Uav, "uav", "werkbank.killstreak_uav_titel", "events.streak_uav_kurz",
                "werkbank.killstreak_uav_kurz_info", "streak_uav", 5, "UAV · Aufklärungsdrohne", "UAV",
                "Markiert Gegner 25 s auf dem Radar", 0x48E8FF};
    case KillstreakArt::Moerserschlag:
        return {KillstreakArt::Moerserschlag, "moerser", "events.streak_moerser_name", "events.streak_moerser_kurz",
                "werkbank.killstreak_moerser_kurz_info", "streak_moerser", 9, "Mörserschlag", "Mörser",
                "5 Artillerie-Salven auf Zielposition", 0xFF8436};
    case KillstreakArt::Overdrive:
        return {KillstreakArt::Overdrive, "overdrive", "events.streak_overdrive_name", "events.streak_overdrive_kurz",
                "werkbank.killstreak_overdrive_kurz_info", "streak_overdrive", 13, "Kampf-Overdrive", "Overdrive",
                "15 s +25 % Schaden, Feuerrate & Tempo", 0xFFD034};
    case KillstreakArt::StoerImpuls:
        return {art, "stoer_impuls", "events.streak_stoerimpuls_name", "events.streak_stoerimpuls_kurz",
                "werkbank.killstreak_stoerimpuls_kurz_info", "streak_stoerimpuls", 6, "Stör-Impuls", "Stör-Impuls",
                "EMP-Überflug: Kurz-Stun, danach ungenauere & langsamere Gegner", 0x60B9EE};
    case KillstreakArt::SpielerSentry:
        return {art, "sentry", "events.streak_sentry_name", "events.streak_sentry_kurz",
                "werkbank.killstreak_sentry_kurz_info", "streak_sentry", 7, "Selbstschuss-Geschütz", "Geschütz",
                "Aufstellbares Geschütz: 45 s oder 120 Schuss", 0x8CE05A};
    case KillstreakArt::JaegerDrohnen:
        return {art, "jaeger_drohnen", "events.streak_drohnen_name", "events.streak_drohnen_kurz",
                "werkbank.killstreak_drohnen_kurz_info", "streak_drohnen", 8, "Jäger-Drohnen-Schwarm", "Drohnen",
                "3 Kamikaze-Drohnen jagen gefährliche Gegner", 0xC08CFF};
    case KillstreakArt::Napalm:
        return {art, "napalm", "events.streak_napalm_name", "events.streak_napalm_kurz",
                "werkbank.killstreak_napalm_kurz_info", "streak_napalm", 10, "Napalm-Schlag", "Napalm",
                "Per Laser gesetzter Brand-Teppich (12 s)", 0xFF5A24};
    case KillstreakArt::JuggernautAnzug:
        return {art, "juggernaut_anzug", "events.streak_juggernaut_name", "events.streak_juggernaut_kurz",
                "werkbank.killstreak_juggernaut_kurz_info", "streak_juggernaut", 15, "Juggernaut-Anzug", "Juggernaut",
                "Minigun (250 Schuss) + dicke Bonus-Panzerung", 0xE23A3A};
    }
    return killstreakInfo(KillstreakArt::Uav);
}

int killstreakKills(const KillstreakWerte& ks, KillstreakArt art) {
    switch (art) {
    case KillstreakArt::Uav: return ks.uavKills;
    case KillstreakArt::Moerserschlag: return ks.moerserKills;
    case KillstreakArt::Overdrive: return ks.overdriveKills;
    case KillstreakArt::StoerImpuls: return ks.stoerImpuls.kills;
    case KillstreakArt::SpielerSentry: return ks.sentry.kills;
    case KillstreakArt::JaegerDrohnen: return ks.drohnen.kills;
    case KillstreakArt::Napalm: return ks.napalm.kills;
    case KillstreakArt::JuggernautAnzug: return ks.juggernaut.kills;
    }
    return ks.uavKills;
}

int killstreakFortschritt(int serie, int benoetigt) {
    if (benoetigt <= 0 || serie <= 0) return 0;
    return serie % benoetigt;
}

const char* killstreakPlatzTaste(int platz) {
    switch (platz) {
    case 0: return "[4]";
    case 1: return "[5]";
    case 2: return "[6]";
    }
    return "";
}

const char* aufgabenKennung(AufgabenArt art) {
    for (const AufgabenName& a : AUFGABEN) {
        if (a.art == art) return a.kennung;
    }
    return "kills";
}

std::optional<AufgabenArt> aufgabeAusKennung(const std::string& kennung) {
    for (const AufgabenName& a : AUFGABEN) {
        if (kennung == a.kennung) return a.art;
    }
    return std::nullopt;
}

// --- Spieler-Profil: Kennungen ---------------------------------------------------------------------------
namespace {
const char* const PROFIL_ART_NAMEN[PROFIL_ARTEN] = {"skin", "accessoire", "bild", "banner"};
const char* const PROFIL_SLOT_NAMEN[PROFIL_SLOTS] = {"kopf", "gesicht", "ruecken"};
const char* const PROFIL_BEDINGUNG_NAMEN[PROFIL_BEDINGUNGEN] = {
    "frei", "spielerlevel", "kills", "kopfschuesse", "beste_welle", "runden", "spielzeit_stunden",
    "medaille", "boss_sieg", "wellen_boss_siege", "hardcore_welle", "wiederbelebungen"};
} // namespace

const char* profilArtKennung(ProfilArt art) {
    const int i = static_cast<int>(art);
    return i >= 0 && i < PROFIL_ARTEN ? PROFIL_ART_NAMEN[i] : "bild";
}

std::optional<ProfilArt> profilArtAusKennung(const std::string& kennung) {
    for (int i = 0; i < PROFIL_ARTEN; ++i) {
        if (kennung == PROFIL_ART_NAMEN[i]) return static_cast<ProfilArt>(i);
    }
    return std::nullopt;
}

const char* profilSlotKennung(ProfilSlot slot) {
    const int i = static_cast<int>(slot);
    return i >= 0 && i < PROFIL_SLOTS ? PROFIL_SLOT_NAMEN[i] : "kopf";
}

std::optional<ProfilSlot> profilSlotAusKennung(const std::string& kennung) {
    for (int i = 0; i < PROFIL_SLOTS; ++i) {
        if (kennung == PROFIL_SLOT_NAMEN[i]) return static_cast<ProfilSlot>(i);
    }
    return std::nullopt;
}

const char* profilBedingungKennung(ProfilBedingung bedingung) {
    const int i = static_cast<int>(bedingung);
    return i >= 0 && i < PROFIL_BEDINGUNGEN ? PROFIL_BEDINGUNG_NAMEN[i] : "frei";
}

std::optional<ProfilBedingung> profilBedingungAusKennung(const std::string& kennung) {
    for (int i = 0; i < PROFIL_BEDINGUNGEN; ++i) {
        if (kennung == PROFIL_BEDINGUNG_NAMEN[i]) return static_cast<ProfilBedingung>(i);
    }
    return std::nullopt;
}

const char* bossKennung(int gegnerTyp) {
    switch (static_cast<GegnerTyp>(gegnerTyp)) {
    case GegnerTyp::Juggernaut: return "juggernaut";
    case GegnerTyp::Pyromane: return "pyromane";
    case GegnerTyp::Phantom: return "phantom";
    case GegnerTyp::Techniker: return "techniker";
    case GegnerTyp::KommandantVex: return "vex";
    default: return nullptr;
    }
}

int bossAusKennung(const std::string& kennung) {
    for (int g = 0; g < GEGNER_TYPEN; ++g) {
        const char* k = bossKennung(g);
        if (k && kennung == k) return g;
    }
    return -1;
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
