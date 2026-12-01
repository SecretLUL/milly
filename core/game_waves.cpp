// Ablauf des Wellen-Modus (M3, PLAN.md Abschnitt 2 und „Festlegungen für M3“):
// Vorbereitung -> Welle 1 -> Pause (Auffüllen) -> Welle 2 -> ... bis der Spieler
// stirbt. Jede Welle hat mehr Gegner und mehr Spezialisten. Gegner erscheinen in
// den Schleusen vor den Toren, nie in Sichtweite und nie zu nah am Spieler.
#include "core/game.h"

#include "core/game_helpers.h"

#include <algorithm>
#include <cmath>

namespace milly {

using namespace spielhilfe;

void Spiel::bereiteWellenVor() {
    // Laufwege aus der Map; die Fässer stehen dabei im Weg.
    std::vector<Block> bloecke = karte_.bloecke;
    for (const Vec3& fass : karte_.faesser) {
        Block b;
        b.mitte = fass + Vec3{0.0f, 0.5f * FASS_HOEHE, 0.0f};
        b.groesse = {2.0f * FASS_RADIUS, FASS_HOEHE, 2.0f * FASS_RADIUS};
        bloecke.push_back(b);
    }
    if (nav_.baue(bloecke, {}, nullptr, karte_.aufgaenge, karte_.gebaeude)) nav_.entferneInseln(karte_.spielerStart);
    NavMasse vexMasse;
    vexMasse.radius = 2.0f; // ~2,0 m Abstand zu allen Wänden, Gebäuden, Containern, Zäunen, Tanks
    vexMasse.hoehe = 6.9f;  // passt durch keine Türen (2,3 m), Hallentor (5,0 m), Decken oder Rohrbrücke
    vexMasse.stufe = 0.6f;
    vexMasse.kletternAktiv = false;
    if (navVex_.baue(bloecke, vexMasse, nullptr, {}, karte_.gebaeude)) {
        navVex_.entferneInseln(karte_.spielerStart);
    }
    berechneDeckungen();
    berechneSniperPunkte();
    stelleFaesserAuf();

    ruesteAus();
    z_.spieler.feldLadung = std::clamp(werte_->feld.startLadung, 0.0f, 1.0f);

    gegnerGranatUhr_ = werte_->gegnerGranate.abstandGlobal; // die erste Gegnergranate darf sofort kommen
    z_.wellen = WellenZustand{};
    z_.wellen.phase = WellenPhase::Vorbereitung;
    z_.wellen.rest = werte_->wellen.vorbereitung;
}

// Ausrüstung zu Beginn der Runde (mit den Perks des Loadouts, M4b).
void Spiel::ruesteAus() {
    SpielerZustand& s = z_.spieler;
    const PanzerWerte& p = werte_->panzer;
    const float pzFaktor = z_.wellen.hardcore ? werte_->hardcore.spielerPanzerFaktor : 1.0f;
    s.panzerungMax = static_cast<float>(p.platten + perk_.westenPlatten) * p.punkteProPlatte * pzFaktor;
    s.panzerung = s.panzerungMax;
    s.ersatzPlatten = p.ersatzStart;
    s.splitterGranaten = werte_->handgranate.splitterAnzahl + perk_.splitterGranaten;
    s.taktischeGranaten = werte_->handgranate.taktischAnzahl + perk_.taktischeGranaten;
}

int Spiel::gleichzeitigErlaubt() const {
    const WellenWerte& w = werte_->wellen;
    const int basis = z_.wellen.welle >= w.spaetAbWelle ? w.gleichzeitigSpaet : w.gleichzeitig;
    if (!koopAktiv_) return basis;
    const int extra = std::max(anzahlKoopSpieler() - 1, 0) * 4;
    return std::min(basis + extra, 56);
}

bool Spiel::istBossWelle(int welle) const {
    const BossWelleWerte& bw = werte_->bossWelle;
    return bw.abWelle > 0 && welle >= bw.abWelle && (welle - bw.abWelle) % std::max(bw.alleWellen, 1) == 0;
}

void Spiel::starteWelle(int nummer) {
    if (!karte_.wellen) return;
    beginneWelle(std::max(nummer, 1));
}

void Spiel::stoppeWellen() {
    z_.wellen.phase = WellenPhase::Aus;
    z_.wellen.risikoAngebot = WellenRisiko::Keins;
    z_.wellen.risikoAktiv = WellenRisiko::Keins;
    z_.wellen.risikoAngenommen = false;
    z_.wellen.risikoStimmenMaske = 0;
    z_.wellen.spezialVorschau = SpezialWelle::Keine;
    z_.wellen.spezialAktiv = SpezialWelle::Keine;
    z_.wellen.auftragArt = MiniAuftragArt::Keiner;
    z_.wellen.auftragAktiv = false;
    z_.wellen.auftragErledigt = false;
    z_.wellen.auftragZielIndex = -1;
    z_.wellen.auftragRest = 0.0f;
    z_.wellen.auftragDauer = 0.0f;
    z_.wellen.auftragFortschritt = 0.0f;
    z_.wellen.uavRest = 0.0f;
    z_.wellen.bossStromausfallRest = 0.0f;
    z_.wellen.pausiert = false;
    wellenPausiert_ = false;
    auftragWarteUhr_ = 0.0f;
    auftragFuerWelleGestartet_ = false;
    warteschlange_.clear();
    z_.moerserZiele.clear();
    resetVexZustand();
    entferneAlleSentries();
    std::erase_if(z_.weltObjekte, [](const WeltObjekt& o) { return o.art == WeltObjektArt::NachschubKiste; });
}

void Spiel::testSetzeWellenPauseMitRisiko(int welle, WellenRisiko risiko, bool aktiviert, float schutzRest) {
    if (!karte_.wellen) return;
    warteschlange_.clear();
    WellenZustand& wz = z_.wellen;
    wz.welle = std::max(welle, 1);
    if (aktiviert) {
        wz.phase = WellenPhase::Kampf;
        wz.gesamt = 12;
        wz.uebrig = 9;
        wz.rest = 0.0f;
        wz.seitWellenStart = 6.0f;
        wz.risikoAngebot = WellenRisiko::Keins;
        wz.risikoAktiv = risiko;
        wz.risikoAngenommen = false;
        wz.risikoStimmenMaske = 0;
    } else {
        wz.phase = WellenPhase::Pause;
        wz.rest = std::max(werte_->wellen.pause - 3.0f, 8.0f);
        wz.seitWellenStart = 6.0f;
        wz.risikoAngebot = risiko;
        wz.risikoAktiv = WellenRisiko::Keins;
        wz.risikoAngenommen = false;
        wz.risikoStimmenMaske = 0;
        aktualisiereWellenRisikoSchwelle();
    }
    if (schutzRest > 0.0f) {
        z_.spieler.aufhebSchutzRest = schutzRest;
    }
}

void Spiel::aktualisiereWellenRisikoSchwelle() {
    WellenZustand& wz = z_.wellen;
    if (!koopAktiv_) {
        wz.risikoStimmenMaske = static_cast<std::uint16_t>(wz.risikoStimmenMaske & 0x01u);
        wz.risikoBenoetigt = 1;
        if (wz.phase == WellenPhase::Pause && wz.risikoAngebot != WellenRisiko::Keins && !wz.risikoAngenommen &&
            (wz.risikoStimmenMaske & 0x01u) != 0) {
            wz.risikoAngenommen = true;
            melde(EreignisArt::WellenRisikoAktiv, z_.spieler.ort, static_cast<float>(wz.risikoAngebot));
            ereignisse_.back().wert = static_cast<int>(wz.risikoAngebot);
        }
        return;
    }
    std::uint16_t belegtMaske = 0;
    int stimmen = 0;
    for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
        if (slots_[static_cast<std::size_t>(p)].belegt) {
            const std::uint16_t bit = static_cast<std::uint16_t>(1u << p);
            belegtMaske = static_cast<std::uint16_t>(belegtMaske | bit);
            if ((wz.risikoStimmenMaske & bit) != 0) ++stimmen;
        }
    }
    wz.risikoStimmenMaske = static_cast<std::uint16_t>(wz.risikoStimmenMaske & belegtMaske);
    // Mehrheitsbeschluss (> 50 %): 1->1, 2->2, 3->2, 4->3, ..., 10->6 (Ammar, 28.11.2026)
    const int spielerZahl = std::max(1, anzahlKoopSpieler());
    const int benoetigt = (spielerZahl / 2) + 1;
    wz.risikoBenoetigt = static_cast<std::uint8_t>(benoetigt);
    if (wz.phase == WellenPhase::Pause && wz.risikoAngebot != WellenRisiko::Keins && !wz.risikoAngenommen &&
        stimmen >= benoetigt) {
        wz.risikoAngenommen = true;
        melde(EreignisArt::WellenRisikoAktiv, z_.spieler.ort, static_cast<float>(wz.risikoAngebot));
        ereignisse_.back().wert = static_cast<int>(wz.risikoAngebot);
        ereignisse_.back().spieler = -1;
    }
}

float Spiel::wellenRisikoXpBonus() const {
    if (!karte_.wellen || z_.wellen.phase != WellenPhase::Kampf) return 0.0f;
    const WellenRisikoWerte& r = werte_->wellenRisiko;
    switch (z_.wellen.risikoAktiv) {
    case WellenRisiko::MehrSpezialisten: return std::max(r.spezialistenXpBonus, 0.0f);
    case WellenRisiko::Aggressiv: return std::max(r.aggressivXpBonus, 0.0f);
    case WellenRisiko::OhneRegeneration: return std::max(r.ohneRegenXpBonus, 0.0f);
    case WellenRisiko::Keins: break;
    }
    return 0.0f;
}

void Spiel::bedieneWellenRisiko(const Eingabe& e, int spielerPlatz) {
    if (!karte_.wellen) return;
    WellenZustand& wz = z_.wellen;
    if (wz.phase != WellenPhase::Pause || wz.risikoAngebot == WellenRisiko::Keins || wz.risikoAngenommen) return;
    if (!neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_WELLEN_RISIKO)) return;
    if (spielerPlatz < 0 || spielerPlatz >= MAX_KOOP_SPIELER) return;

    const std::uint16_t bit = static_cast<std::uint16_t>(1u << spielerPlatz);
    if ((wz.risikoStimmenMaske & bit) != 0) return;
    wz.risikoStimmenMaske = static_cast<std::uint16_t>(wz.risikoStimmenMaske | bit);
    aktualisiereWellenRisikoSchwelle();
}

void Spiel::setzeWellenPausiert(bool an) {
    if (!karte_.wellen) return;
    wellenPausiert_ = an;
    z_.wellen.pausiert = an;
}

void Spiel::entferneAlleGegner() {
    if (!karte_.wellen) return;
    for (std::size_t i = 0; i < soldaten_.size(); ++i) {
        SoldatIntern& intern = soldaten_[i];
        SoldatZustand& g = z_.soldaten[i];
        if (!g.lebt) continue;
        if (intern.laeufer >= 0) {
            navFuerSoldat(i).entferneLaeufer(intern.laeufer);
            intern.laeufer = -1;
        }
        if (intern.deckung >= 0 && static_cast<std::size_t>(intern.deckung) < deckungen_.size()) {
            deckungen_[static_cast<std::size_t>(intern.deckung)].belegt = -1;
            intern.deckung = -1;
        }
        g.lebt = false;
        g.leiche = false;
        g.gesundheit = 0.0f;
        g.geblendet = 0.0f;
        g.brennt = 0.0f;
        intern.kampf = false;
        intern.brandRest = 0.0f;
        intern.frei = true;
    }
    warteschlange_.clear();
    entferneAlleSentries();
    resetVexZustand();
    std::erase_if(z_.granaten, [](const Granate& g) { return g.vomGegner; });
    z_.wellen.uebrig = 0;
}

void Spiel::springeZuWelle(int nummer) {
    if (!karte_.wellen) return;
    entferneAlleGegner();
    stelleFaesserAuf();
    setzeWellenPausiert(false);
    beginneWelle(std::max(nummer, 1));
}

void Spiel::ueberspringeWelle() {
    if (!karte_.wellen) return;
    springeZuWelle(std::max(z_.wellen.welle + 1, 1));
}

int Spiel::spawneGegnerImSandkasten(GegnerTyp typ) {
    if (!karte_.wellen || !nav_.bereit()) return -1;
    if (typ == GegnerTyp::KommandantVex && z_.vex.aktiv && z_.vex.soldatIndex >= 0 &&
        static_cast<std::size_t>(z_.vex.soldatIndex) < z_.soldaten.size() &&
        z_.soldaten[static_cast<std::size_t>(z_.vex.soldatIndex)].lebt) {
        return -1;
    }
    const Vec3 spielerOrt = z_.spieler.ort;
    const Vec3 vorn{std::sin(z_.spieler.gier), 0.0f, std::cos(z_.spieler.gier)};
    const Vec3 rechts{-std::cos(z_.spieler.gier), 0.0f, std::sin(z_.spieler.gier)};
    const Navigation& zielNav = navFuer(typ);
    const bool meideGebaeude = typ == GegnerTyp::Sniper || typ == GegnerTyp::KommandantVex;

    auto platzFrei = [&](Vec3 p) {
        if (abstandWaagerecht(p, spielerOrt) < 4.5f) return false;
        for (const SoldatZustand& g : z_.soldaten) {
            if (!g.lebt) continue;
            if (abstandWaagerecht(p, g.figur.pos) < 1.15f && std::abs(p.y - g.figur.pos.y) < 1.8f) return false;
        }
        return true;
    };

    std::optional<Vec3> ziel;
    const float distanzenNormal[] = {12.0f, 16.0f, 9.0f, 20.0f, 7.0f};
    const float distanzenFern[] = {20.0f, 15.0f, 26.0f, 12.0f, 9.0f};
    const float* distanzen = (typ == GegnerTyp::Sniper || typ == GegnerTyp::Grenadier) ? distanzenFern : distanzenNormal;
    const float seiten[] = {0.0f, 2.2f, -2.2f, 4.5f, -4.5f};

    for (int d = 0; d < 5 && !ziel; ++d) {
        for (float s : seiten) {
            const Vec3 wunsch = spielerOrt + vorn * distanzen[d] + rechts * s;
            const auto punkt = zielNav.naechsterPunkt(wunsch, 3.0f, false, meideGebaeude);
            if (!punkt) continue;
            if (meideGebaeude && imGebaeude(*punkt)) continue;
            if (!platzFrei(*punkt)) continue;
            ziel = *punkt;
            break;
        }
    }
    if (!ziel) {
        for (int versuch = 0; versuch < 12 && !ziel; ++versuch) {
            const auto punkt = zielNav.zufallsPunkt(spielerOrt, 20.0f, zufall_);
            if (!punkt) continue;
            if (meideGebaeude && imGebaeude(*punkt)) continue;
            if (platzFrei(*punkt)) ziel = *punkt;
        }
    }
    if (!ziel) {
        if (const auto verteilt = verteileAufKarte(meideGebaeude, &zielNav)) ziel = *verteilt;
    }
    int nummer = -1;
    if (ziel) {
        nummer = belegePlatz(typ, *ziel, gierZu(*ziel, spielerOrt));
    } else if (erscheineGegner(typ)) {
        for (int i = static_cast<int>(z_.soldaten.size()) - 1; i >= 0; --i) {
            if (z_.soldaten[static_cast<std::size_t>(i)].lebt && z_.soldaten[static_cast<std::size_t>(i)].typ == typ) {
                nummer = i;
                break;
            }
        }
    }
    if (nummer >= 0 && z_.wellen.phase == WellenPhase::Kampf) {
        ++z_.wellen.uebrig;
        ++z_.wellen.gesamt;
    }
    return nummer;
}

int Spiel::spawneVexImSandkasten(int phase, bool sofortGelandet) {
    if (!karte_.wellen || !nav_.bereit()) return -1;
    if (z_.vex.aktiv && z_.vex.soldatIndex >= 0 &&
        static_cast<std::size_t>(z_.vex.soldatIndex) < z_.soldaten.size() &&
        z_.soldaten[static_cast<std::size_t>(z_.vex.soldatIndex)].lebt) {
        return -1;
    }
    bossFinaleAusstehend_ = false;
    bossAnkuendigungAktiv_ = false;
    bossAnkuendigungRest_ = 0.0f;
    const int nummer = spawneGegnerImSandkasten(GegnerTyp::KommandantVex);
    if (nummer < 0) return -1;
    initialisiereVexZustand(nummer, phase, sofortGelandet);
    if (sofortGelandet) beginneKampf(static_cast<std::size_t>(nummer), true);
    melde(EreignisArt::VexAnkuendigung, z_.soldaten[static_cast<std::size_t>(nummer)].figur.pos, 1.0f);
    if (koopAktiv_) ereignisse_.back().spieler = -1;
    return nummer;
}

void Spiel::testLeereRegulaereWelle() {
    if (!karte_.wellen) return;
    for (std::size_t i = 0; i < soldaten_.size(); ++i) {
        SoldatIntern& intern = soldaten_[i];
        SoldatZustand& g = z_.soldaten[i];
        if (!g.lebt || g.typ == GegnerTyp::KommandantVex) continue;
        if (intern.laeufer >= 0) {
            navFuerSoldat(i).entferneLaeufer(intern.laeufer);
            intern.laeufer = -1;
        }
        if (intern.deckung >= 0 && static_cast<std::size_t>(intern.deckung) < deckungen_.size()) {
            deckungen_[static_cast<std::size_t>(intern.deckung)].belegt = -1;
            intern.deckung = -1;
        }
        g.lebt = false;
        g.leiche = false;
        g.gesundheit = 0.0f;
        intern.kampf = false;
        intern.frei = true;
    }
    warteschlange_.clear();
    z_.wellen.uebrig = lebendeSoldaten();
}

int Spiel::spawneVexFuerBossWelle(int nummer, Vec3 ort) {
    Vec3 blickZiel = z_.spieler.ort;
    if (koopAktiv_) {
        for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
            if (slots_[static_cast<std::size_t>(p)].belegt) {
                blickZiel = slots_[static_cast<std::size_t>(p)].spieler.ort;
                break;
            }
        }
    }
    const int vexIdx = belegePlatz(GegnerTyp::KommandantVex, ort, gierZu(ort, blickZiel));
    if (vexIdx >= 0) {
        const BossWelleWerte& bw = werte_->bossWelle;
        const int bossIndex = std::max((nummer - bw.abWelle) / std::max(bw.alleWellen, 1), 0);
        const int spielerZahl = std::max(anzahlKoopSpieler(), 1);
        const float hpSkala = (1.0f + static_cast<float>(bossIndex) * std::max(bw.bossHpZuwachsProBoss, 0.0f)) *
                              koopSkala(bw.koopHpFaktorProSpieler, spielerZahl);
        SoldatZustand& vx = z_.soldaten[static_cast<std::size_t>(vexIdx)];
        SoldatIntern& vxi = soldaten_[static_cast<std::size_t>(vexIdx)];
        vx.gesundheit = werte_->kommandantVex.gesundheit * hpSkala;
        vx.maxGesundheit = vx.gesundheit;
        vxi.maxGesundheit = vx.gesundheit;
        vxi.garantierteBeute = true;
        initialisiereVexZustand(vexIdx, 1, false);
    }
    return vexIdx;
}

void Spiel::heileUndPlattenVoll() {
    SpielerZustand& s = z_.spieler;
    const float hpFaktor = z_.wellen.hardcore ? werte_->hardcore.spielerHpFaktor : 1.0f;
    s.gesundheitMax = std::max(werte_->spieler.gesundheitMax * hpFaktor, 1.0f);
    s.gesundheit = s.gesundheitMax;
    p_.ohneTreffer = werte_->spieler.regenerationVerzoegerung;
    if (karte_.wellen) {
        const PanzerWerte& p = werte_->panzer;
        const float pzFaktor = z_.wellen.hardcore ? werte_->hardcore.spielerPanzerFaktor : 1.0f;
        s.panzerungMax = static_cast<float>(p.platten + perk_.westenPlatten) * p.punkteProPlatte * pzFaktor;
        s.panzerung = s.panzerungMax;
        s.ersatzPlatten = p.ersatzMax;
        s.plattenAnteil = 0.0f;
    }
    z_.anzeige.blendung = 0.0f;
    z_.anzeige.pfeifen = 0.0f;
}

void Spiel::fuelleMunitionUndGranaten() {
    const int n = std::clamp(z_.waffenAnzahl, 2, ZUSTAND_WAFFEN_PLAETZE);
    const int akt = std::clamp(z_.aktiveWaffe, 0, n - 1);
    z_.waffenPlaetze[static_cast<std::size_t>(akt)] = z_.waffe;
    for (int k = 0; k < n; ++k) {
        WaffenZustand& wz = z_.waffenPlaetze[static_cast<std::size_t>(k)];
        wz.munition = wz.magazin;
        wz.reserve = wz.reserveMax;
        wz.unterlaufMunition = wz.unterlaufMagazin;
        wz.unterlaufReserve = wz.unterlaufReserveMax;
        wz.laedtNach = false;
        wz.nachladeAnteil = 0.0f;
    }
    z_.waffe = z_.waffenPlaetze[static_cast<std::size_t>(akt)];
    z_.ruhendeWaffe = z_.waffenPlaetze[static_cast<std::size_t>((akt + 1) % n)];
    p_.nachladeRest = 0.0f;
    if (karte_.wellen) {
        z_.spieler.splitterGranaten = std::max(z_.spieler.splitterGranaten, werte_->handgranate.splitterAnzahl + perk_.splitterGranaten);
        z_.spieler.taktischeGranaten = std::max(z_.spieler.taktischeGranaten, werte_->handgranate.taktischAnzahl + perk_.taktischeGranaten);
    }
}

void Spiel::ruesteNeuAus() {
    if (karte_.wellen) ruesteAus();
}

void Spiel::beendeRundeJetzt() {
    WellenZustand& wz = z_.wellen;
    if (wz.phase == WellenPhase::Aus || wz.phase == WellenPhase::Ende) return;
    if (koopAktiv_) {
        // Auf dem Server (Online-Solo): erst im nächsten Takt, damit die Meldung „Runde vorbei“ mit den übrigen
        // Ereignissen dieses Takts beim Spieler ankommt (steuereWellen). Bis zum 24.11.2026 tat der Aufruf hier
        // gar nichts: Der Server buchte die Runde, ließ sie aber weiterlaufen, und beim Spieler erschien keine
        // Auswertung.
        rundeVonHandBeenden_ = true;
        return;
    }
    wz.phase = WellenPhase::Ende;
    warteschlange_.clear();
    entferneAlleSentries();
    melde(EreignisArt::RundeVorbei, z_.spieler.ort, static_cast<float>(wz.welle));
}

void Spiel::beginneWelle(int nummer) {
    const WellenWerte& w = werte_->wellen;
    WellenZustand& wz = z_.wellen;
    wz.welle = nummer;
    // Wellenrisiko („Doppelt oder Nichts“): Wenn in der Pause angenommen, gilt es genau für diese Welle.
    if (wz.risikoAngenommen && wz.risikoAngebot != WellenRisiko::Keins) {
        wz.risikoAktiv = wz.risikoAngebot;
    } else {
        wz.risikoAktiv = WellenRisiko::Keins;
    }
    wz.risikoAngebot = WellenRisiko::Keins;
    wz.risikoAngenommen = false;
    wz.risikoStimmenMaske = 0;
    wz.risikoBenoetigt = 1;
    // Mini-Auftrag für die neue Welle sauber zurücksetzen.
    wz.auftragArt = MiniAuftragArt::Keiner;
    wz.auftragAktiv = false;
    wz.auftragErledigt = false;
    wz.auftragZielIndex = -1;
    wz.auftragOrt = {};
    wz.auftragRest = 0.0f;
    wz.auftragDauer = 0.0f;
    wz.auftragFortschritt = 0.0f;
    auftragWarteUhr_ = 0.0f;
    auftragFuerWelleGestartet_ = false;
    resetVexZustand();
    std::erase_if(z_.weltObjekte, [](const WeltObjekt& o) { return o.art == WeltObjektArt::NachschubKiste; });
    // Spezial-Welle (v9): angekündigte Vorschau aus der Pause aktivieren (bei Boss-Wellen unterdrückt).
    wendeSpezialWelleAn(nummer);
    if (istBossWelle(nummer)) {
        // Variante A: Boss-Welle startet zuerst regulär mit normalen Gegnern; Kommandant VEX erscheint nach
        // dem letzten regulären Gegner + dramatischer Boss-Ankündigung (start_verzoegerung).
        wz.spezialAktiv = SpezialWelle::Keine;
        wz.spezialVorschau = SpezialWelle::Keine;
        bossFinaleAusstehend_ = true;
    }
    const int basisGegner = w.gegnerStart + w.gegnerProWelle * (nummer - 1);
    if (koopAktiv_) {
        const float skalierung = 1.0f + 0.5f * static_cast<float>(std::max(anzahlKoopSpieler() - 1, 0));
        wz.gesamt = static_cast<int>(std::lround(static_cast<float>(basisGegner) * skalierung));
    } else {
        wz.gesamt = basisGegner;
    }
    FortschrittsEreignis fe; // „Erreiche Welle N“ (M4b)
    fe.art = FortschrittsEreignis::Art::Welle;
    fe.welle = nummer;
    fe.spieler = koopAktiv_ ? -1 : 0;
    fortschritt_.push_back(fe);
    warteschlange_.clear();
    if (wz.spezialAktiv == SpezialWelle::Ueberfall) {
        // Spezial-Welle „Überfall“: schnelle Blitz-Welle dominiert von Stürmern & Infiltratoren.
        const float anteil = std::clamp(werte_->spezialWellen.ueberfallStuermerAnteil, 0.1f, 0.95f);
        const int stuermerZahl = std::clamp(static_cast<int>(std::lround(static_cast<float>(wz.gesamt) * anteil)), 0, wz.gesamt);
        const int infiltZahl = std::max(wz.gesamt - stuermerZahl, 0);
        for (int i = 0; i < stuermerZahl; ++i) warteschlange_.push_back(GegnerTyp::Stuermer);
        for (int i = 0; i < infiltZahl; ++i) warteschlange_.push_back(GegnerTyp::Infiltrator);
    } else {
        int gepanzerte = nummer >= w.gepanzerteAbWelle ? 1 + (nummer - w.gepanzerteAbWelle) / std::max(w.gepanzerteAlle, 1) : 0;
        int stuermer = nummer >= w.stuermerAbWelle
                           ? static_cast<int>(std::lround(static_cast<float>(wz.gesamt) * w.stuermerAnteil))
                           : 0;
        gepanzerte = std::min(gepanzerte, wz.gesamt);
        stuermer = std::min(stuermer, wz.gesamt - gepanzerte);
        // Neue Gegner (24.11.2026): Jeder Typ kommt ab seiner Welle, alle paar Wellen einer mehr, bis zu seinem
        // Höchstwert. Sie ersetzen Söldner, zusammen aber höchstens die Hälfte von ihnen (die Masse bleibt Masse).
        // Fair reihum verteilen, damit bei vielen Spezialisten kein späterer Typ (Bomber, Schildträger) leer ausgeht.
        int platz = std::max((wz.gesamt - gepanzerte - stuermer) / 2, 0);
        auto wunsch = [&](int ab, int alle, int hoechstens) {
            return nummer >= ab ? std::max(std::min(1 + (nummer - ab) / std::max(alle, 1), hoechstens), 0) : 0;
        };
        const std::array<GegnerTyp, 9> spezTyp = {GegnerTyp::Juggernaut, GegnerTyp::Sniper,     GegnerTyp::Grenadier,
                                                  GegnerTyp::Infiltrator, GegnerTyp::Schildtraeger, GegnerTyp::Pyromane,
                                                  GegnerTyp::Phantom,    GegnerTyp::Techniker,  GegnerTyp::Bomber};
        const std::array<int, 9> spezWunsch = {
            wunsch(w.juggernautAbWelle, w.juggernautAlle, w.juggernautMax),
            wunsch(w.sniperAbWelle, w.sniperAlle, w.sniperMax),
            wunsch(w.grenadierAbWelle, w.grenadierAlle, w.grenadierMax),
            wunsch(w.infiltratorAbWelle, w.infiltratorAlle, w.infiltratorMax),
            wunsch(w.schildtraegerAbWelle, w.schildtraegerAlle, w.schildtraegerMax),
            wunsch(w.pyromaneAbWelle, w.pyromaneAlle, w.pyromaneMax),
            wunsch(w.phantomAbWelle, w.phantomAlle, w.phantomMax),
            wunsch(w.technikerAbWelle, w.technikerAlle, w.technikerMax),
            wunsch(w.bomberAbWelle, w.bomberAlle, w.bomberMax),
        };
        std::array<int, 9> spezZahl{};
        while (platz > 0) {
            bool vergeben = false;
            for (std::size_t k = 0; k < spezTyp.size() && platz > 0; ++k) {
                if (spezZahl[k] < spezWunsch[k]) {
                    ++spezZahl[k];
                    --platz;
                    vergeben = true;
                }
            }
            if (!vergeben) break;
        }
        // Spezial-Welle „Juggernaut-Einsatz“: garantierter Juggernaut-Boss + Eskorte (Grenadiere/Gepanzerte).
        if (wz.spezialAktiv == SpezialWelle::JuggernautEinsatz && wz.gesamt > 0) {
            const int minJugg =
                std::clamp(1 + std::max(0, (nummer - werte_->spezialWellen.abWelle) / 6), 1, std::max(1, w.juggernautMax));
            spezZahl[0] = std::max(spezZahl[0], std::min(minJugg, wz.gesamt));
            if (wz.gesamt >= 4) spezZahl[2] = std::max(spezZahl[2], 1); // Grenadier-Eskorte
            if (wz.gesamt >= 6) gepanzerte = std::max(gepanzerte, 1);   // Gepanzerter-Eskorte
            int summe = gepanzerte + stuermer;
            for (int n : spezZahl) summe += n;
            while (summe > wz.gesamt && stuermer > 0) {
                --stuermer;
                --summe;
            }
            while (summe > wz.gesamt && gepanzerte > 1) {
                --gepanzerte;
                --summe;
            }
            for (std::size_t k = spezTyp.size(); k > 1 && summe > wz.gesamt; --k) {
                while (summe > wz.gesamt && spezZahl[k - 1] > 0) {
                    --spezZahl[k - 1];
                    --summe;
                }
            }
        }
        for (int i = 0; i < gepanzerte; ++i) warteschlange_.push_back(GegnerTyp::Gepanzerter);
        for (int i = 0; i < stuermer; ++i) warteschlange_.push_back(GegnerTyp::Stuermer);
        for (std::size_t k = 0; k < spezTyp.size(); ++k) {
            for (int i = 0; i < spezZahl[k]; ++i) warteschlange_.push_back(spezTyp[k]);
        }
    }
    // Wellenrisiko „Mehr Spezialisten“: zusätzliche Spezialisten deterministisch über die Saat einmischen.
    if (wz.risikoAktiv == WellenRisiko::MehrSpezialisten && werte_->wellenRisiko.spezialistenExtra > 0) {
        static constexpr GegnerTyp SPEZ_POOL[] = {
            GegnerTyp::Gepanzerter, GegnerTyp::Infiltrator,   GegnerTyp::Grenadier,
            GegnerTyp::Sniper,      GegnerTyp::Bomber,        GegnerTyp::Schildtraeger,
        };
        const int extra = werte_->wellenRisiko.spezialistenExtra;
        wz.gesamt += extra;
        for (int i = 0; i < extra; ++i) {
            const GegnerTyp typ = SPEZ_POOL[zufall_.ganzzahl(static_cast<std::uint32_t>(std::size(SPEZ_POOL)))];
            warteschlange_.push_back(typ);
        }
    }
    while (static_cast<int>(warteschlange_.size()) < wz.gesamt) warteschlange_.push_back(GegnerTyp::Soldat);
    // Mischen (fest durch die Saat), damit die Spezialisten nicht alle zuerst kommen.
    for (std::size_t i = warteschlange_.size(); i > 1; --i) {
        std::swap(warteschlange_[i - 1], warteschlange_[zufall_.ganzzahl(static_cast<std::uint32_t>(i))]);
    }
    wz.uebrig = wz.gesamt;
    wz.phase = WellenPhase::Kampf;
    wz.seitWellenStart = 0.0f;
    wz.tor = -1; // die Tor-Ansage beginnt mit jeder Welle neu (nur Anzeige)
    wz.torMaske = 0;
    erscheinUhr_ = 0.0f;
    ohneKontakt_ = 0.0f;
    melde(EreignisArt::WelleStart, z_.spieler.ort, static_cast<float>(nummer));
    if (koopAktiv_) ereignisse_.back().spieler = -1;
}

// Wellenpause: Munition, Panzerung und Granaten auffüllen, Fässer neu aufstellen.
void Spiel::fuelleNachWelle() {
    auto fuelleEinen = [&](SpielerZustand& s, WaffenZustand& aktivW,
                           std::array<WaffenZustand, ZUSTAND_WAFFEN_PLAETZE>& plaetze, WaffenZustand& ruhend,
                           int aktivIdx, int waffenAnz, const PerkWirkung& pk, int platz) {
        if (koopAktiv_ && (s.tot || s.amBodenLiegt || s.ausgeblutet)) {
            // Koop: ausgeblutete oder am Boden liegende Spieler steigen zur nächsten Welle wieder ein.
            s.tot = false;
            s.amBodenLiegt = false;
            s.ausgeblutet = false;
            s.ausblutRest = 0.0f;
            s.aufhebeFortschritt = 0.0f;
            s.gesundheit = s.gesundheitMax;
            const Vec3 start = koopStartPunkt(platz);
            s.ort = start;
            s.tempo = {};
            s.bewegt = {};
            physik_.waehleFigur(platz);
            physik_.setzeGeduckt(false);
            physik_.versetzeFigur(start);
        }
        if (s.tot) return;
        const int n = std::clamp(waffenAnz, 2, ZUSTAND_WAFFEN_PLAETZE);
        const int akt = std::clamp(aktivIdx, 0, n - 1);
        plaetze[static_cast<std::size_t>(akt)] = aktivW;
        for (int k = 0; k < n; ++k) {
            WaffenZustand& wz = plaetze[static_cast<std::size_t>(k)];
            wz.munition = wz.magazin;
            wz.reserve = wz.reserveMax;
            wz.unterlaufMunition = wz.unterlaufMagazin;
            wz.unterlaufReserve = wz.unterlaufReserveMax;
        }
        aktivW = plaetze[static_cast<std::size_t>(akt)];
        ruhend = plaetze[static_cast<std::size_t>((akt + 1) % n)];
        s.panzerung = s.panzerungMax;
        // Ammar (23.11.2026): Zu jeder neuen Welle gibt es +2 Ersatzplatten dazu (bis zum Maximum; Titan-Bonusplatten bleiben erhalten).
        s.ersatzPlatten = std::min(s.ersatzPlatten + werte_->panzer.ersatzStart,
                                   std::max(s.ersatzPlatten, werte_->panzer.ersatzMax));
        s.splitterGranaten = std::max(s.splitterGranaten, werte_->handgranate.splitterAnzahl + pk.splitterGranaten);
        s.taktischeGranaten = std::max(s.taktischeGranaten, werte_->handgranate.taktischAnzahl + pk.taktischeGranaten);
    };
    if (!koopAktiv_) {
        fuelleEinen(z_.spieler, z_.waffe, z_.waffenPlaetze, z_.ruhendeWaffe, z_.aktiveWaffe, z_.waffenAnzahl, perk_, 0);
    } else {
        for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
            SpielerSlot& sl = slots_[static_cast<std::size_t>(p)];
            if (!sl.belegt) continue;
            fuelleEinen(sl.spieler, sl.waffeZustand, sl.waffenPlaetze, sl.ruhendeWaffe, sl.aktiveWaffe, sl.waffenAnzahl,
                        sl.perk, p);
        }
    }
    stelleFaesserAuf();
}

void Spiel::steuereWellen() {
    WellenZustand& wz = z_.wellen;
    if (wz.phase == WellenPhase::Aus) return;
    wz.seitWellenStart += DT;
    wz.seitZwischenziel += DT;
    wz.seitTor = std::min(wz.seitTor + DT, 99.0f);
    for (float& seit : wz.torSeit) seit = std::min(seit + DT, 99.0f);
    if (wz.phase == WellenPhase::Ende) return;
    if (rundeVonHandBeenden_ || (koopAktiv_ ? alleKoopSpielerBesiegt() : z_.spieler.tot)) {
        if (rundeVonHandBeenden_) warteschlange_.clear(); // es erscheint niemand mehr
        rundeVonHandBeenden_ = false;
        wz.phase = WellenPhase::Ende;
        entferneAlleSentries();
        melde(EreignisArt::RundeVorbei, z_.spieler.ort, static_cast<float>(wz.welle));
        if (koopAktiv_) ereignisse_.back().spieler = -1;
        return;
    }
    wz.zeit += DT;
    wz.pausiert = wellenPausiert_;
    if (wellenPausiert_) return;
    const WellenWerte& w = werte_->wellen;

    if (wz.phase == WellenPhase::Vorbereitung || wz.phase == WellenPhase::Pause) {
        wz.rest -= DT;
        if (wz.rest <= 0.0f) beginneWelle(wz.welle + 1);
        return;
    }

    // Kampf: Boss-Stromausfall-Timer herunterzählen und neue Gegner erscheinen lassen, solange Platz ist.
    if (wz.bossStromausfallRest > 0.0f) {
        wz.bossStromausfallRest = std::max(wz.bossStromausfallRest - DT, 0.0f);
    }
    const float spawnFaktor = (wz.spezialAktiv == SpezialWelle::Ueberfall)
                                  ? std::clamp(werte_->spezialWellen.ueberfallSpawnFaktor, 0.25f, 1.0f)
                                  : 1.0f;
    const float spawnAbstand = std::max(w.erscheinenAbstand * spawnFaktor, 0.0f);
    erscheinUhr_ = std::max(erscheinUhr_ - DT, -spawnAbstand);
    int lebend = lebendeSoldaten();
    while (!warteschlange_.empty() && lebend < gleichzeitigErlaubt() && erscheinUhr_ <= 0.0f) {
        if (!erscheineGegner(warteschlange_.back())) break;
        warteschlange_.pop_back();
        erscheinUhr_ += spawnAbstand;
        ++lebend;
        if (spawnAbstand <= 0.0f) continue;
    }

    // Variante A (Phase 2 Boss-Finale): Nach dem letzten regulären Gegner einer Boss-Welle startet zuerst
    // die 4,5-s-Boss-Ankündigung (Ruhe vor dem Sturm), erst danach stürzt Kommandant VEX vom Himmel!
    if (bossAnkuendigungAktiv_) {
        bossAnkuendigungRest_ -= DT;
        if (bossAnkuendigungRest_ <= 0.0f) {
            bossAnkuendigungAktiv_ = false;
            bossAnkuendigungRest_ = 0.0f;
            const int vexIdx = spawneVexFuerBossWelle(wz.welle, bossLandeOrt_);
            wz.uebrig = std::max(wz.uebrig, vexIdx >= 0 ? 1 : 0);
        }
        return;
    }
    if (bossFinaleAusstehend_ && warteschlange_.empty() && lebend == 0) {
        bossFinaleAusstehend_ = false;
        bossAnkuendigungAktiv_ = true;
        bossAnkuendigungRest_ = std::max(werte_->bossWelle.startVerzoegerung, 0.0f);
        Vec3 ort{0.0f, 0.0f, 0.0f};
        const Navigation& vexNav = navFuer(GegnerTyp::KommandantVex);
        if (vexNav.bereit()) {
            if (const auto mitte = vexNav.naechsterPunkt(Vec3{0.0f, 0.0f, 0.0f}, 6.0f, false, true)) ort = *mitte;
            else if (const auto nah = vexNav.zufallsPunkt(Vec3{0.0f, 0.0f, 0.0f}, 12.0f, zufall_);
                     nah && !imGebaeude(*nah)) {
                ort = *nah;
            } else if (const auto verteilt = verteileAufKarte(true, &vexNav)) {
                ort = *verteilt;
            }
        }
        bossLandeOrt_ = ort;
        wz.uebrig = 1;
        wz.gesamt += 1;
        melde(EreignisArt::VexAnkuendigung, bossLandeOrt_, 1.0f);
        ereignisse_.back().wert = wz.welle;
        if (koopAktiv_) ereignisse_.back().spieler = -1;
        if (bossAnkuendigungRest_ <= 0.0f) {
            bossAnkuendigungAktiv_ = false;
            spawneVexFuerBossWelle(wz.welle, bossLandeOrt_);
        }
        return;
    }

    // Welle geschafft: Pause, Auffüllen, Risiko-Angebot & Spezial-Wellen-Vorschau für die nächste Welle, alle 5 Wellen Bonus-XP.
    if (wz.uebrig <= 0 && warteschlange_.empty()) {
        const SpezialWelle alteSpezial = wz.spezialAktiv;
        const WellenRisiko altesRisiko = wz.risikoAktiv;
        auto pruefeWellenMedaillen = [&]() {
            if (z_.spieler.tot || z_.spieler.ausgeblutet) return;
            if (!p_.welleSchadenGenommen) vergibMedaille(Medaille::Unantastbar);
            if (altesRisiko != WellenRisiko::Keins) vergibMedaille(Medaille::RisikoSieger);
            p_.welleSchadenGenommen = false;
            p_.stromausfallKills = 0;
        };
        if (!koopAktiv_) {
            pruefeWellenMedaillen();
        } else {
            for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
                if (!slots_[static_cast<std::size_t>(p)].belegt) continue;
                const SpielerKontextWechsel kontext(*this, p);
                pruefeWellenMedaillen();
            }
        }
        wz.phase = WellenPhase::Pause;
        wz.rest = w.pause;
        wz.risikoAktiv = WellenRisiko::Keins; // Risiko endet sauber nach der Welle
        wz.risikoAngebot = WellenRisiko::Keins;
        wz.risikoAngenommen = false;
        wz.risikoStimmenMaske = 0;
        wz.spezialAktiv = SpezialWelle::Keine;
        wz.auftragAktiv = false;
        wz.auftragArt = MiniAuftragArt::Keiner;
        wz.auftragZielIndex = -1;
        wz.auftragFortschritt = 0.0f;
        wz.bossStromausfallRest = 0.0f;
        entferneAlleSentries();
        // VEX 2-Wellen-Siegerbuff erst nach Abschluss regulärer Folge-Wellen herunterzählen (nicht am Ende der Boss-Welle).
        if (!istBossWelle(wz.welle)) {
            auto tickVexBuff = [](SpielerZustand& ps) {
                if (ps.vexBuffWellen > 0) {
                    --ps.vexBuffWellen;
                    if (ps.vexBuffWellen == 0) ps.vexBuffArt = VexBuffArt::Keiner;
                }
            };
            if (!koopAktiv_) {
                tickVexBuff(z_.spieler);
            } else {
                for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
                    if (slots_[static_cast<std::size_t>(p)].belegt) {
                        tickVexBuff(slots_[static_cast<std::size_t>(p)].spieler);
                    }
                }
            }
        }
        std::erase_if(z_.weltObjekte, [](const WeltObjekt& o) { return o.art == WeltObjektArt::NachschubKiste; });
        if (alteSpezial == SpezialWelle::Stromausfall) {
            melde(EreignisArt::SpezialWelleAnkuendigung, z_.spieler.ort, -1.0f);
            ereignisse_.back().wert = static_cast<int>(SpezialWelle::Stromausfall);
            if (koopAktiv_) ereignisse_.back().spieler = -1;
        }
        const WellenRisikoWerte& wr = werte_->wellenRisiko;
        const int naechsteWelle = wz.welle + 1;
        if (wr.abWelle > 0 && naechsteWelle >= wr.abWelle &&
            (naechsteWelle - wr.abWelle) % std::max(wr.alleWellen, 1) == 0) {
            wz.risikoAngebot = static_cast<WellenRisiko>(1u + zufall_.ganzzahl(WELLEN_RISIKO_ANZAHL));
            aktualisiereWellenRisikoSchwelle();
        }
        waehleSpezialWelleVorschau(naechsteWelle);
        // Leih-Waffen („für diese Welle“) beim Übergang Kampf -> Pause zurückgeben, bevor fuelleNachWelle() auffüllt.
        if (!koopAktiv_) {
            if (p_.leihwaffeAktiv && wz.welle >= p_.leihwaffeWelle) {
                gibLeihwaffeZurueck();
            }
        } else {
            for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
                if (!slots_[static_cast<std::size_t>(p)].belegt) continue;
                const SpielerKontextWechsel kontext(*this, p);
                if (p_.leihwaffeAktiv && wz.welle >= p_.leihwaffeWelle) {
                    gibLeihwaffeZurueck();
                }
            }
        }
        fuelleNachWelle();
        melde(EreignisArt::WelleEnde, z_.spieler.ort, static_cast<float>(wz.welle));
        if (koopAktiv_) ereignisse_.back().spieler = -1;
        if (w.zwischenzielAlle > 0 && wz.welle % w.zwischenzielAlle == 0) {
            const int xp = w.bonusXp * (wz.welle / w.zwischenzielAlle);
            if (!koopAktiv_) {
                z_.anzeige.xpGesamt += xp;
                z_.anzeige.xp.push_back({XpArt::Zwischenziel, xp, 0.0f});
            } else {
                for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
                    SpielerSlot& sl = slots_[static_cast<std::size_t>(p)];
                    if (!sl.belegt) continue;
                    sl.anzeige.xpGesamt += xp;
                    sl.anzeige.xp.push_back({XpArt::Zwischenziel, xp, 0.0f});
                }
            }
            FortschrittsEreignis fe;
            fe.art = FortschrittsEreignis::Art::Zwischenziel;
            fe.xp = xp;
            fe.welle = wz.welle;
            fe.spieler = koopAktiv_ ? -1 : 0;
            fortschritt_.push_back(fe);
            wz.seitZwischenziel = 0.0f;
            wz.zwischenzielXp = xp;
            melde(EreignisArt::Zwischenziel, z_.spieler.ort, static_cast<float>(xp));
            if (koopAktiv_) ereignisse_.back().spieler = -1;
        }
    }
}

// Lässt einen Gegner an einem Tor erscheinen, das der Spieler nicht sieht und
// das weit genug weg ist. false, wenn das gerade nicht geht.
bool Spiel::erscheineGegner(GegnerTyp typ) {
    if (!nav_.bereit() || karte_.eingaenge.empty()) return false;
    const WellenWerte& w = werte_->wellen;
    const Vec3 spieler = z_.spieler.ort;
    std::vector<std::size_t> gut;
    std::size_t fernstes = 0;
    float fernsteEntfernung = -1.0f;
    for (std::size_t e = 0; e < karte_.eingaenge.size(); ++e) {
        const Vec3 tor = karte_.eingaenge[e];
        float dMin = abstandWaagerecht(tor, spieler);
        bool sichtbar = !koopAktiv_ && sichtFrei(auge(), tor + Vec3{0.0f, 1.6f, 0.0f});
        if (koopAktiv_) {
            dMin = 1.0e9f;
            for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
                if (!istSpielerZielbar(p)) continue;
                const SpielerZustand& ps = slots_[static_cast<std::size_t>(p)].spieler;
                dMin = std::min(dMin, abstandWaagerecht(tor, ps.ort));
                if (sichtFrei(ps.ort + Vec3{0.0f, ps.augenhoehe, 0.0f}, tor + Vec3{0.0f, 1.6f, 0.0f})) sichtbar = true;
            }
            if (dMin > 1.0e8f) dMin = abstandWaagerecht(tor, karte_.spielerStart);
        }
        if (dMin > fernsteEntfernung) {
            fernsteEntfernung = dMin;
            fernstes = e;
        }
        if (dMin < w.mindestabstand) continue;
        if (sichtbar) continue; // ein Spieler würde es sehen
        gut.push_back(e);
    }
    const Vec3 tor = gut.empty() ? karte_.eingaenge[fernstes]
                                 : karte_.eingaenge[gut[zufall_.ganzzahl(static_cast<std::uint32_t>(gut.size()))]];
    Vec3 ort = tor;
    if (const auto p = nav_.zufallsPunkt(tor, 2.0f, zufall_)) ort = *p;
    const bool erschienen = belegePlatz(typ, ort, gierZu(ort, spieler)) >= 0;
    // M5d, Schritt 16.2: fürs Anzeigen merken, an welchem Tor die Gegner gerade kommen (keine Regel).
    if (erschienen) {
        const int richtung = himmelsrichtung(tor);
        z_.wellen.torSeit[static_cast<std::size_t>(richtung)] = 0.0f;
        // Jedes Tor wird in einer Welle nur einmal angesagt (die Gegner kommen sonst abwechselnd von überall).
        const std::uint8_t bit = static_cast<std::uint8_t>(1u << richtung);
        if ((z_.wellen.torMaske & bit) == 0) {
            z_.wellen.torMaske = static_cast<std::uint8_t>(z_.wellen.torMaske | bit);
            z_.wellen.tor = richtung;
            z_.wellen.seitTor = 0.0f;
        }
    }
    return erschienen;
}

int Spiel::setzeGegner(GegnerTyp typ, Vec3 ort, float richtung) {
    if (!karte_.wellen || !nav_.bereit()) return -1;
    const int nummer = belegePlatz(typ, ort, richtung);
    if (nummer >= 0) {
        // Ein von Hand gesetzter Gegner steht erst einmal und sucht nicht los.
        SoldatIntern& intern = soldaten_[static_cast<std::size_t>(nummer)];
        intern.suchMitte = z_.soldaten[static_cast<std::size_t>(nummer)].figur.pos;
        intern.kiUhr = 1.0e9f;
    }
    return nummer;
}

int Spiel::belegePlatz(GegnerTyp typ, Vec3 ort, float richtung) {
    // Freien Platz suchen (getötete Gegner, deren Körper schon weg ist), sonst anhängen.
    std::size_t nummer = soldaten_.size();
    for (std::size_t i = 0; i < soldaten_.size(); ++i) {
        if (soldaten_[i].frei) {
            nummer = i;
            break;
        }
    }
    if (nummer == soldaten_.size()) {
        soldaten_.emplace_back();
        z_.soldaten.emplace_back();
    }
    SoldatIntern& intern = soldaten_[nummer];
    SoldatZustand& g = z_.soldaten[nummer];
    intern = SoldatIntern{};
    g = SoldatZustand{};
    g.typ = typ;
    g.figur.fuelle = gegnerFuelle(typ);
    g.figur.pos = ort;
    g.figur.richtung = richtung;
    g.figur.schrittWeite = 0.0f;
    float tempo = werte_->soldat.laufTempo;
    switch (typ) {
    case GegnerTyp::Soldat:
        g.gesundheit = werte_->soldat.gesundheit;
        break;
    case GegnerTyp::Stuermer:
        g.gesundheit = werte_->stuermer.gesundheit;
        tempo = werte_->stuermer.laufTempo;
        break;
    case GegnerTyp::Gepanzerter:
        g.gesundheit = werte_->gepanzerter.gesundheit;
        g.helm = true;
        intern.helmRest = werte_->gepanzerter.helm;
        tempo = werte_->gepanzerter.laufTempo;
        break;
    case GegnerTyp::Juggernaut:
        g.gesundheit = werte_->juggernaut.gesundheit;
        g.helm = true;
        intern.helmRest = werte_->juggernaut.helm;
        intern.gurt = werte_->juggernaut.gurt;
        tempo = werte_->juggernaut.laufTempo;
        break;
    case GegnerTyp::Infiltrator:
        g.gesundheit = werte_->infiltrator.gesundheit;
        // Jeder Infiltrator kommt von einer anderen Seite (fest durch die Saat).
        intern.flankenSeite = zufall_.ganzzahl(2) == 0 ? 1.0f : -1.0f;
        intern.hakenSeite = intern.flankenSeite;
        intern.hakenUhr = werte_->infiltrator.hakenTakt;
        tempo = werte_->infiltrator.laufTempo;
        break;
    case GegnerTyp::Grenadier:
        g.gesundheit = werte_->grenadier.gesundheit;
        tempo = werte_->grenadier.laufTempo;
        break;
    case GegnerTyp::Sniper:
        g.gesundheit = werte_->sniper.gesundheit;
        tempo = werte_->sniper.laufTempo;
        break;
    case GegnerTyp::Bomber:
        g.gesundheit = werte_->bomber.gesundheit;
        tempo = werte_->bomber.laufTempo;
        break;
    case GegnerTyp::Schildtraeger:
        g.gesundheit = werte_->schildtraeger.gesundheit;
        g.schildFenster = true;
        g.schildOffen = 0.0f;
        intern.fensterRest = werte_->schildtraeger.fenster;
        tempo = werte_->schildtraeger.laufTempo;
        break;
    case GegnerTyp::Pyromane:
        g.gesundheit = werte_->pyromane.gesundheit;
        g.tankIntakt = true;
        g.flammeAktiv = false;
        intern.tankRest = werte_->pyromane.tankHp;
        intern.brandGranatSperre = 2.5f;
        tempo = werte_->pyromane.laufTempo;
        break;
    case GegnerTyp::Phantom:
        g.gesundheit = werte_->phantom.gesundheit;
        intern.hakenSeite = zufall_.ganzzahl(2) == 0 ? 1.0f : -1.0f;
        intern.hakenUhr = werte_->phantom.hakenTakt;
        intern.teleportSperre = 0.0f;
        tempo = werte_->phantom.laufTempo;
        break;
    case GegnerTyp::Techniker:
        g.gesundheit = werte_->techniker.gesundheit;
        g.drohneAktiv = true;
        g.schildFeldAktiv = true;
        g.drohneHpAnteil = 1.0f;
        intern.drohneRest = werte_->techniker.drohneHp;
        intern.sentrySperre = 2.0f;
        intern.empSperre = 4.0f;
        tempo = werte_->techniker.laufTempo;
        break;
    case GegnerTyp::KommandantVex:
        g.gesundheit = werte_->kommandantVex.gesundheit;
        intern.garantierteBeute = true;
        tempo = werte_->kommandantVex.laufTempo;
        break;
    }
    intern.maxGesundheit = g.gesundheit;
    g.maxGesundheit = g.gesundheit;
    if (z_.wellen.phase == WellenPhase::Kampf && z_.wellen.risikoAktiv == WellenRisiko::Aggressiv) {
        tempo *= werte_->wellenRisiko.aggressivTempoFaktor;
    }
    // Kletterfähige Gegnertypen: agile Nahkämpfer & Infanterie (Stürmer, Soldat, Infiltrator, Bomber, Phantom).
    // Schwer gepanzerte / schildtragende / fernkämpfende Spezialisten klettern bewusst nicht.
    const bool kannKlettern = typ == GegnerTyp::Stuermer || typ == GegnerTyp::Soldat || typ == GegnerTyp::Infiltrator ||
                              typ == GegnerTyp::Bomber || typ == GegnerTyp::Phantom;
    Navigation& zielNav = navFuer(typ);
    const bool meideGeb = typ == GegnerTyp::Sniper || typ == GegnerTyp::KommandantVex;
    intern.laeufer = zielNav.neuerLaeufer(ort, tempo, meideGeb, kannKlettern); // Sniper & VEX betreten kein Gebäude
    if (intern.laeufer < 0) {
        // Kein Platz bei den Laufwegen: Gegner wieder freigeben.
        g.lebt = false;
        intern.frei = true;
        return -1;
    }
    g.figur.pos = zielNav.ort(intern.laeufer);
    intern.ki = Ki::Suchen;
    intern.suchMitte = z_.spieler.ort;
    if (const auto mitte = zielNav.zufallsPunkt(z_.spieler.ort, werte_->wahrnehmung.suchradius, zufall_);
        mitte && (!meideGeb || !imGebaeude(*mitte))) {
        intern.suchMitte = *mitte;
    } else if (const auto verteilt = verteileAufKarte(meideGeb, &zielNav)) {
        intern.suchMitte = *verteilt;
    }
    intern.kiUhr = 0.0f;
    intern.letzterOrt = intern.suchMitte;
    const bool aktiverVexLebt = z_.vex.aktiv && z_.vex.soldatIndex >= 0 &&
                                static_cast<std::size_t>(z_.vex.soldatIndex) < z_.soldaten.size() &&
                                z_.soldaten[static_cast<std::size_t>(z_.vex.soldatIndex)].lebt;
    if (typ == GegnerTyp::KommandantVex && !aktiverVexLebt) {
        initialisiereVexZustand(static_cast<int>(nummer), 1, true);
    }
    return static_cast<int>(nummer);
}

// Getötete Gegner: Nach einer Weile wird der Platz frei (der Körper liegt noch länger, M5a).
void Spiel::raeumeGegnerAuf() {
    for (std::size_t i = 0; i < soldaten_.size(); ++i) {
        SoldatIntern& intern = soldaten_[i];
        SoldatZustand& g = z_.soldaten[i];
        if (intern.frei || g.lebt) continue;
        intern.wiederkehr -= DT;
        if (intern.wiederkehr > 0.0f) continue;
        lasseKoerperLiegen(i); // der Körper bleibt noch liegen (M5a), der Platz wird frei wie bisher
        intern.frei = true;
    }
}

} // namespace milly
