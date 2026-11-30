// Koop-Modus (M6-Einschub): bis zu 10 Spieler im Wellen-Modus auf derselben Map.
// Jeder Spieler hat einen eigenen SpielerSlot mit eigener Physik-Figur, eigenem Loadout,
// Waffen, Panzerung, Anzeige und Fortschritts-Ereignissen. Im Einzelspieler (koopAktiv_ == false)
// wird keine Funktion dieser Datei aufgerufen; der Solo-Ablauf bleibt bitgenau unverändert.
#include "kern/spiel.h"

#include "kern/spiel_hilfe.h"
#include "kern/takt.h"

#include <algorithm>
#include <cmath>

namespace milly {

using namespace spielhilfe;

Vec3 Spiel::koopStartPunkt(int platz) const {
    static constexpr Vec3 VERSATZ[MAX_KOOP_SPIELER] = {
        {-1.4f, 0.0f, 0.0f},
        {1.4f, 0.0f, 0.0f},
        {0.0f, 0.0f, -1.4f},
        {0.0f, 0.0f, 1.4f},
        {-1.4f, 0.0f, -1.4f},
        {1.4f, 0.0f, -1.4f},
        {-1.4f, 0.0f, 1.4f},
        {1.4f, 0.0f, 1.4f},
        {-2.8f, 0.0f, 0.0f},
        {2.8f, 0.0f, 0.0f},
    };
    const int idx = std::clamp(platz, 0, MAX_KOOP_SPIELER - 1);
    const Vec3 ziel = karte_.spielerStart + VERSATZ[idx];
    if (physik_.figurPasst(ziel, false)) return ziel;
    for (int i = 0; i < MAX_KOOP_SPIELER; ++i) {
        const Vec3 alt = karte_.spielerStart + VERSATZ[(idx + i) % MAX_KOOP_SPIELER];
        if (physik_.figurPasst(alt, false)) return alt;
    }
    return karte_.spielerStart;
}

Vec3 Spiel::koopSichererStartPunkt(int platz) const {
    const Vec3 standard = koopStartPunkt(platz);
    if (z_.wellen.phase != WellenPhase::Kampf) return standard;

    static constexpr Vec3 VERSATZ[MAX_KOOP_SPIELER] = {
        {-1.4f, 0.0f, 0.0f},  {1.4f, 0.0f, 0.0f},  {0.0f, 0.0f, -1.4f}, {0.0f, 0.0f, 1.4f},  {-1.4f, 0.0f, -1.4f},
        {1.4f, 0.0f, -1.4f},  {-1.4f, 0.0f, 1.4f}, {1.4f, 0.0f, 1.4f},  {-2.8f, 0.0f, 0.0f}, {2.8f, 0.0f, 0.0f},
    };
    static constexpr Vec3 TEAM_VERSATZ[4] = {
        {1.6f, 0.0f, 0.0f},
        {-1.6f, 0.0f, 0.0f},
        {0.0f, 0.0f, 1.6f},
        {0.0f, 0.0f, -1.6f},
    };

    const int idx = std::clamp(platz, 0, MAX_KOOP_SPIELER - 1);
    std::vector<Vec3> kandidaten;
    kandidaten.reserve(MAX_KOOP_SPIELER + 4 * MAX_KOOP_SPIELER);
    for (int i = 0; i < MAX_KOOP_SPIELER; ++i) {
        const Vec3 p = karte_.spielerStart + VERSATZ[(idx + i) % MAX_KOOP_SPIELER];
        if (physik_.figurPasst(p, false)) kandidaten.push_back(p);
    }
    for (int q = 0; q < MAX_KOOP_SPIELER; ++q) {
        if (q == platz || !istSpielerZielbar(q)) continue;
        const Vec3 basis = slots_[static_cast<std::size_t>(q)].spieler.ort;
        for (const Vec3& v : TEAM_VERSATZ) {
            const Vec3 p = basis + v;
            if (physik_.figurPasst(p, false)) kandidaten.push_back(p);
        }
    }
    if (kandidaten.empty()) return standard;

    auto bewerte = [&](const Vec3& p, bool istStandard) {
        float minGegner = 50.0f;
        for (const SoldatZustand& g : z_.soldaten) {
            if (!g.lebt) continue;
            float d = abstandWaagerecht(p, g.figur.pos);
            if (g.typ == GegnerTyp::KommandantVex) d *= 0.5f;
            minGegner = std::min(minGegner, d);
        }
        float wert = minGegner;
        for (const Feuerfeld& ff : z_.feuerfelder) {
            if (abstandWaagerecht(p, ff.ort) < ff.radius + 1.5f) wert -= 1000.0f;
        }
        const float moerserR = werte_->killstreaks.moerserRadius + 1.5f;
        for (const MoerserZiel& mz : z_.moerserZiele) {
            if (abstandWaagerecht(p, mz.ort) < moerserR) wert -= 1000.0f;
        }
        for (int q = 0; q < MAX_KOOP_SPIELER; ++q) {
            if (q == platz || !istSpielerZielbar(q)) continue;
            if (abstandWaagerecht(p, slots_[static_cast<std::size_t>(q)].spieler.ort) < 1.0f) wert -= 4.0f;
        }
        if (istStandard && minGegner >= 10.0f) wert += 1.0f;
        return wert;
    };

    Vec3 bester = kandidaten.front();
    float besteWertung = bewerte(bester, true);
    for (std::size_t i = 1; i < kandidaten.size(); ++i) {
        const float w = bewerte(kandidaten[i], false);
        if (w > besteWertung) {
            besteWertung = w;
            bester = kandidaten[i];
        }
    }
    return bester;
}

void Spiel::aktiviereKoop(bool ohneLeichenPhysik) {
    koopAktiv_ = true;
    ohneLeichenPhysik_ = ohneLeichenPhysik;
    koopTakt_ = 0;
    aktiverSpieler_ = 0;
    for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
        slots_[static_cast<std::size_t>(p)] = SpielerSlot{};
        physik_.entferneFigurAnPlatz(p);
        nav_.setzeHindernisAnPlatz(p, {}, {}, false);
        navVex_.setzeHindernisAnPlatz(p, {}, {}, false);
    }
    for (auto& e : gegnerVerlauf_) e = GegnerVerlaufEintrag{};
    lagMitspielerAktiv_ = false;
    lagMitspielerZielbar_.fill(false);
    if (karte_.wellen) {
        z_.wellen = WellenZustand{};
        z_.wellen.phase = WellenPhase::Vorbereitung;
        z_.wellen.rest = werte_->wellen.vorbereitung;
    }
}

void Spiel::ladeSpielerKontext(int platz) {
    if (platz < 0 || platz >= MAX_KOOP_SPIELER) return;
    const SpielerSlot& sl = slots_[static_cast<std::size_t>(platz)];
    aktiverSpieler_ = platz;
    physik_.waehleFigur(platz);
    loadout_ = sl.loadout;
    waffen_ = sl.waffen;
    perk_ = sl.perk;
    waffe_ = sl.waffe;
    z_.spieler = sl.spieler;
    z_.waffe = sl.waffeZustand;
    z_.ruhendeWaffe = sl.ruhendeWaffe;
    z_.waffenPlaetze = sl.waffenPlaetze;
    z_.waffenAnzahl = sl.waffenAnzahl;
    z_.aktiveWaffe = sl.aktiveWaffe;
    z_.ansicht = sl.ansicht;
    z_.anzeige = sl.anzeige;
    z_.wellen.schuesse = sl.schuesse;
    z_.wellen.treffer = sl.treffer;

    tastenVorher_ = sl.tastenVorher;
    sprungPuffer_ = sl.sprungPuffer;
    luftZeit_ = sl.luftZeit;
    rutschPause_ = sl.rutschPause;
    rutschRichtung_ = sl.rutschRichtung;
    kletterSperre_ = sl.kletterSperre;
    kletterVon_ = sl.kletterVon;
    kletterNach_ = sl.kletterNach;
    kletterZeit_ = sl.kletterZeit;
    kletterDauer_ = sl.kletterDauer;
    kletterGeduckt_ = sl.kletterGeduckt;
    schrittStrecke_ = sl.schrittStrecke;
    ohneTreffer_ = sl.ohneTreffer;
    sprintet_ = sl.sprintet;
    gierVorher_ = sl.gierVorher;
    neigungVorher_ = sl.neigungVorher;
    schussUhr_ = sl.schussUhr;
    nachladeRest_ = sl.nachladeRest;
    schussImFeuerstoss_ = sl.schussImFeuerstoss;
    feuerRuhe_ = sl.feuerRuhe;
    rueckZielGier_ = sl.rueckZielGier;
    rueckZielNeigung_ = sl.rueckZielNeigung;
    schussWunsch_ = sl.schussWunsch;
    nachladeDauer_ = sl.nachladeDauer;
    nachladeUnterlauf_ = sl.nachladeUnterlauf;
    nachladeZaehler_ = sl.nachladeZaehler;
    unterlaufUhr_ = sl.unterlaufUhr;
    nachladeZaehlerPlatz_ = sl.nachladeZaehlerPlatz;
    wechselZiel_ = sl.wechselZiel;
    wechselZeit_ = sl.wechselZeit;
    wechselDauer_ = sl.wechselDauer;
    wechselGetauscht_ = sl.wechselGetauscht;
    patronenGeladen_ = sl.patronenGeladen;
    pumpUhr_ = sl.pumpUhr;
    pumpGemeldet_ = sl.pumpGemeldet;
    trefferImSchuss_ = sl.trefferImSchuss;
    wackelZeit_ = sl.wackelZeit;
    wackelStaerke_ = sl.wackelStaerke;
    nachladenMitPatrone_ = sl.nachladenMitPatrone;
    messerZeit_ = sl.messerZeit;
    messerZiel_ = sl.messerZiel;
    messerGetroffen_ = sl.messerGetroffen;
    ausfallTempo_ = sl.ausfallTempo;
    ausruestungSperre_ = sl.ausruestungSperre;
    empSchockRest_ = sl.empSchockRest;
    seitKill_ = sl.seitKill;
    kopfSerie_ = sl.kopfSerie;
    zielZeit_ = sl.zielZeit;
    seitWaffenwechsel_ = sl.seitWaffenwechsel;
    seitKlettern_ = sl.seitKlettern;
    seitFeuerKill_ = sl.seitFeuerKill;
    feuerKillSerie_ = sl.feuerKillSerie;
    welleSchadenGenommen_ = sl.welleSchadenGenommen;
    stromausfallKills_ = sl.stromausfallKills;
    feldNeuSpieler_ = sl.feldNeu;
    ksLuftschlagSpieler_ = sl.ksLuftschlag;
    ksGeschuetzSpieler_ = sl.ksGeschuetz;
    ksJuggernautSpieler_ = sl.ksJuggernaut;
    pingSperre_ = sl.pingSperre;
    doppelGUhr_ = sl.doppelGUhr;
    waffeVorBoden_ = sl.waffeVorBoden;
    downedErsatzPistoleAktiv_ = sl.downedErsatzPistoleAktiv;
    gesicherteSekundaerWaffe_ = sl.gesicherteSekundaerWaffe;
    gesicherterSekundaerZustand_ = sl.gesicherterSekundaerZustand;
    leihwaffeAktiv_ = sl.leihwaffeAktiv;
    leihwaffePlatz_ = sl.leihwaffePlatz;
    gesicherteLeihWaffe_ = sl.gesicherteLeihWaffe;
    gesicherterLeihZustand_ = sl.gesicherterLeihZustand;
    gesicherteLeihKlasse_ = sl.gesicherteLeihKlasse;
    gesicherterLeihBau_ = sl.gesicherterLeihBau;
    hatLeihZielBau_ = sl.hatLeihZielBau;
    leihZielKlasse_ = sl.leihZielKlasse;
    gesicherterLeihZielBau_ = sl.gesicherterLeihZielBau;
    leihwaffeLeerUhr_ = sl.leihwaffeLeerUhr;
    leihwaffeWelle_ = sl.leihwaffeWelle;
    ePlattenSperre_ = sl.ePlattenSperre;
    sprintSchussPuffer_ = sl.sprintSchussPuffer;
    atemWunsch_ = sl.atemWunsch;
    messerWechselHand_ = sl.messerWechselHand;
    flammenFeldSperre_ = sl.flammenFeldSperre;
}

void Spiel::ladeSpielerSicht(int platz) {
    if (platz < 0 || platz >= MAX_KOOP_SPIELER) return;
    const SpielerSlot& sl = slots_[static_cast<std::size_t>(platz)];
    aktiverSpieler_ = platz;
    z_.spieler = sl.spieler;
    z_.waffe = sl.waffeZustand;
}

void Spiel::speichereSpielerKontext(int platz) {
    if (platz < 0 || platz >= MAX_KOOP_SPIELER) return;
    SpielerSlot& sl = slots_[static_cast<std::size_t>(platz)];
    sl.loadout = loadout_;
    sl.waffen = waffen_;
    sl.perk = perk_;
    sl.waffe = waffe_;
    sl.spieler = z_.spieler;
    sl.waffeZustand = z_.waffe;
    sl.ruhendeWaffe = z_.ruhendeWaffe;
    sl.waffenPlaetze = z_.waffenPlaetze;
    sl.waffenAnzahl = z_.waffenAnzahl;
    sl.aktiveWaffe = z_.aktiveWaffe;
    sl.ansicht = z_.ansicht;
    sl.anzeige = z_.anzeige;
    sl.schuesse = z_.wellen.schuesse;
    sl.treffer = z_.wellen.treffer;

    sl.tastenVorher = tastenVorher_;
    sl.sprungPuffer = sprungPuffer_;
    sl.luftZeit = luftZeit_;
    sl.rutschPause = rutschPause_;
    sl.rutschRichtung = rutschRichtung_;
    sl.kletterSperre = kletterSperre_;
    sl.kletterVon = kletterVon_;
    sl.kletterNach = kletterNach_;
    sl.kletterZeit = kletterZeit_;
    sl.kletterDauer = kletterDauer_;
    sl.kletterGeduckt = kletterGeduckt_;
    sl.schrittStrecke = schrittStrecke_;
    sl.ohneTreffer = ohneTreffer_;
    sl.sprintet = sprintet_;
    sl.gierVorher = gierVorher_;
    sl.neigungVorher = neigungVorher_;
    sl.schussUhr = schussUhr_;
    sl.nachladeRest = nachladeRest_;
    sl.schussImFeuerstoss = schussImFeuerstoss_;
    sl.feuerRuhe = feuerRuhe_;
    sl.rueckZielGier = rueckZielGier_;
    sl.rueckZielNeigung = rueckZielNeigung_;
    sl.schussWunsch = schussWunsch_;
    sl.nachladeDauer = nachladeDauer_;
    sl.nachladeUnterlauf = nachladeUnterlauf_;
    sl.nachladeZaehler = nachladeZaehler_;
    sl.unterlaufUhr = unterlaufUhr_;
    sl.nachladeZaehlerPlatz = nachladeZaehlerPlatz_;
    sl.wechselZiel = wechselZiel_;
    sl.wechselZeit = wechselZeit_;
    sl.wechselDauer = wechselDauer_;
    sl.wechselGetauscht = wechselGetauscht_;
    sl.patronenGeladen = patronenGeladen_;
    sl.pumpUhr = pumpUhr_;
    sl.pumpGemeldet = pumpGemeldet_;
    sl.trefferImSchuss = trefferImSchuss_;
    sl.wackelZeit = wackelZeit_;
    sl.wackelStaerke = wackelStaerke_;
    sl.nachladenMitPatrone = nachladenMitPatrone_;
    sl.messerZeit = messerZeit_;
    sl.messerZiel = messerZiel_;
    sl.messerGetroffen = messerGetroffen_;
    sl.ausfallTempo = ausfallTempo_;
    sl.ausruestungSperre = ausruestungSperre_;
    sl.empSchockRest = empSchockRest_;
    sl.seitKill = seitKill_;
    sl.kopfSerie = kopfSerie_;
    sl.zielZeit = zielZeit_;
    sl.seitWaffenwechsel = seitWaffenwechsel_;
    sl.seitKlettern = seitKlettern_;
    sl.seitFeuerKill = seitFeuerKill_;
    sl.feuerKillSerie = feuerKillSerie_;
    sl.welleSchadenGenommen = welleSchadenGenommen_;
    sl.stromausfallKills = stromausfallKills_;
    sl.feldNeu = feldNeuSpieler_;
    sl.ksLuftschlag = ksLuftschlagSpieler_;
    sl.ksGeschuetz = ksGeschuetzSpieler_;
    sl.ksJuggernaut = ksJuggernautSpieler_;
    sl.pingSperre = pingSperre_;
    sl.doppelGUhr = doppelGUhr_;
    sl.waffeVorBoden = waffeVorBoden_;
    sl.downedErsatzPistoleAktiv = downedErsatzPistoleAktiv_;
    sl.gesicherteSekundaerWaffe = gesicherteSekundaerWaffe_;
    sl.gesicherterSekundaerZustand = gesicherterSekundaerZustand_;
    sl.leihwaffeAktiv = leihwaffeAktiv_;
    sl.leihwaffePlatz = leihwaffePlatz_;
    sl.gesicherteLeihWaffe = gesicherteLeihWaffe_;
    sl.gesicherterLeihZustand = gesicherterLeihZustand_;
    sl.gesicherteLeihKlasse = gesicherteLeihKlasse_;
    sl.gesicherterLeihBau = gesicherterLeihBau_;
    sl.hatLeihZielBau = hatLeihZielBau_;
    sl.leihZielKlasse = leihZielKlasse_;
    sl.gesicherterLeihZielBau = gesicherterLeihZielBau_;
    sl.leihwaffeLeerUhr = leihwaffeLeerUhr_;
    sl.leihwaffeWelle = leihwaffeWelle_;
    sl.ePlattenSperre = ePlattenSperre_;
    sl.sprintSchussPuffer = sprintSchussPuffer_;
    sl.atemWunsch = atemWunsch_;
    sl.messerWechselHand = messerWechselHand_;
    sl.flammenFeldSperre = flammenFeldSperre_;
}

bool Spiel::fuegeKoopSpielerHinzu(int platz, const std::string& name, const Loadout& loadout, bool alsZuschauer) {
    if (!koopAktiv_ || platz < 0 || platz >= MAX_KOOP_SPIELER) return false;
    SpielerSlot& sl = slots_[static_cast<std::size_t>(platz)];
    sl = SpielerSlot{};
    sl.belegt = true;
    sl.name = name.empty() ? ("Spieler " + std::to_string(platz + 1)) : name;
    sl.loadout = loadout;
    bereinige(sl.loadout, *werte_);

    const SpielerWerte& sw = werte_->spieler;
    const Vec3 start = (z_.wellen.phase == WellenPhase::Kampf && !alsZuschauer) ? koopSichererStartPunkt(platz)
                                                                                : koopStartPunkt(platz);
    physik_.erzeugeFigurAnPlatz(platz, {sw.radius, sw.hoeheStehend, sw.hoeheGeduckt}, start);

    ladeSpielerKontext(platz);
    z_.aktiveWaffe = 0;
    berechneWaffen();
    z_.spieler = SpielerZustand{};
    z_.spieler.ort = start;
    z_.spieler.gier = karte_.spielerStartGier;
    z_.spieler.augenhoehe = sw.augenhoeheStehend;
    z_.spieler.gesundheit = z_.spieler.gesundheitMax = sw.gesundheitMax;
    z_.spieler.toedlichArt = static_cast<std::uint8_t>(loadout_.toedlich);
    z_.spieler.feldArt = static_cast<std::uint8_t>(loadout_.feld);
    z_.spieler.taktischArt = loadout_.taktik == TaktikArt::Stim
                                 ? GRANATE_STIM
                                 : ((loadout_.taktik == TaktikArt::Rauch || loadout_.rauch) ? GRANATE_RAUCH : GRANATE_BLEND);
    z_.spieler.feldLadung = std::clamp(werte_->feld.startLadung, 0.0f, 1.0f);
    fuelleWaffe();
    if (karte_.wellen) ruesteAus();
    if (z_.wellen.hardcore) {
        const float hpF = werte_->hardcore.spielerHpFaktor;
        z_.spieler.gesundheitMax = std::max(sw.gesundheitMax * hpF, 1.0f);
        z_.spieler.gesundheit = z_.spieler.gesundheitMax;
        // Hinweis: ruesteAus() skaliert panzerungMax/panzerung bereits mit spielerPanzerFaktor (nicht doppelt skalieren!).
    }
    if (alsZuschauer) {
        z_.spieler.gesundheit = 0.0f;
        z_.spieler.tot = true;
        z_.spieler.ausgeblutet = true;
        z_.spieler.amBodenLiegt = false;
    } else if (z_.wellen.phase == WellenPhase::Kampf) {
        // Kurzer Einstiegsschutz für Nachjoiner mitten in einer laufenden Welle.
        z_.spieler.aufhebSchutzRest = std::max(werte_->koop.aufhebSchutzDauer, 4.0f);
    }
    gierVorher_ = z_.spieler.gier;
    speichereSpielerKontext(platz);
    aktualisiereWellenRisikoSchwelle();
    passeVexAnSpielerzahlAn();
    return true;
}

void Spiel::entferneKoopSpieler(int platz) {
    if (!koopAktiv_ || platz < 0 || platz >= MAX_KOOP_SPIELER) return;
    slots_[static_cast<std::size_t>(platz)] = SpielerSlot{};
    physik_.entferneFigurAnPlatz(platz);
    nav_.setzeHindernisAnPlatz(platz, {}, {}, false);
    navVex_.setzeHindernisAnPlatz(platz, {}, {}, false);
    aktualisiereWellenRisikoSchwelle();
    passeVexAnSpielerzahlAn();
}

void Spiel::setzeKoopLoadout(int platz, const Loadout& loadout) {
    if (!koopAktiv_ || platz < 0 || platz >= MAX_KOOP_SPIELER) return;
    if (!slots_[static_cast<std::size_t>(platz)].belegt) return;
    ladeSpielerKontext(platz);
    setzeLoadout(loadout);
    if (karte_.wellen && !z_.spieler.tot && !z_.spieler.amBodenLiegt) ruesteAus();
    speichereSpielerKontext(platz);
}

void Spiel::setzeKoopPing(int platz, int pingMs) {
    if (platz < 0 || platz >= MAX_KOOP_SPIELER) return;
    slots_[static_cast<std::size_t>(platz)].pingMs = std::max(pingMs, 0);
}

int Spiel::anzahlKoopSpieler() const {
    if (!koopAktiv_) return 1;
    int n = 0;
    for (const SpielerSlot& sl : slots_) n += sl.belegt ? 1 : 0;
    return n;
}

bool Spiel::istSpielerZielbar(int platz) const {
    if (platz < 0 || platz >= MAX_KOOP_SPIELER) return false;
    const SpielerSlot& sl = slots_[static_cast<std::size_t>(platz)];
    return sl.belegt && !sl.spieler.tot && !sl.spieler.amBodenLiegt && !sl.spieler.ausgeblutet;
}

bool Spiel::istFriendlyFireAktiv() const {
    return koopAktiv_ && z_.wellen.hardcore && werte_->hardcore.friendlyFire;
}

Figur Spiel::mitspielerFigur(int platz) const {
    Figur fig;
    if (platz < 0 || platz >= MAX_KOOP_SPIELER) return fig;
    if (lagMitspielerAktiv_ && lagMitspielerZielbar_[static_cast<std::size_t>(platz)]) {
        return lagMitspielerFiguren_[static_cast<std::size_t>(platz)];
    }
    const SpielerSlot& sl = slots_[static_cast<std::size_t>(platz)];
    const SpielerZustand& ps = (platz == aktiverSpieler_) ? z_.spieler : sl.spieler;
    fig.pos = ps.ort;
    fig.richtung = ps.gier;
    fig.laufPhase = sl.schrittPhase;
    const float tempo = std::hypot(ps.bewegt.x, ps.bewegt.z);
    fig.schrittWeite = std::clamp(tempo / 5.0f, 0.0f, 1.2f);
    fig.anschlag = std::max(0.45f, ps.zielAnteil);
    fig.ducken = ps.duckAnteil;
    return fig;
}

float Spiel::strahlTrifftMitspieler(Vec3 start, Vec3 richtung, float maxEntfernung, int ignorierPlatz,
                                    int* zielPlatz, int* zielTeil) const {
    if (zielPlatz) *zielPlatz = -1;
    if (zielTeil) *zielTeil = -1;
    if (!istFriendlyFireAktiv()) return -1.0f;

    float beste = -1.0f;
    int besterPlatz = -1;
    int bestesTeil = -1;
    for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
        if (p == ignorierPlatz || !istSpielerZielbar(p)) continue;
        const Figur fig = mitspielerFigur(p);
        const Vec3 mitte = fig.pos + Vec3{0.0f, 0.9f, 0.0f};
        const float entlang = skalar(mitte - start, richtung);
        if (entlang < -1.5f || entlang > maxEntfernung + 1.5f ||
            laenge(mitte - (start + richtung * entlang)) > 1.5f) {
            continue;
        }
        const FigurPose pose = berechnePose(fig);
        for (int t = 0; t < TEILE_PRO_FIGUR; ++t) {
            if (pose[static_cast<std::size_t>(t)].art == TeilArt::Waffe) continue;
            const float d = strahlTrifftQuader(start, richtung, pose[static_cast<std::size_t>(t)].welt);
            if (d >= 0.0f && d <= maxEntfernung && (beste < 0.0f || d < beste)) {
                beste = d;
                besterPlatz = p;
                bestesTeil = t;
            }
        }
    }
    if (zielPlatz) *zielPlatz = besterPlatz;
    if (zielTeil) *zielTeil = bestesTeil;
    return beste;
}

void Spiel::schadeMitspielerFriendlyFire(int zielPlatz, float schaden, Vec3 vonOrt, Vec3 trefferOrt,
                                         bool kopf, bool meldeWarnung) {
    if (!istFriendlyFireAktiv()) return;
    if (zielPlatz < 0 || zielPlatz >= MAX_KOOP_SPIELER || zielPlatz == aktiverSpieler_) return;
    if (!istSpielerZielbar(zielPlatz)) return;

    const float ffSchaden = schaden * std::max(werte_->hardcore.friendlyFireFaktor, 0.0f);
    if (ffSchaden <= 0.0f) return;

    const int schuetze = aktiverSpieler_;
    bool schadenErlitten = false;
    bool neuAmBoden = false;
    {
        const SpielerKontextWechsel kontext(*this, zielPlatz);
        const float hpVorher = z_.spieler.gesundheit + z_.spieler.panzerung;
        const bool warAmBoden = z_.spieler.amBodenLiegt;
        schadeSpieler(ffSchaden, vonOrt);
        const float hpNachher = z_.spieler.gesundheit + z_.spieler.panzerung;
        schadenErlitten = (hpNachher < hpVorher - 1.0e-4f) || z_.spieler.amBodenLiegt;
        neuAmBoden = !warAmBoden && z_.spieler.amBodenLiegt;
        if (neuAmBoden) {
            slots_[static_cast<std::size_t>(zielPlatz)].durchFriendlyFireAmBoden = true;
        }
    }

    if (schadenErlitten && meldeWarnung) {
        bool senden = neuAmBoden;
        if (schuetze >= 0 && schuetze < MAX_KOOP_SPIELER) {
            SpielerSlot& slS = slots_[static_cast<std::size_t>(schuetze)];
            if (slS.ffWarnSperre <= 0.0f) senden = true;
            if (senden) slS.ffWarnSperre = 0.14f;
        } else {
            senden = true;
        }
        if (senden) {
            if (schuetze >= 0 && schuetze < MAX_KOOP_SPIELER) {
                Ereignis evS;
                evS.art = EreignisArt::FriendlyFireTreffer;
                evS.ort = trefferOrt;
                evS.staerke = neuAmBoden ? 1.0f : 0.7f;
                evS.wert = (zielPlatz & 0x0F) | (neuAmBoden ? 16 : 0) | (kopf ? 64 : 0);
                evS.spieler = static_cast<std::int8_t>(schuetze);
                ereignisse_.push_back(evS);
            }
            Ereignis evO;
            evO.art = EreignisArt::FriendlyFireTreffer;
            evO.ort = vonOrt;
            evO.staerke = neuAmBoden ? 1.0f : 0.7f;
            evO.wert = 32 | ((schuetze >= 0 ? schuetze : 0) & 0x0F) | (neuAmBoden ? 16 : 0) | (kopf ? 64 : 0);
            evO.spieler = static_cast<std::int8_t>(zielPlatz);
            ereignisse_.push_back(evO);
        }
    }
}

bool Spiel::alleKoopSpielerBesiegt() const {
    if (!koopAktiv_) return z_.spieler.tot;
    int belegt = 0;
    for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
        const SpielerSlot& sl = slots_[static_cast<std::size_t>(p)];
        if (!sl.belegt) continue;
        ++belegt;
        if (!sl.spieler.tot && !sl.spieler.amBodenLiegt && !sl.spieler.ausgeblutet) return false;
    }
    return belegt > 0;
}

void Spiel::speichereGegnerVerlauf() {
    GegnerVerlaufEintrag& e = gegnerVerlauf_[koopTakt_ % LAG_VERLAUF_GROESSE];
    e.takt = koopTakt_;
    e.figuren.resize(z_.soldaten.size());
    e.lebt.resize(z_.soldaten.size());
    e.schildOffen.resize(z_.soldaten.size());
    for (std::size_t i = 0; i < z_.soldaten.size(); ++i) {
        e.figuren[i] = z_.soldaten[i].figur;
        e.lebt[i] = z_.soldaten[i].lebt;
        e.schildOffen[i] = z_.soldaten[i].schildOffen;
    }
    const bool altLag = lagMitspielerAktiv_;
    lagMitspielerAktiv_ = false;
    for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
        const bool zielbar = istSpielerZielbar(p);
        e.spielerZielbar[static_cast<std::size_t>(p)] = zielbar;
        if (zielbar) {
            e.spielerFiguren[static_cast<std::size_t>(p)] = mitspielerFigur(p);
        }
    }
    lagMitspielerAktiv_ = altLag;
}

bool Spiel::wendeLagAusgleichAn(std::uint32_t zielTakt, std::vector<Figur>& sicherung,
                                std::uint8_t zielTaktFrac, std::vector<float>* schildSicherung) {
    if (zielTakt == 0 || koopTakt_ <= 1 || zielTakt >= koopTakt_) return false;
    std::uint32_t t = zielTakt;
    if (koopTakt_ - t >= LAG_VERLAUF_GROESSE) {
        t = koopTakt_ - static_cast<std::uint32_t>(LAG_VERLAUF_GROESSE - 1);
        zielTaktFrac = 0;
    }
    const GegnerVerlaufEintrag& e = gegnerVerlauf_[t % LAG_VERLAUF_GROESSE];
    if (e.takt != t) return false;

    const float frac = static_cast<float>(zielTaktFrac) / 255.0f;
    const GegnerVerlaufEintrag* eNext = nullptr;
    if (frac > 0.001f && t + 1 < koopTakt_) {
        const GegnerVerlaufEintrag& kandidat = gegnerVerlauf_[(t + 1) % LAG_VERLAUF_GROESSE];
        if (kandidat.takt == t + 1) eNext = &kandidat;
    }

    sicherung.resize(z_.soldaten.size());
    if (schildSicherung) schildSicherung->resize(z_.soldaten.size());
    for (std::size_t i = 0; i < z_.soldaten.size(); ++i) {
        sicherung[i] = z_.soldaten[i].figur;
        if (schildSicherung) (*schildSicherung)[i] = z_.soldaten[i].schildOffen;
        if (i < e.figuren.size() && e.lebt[i] && z_.soldaten[i].lebt) {
            if (eNext && i < eNext->figuren.size() && eNext->lebt[i]) {
                z_.soldaten[i].figur = mische(e.figuren[i], eNext->figuren[i], frac);
                if (i < e.schildOffen.size() && i < eNext->schildOffen.size()) {
                    z_.soldaten[i].schildOffen = mische(e.schildOffen[i], eNext->schildOffen[i], frac);
                }
            } else {
                z_.soldaten[i].figur = e.figuren[i];
                if (i < e.schildOffen.size()) {
                    z_.soldaten[i].schildOffen = e.schildOffen[i];
                }
            }
        }
    }
    lagMitspielerAktiv_ = true;
    for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
        const std::size_t pi = static_cast<std::size_t>(p);
        lagMitspielerZielbar_[pi] = e.spielerZielbar[pi];
        if (e.spielerZielbar[pi]) {
            if (eNext && eNext->spielerZielbar[pi]) {
                lagMitspielerFiguren_[pi] = mische(e.spielerFiguren[pi], eNext->spielerFiguren[pi], frac);
            } else {
                lagMitspielerFiguren_[pi] = e.spielerFiguren[pi];
            }
        }
    }
    return true;
}

void Spiel::stelleGegnerWiederHer(const std::vector<Figur>& sicherung,
                                  const std::vector<float>* schildSicherung) {
    const std::size_t n = std::min(sicherung.size(), z_.soldaten.size());
    for (std::size_t i = 0; i < n; ++i) {
        z_.soldaten[i].figur = sicherung[i];
        if (schildSicherung && i < schildSicherung->size()) {
            z_.soldaten[i].schildOffen = (*schildSicherung)[i];
        }
    }
    lagMitspielerAktiv_ = false;
}

void Spiel::aktualisiereKoopStatus(const std::array<Eingabe, MAX_KOOP_SPIELER>& eingaben) {
    std::array<bool, MAX_KOOP_SPIELER> wirdAufgehoben{};

    // Aufheben prüfen: Ein stehender Spieler hält [E] in Reichweite eines am Boden liegenden Mitspielers.
    for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
        SpielerSlot& helfer = slots_[static_cast<std::size_t>(p)];
        helfer.spieler.hebeAufAnteil = 0.0f;
        helfer.spieler.hebeAufZiel = -1;
        helfer.spieler.kannAufheben = false;
        if (!istSpielerZielbar(p)) continue;

        int naechster = -1;
        float besterAbstand = KOOP_AUFHEBE_WEITE;
        for (int q = 0; q < MAX_KOOP_SPIELER; ++q) {
            if (q == p) continue;
            const SpielerSlot& opfer = slots_[static_cast<std::size_t>(q)];
            if (!opfer.belegt || !opfer.spieler.amBodenLiegt || opfer.spieler.ausgeblutet) continue;
            const float d = laenge(opfer.spieler.ort - helfer.spieler.ort);
            if (d <= besterAbstand) {
                besterAbstand = d;
                naechster = q;
            }
        }
        if (naechster < 0) continue;
        helfer.spieler.kannAufheben = true;

        const bool haeltE = (eingaben[static_cast<std::size_t>(p)].tasten & TASTE_PLATTE) != 0;
        const bool kannHandeln = !helfer.spieler.klettert && helfer.messerZeit < 0.0f && helfer.spieler.granateInHand == 0;
        if (!haeltE || !kannHandeln) continue;

        SpielerSlot& opfer = slots_[static_cast<std::size_t>(naechster)];
        wirdAufgehoben[static_cast<std::size_t>(naechster)] = true;
        helfer.spieler.plattenAnteil = 0.0f; // Aufheben hat Vorrang vor Panzerplatte
        helfer.ePlattenSperre = true;
        const float aufhebeDauer =
            std::max(KOOP_AUFHEBE_DAUER * helfer.perk.aufhebenFaktor * feldNeuAufhebeDauerFaktor(p, naechster), 0.05f);
        opfer.spieler.aufhebeFortschritt =
            std::min(opfer.spieler.aufhebeFortschritt + DT / aufhebeDauer, 1.0f);
        helfer.spieler.hebeAufAnteil = opfer.spieler.aufhebeFortschritt;
        helfer.spieler.hebeAufZiel = naechster;

        if (opfer.spieler.aufhebeFortschritt >= 1.0f) {
            const bool warFriendlyFire = opfer.durchFriendlyFireAmBoden;
            opfer.durchFriendlyFireAmBoden = false;
            opfer.spieler.amBodenLiegt = false;
            opfer.spieler.ausgeblutet = false;
            opfer.spieler.tot = false;
            opfer.spieler.gesundheit = std::max(opfer.spieler.gesundheitMax * 0.5f, 50.0f);
            opfer.spieler.ausblutRest = 0.0f;
            opfer.spieler.aufhebeFortschritt = 0.0f;
            opfer.ohneTreffer = 0.0f;
            // Koop-Aufheb-Schutz: Helfer und Aufgehobener erhalten kurzzeitigen Schadensschutz.
            const float schutzDauer = werte_->koop.aufhebSchutzDauer;
            opfer.spieler.aufhebSchutzRest = std::max(opfer.spieler.aufhebSchutzRest, schutzDauer);
            helfer.spieler.aufhebSchutzRest = std::max(helfer.spieler.aufhebSchutzRest, schutzDauer);
            ++helfer.wiederbelebungen;
            // Anti-Farming: Wer durch Friendly Fire zu Boden ging, gibt beim Aufheben keinen XP-, Medaillen- oder Feld-Bonus.
            if (!warFriendlyFire) {
                int mxp = werte_->medaillen.xpFuer(Medaille::Schutzengel);
                if (z_.wellen.hardcore && werte_->hardcore.xpBonus > 0.0f && mxp > 0) {
                    mxp = static_cast<int>(std::lround(static_cast<float>(mxp) * (1.0f + werte_->hardcore.xpBonus)));
                }
                helfer.anzeige.xpGesamt += mxp;
                ++helfer.anzeige.medaillen[static_cast<std::size_t>(Medaille::Schutzengel)];
                if (mxp > 0) helfer.anzeige.xp.push_back({XpArt::Medaille, mxp, 0.0f});
                Auszeichnung ma;
                ma.medaille = Medaille::Schutzengel;
                ma.xp = mxp;
                helfer.anzeige.auszeichnungen.push_back(ma);
                if (helfer.anzeige.auszeichnungen.size() > 24) {
                    helfer.anzeige.auszeichnungen.erase(helfer.anzeige.auszeichnungen.begin());
                }
                FortschrittsEreignis mfe;
                mfe.art = FortschrittsEreignis::Art::Medaille;
                mfe.medaille = Medaille::Schutzengel;
                mfe.xp = mxp;
                mfe.spieler = static_cast<std::int8_t>(p);
                mfe.hardcore = z_.wellen.hardcore;
                fortschritt_.push_back(mfe);
                melde(EreignisArt::Medaille, helfer.spieler.ort, 1.0f, 0.07f);
                ereignisse_.back().wert = static_cast<int>(Medaille::Schutzengel);
                ereignisse_.back().spieler = static_cast<std::int8_t>(p);
            }
            helfer.spieler.hebeAufAnteil = 0.0f;
            helfer.spieler.hebeAufZiel = -1;
            // Anti-Farming: Wer durch Friendly Fire zu Boden ging, gibt beim Aufheben keinen XP- oder Feld-Bonus.
            if (!warFriendlyFire && werte_->feld.aufhebenBonus > 0.0f && helfer.spieler.feldLadung < 1.0f) {
                const auto fArt = static_cast<FeldAusruestungArt>(
                    std::clamp(static_cast<int>(helfer.spieler.feldArt), 0, FELD_ANZAHL - 1));
                const float cd = feldCooldownSekunden(werte_->feld, fArt);
                helfer.spieler.feldLadung =
                    std::clamp(helfer.spieler.feldLadung + werte_->feld.aufhebenBonus / cd, 0.0f, 1.0f);
            }
            // Spieler-Profil (30.11.2026): Die Wiederbelebung zählt dauerhaft für den Helfer (nicht nach
            // Friendly-Fire-Down, sonst wäre sie farmbar). Ohne XP – die bringt die Sanitäter-Belohnung unten.
            if (!warFriendlyFire) {
                FortschrittsEreignis wfe;
                wfe.art = FortschrittsEreignis::Art::Wiederbelebung;
                wfe.spieler = static_cast<std::int8_t>(p);
                wfe.hardcore = z_.wellen.hardcore;
                fortschritt_.push_back(wfe);
            }
            // Sanitäter-Belohnung für den Helfer (nicht nach Friendly-Fire-Down).
            if (!warFriendlyFire && werte_->koop.sanitaeterXp > 0) {
                helfer.anzeige.xpGesamt += werte_->koop.sanitaeterXp;
                helfer.anzeige.xp.push_back({XpArt::Sanitaeter, werte_->koop.sanitaeterXp, 0.0f});
                FortschrittsEreignis sfe;
                sfe.art = FortschrittsEreignis::Art::TeamBonus;
                sfe.xp = werte_->koop.sanitaeterXp;
                sfe.spieler = static_cast<std::int8_t>(p);
                fortschritt_.push_back(sfe);
            }
            aktiverSpieler_ = naechster;
            melde(EreignisArt::SpielerAufgehoben, opfer.spieler.ort);
            ereignisse_.back().wert = p; // wer geholfen hat
            // Am-Boden-Pistole sauber beenden und ursprüngliche Waffe wiederherstellen.
            ladeSpielerKontext(naechster);
            beendeBodenPistole();
            speichereSpielerKontext(naechster);
        }
    }

    // Ausblut-Timer für alle am Boden liegenden Spieler.
    for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
        SpielerSlot& sl = slots_[static_cast<std::size_t>(p)];
        if (sl.ffWarnSperre > 0.0f) sl.ffWarnSperre = std::max(sl.ffWarnSperre - DT, 0.0f);
        if (!sl.belegt || !sl.spieler.amBodenLiegt) {
            sl.durchFriendlyFireAmBoden = false;
            continue;
        }
        if (!wirdAufgehoben[static_cast<std::size_t>(p)]) {
            sl.spieler.aufhebeFortschritt = 0.0f;
            sl.spieler.ausblutRest -= DT;
            if (sl.spieler.ausblutRest <= 0.0f) {
                sl.spieler.ausblutRest = 0.0f;
                sl.spieler.amBodenLiegt = false;
                sl.durchFriendlyFireAmBoden = false;
                sl.spieler.ausgeblutet = true;
                sl.spieler.tot = true;
                ladeSpielerKontext(p);
                beendeBodenPistole();
                speichereSpielerKontext(p);
                aktiverSpieler_ = p;
                melde(EreignisArt::SpielerAusgeblutet, sl.spieler.ort);
            }
        }
    }
}

int Spiel::waehleGegnerZielKoop(std::size_t nummer) const {
    const SoldatZustand& g = z_.soldaten[nummer];
    const SoldatIntern& intern = soldaten_[nummer];
    // Wenn das bisherige Ziel noch zielbar und nah/sichtbar ist, leicht bevorzugen (verhindert Zittern).
    int bestes = -1;
    float besteWertung = 1.0e9f;
    for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
        if (!istSpielerZielbar(p)) continue;
        const SpielerSlot& sl = slots_[static_cast<std::size_t>(p)];
        float d = laenge(sl.spieler.ort - g.figur.pos);
        if (p == intern.zielSpieler) d *= 0.85f; // Hysterese gegen Ziel-Flackern
        if (d < besteWertung) {
            besteWertung = d;
            bestes = p;
        }
    }
    return bestes;
}

void Spiel::bewegeGegnerKoop() {
    const WahrnehmungWerte& wa = werte_->wahrnehmung;
    const SoldatWerte& sw = werte_->soldat;
    raeumeGegnerAuf();
    hoereGeraeusche();
    gegnerGranatUhr_ += DT;

    bool irgendwerSieht = false;
    const std::size_t anzahl = z_.soldaten.size();
    for (std::size_t i = 0; i < anzahl; ++i) {
        SoldatZustand& g = z_.soldaten[i];
        SoldatIntern& intern = soldaten_[i];
        if (intern.frei) continue;
        g.trefferBlitz = std::max(g.trefferBlitz - DT / 0.12f, 0.0f);
        if (!g.lebt) continue;
        Figur& f = g.figur;
        f.zucken = std::max(f.zucken - DT / 0.25f, 0.0f);
        intern.alarm = std::max(intern.alarm - DT, 0.0f);
        intern.granatenSperre = std::max(intern.granatenSperre - DT, 0.0f);
        g.geblendet = std::max(g.geblendet - DT, 0.0f);
        g.wurfAnteil = std::max(g.wurfAnteil - DT / 0.55f, 0.0f);
        intern.taumelUhr = std::max(intern.taumelUhr - DT, 0.0f);
        g.taumelt = intern.taumelUhr > 0.0f;
        if (g.typ == GegnerTyp::Schildtraeger) {
            const float offenZiel = (intern.taumelUhr > 0.0f || (g.geblendet > 0.25f && intern.lampenZeit <= 0.0f)) ? 1.0f : 0.0f;
            g.schildOffen = naehere(g.schildOffen, offenZiel, (offenZiel > g.schildOffen ? 8.0f : 3.0f) * DT);
        } else if (g.typ == GegnerTyp::Phantom) {
            intern.teleportSperre = std::max(intern.teleportSperre - DT, 0.0f);
            g.teleportEffekt = std::max(g.teleportEffekt - DT / 0.45f, 0.0f);
        } else if (g.typ == GegnerTyp::Techniker) {
            g.schildFeldAktiv = g.drohneAktiv;
            if (g.drohneAktiv && g.gesundheit < intern.maxGesundheit) {
                g.gesundheit = std::min(g.gesundheit + werte_->techniker.drohneRegenSek * DT, intern.maxGesundheit);
            }
        }
        for (float& zt : intern.zuletztBedroht) zt = std::min(zt + DT, 999.0f);

        // Brandmunition: dem ursprünglichen Schützen (intern.brandSpieler / intern.brandQuelle) gutschreiben.
        if (intern.brandRest > 0.0f) {
            const float schaden = intern.brandSchaden * std::min(DT, intern.brandRest);
            intern.brandRest = std::max(intern.brandRest - DT, 0.0f);
            g.brennt = intern.brandRest;
            int schuetze = intern.brandSpieler;
            if (schuetze < 0 || schuetze >= MAX_KOOP_SPIELER || !slots_[static_cast<std::size_t>(schuetze)].belegt) {
                schuetze = intern.zielSpieler;
            }
            if (schuetze < 0 || schuetze >= MAX_KOOP_SPIELER || !slots_[static_cast<std::size_t>(schuetze)].belegt) {
                for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
                    if (slots_[static_cast<std::size_t>(p)].belegt) {
                        schuetze = p;
                        break;
                    }
                }
            }
            if (schuetze >= 0) {
                ladeSpielerKontext(schuetze);
                const QuellenWahl quelle(quelle_, intern.brandQuelle);
                schadeSoldat(i, schaden, static_cast<int>(TeilArt::Brust), f.pos + Vec3{0.0f, 1.2f, 0.0f}, Vec3{},
                             TrefferArt::Brand);
                speichereSpielerKontext(schuetze);
            }
            if (!g.lebt) continue;
        }

        // Lampe aller lebenden Spieler prüfen.
        bool angeleuchtet = false;
        const Vec3 kopf = gegnerAuge(i);
        for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
            if (!istSpielerZielbar(p)) continue;
            const SpielerSlot& sl = slots_[static_cast<std::size_t>(p)];
            if (!sl.waffe.lampe || sl.spieler.empRest > 0.0f) continue;
            const Vec3 pAuge = sl.spieler.ort + Vec3{0.0f, sl.spieler.augenhoehe, 0.0f};
            const float d = laenge(kopf - pAuge);
            const Vec3 blick = blickrichtung(sl.spieler.gier + sl.spieler.rueckstossGier,
                                             sl.spieler.neigung + sl.spieler.rueckstossNeigung);
            if (d < wa.lampeReichweite && d > 0.1f &&
                skalar(blick, (kopf - pAuge) * (1.0f / d)) > std::cos(gradZuBogen(wa.lampeWinkel)) &&
                sichtFrei(pAuge, kopf)) {
                angeleuchtet = true;
                break;
            }
        }
        if (angeleuchtet) {
            intern.lampenZeit += DT;
            if (intern.lampenZeit < wa.lampeMax) g.geblendet = std::max(g.geblendet, 2.0f * DT);
        } else {
            intern.lampenZeit = std::max(intern.lampenZeit - 0.5f * DT, 0.0f);
        }

        // Ziel-Spieler bestimmen: zuerst prüfen, ob ein Spieler sichtbar ist (nächster sichtbarer gewinnt).
        // Refactoring Phase 5: Für die Sichtprüfung reicht der schlanke Kontext (Spieler + Waffe) statt des ganzen
        // (Loadout mit allen Bauten, Waffenwerte, Leihwaffen …). Nur der letzte zielbare Spieler wird voll geladen,
        // damit der Zustand nach der Schleife genau derselbe bleibt wie vorher.
        int sichtSpieler = -1;
        float sichtEntfernung = 1.0e9f;
        int letzterZielbar = -1;
        for (int p = MAX_KOOP_SPIELER - 1; p >= 0; --p) {
            if (istSpielerZielbar(p)) {
                letzterZielbar = p;
                break;
            }
        }
        for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
            if (!istSpielerZielbar(p)) continue;
            if (p == letzterZielbar) {
                ladeSpielerKontext(p);
            } else {
                ladeSpielerSicht(p);
            }
            float d = 0.0f;
            if (gegnerSiehtSpieler(i, &d) && d < sichtEntfernung) {
                sichtEntfernung = d;
                sichtSpieler = p;
            }
        }
        const int vorherZiel = intern.zielSpieler;
        if (sichtSpieler >= 0) {
            intern.zielSpieler = sichtSpieler;
        } else if (!istSpielerZielbar(intern.zielSpieler)) {
            const int neu = waehleGegnerZielKoop(i);
            if (neu >= 0) intern.zielSpieler = neu;
        }
        if (intern.zielSpieler != vorherZiel) {
            intern.eckHaltRest = 0.0f;
            intern.seitDirektSicht = 999.0f;
            if (z_.soldaten[i].typ == GegnerTyp::Sniper) intern.zielUhr = 0.0f;
        }

        const int ziel = intern.zielSpieler;
        if (!istSpielerZielbar(ziel)) {
            f.anschlag = naehere(f.anschlag, 0.0f, 3.0f * DT);
            f.ducken = naehere(f.ducken, 0.0f, 4.0f * DT);
            continue;
        }

        ladeSpielerKontext(ziel);
        const SpielerZustand& s = z_.spieler;
        float entfernung = sichtSpieler == ziel ? sichtEntfernung : laenge(auge() - gegnerAuge(i));
        intern.sieht = sichtSpieler == ziel;
        if (intern.sieht) {
            irgendwerSieht = true;
            intern.ohneSicht = 0.0f;
            intern.seitDirektSicht = 0.0f;
            intern.letzterSichtOrt = s.ort;
            if (intern.ki == Ki::Kampf) {
                intern.letzterOrt = s.ort;
                intern.entdeckung = 1.0f;
                if (entfernung < 8.0f && (s.gesundheit < 0.7f * s.gesundheitMax || s.amBodenLiegt)) {
                    intern.zuletztBedroht[static_cast<std::size_t>(ziel)] = 0.0f;
                }
            } else {
                float dauer = mische(wa.entdeckungNah, wa.entdeckungFern,
                                     std::clamp((entfernung - 10.0f) / std::max(sw.sichtweite - 10.0f, 1.0f), 0.0f, 1.0f));
                if (s.duckAnteil > 0.5f) dauer *= wa.entdeckungGeduckt;
                if (laenge(waagerecht(s.bewegt)) < 0.5f) dauer *= wa.entdeckungStill;
                if (z_.waffe.laserAn) dauer /= wa.laserFaktor;
                if (z_.wellen.phase == WellenPhase::Kampf && z_.wellen.risikoAktiv == WellenRisiko::Aggressiv) {
                    dauer *= werte_->wellenRisiko.aggressivReaktionFaktor;
                }
                intern.entdeckung += DT / std::max(dauer, 0.01f);
                if (intern.entdeckung >= 1.0f) beginneKampf(i, true);
            }
        } else {
            intern.ohneSicht += DT;
            intern.seitDirektSicht += DT;
            if (intern.ki != Ki::Kampf) intern.entdeckung = std::max(intern.entdeckung - 0.4f * DT, 0.0f);
        }

        loeseStau(i, entfernung);
        intern.kiUhr -= DT;
        if (intern.kiUhr <= 0.0f) denkeGegner(i);
        if (intern.ki == Ki::Kampf) {
            gegnerKampf(i, entfernung);
        } else {
            f.anschlag = naehere(f.anschlag, 0.0f, 3.0f * DT);
            f.ducken = naehere(f.ducken, 0.0f, 4.0f * DT);
            if (z_.soldaten[i].typ == GegnerTyp::Sniper) sniperSchautZurStelle(i);
        }
        speichereSpielerKontext(ziel);
    }

    // Lange kein Kontakt: Gegner erfahren den Ort ihres jeweiligen Ziel-Spielers.
    ohneKontakt_ = irgendwerSieht || alleKoopSpielerBesiegt() ? 0.0f : ohneKontakt_ + DT;
    if (ohneKontakt_ > wa.kontaktNach) {
        ohneKontakt_ = 0.0f;
        for (std::size_t i = 0; i < anzahl; ++i) {
            if (!z_.soldaten[i].lebt || soldaten_[i].frei) continue;
            SoldatIntern& intern = soldaten_[i];
            const int ziel = waehleGegnerZielKoop(i);
            if (ziel < 0) continue;
            intern.zielSpieler = ziel;
            const Vec3 zielOrt = slots_[static_cast<std::size_t>(ziel)].spieler.ort;
            intern.letzterOrt = zielOrt;
            if (intern.ki != Ki::Kampf) {
                intern.ki = Ki::Nachsehen;
                intern.nachsehenRest = werte_->verhalten.nachKontaktSuchen;
            }
            laufeZumKontakt(i, zielOrt, true);
        }
    }

    // Alle stehenden Spieler sind Hindernisse für die Gegner-Wegfindung.
    const bool vexNavAktiv = navVex_.bereit();
    for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
        const SpielerSlot& sl = slots_[static_cast<std::size_t>(p)];
        const bool zielbar = istSpielerZielbar(p);
        nav_.setzeHindernisAnPlatz(p, sl.spieler.ort, sl.spieler.bewegt, zielbar);
        if (vexNavAktiv) navVex_.setzeHindernisAnPlatz(p, sl.spieler.ort, sl.spieler.bewegt, zielbar);
    }
    nav_.schritt(DT);
    if (vexNavAktiv) navVex_.schritt(DT);
    for (std::size_t i = 0; i < anzahl; ++i) {
        if (z_.soldaten[i].lebt && !soldaten_[i].frei && soldaten_[i].laeufer >= 0) bewegeGegnerFigur(i);
    }
    aktiverSpieler_ = -1;
    aktualisiereVexWelt();
}

void Spiel::schrittKoop(const std::array<Eingabe, MAX_KOOP_SPIELER>& eingaben,
                        const std::array<bool, MAX_KOOP_SPIELER>& aktiv,
                        const std::array<std::uint32_t, MAX_KOOP_SPIELER>& lagTakt,
                        const std::array<std::uint8_t, MAX_KOOP_SPIELER>& lagFrac) {
    if (!koopAktiv_) return;
    ++koopTakt_;
    ereignisse_.clear();
    fortschritt_.clear();
    geraeusche_.clear();

    for (Leuchtspur& spur : z_.spuren) spur.alter += DT;
    std::erase_if(z_.spuren, [](const Leuchtspur& spur) { return spur.alter > 0.07f; });
    for (Explosion& explosion : z_.explosionen) explosion.alter += DT;
    std::erase_if(z_.explosionen, [](const Explosion& explosion) { return explosion.alter > 0.6f; });

    // 1. Aufheben & Ausblut-Timer aktualisieren, bevor Spieler ihre Ausrüstung bedienen
    // (damit [E] beim Aufheben keine Panzerplatte startet).
    aktualisiereKoopStatus(eingaben);

    // 2. Jeder belegte Spieler rechnet seinen Schritt.
    for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
        SpielerSlot& sl = slots_[static_cast<std::size_t>(p)];
        if (!sl.belegt) continue;
        Eingabe e = aktiv[static_cast<std::size_t>(p)] ? eingaben[static_cast<std::size_t>(p)] : Eingabe{};
        if (!aktiv[static_cast<std::size_t>(p)]) {
            e.gier = sl.spieler.gier;
            e.neigung = sl.spieler.neigung;
        }
        // Wenn der Spieler gerade jemanden aufhebt, blockiere TASTE_PLATTE für die Panzerplatte.
        Eingabe eAusr = e;
        if (sl.spieler.hebeAufZiel >= 0 || sl.spieler.kannAufheben) {
            eAusr.tasten &= ~TASTE_PLATTE;
        }
        ladeSpielerKontext(p);
        if ((e.tasten & TASTE_PLATTE) == 0) {
            ePlattenSperre_ = false;
        }
        // Track C: Am-Boden-Pistole synchronisieren (beim Übergang in Downed aktivieren, sonst sauber beenden).
        if (z_.spieler.amBodenLiegt && !z_.spieler.ausgeblutet && !z_.spieler.tot) {
            aktiviereBodenPistole();
        } else if (waffeVorBoden_ >= 100) {
            beendeBodenPistole();
        }

        const bool liegtAmBoden = z_.spieler.amBodenLiegt && !z_.spieler.ausgeblutet && !z_.spieler.tot;
        if (liegtAmBoden) {
            // Am Boden: langsames Kriechen (WASD, pausiert während des Aufhebens), Umsehen, Zielen, Pistole feuern,
            // Nachladen & Ping erlaubt; Sprint, Sprung, Ducken/Rutschen, Platten, Granaten, Waffenwechsel & Killstreaks blockiert.
            Eingabe eBeweg = e;
            if (z_.spieler.aufhebeFortschritt > 0.0f) {
                eBeweg.tasten &= ~(TASTE_VOR | TASTE_ZURUECK | TASTE_LINKS | TASTE_RECHTS | TASTE_SPRINGEN | TASTE_SPRINTEN |
                                   TASTE_DUCKEN);
            } else {
                eBeweg.tasten &= ~(TASTE_SPRINGEN | TASTE_SPRINTEN | TASTE_DUCKEN);
            }
            bewegeSpieler(eBeweg);
            bedieneWellenRisiko(e, p);
            z_.spieler.kannInteragieren = false;
            z_.spieler.interaktionArt = 0;
            z_.spieler.wurfAnteil = std::max(z_.spieler.wurfAnteil - DT / 0.35f, 0.0f);
            bedienePing(e);
            aktualisiereSpielerBuffs();

            std::vector<Figur> sicherung;
            std::vector<float> schildSicherung;
            const bool hatLag = lagTakt[static_cast<std::size_t>(p)] != 0 &&
                                wendeLagAusgleichAn(lagTakt[static_cast<std::size_t>(p)], sicherung,
                                                    lagFrac[static_cast<std::size_t>(p)], &schildSicherung);
            if (istBodenHandlungsfaehig()) {
                Eingabe eWaffe = e;
                eWaffe.tasten &= (TASTE_FEUERN | TASTE_ZIELEN | TASTE_NACHLADEN | TASTE_FEUERMODUS);
                const float gesHp = z_.spieler.gesundheit;
                const float gesAusblut = z_.spieler.ausblutRest;
                const bool altUnverw = unverwundbar_;
                z_.spieler.amBodenLiegt = false;
                unverwundbar_ = true;
                bedieneWaffe(eWaffe);
                unverwundbar_ = altUnverw;
                z_.spieler.amBodenLiegt = true;
                z_.spieler.tot = false;
                z_.spieler.ausgeblutet = false;
                z_.spieler.gesundheit = gesHp;
                z_.spieler.ausblutRest = gesAusblut;
            } else {
                Eingabe eLeer{};
                eLeer.gier = e.gier;
                eLeer.neigung = e.neigung;
                bedieneWaffe(eLeer);
            }
            if (hatLag) stelleGegnerWiederHer(sicherung, &schildSicherung);

            aktualisiereAnsicht(eBeweg);
            aktualisiereAnzeige();
        } else {
            bewegeSpieler(e);
            bedieneWellenRisiko(e, p);
            aktualisiereInteraktionHinweis();
            Eingabe eEvents = e;
            if (sl.spieler.hebeAufZiel >= 0 || sl.spieler.kannAufheben) {
                eAusr.tasten &= ~TASTE_PLATTE;
                eEvents.tasten &= ~TASTE_PLATTE;
                if ((e.tasten & TASTE_PLATTE) != 0) ePlattenSperre_ = true;
            } else if (z_.spieler.interaktionArt == 3) {
                eAusr.tasten &= ~TASTE_PLATTE;
                if ((e.tasten & TASTE_PLATTE) != 0) ePlattenSperre_ = true;
            } else if (versucheInteraktionE(eAusr)) {
                eAusr.tasten &= ~TASTE_PLATTE;
                eEvents.tasten &= ~TASTE_PLATTE;
                ePlattenSperre_ = true;
            } else if (z_.spieler.interaktionArt == 4 && neuGedrueckt(e.tasten, tastenVorher_, TASTE_PLATTE)) {
                eAusr.tasten &= ~TASTE_PLATTE;
                ePlattenSperre_ = true;
            }
            if (ePlattenSperre_) {
                eAusr.tasten &= ~TASTE_PLATTE;
            }
            bedieneAusruestung(eAusr);
            bedieneFeldAusruestung(e);
            feldNeuSpielerTakt();       // Grundgerüst 29.11.2026, Gruppe „feld“
            bedieneStim(e);
            bedieneKillstreaks(eEvents);
            bedienePing(e);
            aktualisiereSpielerBuffs();
            ksJuggernautSpielerTakt();  // Grundgerüst 29.11.2026, Gruppe „juggernaut“

            // Ping-Ausgleich (Lag-Compensation) beim Schießen: historische Gegner-Positionen & Schild-Status verwenden.
            std::vector<Figur> sicherung;
            std::vector<float> schildSicherung;
            const bool hatLag = lagTakt[static_cast<std::size_t>(p)] != 0 &&
                                wendeLagAusgleichAn(lagTakt[static_cast<std::size_t>(p)], sicherung,
                                                    lagFrac[static_cast<std::size_t>(p)], &schildSicherung);
            // Grundgerüst 29.11.2026 (Gruppe „juggernaut“): Im Anzug führt die Minigun (mit demselben Ping-Ausgleich).
            if (!ksJuggernautWaffe(e)) {
                wechsleWaffe(e);
                bedieneWaffe(e);
            }
            if (hatLag) stelleGegnerWiederHer(sicherung, &schildSicherung);

            bedieneInspektion(e);
            aktualisiereAnsicht(e);
            aktualisiereAnzeige();
        }

        const float tempo = laenge(waagerecht(z_.spieler.bewegt));
        if (z_.spieler.amBoden && !z_.spieler.rutscht && !z_.spieler.klettert && !z_.spieler.tot) {
            if (z_.spieler.amBodenLiegt) {
                if (tempo > 0.05f) {
                    sl.schrittPhase += tempo * DT * (1.2f * PI / SCHRITT_ZYKLUS);
                }
            } else {
                sl.schrittPhase += tempo * DT * (2.0f * PI / SCHRITT_ZYKLUS);
            }
        }

        tastenVorher_ = e.tasten;
        gierVorher_ = z_.spieler.gier;
        neigungVorher_ = z_.spieler.neigung;
        speichereSpielerKontext(p);
    }

    // 3. Gemeinsame Welt-Objekte, Wellen und Gegner.
    aktiverSpieler_ = -1;
    bewegeGranaten();
    bewegeFeuerfelder();
    bewegeWeltObjekte();
    bewegePings();
    if (karte_.wellen) {
        bewegeFaesser();
        bewegeRauch();
        bewegeBeute();
        bewegeHelme();
        // Grundgerüst 29.11.2026: Welt-Takte der neuen Feld-Ausrüstungen & Killserien (aktiverSpieler_ = -1).
        feldNeuWeltTakt();
        ksLuftschlagWeltTakt();
        ksGeschuetzWeltTakt();
        bewegeMoerser();
        steuereWellen();
        aktualisiereMiniAuftrag();
        bewegeGegnerKoop();
        bewegeSentries();
    }

    // Track C: Übergänge nach Gegner-/Explosions-/Wellen-Logik noch im selben Takt auf die Am-Boden-Pistole anwenden.
    for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
        const SpielerSlot& sl = slots_[static_cast<std::size_t>(p)];
        if (!sl.belegt) continue;
        if (sl.spieler.amBodenLiegt && !sl.spieler.ausgeblutet && !sl.spieler.tot && sl.waffeVorBoden < 100) {
            ladeSpielerKontext(p);
            aktiviereBodenPistole();
            speichereSpielerKontext(p);
        } else if (!sl.spieler.amBodenLiegt && sl.waffeVorBoden >= 100) {
            ladeSpielerKontext(p);
            beendeBodenPistole();
            speichereSpielerKontext(p);
        }
    }

    // Hardcore-Modus (v9+): alle noch nicht markierten Fortschrittsereignisse dieses Takts
    // (Welle, Zwischenziel, Mini-Auftrag, TeamBonus) im Koop markieren und Hardcore-XP-Bonus (+200 %) gutschreiben.
    if (z_.wellen.hardcore) {
        const float hcBonus = std::max(werte_->hardcore.xpBonus, 0.0f);
        for (FortschrittsEreignis& fe : fortschritt_) {
            if (!fe.hardcore) {
                fe.hardcore = true;
                if (fe.xp > 0 && hcBonus > 0.0f) {
                    const int extra = static_cast<int>(std::lround(static_cast<float>(fe.xp) * hcBonus));
                    if (extra > 0) {
                        fe.xp += extra;
                        if (fe.spieler < 0) {
                            for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
                                SpielerSlot& sl = slots_[static_cast<std::size_t>(p)];
                                if (!sl.belegt) continue;
                                sl.anzeige.xpGesamt += extra;
                                sl.anzeige.xp.push_back({XpArt::HardcoreBonus, extra, 0.0f});
                            }
                        } else if (fe.spieler < MAX_KOOP_SPIELER &&
                                   slots_[static_cast<std::size_t>(fe.spieler)].belegt) {
                            SpielerSlot& sl = slots_[static_cast<std::size_t>(fe.spieler)];
                            sl.anzeige.xpGesamt += extra;
                            sl.anzeige.xp.push_back({XpArt::HardcoreBonus, extra, 0.0f});
                        }
                    }
                }
            }
        }
    }

    if (!ohneLeichenPhysik_) {
        physik_.schritt(DT);
        for (std::size_t i = 0; i < soldaten_.size(); ++i) {
            if (soldaten_[i].leiche == 0) continue;
            physik_.leseLeiche(soldaten_[i].leiche, z_.soldaten[i].teile);
            z_.soldaten[i].leichenAlter += DT;
        }
        pflegeKoerper();
    }
    for (SoldatZustand& soldat : z_.soldaten) soldat.reaktionAlter = std::min(soldat.reaktionAlter + DT, 100.0f);
    speichereGegnerVerlauf();

    // Ersten belegten Spieler als Standard-Ansicht lassen.
    for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
        if (slots_[static_cast<std::size_t>(p)].belegt) {
            ladeSpielerKontext(p);
            break;
        }
    }
}

const SpielerZustand& Spiel::spielerFuerPlatz(int platz) const {
    if (!koopAktiv_ || platz < 0 || platz >= MAX_KOOP_SPIELER) return z_.spieler;
    const SpielerSlot& eigen = slots_[static_cast<std::size_t>(platz)];
    return eigen.belegt ? eigen.spieler : z_.spieler;
}

Spiel::SpielerSnapshotDaten Spiel::spielerSnapshotDaten(int platz) const {
    if (koopAktiv_ && platz >= 0 && platz < MAX_KOOP_SPIELER) {
        const SpielerSlot& eigen = slots_[static_cast<std::size_t>(platz)];
        if (eigen.belegt) {
            return {&eigen.spieler,
                    &eigen.waffeZustand,
                    &eigen.ruhendeWaffe,
                    &eigen.waffenPlaetze,
                    eigen.waffenAnzahl,
                    eigen.aktiveWaffe,
                    &eigen.anzeige,
                    eigen.wiederbelebungen,
                    eigen.schuesse,
                    eigen.treffer};
        }
    }
    return {&z_.spieler,
            &z_.waffe,
            &z_.ruhendeWaffe,
            &z_.waffenPlaetze,
            z_.waffenAnzahl,
            z_.aktiveWaffe,
            &z_.anzeige,
            z_.anzeige.wiederbelebungen,
            z_.wellen.schuesse,
            z_.wellen.treffer};
}

void Spiel::baueMitspielerListe(int ohnePlatz, std::vector<MitspielerZustand>& aus) const {
    aus.clear();
    if (!koopAktiv_ || ohnePlatz < 0 || ohnePlatz >= MAX_KOOP_SPIELER) return;
    for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
        if (p == ohnePlatz) continue;
        const SpielerSlot& sl = slots_[static_cast<std::size_t>(p)];
        if (!sl.belegt) continue;
        MitspielerZustand m;
        m.platz = p;
        m.name = sl.name;
        m.ort = sl.spieler.ort;
        m.tempo = sl.spieler.bewegt;
        m.gier = sl.spieler.gier;
        m.neigung = sl.spieler.neigung;
        m.duckAnteil = sl.spieler.duckAnteil;
        m.sprintAnteil = sl.spieler.sprintAnteil;
        m.zielAnteil = sl.spieler.zielAnteil;
        m.amBoden = sl.spieler.amBoden;
        m.rutscht = sl.spieler.rutscht;
        m.klettert = sl.spieler.klettert;
        m.amBodenLiegt = sl.spieler.amBodenLiegt;
        m.ausgeblutet = sl.spieler.ausgeblutet;
        m.tot = sl.spieler.tot;
        m.ausblutRest = sl.spieler.ausblutRest;
        m.aufhebeFortschritt = sl.spieler.aufhebeFortschritt;
        m.gesundheit = sl.spieler.gesundheit;
        m.gesundheitMax = sl.spieler.gesundheitMax;
        m.panzerung = sl.spieler.panzerung;
        m.panzerungMax = sl.spieler.panzerungMax;
        m.aktiveWaffeKlasse = sl.waffeZustand.klasse;
        m.muendungsfeuer = sl.waffeZustand.muendungsfeuer;
        m.laserAn = sl.waffeZustand.laserAn;
        m.messerAusgeruestet = sl.spieler.messerAusgeruestet;
        const bool hatAktiveLeih = sl.spieler.hatLeihwaffe && sl.spieler.leihwaffeSaat != 0u &&
                                   static_cast<int>(sl.spieler.leihwaffePlatz) == sl.aktiveWaffe;
        m.hatLeihwaffe = hatAktiveLeih;
        // Grundgerüst 29.11.2026: je Gruppe 2 Bit für die 3.-Person-Darstellung
        m.feldNeuBits = feldNeuMitspielerBits(sl.spieler.feldNeu);
        m.ksLuftschlagBits = ksLuftschlagMitspielerBits(sl.spieler.ksLuftschlag);
        m.ksGeschuetzBits = ksGeschuetzMitspielerBits(sl.spieler.ksGeschuetz);
        m.ksJuggernautBits = ksJuggernautMitspielerBits(sl.spieler.ksJuggernaut);
        m.leihwaffeSaat = hatAktiveLeih ? sl.spieler.leihwaffeSaat : 0u;
        m.schussNummer = sl.waffeZustand.schussNummer;
        m.schrittPhase = sl.schrittPhase;
        m.kills = sl.anzeige.kills;
        m.kopfschuesse = sl.anzeige.kopfschuesse;
        m.wiederbelebungen = sl.wiederbelebungen;
        m.schaden = static_cast<int>(sl.anzeige.schadenSumme + 0.5f);
        m.ersatzPlatten = sl.spieler.ersatzPlatten;
        m.pingMs = sl.pingMs;
        m.aktiv = true;
        m.aufhebSchutzRest = sl.spieler.aufhebSchutzRest;
        m.vorlagen = sl.anzeige.vorlagen;
        m.retterKills = sl.anzeige.retterKills;
        m.explosionsKills = sl.anzeige.explosionsKills;
        m.spezialistenKills = sl.anzeige.spezialistenKills;
        m.erlittenerSchaden = static_cast<int>(sl.anzeige.erlittenerSchaden + 0.5f);
        aus.push_back(std::move(m));
    }
}

SpielZustand Spiel::zustandFuerSpieler(int platz) const {
    SpielZustand r = z_;
    r.mitspieler.clear();
    if (!koopAktiv_ || platz < 0 || platz >= MAX_KOOP_SPIELER) return r;
    const SpielerSlot& eigen = slots_[static_cast<std::size_t>(platz)];
    if (eigen.belegt) {
        r.spieler = eigen.spieler;
        r.waffe = eigen.waffeZustand;
        r.ruhendeWaffe = eigen.ruhendeWaffe;
        r.waffenPlaetze = eigen.waffenPlaetze;
        r.waffenAnzahl = eigen.waffenAnzahl;
        r.aktiveWaffe = eigen.aktiveWaffe;
        r.ansicht = eigen.ansicht;
        r.anzeige = eigen.anzeige;
        r.anzeige.wiederbelebungen = eigen.wiederbelebungen; // M5d: für die Koop-Auszeichnung „Lebensretter“
        r.wellen.schuesse = eigen.schuesse;
        r.wellen.treffer = eigen.treffer;
    }
    baueMitspielerListe(platz, r.mitspieler);
    return r;
}

ZuschauerZustand Spiel::zuschauerZustandFuerPlatz(int zielPlatz) const {
    ZuschauerZustand zusch;
    if (!koopAktiv_ || zielPlatz < 0 || zielPlatz >= MAX_KOOP_SPIELER) return zusch;
    const SpielerSlot& sl = slots_[static_cast<std::size_t>(zielPlatz)];
    if (!sl.belegt || sl.spieler.tot || sl.spieler.ausgeblutet) return zusch;
    zusch.aktiv = true;
    zusch.platz = zielPlatz;
    zusch.spieler = sl.spieler;
    zusch.waffe = sl.waffeZustand;
    zusch.ruhendeWaffe = sl.ruhendeWaffe;
    zusch.waffenPlaetze = sl.waffenPlaetze;
    zusch.waffenAnzahl = sl.waffenAnzahl;
    zusch.aktiveWaffe = sl.aktiveWaffe;
    zusch.ansicht = sl.ansicht;
    return zusch;
}

void Spiel::entnehmeKoopPopups(int platz, std::vector<KillMeldung>& killFeed, std::vector<XpMeldung>& xp,
                               std::vector<Auszeichnung>& auszeichnungen, std::vector<SchadenRichtung>& schaden,
                               std::vector<SchadenRichtung>& entdeckt, bool& trefferMarke, bool& trefferKill,
                               bool& trefferKopf, bool& trefferPanzer, float& schadenBlitz) {
    killFeed.clear();
    xp.clear();
    auszeichnungen.clear();
    schaden.clear();
    entdeckt.clear();
    trefferMarke = trefferKill = trefferKopf = trefferPanzer = false;
    schadenBlitz = 0.0f;
    if (!koopAktiv_ || platz < 0 || platz >= MAX_KOOP_SPIELER) return;
    SpielerSlot& sl = slots_[static_cast<std::size_t>(platz)];
    if (!sl.belegt) return;
    AnzeigeZustand& a = sl.anzeige;
    killFeed.swap(a.killFeed);
    xp.swap(a.xp);
    auszeichnungen.swap(a.auszeichnungen);
    schaden.swap(a.schaden);
    entdeckt.swap(a.entdeckt);
    if (a.trefferMarke > 0.5f) {
        trefferMarke = true;
        trefferKill = a.trefferMarkeKill;
        trefferKopf = a.trefferMarkeKopf;
        trefferPanzer = a.trefferMarkePanzer;
        a.trefferMarke = 0.0f;
    }
    if (a.schadenBlitz > 0.05f) {
        schadenBlitz = a.schadenBlitz;
        a.schadenBlitz = 0.0f;
    }
}

void Spiel::schrittClientVorhersage(const Eingabe& eingabe) {
    ereignisse_.clear();
    fortschritt_.clear();
    geraeusche_.clear();

    for (Leuchtspur& spur : z_.spuren) spur.alter += DT;
    std::erase_if(z_.spuren, [](const Leuchtspur& spur) { return spur.alter > 0.07f; });
    for (Explosion& explosion : z_.explosionen) explosion.alter += DT;
    std::erase_if(z_.explosionen, [](const Explosion& explosion) { return explosion.alter > 0.6f; });

    auto ohneGegnerSchaden = [&](auto&& fn) {
        std::array<bool, 96> warLebend{};
        const std::size_t n = std::min(z_.soldaten.size(), warLebend.size());
        for (std::size_t i = 0; i < n; ++i) {
            warLebend[i] = z_.soldaten[i].lebt;
            z_.soldaten[i].lebt = false;
        }
        fn();
        for (std::size_t i = 0; i < n; ++i) {
            z_.soldaten[i].lebt = warLebend[i];
        }
    };

    // Wenn der Spieler ausgeblutet/tot ist, bewegt er sich nicht selbst.
    if (!z_.spieler.ausgeblutet && !z_.spieler.tot) {
        // Ausrüstungs-Sperre, Stim-Timer & Buff-Multiplikatoren lokal spiegeln (verhindert Rubberbanding & Schuss-Desync).
        ausruestungSperre_ = std::max(ausruestungSperre_ - DT, 0.0f);
        if (z_.spieler.stimAnteil > 0.0f) {
            z_.spieler.stimAnteil = std::max(z_.spieler.stimAnteil - DT / std::max(werte_->stim.anwendungDauer, 0.10f), 0.0f);
        }
        if (z_.spieler.stimRest > 0.0f) {
            if (z_.spieler.amBodenLiegt) {
                z_.spieler.stimRest = 0.0f;
                z_.spieler.stimAnteil = 0.0f;
            } else {
                z_.spieler.stimRest = std::max(z_.spieler.stimRest - DT, 0.0f);
            }
        }
        aktualisiereSpielerBuffs();

        // Gesundheit kommt autoritativ vom Server — lokale Regeneration in bewegeSpieler()
        // unterdrücken, damit die Anzeige nicht zwischen Client-Regen und Server-Snapshot flackert (56/57).
        const float serverHp = z_.spieler.gesundheit;
        if (z_.spieler.amBodenLiegt) {
            Eingabe eBeweg = eingabe;
            if (z_.spieler.aufhebeFortschritt > 0.0f) {
                eBeweg.tasten &= ~(TASTE_VOR | TASTE_ZURUECK | TASTE_LINKS | TASTE_RECHTS | TASTE_SPRINGEN | TASTE_SPRINTEN |
                                   TASTE_DUCKEN);
            } else {
                eBeweg.tasten &= ~(TASTE_SPRINGEN | TASTE_SPRINTEN | TASTE_DUCKEN);
            }
            bewegeSpieler(eBeweg);
            z_.spieler.gesundheit = serverHp;
            if (istBodenHandlungsfaehig()) {
                Eingabe eWaffe = eingabe;
                eWaffe.tasten &= (TASTE_FEUERN | TASTE_ZIELEN | TASTE_NACHLADEN | TASTE_FEUERMODUS);
                ohneGegnerSchaden([&]() {
                    z_.spieler.amBodenLiegt = false;
                    bedieneWaffe(eWaffe);
                    z_.spieler.amBodenLiegt = true;
                });
            }
        } else {
            bewegeSpieler(eingabe);
            z_.spieler.gesundheit = serverHp;
            if (z_.spieler.moerserZielt) {
                int moerserPlatz = -1;
                for (int platz = 0; platz < KILLSTREAK_PLAETZE; ++platz) {
                    if (loadout_.killstreaks[static_cast<std::size_t>(platz)] == KillstreakArt::Moerserschlag &&
                        (z_.spieler.streakBereitMaske & static_cast<std::uint8_t>(1u << platz)) != 0) {
                        moerserPlatz = platz;
                        break;
                    }
                }
                const bool beschaeftigt = z_.spieler.klettert || z_.spieler.messerAnteil > 0.0f ||
                                          z_.spieler.granateInHand != 0 || z_.spieler.plattenAnteil > 0.0f ||
                                          z_.spieler.stimAnteil > 0.0f || z_.spieler.hebeAufAnteil > 0.0f;
                if (moerserPlatz < 0 || beschaeftigt) {
                    z_.spieler.moerserZielt = false;
                    z_.spieler.moerserZielGueltig = false;
                    z_.spieler.moerserDachBlockiert = false;
                } else {
                    aktualisiereMoerserZiel();
                    static constexpr std::array<Taste, KILLSTREAK_PLAETZE> STREAK_TASTEN = {
                        TASTE_STREAK_1,
                        TASTE_STREAK_2,
                        TASTE_STREAK_3,
                    };
                    const bool abbrechen =
                        neuGedrueckt(eingabe.tasten, tastenVorher_, TASTE_ZIELEN) ||
                        neuGedrueckt(eingabe.tasten, tastenVorher_, STREAK_TASTEN[static_cast<std::size_t>(moerserPlatz)]) ||
                        neuGedrueckt(eingabe.tasten, tastenVorher_, TASTE_WAFFE_1) ||
                        neuGedrueckt(eingabe.tasten, tastenVorher_, TASTE_WAFFE_2) ||
                        neuGedrueckt(eingabe.tasten, tastenVorher_, TASTE_WAFFE_3) ||
                        neuGedrueckt(eingabe.tasten, tastenVorher_, TASTE_WAFFE_WECHSEL) ||
                        neuGedrueckt(eingabe.tasten, tastenVorher_, TASTE_WAFFE_MESSER);
                    const bool bestaetigen =
                        neuGedrueckt(eingabe.tasten, tastenVorher_, TASTE_FEUERN) && z_.spieler.moerserZielGueltig;
                    if (abbrechen || bestaetigen) {
                        z_.spieler.moerserZielt = false;
                        z_.spieler.moerserZielGueltig = false;
                        z_.spieler.moerserDachBlockiert = false;
                        ausruestungSperre_ = std::max(ausruestungSperre_, bestaetigen ? 0.25f : 0.18f);
                    }
                }
            } else {
                const bool frei = !z_.spieler.klettert && z_.spieler.messerAnteil <= 0.0f &&
                                  z_.spieler.granateInHand == 0 && z_.spieler.plattenAnteil <= 0.0f &&
                                  z_.spieler.stimAnteil <= 0.0f && z_.spieler.hebeAufAnteil <= 0.0f;
                static constexpr std::array<Taste, KILLSTREAK_PLAETZE> STREAK_TASTEN = {
                    TASTE_STREAK_1,
                    TASTE_STREAK_2,
                    TASTE_STREAK_3,
                };
                if (frei) {
                    for (int platz = 0; platz < KILLSTREAK_PLAETZE; ++platz) {
                        if (loadout_.killstreaks[static_cast<std::size_t>(platz)] == KillstreakArt::Moerserschlag &&
                            (z_.spieler.streakBereitMaske & static_cast<std::uint8_t>(1u << platz)) != 0 &&
                            neuGedrueckt(eingabe.tasten, tastenVorher_, STREAK_TASTEN[static_cast<std::size_t>(platz)])) {
                            z_.spieler.moerserZielt = true;
                            z_.spieler.zielAnteil = 0.0f;
                            z_.waffe.laedtNach = false;
                            z_.waffe.nachladeAnteil = 0.0f;
                            nachladeRest_ = 0.0f;
                            wechselZiel_ = -1;
                            z_.spieler.wechselAnteil = 0.0f;
                            aktualisiereMoerserZiel();
                            break;
                        }
                    }
                }
            }
            // Server-Ausrüstungs-Blockade lokal spiegeln (verhindert heimliches Durchladen während Platte/Messer/Granate/Stim).
            if (z_.spieler.plattenAnteil > 0.0f || z_.spieler.messerAnteil > 0.0f || z_.spieler.granateInHand != 0 ||
                z_.spieler.wurfAnteil > 0.5f || z_.spieler.stimAnteil > 0.0f || z_.spieler.hebeAufAnteil > 0.0f) {
                z_.waffe.laedtNach = false;
                z_.waffe.nachladeAnteil = 0.0f;
                nachladeRest_ = 0.0f;
                if (z_.spieler.messerAnteil > 0.0f || z_.spieler.stimAnteil > 0.0f) {
                    ausruestungSperre_ = std::max(ausruestungSperre_, DT);
                }
            }
            // 0-ms-Sofort-Abbruch bei Ausrüstungs-Eingabe während des Nachladens (noch vor dem nächsten Server-Snapshot).
            if (z_.waffe.laedtNach && !z_.spieler.klettert) {
                const bool startetPlatte =
                    (eingabe.tasten & TASTE_PLATTE) != 0 && z_.spieler.ersatzPlatten > 0 &&
                    z_.spieler.panzerung < z_.spieler.panzerungMax - 0.01f && !z_.spieler.kannAufheben &&
                    !z_.spieler.kannInteragieren;
                const bool startetMesser = neuGedrueckt(eingabe.tasten, tastenVorher_, TASTE_MESSER);
                const bool startetGranate =
                    neuGedrueckt(eingabe.tasten, tastenVorher_, TASTE_GRANATE) && z_.spieler.splitterGranaten > 0;
                const bool startetTaktik =
                    neuGedrueckt(eingabe.tasten, tastenVorher_, TASTE_TAKTISCH) && z_.spieler.taktischeGranaten > 0;
                const bool startetFeld =
                    neuGedrueckt(eingabe.tasten, tastenVorher_, TASTE_FELD_AUSRUESTUNG) && z_.spieler.feldLadung >= 0.999f &&
                    static_cast<FeldAusruestungArt>(std::clamp(static_cast<int>(z_.spieler.feldArt), 0, FELD_ANZAHL - 1)) !=
                        FeldAusruestungArt::SpezialMagazin;
                if (startetPlatte || startetMesser || startetGranate || startetTaktik || startetFeld) {
                    z_.waffe.laedtNach = false;
                    z_.waffe.nachladeAnteil = 0.0f;
                    nachladeRest_ = 0.0f;
                }
            }
            // Grundgerüst 29.11.2026: Spezial-Magazin („feld“), Napalm-Zielgerät („luftschlag“),
            // Sentry-Aufstell-Modus („geschuetz“) und Minigun im Anzug („juggernaut“) lokal vorhersagen.
            feldNeuClientVorhersage(eingabe);
            ksLuftschlagClientVorhersage(eingabe);
            ksGeschuetzClientVorhersage(eingabe);
            if (!ksJuggernautClientVorhersage(eingabe)) {
                wechsleWaffe(eingabe);
                // Lokale Waffen-Animation (Zielen, Rückstoß, Nachladen, Schießen für sofortiges Gefühl).
                // Treffer auf Gegner kommen aber autoritativ vom Server!
                ohneGegnerSchaden([&]() { bedieneWaffe(eingabe); });
            }
            bedieneInspektion(eingabe);
        }
    }
    aktualisiereAnsicht(eingabe);
    aktualisiereAnzeige();
    pflegeClientLeichen();

    tastenVorher_ = eingabe.tasten;
    gierVorher_ = z_.spieler.gier;
    neigungVorher_ = z_.spieler.neigung;
}

void Spiel::synchronisiereClientWaffe(int aktiverPlatz, const WaffenZustand& aktivWaffe,
                                     const std::array<WaffenZustand, ZUSTAND_WAFFEN_PLAETZE>& plaetze,
                                     int anzahlPlaetze, std::uint8_t leihPlatz, std::uint32_t leihSaat) {
    const int n = std::clamp(anzahlPlaetze, 2, ZUSTAND_WAFFEN_PLAETZE);
    const int akt = std::clamp(aktiverPlatz, 0, n - 1);
    z_.waffenAnzahl = n;
    z_.aktiveWaffe = akt;
    z_.waffenPlaetze = plaetze;
    z_.waffe = aktivWaffe;

    auto baueWaffeMitPerks = [&](const Bau& b, WaffenKlasse kl) {
        WaffenWerte w = berechneWaffe(*werte_, b, kl);
        w.nachladezeit *= perk_.nachladeFaktor;
        w.nachladenLeer *= perk_.nachladeFaktor;
        w.sprintZuSchuss *= perk_.sprintZuSchussFaktor;
        return w;
    };

    const bool hatLeih = (leihPlatz < static_cast<std::uint8_t>(n)) && (leihSaat != 0u);
    if (hatLeih) {
        const int lp = static_cast<int>(leihPlatz);
        if (!leihwaffeAktiv_) {
            gesicherteLeihKlasse_ = waffen_[static_cast<std::size_t>(lp)].klasse;
            gesicherterLeihBau_ = loadout_.bauVon(gesicherteLeihKlasse_);
            gesicherteLeihWaffe_ = waffen_[static_cast<std::size_t>(lp)];
            gesicherterLeihZustand_ = z_.waffenPlaetze[static_cast<std::size_t>(lp)];
        } else if (hatLeihZielBau_) {
            loadout_.bauVon(leihZielKlasse_) = gesicherterLeihZielBau_;
            hatLeihZielBau_ = false;
        }
        const WaffenKlasse leihKl = static_cast<WaffenKlasse>(
            std::clamp(plaetze[static_cast<std::size_t>(lp)].klasse, 0, WAFFEN_ANZAHL - 1));
        if (leihKl != gesicherteLeihKlasse_) {
            hatLeihZielBau_ = true;
            leihZielKlasse_ = leihKl;
            gesicherterLeihZielBau_ = loadout_.bauVon(leihKl);
        }
        z_.spieler.hatLeihwaffe = true;
        z_.spieler.leihwaffePlatz = leihPlatz;
        z_.spieler.leihwaffeSaat = leihSaat;
        leihwaffeAktiv_ = true;
        leihwaffePlatz_ = lp;
    } else if (leihwaffeAktiv_) {
        // Server hat die Leih-Waffe zurückgegeben (true -> false): echten Original-Bau & Slot sofort wiederherstellen!
        const int lp = std::clamp(leihwaffePlatz_, 0, n - 1);
        if (hatLeihZielBau_) {
            loadout_.bauVon(leihZielKlasse_) = gesicherterLeihZielBau_;
            hatLeihZielBau_ = false;
        }
        loadout_.bauVon(gesicherteLeihKlasse_) = gesicherterLeihBau_;
        const WaffenKlasse slotKl = static_cast<WaffenKlasse>(
            std::clamp(plaetze[static_cast<std::size_t>(lp)].klasse, 0, WAFFEN_ANZAHL - 1));
        waffen_[static_cast<std::size_t>(lp)] = baueWaffeMitPerks(loadout_.bauVon(slotKl), slotKl);
        leihwaffeAktiv_ = false;
        leihwaffePlatz_ = 0;
        z_.spieler.hatLeihwaffe = false;
        z_.spieler.leihwaffePlatz = 255;
        z_.spieler.leihwaffeSaat = 0;
    }

    // Alle Plätze aktuell halten (inkl. Leih-Waffe), damit 1 -> 2 -> 1 lokal niemals zurückspringt.
    for (int i = 0; i < n; ++i) {
        const int klIdx = std::clamp(plaetze[static_cast<std::size_t>(i)].klasse, 0, WAFFEN_ANZAHL - 1);
        const WaffenKlasse kl = static_cast<WaffenKlasse>(klIdx);
        if (hatLeih && i == static_cast<int>(leihPlatz)) {
            const Bau leihBau = generiereLeihWaffeBau(*werte_, kl, leihSaat);
            loadout_.bauVon(kl) = leihBau;
            waffen_[static_cast<std::size_t>(i)] = baueWaffeMitPerks(leihBau, kl);
        } else if (waffen_[static_cast<std::size_t>(i)].klasse != kl) {
            waffen_[static_cast<std::size_t>(i)] = baueWaffeMitPerks(loadout_.bauVon(kl), kl);
        }
    }

    const int kl = std::clamp(aktivWaffe.klasse, 0, WAFFEN_ANZAHL - 1);
    const WaffenKlasse zielKlasse = static_cast<WaffenKlasse>(kl);
    if (hatLeih && akt == static_cast<int>(leihPlatz)) {
        const Bau leihBau = generiereLeihWaffeBau(*werte_, zielKlasse, leihSaat);
        loadout_.bauVon(zielKlasse) = leihBau;
        waffen_[static_cast<std::size_t>(akt)] = baueWaffeMitPerks(leihBau, zielKlasse);
        waffe_ = waffen_[static_cast<std::size_t>(akt)];
    } else if (waffen_[static_cast<std::size_t>(akt)].klasse == zielKlasse) {
        waffe_ = waffen_[static_cast<std::size_t>(akt)];
    } else {
        waffen_[static_cast<std::size_t>(akt)] = baueWaffeMitPerks(loadout_.bauVon(zielKlasse), zielKlasse);
        waffe_ = waffen_[static_cast<std::size_t>(akt)];
    }

    aktualisiereSpielerBuffs();
    syncWaffenZustand();
    wechselZiel_ = -1;
    wechselZeit_ = 0.0f;
    wechselGetauscht_ = false;
    z_.spieler.wechselAnteil = 0.0f;
    nachladeRest_ = 0.0f;
    schussWunsch_ = 0;
    pumpUhr_ = -1.0f;
    z_.waffe.pumpAnteil = 0.0f;
}

void Spiel::synchronisiereClientNachladen(bool serverLaedtNach, float serverNachladeAnteil, int serverMunition) {
    WaffenZustand& wz = z_.waffe;
    wz.laedtNach = serverLaedtNach;
    wz.munition = serverMunition;
    wz.nachladeAnteil = serverLaedtNach ? std::clamp(serverNachladeAnteil, 0.0f, 1.0f) : 0.0f;
    if (serverLaedtNach) {
        float dauer = waffe_.nachladezeit;
        if (wz.unterlaufAktiv) {
            dauer = (waffe_.unterlauf == UnterlaufArt::Granatwerfer ? werte_->granatwerfer.nachladezeit
                                                                    : werte_->schrot.nachladezeit) *
                    perk_.nachladeFaktor;
        } else if (waffe_.einzelnNachladen && feldNeuSpieler_.smLaedtSpezial) {
            dauer = std::max(waffe_.nachladezeit * 2.0f, 0.9f);
        } else if (!waffe_.einzelnNachladen && serverMunition == 0 && waffe_.nachladenLeer > 0.0f) {
            dauer += waffe_.nachladenLeer;
        }
        nachladeDauer_ = std::max(dauer, 0.02f);
        nachladeRest_ = std::max(nachladeDauer_ * (1.0f - wz.nachladeAnteil), DT);
        nachladeUnterlauf_ = wz.unterlaufAktiv;
        schussWunsch_ = 0;
        pumpUhr_ = -1.0f;
        wz.pumpAnteil = 0.0f;
        wz.chambernAnteil = (!wz.unterlaufAktiv && !waffe_.einzelnNachladen && serverMunition == 0 && waffe_.nachladenLeer > 0.0f)
                                ? (waffe_.nachladenLeer / nachladeDauer_)
                                : 0.0f;
    } else {
        nachladeRest_ = 0.0f;
        wz.chambernAnteil = 0.0f;
    }
    syncWaffenZustand();
}

void Spiel::erzeugeClientLeiche(GegnerTyp typ, bool helm, Vec3 pos, float richtung, float ducken, int teil, Vec3 stoss) {
    Figur f;
    f.pos = pos;
    f.richtung = richtung;
    f.ducken = ducken;
    f.fuelle = gegnerFuelle(typ);
    const int nummer = physik_.erzeugeLeiche(berechnePose(f), Vec3{}, teil, stoss);
    if (nummer <= 0) return;
    LiegenderKoerper k;
    k.nummer = nummer;
    k.alter = 0.0f;
    k.typ = typ;
    k.gepanzert = typ == GegnerTyp::Gepanzerter;
    k.helm = helm;
    physik_.leseLeiche(nummer, k.teile);
    z_.koerper.push_back(k);
}

void Spiel::pflegeClientLeichen() {
    physik_.schritt(DT);
    pflegeKoerper();
}

void Spiel::testMacheKoopFeldUndKillserienBereit(int nurPlatz) {
    if (!koopAktiv_) return;
    for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
        if (nurPlatz >= 0 && p != nurPlatz) continue;
        SpielerSlot& sl = slots_[static_cast<std::size_t>(p)];
        if (!sl.belegt) continue;
        sl.spieler.streakBereitMaske = 0x7u;
        sl.spieler.feldLadung = 1.0f;
        if (p == aktiverSpieler_) {
            z_.spieler.streakBereitMaske = 0x7u;
            z_.spieler.feldLadung = 1.0f;
        }
    }
}

void Spiel::testSetzeKoopTestGegner() {
    if (!koopAktiv_ || !karte_.wellen) return;
    entferneAlleGegner();
    setzeWellenPausiert(true);
    setzeGegnerStehen(true);
    setzeUnverwundbar(true);
    z_.wellen.welle = 1;
    z_.wellen.phase = WellenPhase::Kampf;
    z_.wellen.rest = 0.0f;
    const Vec3 basis = karte_.spielerStart;
    const float g = karte_.spielerStartGier;
    const Vec3 vorn{std::sin(g), 0.0f, std::cos(g)};
    const Vec3 rechts{-std::cos(g), 0.0f, std::sin(g)};
    const float zumSpieler = g + PI;
    int gesetzt = 0;
    if (setzeGegner(GegnerTyp::Soldat, basis + vorn * 9.0f - rechts * 2.6f, zumSpieler) >= 0) ++gesetzt;
    if (setzeGegner(GegnerTyp::Juggernaut, basis + vorn * 10.0f - rechts * 0.8f, zumSpieler) >= 0) ++gesetzt;
    if (setzeGegner(GegnerTyp::Grenadier, basis + vorn * 12.0f + rechts * 1.0f, zumSpieler) >= 0) ++gesetzt;
    if (setzeGegner(GegnerTyp::Sniper, basis + vorn * 12.0f + rechts * 2.8f, zumSpieler) >= 0) ++gesetzt;
    if (setzeGegner(GegnerTyp::Infiltrator, basis + vorn * 8.0f + rechts * 4.0f, zumSpieler) >= 0) ++gesetzt;
    z_.wellen.gesamt = gesetzt;
    z_.wellen.uebrig = gesetzt;
}

} // namespace milly
