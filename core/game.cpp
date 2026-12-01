#include "core/game.h"

#include "core/checksum.h"
#include "core/game_helpers.h"
#include "core/net_bytes.h"
#include "core/tick.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace milly {

using namespace spielhilfe;

namespace {

constexpr float SPRUNG_PUFFER = 0.12f; // so lange gilt ein Sprung-Tastendruck noch
constexpr float KANTEN_GNADE = 0.10f;  // so lange nach einer Kante darf man noch springen

} // namespace

Spiel::Spiel(Karte karte, std::shared_ptr<const Werte> werte, std::uint64_t saat, Bau bau)
    : Spiel(std::move(karte), std::move(werte), saat, loadoutMit(bau)) {}

Spiel::Spiel(Karte karte, std::shared_ptr<const Werte> werte, std::uint64_t saat, const Loadout& loadout)
    : karte_(std::move(karte)), werte_(std::move(werte)), loadout_(loadout), zufall_(saat) {
    bereinige(loadout_, *werte_);
    berechneWaffen();
    physik_.baueKarte(karte_.bloecke);
    z_.spieler.toedlichArt = static_cast<std::uint8_t>(loadout_.toedlich);
    z_.spieler.feldArt = static_cast<std::uint8_t>(loadout_.feld);
    z_.spieler.taktischArt = loadout_.taktik == TaktikArt::Stim
                                 ? GRANATE_STIM
                                 : ((loadout_.taktik == TaktikArt::Rauch || loadout_.rauch) ? GRANATE_RAUCH : GRANATE_BLEND);

    const SpielerWerte& s = werte_->spieler;
    physik_.erzeugeFigur({s.radius, s.hoeheStehend, s.hoeheGeduckt}, karte_.spielerStart);
    z_.spieler.ort = karte_.spielerStart;
    z_.spieler.gier = karte_.spielerStartGier;
    z_.spieler.augenhoehe = s.augenhoeheStehend;
    z_.spieler.gesundheit = z_.spieler.gesundheitMax = s.gesundheitMax;
    fuelleWaffe();
    p_.gierVorher = z_.spieler.gier;

    // Im Schießstand stehen Puppen, sonst laufen Soldaten ihre Wege ab.
    const int anzahl = !karte_.puppen.empty() ? static_cast<int>(karte_.puppen.size())
                                              : (karte_.patrouillen.empty() ? 0 : werte_->soldat.anzahl);
    soldaten_.resize(static_cast<std::size_t>(anzahl));
    z_.soldaten.resize(static_cast<std::size_t>(anzahl));
    for (std::size_t i = 0; i < soldaten_.size(); ++i) stelleSoldatAuf(i, true);
    // Wellen-Modus (M3): Laufwege, Deckungen, Fässer, Ausrüstung, Vorbereitungszeit.
    if (karte_.wellen) bereiteWellenVor();
}

// Kann der Spieler schießen und zielen? Nicht, solange er klettert, ein Messer
// führt, eine Granate in der Hand hat oder eine Platte einsetzt.
bool Spiel::handlungsfaehig() const {
    const SpielerZustand& s = z_.spieler;
    return !s.tot && !s.amBodenLiegt && !s.ausgeblutet && !s.klettert && p_.messerZeit < 0.0f && s.granateInHand == 0 &&
           s.plattenAnteil <= 0.0f && s.hebeAufAnteil <= 0.0f && p_.ausruestungSperre <= 0.0f && p_.wechselZiel < 0 &&
           !s.moerserZielt && s.betaebtRest <= 0.0f;
}

void Spiel::melde(EreignisArt art, Vec3 ort, float staerke, float verzoegerung) {
    Ereignis ev{art, ort, staerke, verzoegerung, static_cast<std::uint8_t>(waffe_.klasse)};
    ev.spieler = static_cast<std::int8_t>(aktiverSpieler_);
    ereignisse_.push_back(ev);
}

void Spiel::meldeEinschlag(EreignisArt art, Vec3 ort, Vec3 normale, Vec3 richtung, float staerke, float verzoegerung) {
    melde(art, ort, staerke, verzoegerung);
    ereignisse_.back().normale = normale;
    ereignisse_.back().richtung = richtung;
}

const Bau& Spiel::bau() const {
    return loadout_.bauVon(waffe_.klasse);
}

// Rechnet alle Waffen des Loadouts aus (Grundwaffe plus Teile) und merkt sich, ob der 3. Platz aktiv ist.
void Spiel::berechneWaffen() {
    perk_ = perkWirkung(*werte_, loadout_);
    z_.waffenAnzahl = perk_.dritterWaffenplatz ? 3 : 2;
    z_.aktiveWaffe = std::clamp(z_.aktiveWaffe, 0, z_.waffenAnzahl - 1);
    for (int platz = 0; platz < MAX_WAFFEN_PLAETZE; ++platz) {
        const WaffenKlasse klasse = loadout_.waffeImPlatz(platz);
        WaffenWerte& w = waffen_[static_cast<std::size_t>(platz)];
        w = berechneWaffe(*werte_, loadout_.bauVon(klasse), klasse);
        // Perks (M4b): „Schnelle Hände“ und „Sprintreflex“ wirken auf jede Waffe.
        w.nachladezeit *= perk_.nachladeFaktor;
        w.nachladenLeer *= perk_.nachladeFaktor;
        w.sprintZuSchuss *= perk_.sprintZuSchussFaktor;
    }
    waffe_ = waffen_[static_cast<std::size_t>(z_.aktiveWaffe)];
}

void Spiel::syncWaffenZustand() {
    const int n = std::clamp(z_.waffenAnzahl, 2, ZUSTAND_WAFFEN_PLAETZE);
    const int akt = std::clamp(z_.aktiveWaffe, 0, n - 1);
    z_.waffenPlaetze[static_cast<std::size_t>(akt)] = z_.waffe;
    z_.ruhendeWaffe = z_.waffenPlaetze[static_cast<std::size_t>((akt + 1) % n)];
}

Vec3 Spiel::auge() const {
    return z_.spieler.ort + Vec3{0.0f, z_.spieler.augenhoehe, 0.0f};
}

int Spiel::lebendeSoldaten() const {
    int anzahl = 0;
    for (const SoldatZustand& s : z_.soldaten) anzahl += s.lebt ? 1 : 0;
    return anzahl;
}

void Spiel::setzeWerte(std::shared_ptr<const Werte> werte) {
    const SpielerWerte alt = werte_->spieler;
    werte_ = std::move(werte);
    const SpielerWerte& neu = werte_->spieler;
    // Hat sich der Körper geändert, bekommt die Spielfigur eine neue Form.
    if (alt.radius != neu.radius || alt.hoeheStehend != neu.hoeheStehend || alt.hoeheGeduckt != neu.hoeheGeduckt) {
        physik_.erzeugeFigur({neu.radius, neu.hoeheStehend, neu.hoeheGeduckt}, z_.spieler.ort);
    }
    // Die Waffen mit den neuen Werten neu ausrechnen; die Bauten bleiben.
    bereinige(loadout_, *werte_);
    berechneWaffen();
    for (int platz = 0; platz < MAX_WAFFEN_PLAETZE; ++platz) {
        WaffenZustand& wz = z_.waffenPlaetze[static_cast<std::size_t>(platz)];
        const WaffenWerte& ww = waffen_[static_cast<std::size_t>(platz)];
        const WaffenZustand neuVoll = volleWaffe(platz);
        wz.magazin = ww.magazin;
        wz.munition = std::min(wz.munition, ww.magazin);
        if (neuVoll.reserveMax >= 0) {
            const int delta = neuVoll.reserveMax - wz.reserveMax;
            wz.reserveMax = neuVoll.reserveMax;
            if (wz.reserve >= 0) wz.reserve = std::clamp(wz.reserve + (delta > 0 ? delta : 0), 0, wz.reserveMax);
        }
    }
    const int aktPlatz = std::clamp(z_.aktiveWaffe, 0, MAX_WAFFEN_PLAETZE - 1);
    const WaffenZustand& aktVoll = z_.waffenPlaetze[static_cast<std::size_t>(aktPlatz)];
    z_.waffe.magazin = waffe_.magazin;
    z_.waffe.munition = std::min(z_.waffe.munition, waffe_.magazin);
    if (aktVoll.reserveMax >= 0) {
        const int delta = aktVoll.reserveMax - z_.waffe.reserveMax;
        z_.waffe.reserveMax = aktVoll.reserveMax;
        if (z_.waffe.reserve >= 0) {
            z_.waffe.reserve = std::clamp(z_.waffe.reserve + (delta > 0 ? delta : 0), 0, z_.waffe.reserveMax);
        }
    }
    z_.waffe.unterlaufMagazin = unterlaufMagazin();
    z_.waffe.unterlaufMunition = std::min(z_.waffe.unterlaufMunition, z_.waffe.unterlaufMagazin);
    syncWaffenZustand();
}

void Spiel::versetzeSpieler(Vec3 ort, float gier) {
    physik_.versetzeFigur(ort);
    z_.spieler.ort = ort;
    z_.spieler.gier = gier;
    z_.spieler.tempo = {};
    z_.spieler.bewegt = {};
    z_.spieler.klettert = false;
    z_.spieler.rutscht = false;
    p_.gierVorher = gier;
}

void Spiel::setzeHardcore(bool an) {
    z_.wellen.hardcore = an;
    const float hpFaktor = an ? werte_->hardcore.spielerHpFaktor : 1.0f;
    const float pzFaktor = an ? werte_->hardcore.spielerPanzerFaktor : 1.0f;
    auto passeSpielerAn = [&](SpielerZustand& s, const PerkWirkung& pk) {
        s.gesundheitMax = std::max(werte_->spieler.gesundheitMax * hpFaktor, 1.0f);
        s.gesundheit = std::min(s.gesundheit, s.gesundheitMax);
        if (z_.wellen.phase == WellenPhase::Vorbereitung || z_.wellen.phase == WellenPhase::Aus) {
            s.gesundheit = s.gesundheitMax;
        }
        if (karte_.wellen) {
            const PanzerWerte& p = werte_->panzer;
            s.panzerungMax = static_cast<float>(p.platten + pk.westenPlatten) * p.punkteProPlatte * pzFaktor;
            s.panzerung = std::min(s.panzerung, s.panzerungMax);
            if (z_.wellen.phase == WellenPhase::Vorbereitung) s.panzerung = s.panzerungMax;
        }
    };
    if (koopAktiv_) {
        for (SpielerSlot& sl : slots_) {
            if (sl.belegt) passeSpielerAn(sl.spieler, sl.perk);
        }
    }
    passeSpielerAn(z_.spieler, perk_);
}

void Spiel::schritt(const Eingabe& eingabe) {
    ereignisse_.clear();
    fortschritt_.clear();
    geraeusche_.clear();

    // Leuchtspuren sind nur wenige Takte sichtbar.
    for (Leuchtspur& spur : z_.spuren) spur.alter += DT;
    std::erase_if(z_.spuren, [](const Leuchtspur& spur) { return spur.alter > 0.07f; });

    for (Explosion& explosion : z_.explosionen) explosion.alter += DT;
    std::erase_if(z_.explosionen, [](const Explosion& explosion) { return explosion.alter > 0.6f; });

    bewegeSpieler(eingabe);
    bedieneWellenRisiko(eingabe, 0);
    aktualisiereInteraktionHinweis();
    if ((eingabe.tasten & TASTE_PLATTE) == 0) p_.ePlattenSperre = false;
    Eingabe eAusr = eingabe;
    Eingabe eEvents = eingabe;
    if (z_.spieler.interaktionArt == 3) {
        eAusr.tasten &= ~TASTE_PLATTE;
        if ((eingabe.tasten & TASTE_PLATTE) != 0) p_.ePlattenSperre = true;
    } else if (versucheInteraktionE(eingabe)) {
        eAusr.tasten &= ~TASTE_PLATTE;
        eEvents.tasten &= ~TASTE_PLATTE;
        p_.ePlattenSperre = true;
    } else if (z_.spieler.interaktionArt == 4 && neuGedrueckt(eingabe.tasten, p_.tastenVorher, TASTE_PLATTE)) {
        eAusr.tasten &= ~TASTE_PLATTE;
        p_.ePlattenSperre = true;
    }
    if (p_.ePlattenSperre) eAusr.tasten &= ~TASTE_PLATTE;
    bedieneAusruestung(eAusr);
    bedieneFeldAusruestung(eingabe);
    feldNeuSpielerTakt();       // Grundgerüst 29.11.2026, Gruppe „feld“
    bedieneStim(eingabe);
    bedieneKillstreaks(eEvents);
    bedienePing(eingabe);
    aktualisiereSpielerBuffs();
    ksJuggernautSpielerTakt();  // Grundgerüst 29.11.2026, Gruppe „juggernaut“
    if (!ksJuggernautWaffe(eingabe)) {
        wechsleWaffe(eingabe);
        bedieneWaffe(eingabe);
    }
    bedieneInspektion(eingabe);
    p_.tastenVorher = eingabe.tasten;
    bewegeGranaten();
    bewegeFeuerfelder();
    bewegeWeltObjekte();
    bewegePings();
    if (karte_.wellen) {
        bewegeFaesser();
        bewegeRauch();
        bewegeBeute();
        bewegeHelme();
        // Grundgerüst 29.11.2026: Welt-Takte der neuen Feld-Ausrüstungen & Killserien (vor bewegeMoerser, damit
        // deren Kills im selben Takt noch für Beute zählen).
        feldNeuWeltTakt();
        ksLuftschlagWeltTakt();
        ksGeschuetzWeltTakt();
        bewegeMoerser();
        steuereWellen();
        aktualisiereMiniAuftrag();
        bewegeGegner();
        bewegeSentries();
    } else {
        bewegeSoldaten();
    }

    physik_.schritt(DT);
    for (std::size_t i = 0; i < soldaten_.size(); ++i) {
        if (soldaten_[i].leiche == 0) continue;
        physik_.leseLeiche(soldaten_[i].leiche, z_.soldaten[i].teile);
        z_.soldaten[i].leichenAlter += DT;
    }
    pflegeKoerper();
    for (SoldatZustand& soldat : z_.soldaten) soldat.reaktionAlter = std::min(soldat.reaktionAlter + DT, 100.0f);

    aktualisiereAnsicht(eingabe);
    aktualisiereAnzeige();

    // Hardcore-Modus (v9+): alle noch nicht markierten Fortschrittsereignisse dieses Takts
    // (z. B. Welle, Zwischenziel, Mini-Auftrag) markieren und Hardcore-XP-Bonus (+200 %) anwenden.
    if (z_.wellen.hardcore) {
        const float hcBonus = std::max(werte_->hardcore.xpBonus, 0.0f);
        for (FortschrittsEreignis& fe : fortschritt_) {
            if (!fe.hardcore) {
                fe.hardcore = true;
                if (fe.xp > 0 && hcBonus > 0.0f) {
                    const int extra = static_cast<int>(std::lround(static_cast<float>(fe.xp) * hcBonus));
                    if (extra > 0) {
                        fe.xp += extra;
                        z_.anzeige.xpGesamt += extra;
                        z_.anzeige.xp.push_back({XpArt::HardcoreBonus, extra, 0.0f});
                    }
                }
            }
        }
    }

    p_.gierVorher = z_.spieler.gier;
    p_.neigungVorher = z_.spieler.neigung;
}

// ---------------------------------------------------------------------------
// Spieler: laufen, sprinten, springen, ducken, rutschen, klettern
// ---------------------------------------------------------------------------

void Spiel::bewegeSpieler(const Eingabe& e) {
    const SpielerWerte& w = werte_->spieler;
    SpielerZustand& s = z_.spieler;
    s.gier = e.gier;
    s.neigung = std::clamp(e.neigung, -MAX_NEIGUNG, MAX_NEIGUNG);
    const float hpFaktor = z_.wellen.hardcore ? werte_->hardcore.spielerHpFaktor : 1.0f;
    s.gesundheitMax = std::max(w.gesundheitMax * hpFaktor, 1.0f);
    s.gesundheit = std::min(s.gesundheit, s.gesundheitMax);
    if (karte_.wellen) {
        const PanzerWerte& p = werte_->panzer;
        const float pzFaktor = z_.wellen.hardcore ? werte_->hardcore.spielerPanzerFaktor : 1.0f;
        s.panzerungMax = static_cast<float>(p.platten + perk_.westenPlatten) * p.punkteProPlatte * pzFaktor;
        s.panzerung = std::min(s.panzerung, s.panzerungMax);
    }

    if (s.tot || s.ausgeblutet) {
        p_.sprintet = false;
        s.moerserZielt = false;
        s.moerserZielGueltig = false;
        s.moerserDachBlockiert = false;
        // Im Wellen-Modus ist die Runde vorbei (kein Neustart; die Auswertung kommt).
        if (karte_.wellen) {
            s.neustartRest = std::max(s.neustartRest - DT, 0.0f); // nur für das Zusammensacken der Kamera
            return;
        }
        s.neustartRest -= DT;
        if (s.neustartRest <= 0.0f) starteNeu();
        return;
    }

    // Koop: liegt am Boden — langsames Kriechen, kein Sprint/Sprung/Klettern/Regeneration.
    if (s.amBodenLiegt) {
        p_.sprintet = false;
        s.rutscht = false;
        s.klettert = false;
        s.moerserZielt = false;
        s.moerserZielGueltig = false;
        s.moerserDachBlockiert = false;
        physik_.setzeGeduckt(true);
        float vor = 0.0f, seitlich = 0.0f;
        if (e.tasten & TASTE_VOR) vor += 1.0f;
        if (e.tasten & TASTE_ZURUECK) vor -= 1.0f;
        if (e.tasten & TASTE_RECHTS) seitlich += 1.0f;
        if (e.tasten & TASTE_LINKS) seitlich -= 1.0f;
        const float sg = std::sin(s.gier), cg = std::cos(s.gier);
        const Vec3 wunsch = normiert({sg * vor - cg * seitlich, 0.0f, cg * vor + sg * seitlich});
        Vec3 flach = wunsch * 1.35f;
        // Wichtig: vy = 0 am Boden (wie beim normalen Laufen), sonst blockiert negatives vy Jolts WalkStairs!
        float vy = s.amBoden ? 0.0f : s.tempo.y - w.schwerkraft * DT;
        const FigurBewegung bew = physik_.bewegeFigur({flach.x, vy, flach.z}, DT, w.schwerkraft);
        s.ort = bew.ort;
        s.bewegt = bew.tempo;
        s.amBoden = bew.amBoden;
        s.tempo = {flach.x, bew.amBoden ? 0.0f : bew.tempo.y, flach.z};
        s.duckAnteil = naehere(s.duckAnteil, 1.0f, DT / w.duckDauer);
        s.augenhoehe = mische(w.augenhoeheStehend, 0.65f, sanft(s.duckAnteil));
        return;
    }

    // Aufheb-Schutz (Koop) sowie Boss-Effekte (Phantom-Betäubung, Techniker-EMP) laufen herunter.
    s.aufhebSchutzRest = std::max(s.aufhebSchutzRest - DT, 0.0f);
    s.betaebtRest = std::max(s.betaebtRest - DT, 0.0f);
    s.empRest = std::max(s.empRest - DT, 0.0f);
    p_.empSchockRest = std::max(p_.empSchockRest - DT, 0.0f);

    // Gesundheit regeneriert sich, wenn man eine Weile nicht getroffen wurde
    // (außer bei aktivem Wellenrisiko „Ohne Regeneration“ oder im Hardcore-Modus).
    p_.ohneTreffer += DT;
    const bool regenGesperrt =
        (karte_.wellen && z_.wellen.phase == WellenPhase::Kampf && z_.wellen.risikoAktiv == WellenRisiko::OhneRegeneration) ||
        (z_.wellen.hardcore && werte_->hardcore.regenerationAus);
    if (!regenGesperrt && p_.ohneTreffer >= w.regenerationVerzoegerung * perk_.regenerationFaktor &&
        s.gesundheit < s.gesundheitMax) {
        s.gesundheit = std::min(s.gesundheit + w.regenerationProSekunde * DT, s.gesundheitMax);
    }

    const bool sprungNeu = neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_SPRINGEN);
    const bool duckNeu = neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_DUCKEN);
    p_.sprungPuffer = sprungNeu ? SPRUNG_PUFFER : std::max(p_.sprungPuffer - DT, 0.0f);
    p_.rutschPause = std::max(p_.rutschPause - DT, 0.0f);
    p_.kletterSperre = std::max(p_.kletterSperre - DT, 0.0f);

    // --- Klettern läuft gerade: erst hoch, dann nach vorn -------------------
    if (s.klettert) {
        p_.sprintet = false;
        p_.kletterZeit += DT;
        const float t = std::min(p_.kletterZeit / p_.kletterDauer, 1.0f);
        s.kletterAnteil = t;
        const float hoch = sanft(t / 0.7f);
        const float weit = sanft((t - 0.3f) / 0.7f);
        const Vec3 ort{mische(p_.kletterVon.x, p_.kletterNach.x, weit), mische(p_.kletterVon.y, p_.kletterNach.y, hoch),
                       mische(p_.kletterVon.z, p_.kletterNach.z, weit)};
        physik_.versetzeFigur(ort);
        s.bewegt = (ort - s.ort) * (1.0f / DT);
        s.ort = ort;
        s.tempo = {};
        s.amBoden = false;
        s.duckAnteil = naehere(s.duckAnteil, p_.kletterGeduckt ? 1.0f : 0.0f, DT / w.duckDauer);
        s.augenhoehe = mische(w.augenhoeheStehend, w.augenhoeheGeduckt, sanft(s.duckAnteil));
        if (t >= 1.0f) {
            s.klettert = false;
            s.kletterAnteil = 0.0f;
            s.amBoden = true;
            p_.luftZeit = 0.0f;
            p_.kletterSperre = 0.25f;
            p_.seitKlettern = 0.0f;
            s.tempo = Vec3{std::sin(s.gier), 0.0f, std::cos(s.gier)} * 2.0f; // kleiner Schwung nach vorn
        }
        return;
    }

    // --- Wunschrichtung aus den Tasten, relativ zur Blickrichtung ------------
    float vor = 0.0f, seitlich = 0.0f;
    if (e.tasten & TASTE_VOR) vor += 1.0f;
    if (e.tasten & TASTE_ZURUECK) vor -= 1.0f;
    if (e.tasten & TASTE_RECHTS) seitlich += 1.0f;
    if (e.tasten & TASTE_LINKS) seitlich -= 1.0f;
    const float sg = std::sin(s.gier), cg = std::cos(s.gier);
    // vorn = (sin, 0, cos); rechts = (-cos, 0, sin)
    const Vec3 wunsch = normiert({sg * vor - cg * seitlich, 0.0f, cg * vor + sg * seitlich});
    const bool willLaufen = vor != 0.0f || seitlich != 0.0f;

    Vec3 flach = waagerecht(s.tempo);
    float vy = s.tempo.y;
    const float tempoFlach = laenge(waagerecht(s.bewegt)); // so schnell ist man wirklich

    const bool betaebt = s.betaebtRest > 0.0f;
    const bool empSchock = p_.empSchockRest > 0.0f;
    const bool willDucken = (e.tasten & TASTE_DUCKEN) != 0 && !betaebt;
    // Sprinten geht nur vorwärts und nicht beim Zielen, Feuern, Betäubung, EMP-Schock oder kurzem Sprint-Schuss-Puffer.
    const bool willSprinten = (e.tasten & TASTE_SPRINTEN) && vor > 0.0f && !willDucken && !betaebt && !empSchock &&
                              !(e.tasten & (TASTE_FEUERN | TASTE_ZIELEN)) && p_.sprintSchussPuffer <= 0.0f;

    // --- Rutschen: Ducken aus dem Sprint heraus -----------------------------
    const float rutschFaktor =
        s.messerAusgeruestet ? werte_->messer.ausgeruestetRutschFaktor : waffe_.rutschTempoFaktor;
    if (empSchock && s.rutscht) s.rutscht = false;
    if (duckNeu && s.amBoden && !s.rutscht && !empSchock && p_.rutschPause <= 0.0f && p_.sprintet &&
        tempoFlach >= w.rutschMindestTempo) {
        s.rutscht = true;
        p_.rutschRichtung = normiert(flach);
        flach = p_.rutschRichtung * std::max(tempoFlach, w.rutschStartTempo * rutschFaktor);
        melde(EreignisArt::RutschenStart, s.ort);
    }
    if (s.rutscht) {
        const float rutschReibung = w.rutschReibung / std::max(rutschFaktor, 0.5f);
        const float tempo = std::max(laenge(flach) - rutschReibung * DT, 0.0f);
        if (willLaufen) p_.rutschRichtung = normiert(p_.rutschRichtung + wunsch * (1.5f * DT)); // leichtes Lenken
        flach = p_.rutschRichtung * tempo;
        // Ende: Taste los, zu langsam, in der Luft oder vor einem Hindernis hängen geblieben.
        if (!willDucken || tempo < w.rutschEndeTempo || p_.luftZeit > 0.25f || tempoFlach < 0.5f * w.rutschEndeTempo) {
            s.rutscht = false;
            p_.rutschPause = w.rutschAbklingzeit;
        }
    }

    // --- Ducken: Form der Spielfigur wechseln -------------------------------
    physik_.setzeGeduckt(willDucken || s.rutscht); // Aufstehen klappt nur, wenn Platz ist
    bool geduckt = physik_.istGeduckt();

    // --- Laufen -------------------------------------------------------------
    if (!s.rutscht) {
        float ziel = w.laufTempo;
        if (geduckt) ziel = w.duckTempo;
        else if (willSprinten) ziel = w.sprintTempo;
        const float zielTempo = std::clamp(w.zielTempoFaktor * waffe_.zielTempoFaktor, 0.25f, 1.05f);
        float waffenTempo = waffe_.laufTempoFaktor;
        if (s.messerAusgeruestet) {
            float messerBuffTempo = 1.0f;
            if ((s.buffMaske & 4u) != 0 || s.overdriveRest > 0.0f) {
                messerBuffTempo = std::max(messerBuffTempo, werte_->killstreaks.overdriveTempoFaktor);
            }
            if ((s.buffMaske & 2u) != 0 || s.buffTempoRest > 0.0f) {
                messerBuffTempo = std::max(messerBuffTempo, werte_->beute.tempoBuffFaktor);
            }
            if (s.vexBuffWellen > 0 && s.vexBuffArt == VexBuffArt::Tempo) {
                messerBuffTempo *= std::max(werte_->kommandantVex.buffTempoFaktor, 1.0f);
            }
            waffenTempo = werte_->messer.ausgeruestetTempoFaktor * messerBuffTempo;
        }
        const float stimFaktor = s.stimRest > 0.0f ? std::max(werte_->stim.speedFaktor, 1.0f) : 1.0f;
        const float stunFaktor = betaebt ? 0.15f : 1.0f;
        const float empTempoFaktor =
            empSchock ? std::clamp(werte_->techniker.empSchockTempoFaktor, 0.25f, 1.0f) : 1.0f;
        ziel *= waffenTempo * stimFaktor * stunFaktor * empTempoFaktor * ksJuggernautTempoFaktor() *
                mische(1.0f, zielTempo, s.zielAnteil);
        const Vec3 wunschTempo = wunsch * ziel;
        if (s.amBoden) {
            flach = naehere(flach, wunschTempo, (willLaufen ? w.beschleunigung : w.bremsen) * DT);
        } else if (willLaufen) {
            flach = naehere(flach, wunschTempo, w.luftSteuerung * DT);
        }
    }
    p_.sprintet = willSprinten && !geduckt && !s.rutscht && tempoFlach > 0.5f * w.laufTempo;

    // --- Ausfallschritt beim Messer: zieht den Spieler die letzten Meter heran ---
    if (p_.messerZeit >= 0.0f && laenge(p_.ausfallTempo) > 0.01f && s.amBoden) flach = p_.ausfallTempo;

    // --- Klettern: Sprungtaste halten und auf eine Kante zulaufen ------------
    if (!betaebt && (e.tasten & TASTE_SPRINGEN) && vor > 0.0f && !s.rutscht && p_.kletterSperre <= 0.0f && versucheKlettern(e)) {
        p_.sprintet = false;
        return;
    }

    // --- Springen -----------------------------------------------------------
    bool gesprungen = false;
    if (!betaebt && p_.sprungPuffer > 0.0f && (s.amBoden || p_.luftZeit < KANTEN_GNADE) && vy <= 0.01f) {
        const bool darf = !geduckt || s.rutscht || physik_.setzeGeduckt(false);
        if (darf) {
            vy = std::sqrt(2.0f * w.schwerkraft * w.sprungHoehe);
            p_.sprungPuffer = 0.0f;
            p_.luftZeit = KANTEN_GNADE;
            gesprungen = true;
            if (s.rutscht) {
                s.rutscht = false;
                p_.rutschPause = w.rutschAbklingzeit;
            }
            melde(EreignisArt::Sprung, s.ort);
        }
    }
    if (!s.amBoden || gesprungen) vy -= w.schwerkraft * DT;
    else vy = 0.0f;

    // --- Bewegen mit Kollisionen --------------------------------------------
    const bool warAmBoden = s.amBoden;
    const float fallTempo = -vy;
    const FigurBewegung bewegung = physik_.bewegeFigur({flach.x, vy, flach.z}, DT, w.schwerkraft);
    s.ort = bewegung.ort;
    s.bewegt = bewegung.tempo;
    const bool boden = bewegung.amBoden && vy <= 0.01f;
    if (boden) {
        s.tempo = {flach.x, 0.0f, flach.z};
        s.bewegt.y = 0.0f; // Stufen und Schrägen zählen nicht als Springen
        p_.luftZeit = 0.0f;
        if (!warAmBoden && fallTempo > 2.0f) {
            melde(EreignisArt::Landung, s.ort, std::min(fallTempo / 12.0f, 1.0f));
            z_.ansicht.landung = std::min(z_.ansicht.landung + fallTempo / 14.0f, 1.2f);
        }
    } else {
        // Mit dem Kopf an die Decke gestoßen: Der Sprung ist vorbei.
        if (vy > 0.0f && bewegung.tempo.y < 0.5f * vy) vy = std::max(bewegung.tempo.y, 0.0f);
        s.tempo = {flach.x, vy, flach.z};
        p_.luftZeit += DT;
    }
    s.amBoden = boden;

    // --- Schritte hörbar machen ---------------------------------------------
    geduckt = physik_.istGeduckt();
    if (boden && !s.rutscht) {
        const float tempo = laenge(waagerecht(s.bewegt));
        if (tempo > 1.0f) {
            p_.schrittStrecke += tempo * DT;
            const float weite = p_.sprintet ? 2.3f : (geduckt ? 1.5f : 1.9f);
            if (p_.schrittStrecke >= weite) {
                p_.schrittStrecke -= weite;
                // Auf Laufstegen und Containern klingen Schritte nach Metall.
                bool metall = false;
                if (karte_.wellen) {
                    const Vec3 start = s.ort + Vec3{0.0f, 0.3f, 0.0f};
                    const StrahlTreffer unter = physik_.strahl(start, Vec3{0.0f, -1.0f, 0.0f}, 0.6f);
                    if (unter.getroffen) {
                        float ein = 0.0f, aus = 0.0f;
                        const int block = findeBlock(start, Vec3{0.0f, -1.0f, 0.0f}, unter.entfernung, &ein, &aus);
                        metall = block >= 0 && karte_.bloecke[static_cast<std::size_t>(block)].art == BlockArt::Metall;
                    }
                }
                melde(metall ? EreignisArt::SchrittMetall : EreignisArt::Schritt, s.ort,
                      std::clamp(tempo / w.sprintTempo, 0.3f, 1.0f));
                // Gegner hören Schritte: laut beim Sprinten, kaum beim Ducken.
                const WahrnehmungWerte& wa = werte_->wahrnehmung;
                geraeusch(s.ort,
                          perk_.schrittHoerFaktor *
                              (p_.sprintet ? wa.hoerweiteSprint : (geduckt ? wa.hoerweiteGeduckt : wa.hoerweiteGehen)),
                          false);
            }
        }
    }

    s.duckAnteil = naehere(s.duckAnteil, geduckt ? 1.0f : 0.0f, DT / w.duckDauer);
    s.augenhoehe = mische(w.augenhoeheStehend, w.augenhoeheGeduckt, sanft(s.duckAnteil));
}

bool Spiel::versucheKlettern(const Eingabe& e) {
    (void)e;
    const SpielerWerte& w = werte_->spieler;
    SpielerZustand& s = z_.spieler;
    const Vec3 vorn{std::sin(s.gier), 0.0f, std::cos(s.gier)};
    const Vec3 hoch{0.0f, 1.0f, 0.0f};
    // In der Luft erreicht man auch niedrigere Kanten (man hängt ja schon an der Wand).
    const float minHoehe = s.amBoden ? w.kletterMinHoehe : 0.3f;
    const float abstaende[3] = {w.radius + 0.2f, w.radius + 0.5f * w.kletterReichweite, w.radius + w.kletterReichweite};

    for (float abstand : abstaende) {
        // Von oben nach unten tasten: Wo ist vor mir eine begehbare Oberkante (auch Geländer)?
        const Vec3 oben = s.ort + vorn * abstand + hoch * (w.kletterMaxHoehe + 0.2f);
        const StrahlTreffer kante = physik_.strahl(oben, -hoch, w.kletterMaxHoehe + 0.2f - minHoehe, true);
        if (!kante.getroffen || kante.normale.y < 0.7f) continue;
        const float hoehe = kante.ort.y - s.ort.y;
        if (hoehe < minHoehe || hoehe > w.kletterMaxHoehe) continue;

        // Ist oben Platz? Notfalls geduckt.
        const Vec3 ziel = kante.ort + vorn * 0.12f;
        const bool stehend = physik_.figurPasst(ziel, false);
        const bool geduckt = !stehend && physik_.figurPasst(ziel, true);
        if (!stehend && !geduckt) continue;

        // Ist der Weg nach oben frei (keine Decke über mir)?
        const float kopf = s.ort.y + (physik_.istGeduckt() ? w.hoeheGeduckt : w.hoeheStehend);
        const float noetig = kante.ort.y + (geduckt ? w.hoeheGeduckt : w.hoeheStehend);
        if (noetig > kopf && physik_.strahl(s.ort + hoch * (kopf - s.ort.y - 0.1f), hoch, noetig - kopf + 0.1f).getroffen) {
            continue;
        }

        s.klettert = true;
        s.rutscht = false;
        p_.kletterVon = s.ort;
        p_.kletterNach = ziel;
        p_.kletterZeit = 0.0f;
        p_.kletterDauer = w.kletterDauer * (0.55f + 0.45f * hoehe);
        p_.kletterGeduckt = geduckt;
        physik_.setzeGeduckt(geduckt);
        p_.sprungPuffer = 0.0f;
        melde(EreignisArt::Klettern, s.ort);
        return true;
    }
    return false;
}

void Spiel::schadeSpieler(float schaden, Vec3 vonOrt) {
    SpielerZustand& s = z_.spieler;
    if (s.tot || s.amBodenLiegt || s.ausgeblutet || schaden <= 0.0f) return;
    z_.anzeige.schaden.push_back({gierZu(s.ort, vonOrt), 0.0f});
    if (unverwundbar_ || feldNeuSchadenAbwehr()) return;
    // Grundgerüst 29.11.2026 (Gruppe „juggernaut“): Anzug & Bonus-Panzerung fangen zuerst ab.
    schaden = ksJuggernautSchaden(schaden);
    if (schaden <= 0.0f) return;
    // Koop-Aufheb-Schutz: Helfer und Aufgehobener nehmen für kurze Zeit weniger (oder keinen) Schaden.
    if (s.aufhebSchutzRest > 0.0f) {
        schaden *= std::clamp(werte_->koop.aufhebSchutzFaktor, 0.0f, 1.0f);
        if (schaden <= 0.0f) return;
    }
    p_.ohneTreffer = 0.0f;
    p_.welleSchadenGenommen = true;
    // Die Panzerung fängt zuerst ab (M3). Zerbricht dabei eine Platte, hört man es.
    if (s.panzerung > 0.0f) {
        const float pzFaktor = z_.wellen.hardcore ? werte_->hardcore.spielerPanzerFaktor : 1.0f;
        const float proPlatte = std::max(werte_->panzer.punkteProPlatte * pzFaktor, 1.0f);
        const float vorher = s.panzerung;
        const float abgefangen = std::min(s.panzerung, schaden);
        s.panzerung -= abgefangen;
        schaden -= abgefangen;
        z_.anzeige.erlittenerSchaden += abgefangen;
        if (std::ceil(vorher / proPlatte - 1.0e-4f) > std::ceil(s.panzerung / proPlatte - 1.0e-4f)) {
            melde(EreignisArt::PlatteBruch, s.ort);
        }
        if (schaden <= 0.0f) {
            z_.anzeige.schadenBlitz = std::max(z_.anzeige.schadenBlitz, 0.5f);
            melde(EreignisArt::SpielerSchaden, s.ort, 0.6f);
            return;
        }
    }
    const float hpVerlust = std::min(s.gesundheit, schaden);
    z_.anzeige.erlittenerSchaden += hpVerlust;
    s.gesundheit -= schaden;
    z_.anzeige.schadenBlitz = 1.0f;
    melde(EreignisArt::SpielerSchaden, s.ort);
    // Grundgerüst 29.11.2026 (Gruppe „feld“): Notfall-Adrenalin kann das Fallen/Sterben verhindern.
    if (s.gesundheit <= 0.0f && feldNeuVorDownOderTod()) return;
    if (s.gesundheit <= 0.0f) {
        s.gesundheit = 0.0f;
        s.aufhebSchutzRest = 0.0f;
        s.rutscht = false;
        s.klettert = false;
        s.plattenAnteil = 0.0f;
        s.granateInHand = 0;
        s.granateKochen = 0.0f;
        // Struktureller Schutz gegen eingefrorene Messer-/Stim-/Inspektionszustände beim Zu-Boden-Gehen oder Tod.
        p_.messerZeit = -1.0f;
        p_.messerZiel = -1;
        p_.messerGetroffen = false;
        s.messerAnteil = 0.0f;
        s.messerAusgeruestet = false;
        s.messerStichArt = 0;
        p_.ausfallTempo = {};
        s.stimAnteil = 0.0f;
        s.stimRest = 0.0f;
        s.moerserZielt = false;
        s.moerserZielGueltig = false;
        s.moerserDachBlockiert = false;
        s.inspektion = 0.0f;
        s.inspektionZurueck = 0.0f;
        s.betaebtRest = 0.0f;
        s.empRest = 0.0f;
        p_.empSchockRest = 0.0f;
        s.sentryZielAktiv = false;
        p_.ePlattenSperre = false;
        p_.sprintSchussPuffer = 0.0f;
        p_.atemWunsch = false;
        // Koop mit mindestens 2 Spielern: Spieler geht zu Boden und kann aufgehoben werden.
        if (koopAktiv_ && anzahlKoopSpieler() >= 2) {
            s.amBodenLiegt = true;
            s.ausblutRest = KOOP_AUSBLUT_DAUER;
            s.aufhebeFortschritt = 0.0f;
            z_.anzeige.serie = 0;
            p_.seitKill = 1000.0f;
            p_.kopfSerie = 0;
            melde(EreignisArt::SpielerAmBoden, s.ort);
            return;
        }
        s.tot = true;
        s.neustartRest = werte_->spieler.neustartNachTod;
        melde(EreignisArt::SpielerTod, s.ort);
    }
}

void Spiel::starteNeu() {
    const SpielerWerte& w = werte_->spieler;
    SpielerZustand& s = z_.spieler;
    const float gier = s.gier, neigung = s.neigung;
    s = SpielerZustand{};
    s.gier = gier;
    s.neigung = neigung;
    s.ort = karte_.spielerStart;
    s.augenhoehe = w.augenhoeheStehend;
    s.gesundheit = s.gesundheitMax = w.gesundheitMax;
    physik_.setzeGeduckt(false);
    physik_.versetzeFigur(s.ort);

    const int schuesseBisher = z_.waffe.schussNummer; // der Zähler läuft über den Tod hinaus weiter
    z_.waffe = WaffenZustand{};
    z_.waffe.schussNummer = schuesseBisher;
    fuelleWaffe();
    z_.waffe.schussNummer = schuesseBisher;
    z_.granaten.clear();
    entferneAlleSentries();
    resetVexZustand();
    p_.rueckZielGier = p_.rueckZielNeigung = 0.0f;
    p_.luftZeit = p_.sprungPuffer = p_.rutschPause = p_.kletterSperre = 0.0f;
    p_.ohneTreffer = 0.0f;
    p_.welleSchadenGenommen = true;
    p_.messerZeit = -1.0f;
    p_.messerZiel = -1;
    p_.messerGetroffen = false;
    p_.ausfallTempo = {};
    p_.ePlattenSperre = false;
    p_.sprintSchussPuffer = 0.0f;
    p_.atemWunsch = false;
    p_.messerWechselHand = false;
    p_.leihwaffeAktiv = false;
    p_.hatLeihZielBau = false;
    p_.leihwaffeLeerUhr = 0.0f;
    p_.leihwaffeWelle = 0;
    z_.anzeige.schaden.clear();
    z_.anzeige.schadenBlitz = 0.0f;
    // Nach dem Tod beginnen Serie und Kopfjäger-Zählung von vorn (M5a).
    z_.anzeige.serie = 0;
    p_.seitKill = 1000.0f;
    p_.kopfSerie = 0;
    for (SoldatIntern& soldat : soldaten_) soldat.kampf = false;
    melde(EreignisArt::Neustart, s.ort);
}


// ---------------------------------------------------------------------------
// Ansicht (Waffe und Kamera) und Einblendungen
// ---------------------------------------------------------------------------

void Spiel::aktualisiereAnsicht(const Eingabe& e) {
    (void)e;
    AnsichtZustand& a = z_.ansicht;
    const SpielerZustand& s = z_.spieler;

    // Wippen beim Laufen.
    const float tempo = laenge(waagerecht(s.bewegt));
    const bool laeuft = s.amBoden && !s.rutscht && !s.klettert && !s.tot;
    if (laeuft) a.wippPhase += tempo * DT * (2.0f * PI / 2.2f);
    a.wippStaerke = naehere(a.wippStaerke, laeuft ? std::clamp(tempo / werte_->spieler.laufTempo, 0.0f, 1.5f) : 0.0f,
                            6.0f * DT);

    // Die Waffe zieht beim Umsehen etwas nach.
    const float dGier = winkelUnterschied(p_.gierVorher, s.gier);
    const float dNeigung = s.neigung - p_.neigungVorher;
    a.schwankGier = std::clamp(a.schwankGier + 0.5f * dGier, -0.06f, 0.06f);
    a.schwankNeigung = std::clamp(a.schwankNeigung + 0.5f * dNeigung, -0.05f, 0.05f);
    const float zurueck = std::exp(-12.0f * DT);
    a.schwankGier *= zurueck;
    a.schwankNeigung *= zurueck;

    a.waffenRuck *= std::exp(-16.0f * DT);
    a.kameraRuck *= std::exp(-24.0f * DT);
    a.kameraRolle *= std::exp(-18.0f * DT);
    a.landung *= std::exp(-9.0f * DT);
}

void Spiel::aktualisiereAnzeige() {
    AnzeigeZustand& a = z_.anzeige;
    a.trefferMarke = std::max(a.trefferMarke - DT / (a.trefferMarkeKill ? 0.40f : 0.18f), 0.0f);
    a.schadenBlitz = std::max(a.schadenBlitz - DT / 0.5f, 0.0f);
    for (XpMeldung& xp : a.xp) xp.alter += DT;
    std::erase_if(a.xp, [](const XpMeldung& xp) { return xp.alter > 1.8f; });
    for (SchadenZahl& zahl : a.zahlen) zahl.alter += DT;
    std::erase_if(a.zahlen, [](const SchadenZahl& zahl) { return zahl.alter > 1.1f; });
    for (SchadenRichtung& schaden : a.schaden) schaden.alter += DT;
    std::erase_if(a.schaden, [](const SchadenRichtung& schaden) { return schaden.alter > 1.2f; });
    for (SchadenRichtung& e : a.entdeckt) e.alter += DT;
    std::erase_if(a.entdeckt, [](const SchadenRichtung& e) { return e.alter > 1.5f; });
    a.blendung = std::max(a.blendung - DT, 0.0f);
    a.pfeifen = std::max(a.pfeifen - DT, 0.0f);
    // M5a: Kill-Feed (jede Zeile 5 s), Serien und Medaillen (4 s), Uhr der Serie.
    for (KillMeldung& k : a.killFeed) k.alter += DT;
    std::erase_if(a.killFeed, [](const KillMeldung& k) { return k.alter > 5.0f; });
    for (Auszeichnung& m : a.auszeichnungen) m.alter += DT;
    std::erase_if(a.auszeichnungen, [](const Auszeichnung& m) { return m.alter > 4.0f; });
    p_.seitKill += DT;
    if (p_.seitKill > werte_->serien.fenster) a.serie = 0;
    p_.zielZeit = z_.spieler.zielAnteil > 0.05f ? p_.zielZeit + DT : 0.0f;
    p_.seitWaffenwechsel = std::min(p_.seitWaffenwechsel + DT, 100.0f);
    p_.seitKlettern = std::min(p_.seitKlettern + DT, 100.0f);
    p_.seitFeuerKill = std::min(p_.seitFeuerKill + DT, 100.0f);
    if (p_.seitFeuerKill > werte_->medaillen.feuertaufeFenster) p_.feuerKillSerie = 0;
}


// Die Zähler der Runde (core/game_state.h) haben je Waffe einen Platz. Kommt eine Waffe dazu, fällt es hier auf,
// statt dass ihre Schüsse und Treffer still nicht mitgezählt werden.
static_assert(WAFFEN_ZAEHLER == WAFFEN_ANZAHL, "WAFFEN_ZAEHLER in core/game_state.h an WAFFEN_ANZAHL anpassen");
static_assert(ZUSTAND_WAFFEN_PLAETZE == MAX_WAFFEN_PLAETZE, "ZUSTAND_WAFFEN_PLAETZE an MAX_WAFFEN_PLAETZE anpassen");

std::uint64_t Spiel::pruefsumme() const {
    Fnv1a fnv;
    auto bytes = [&fnv](const void* daten, std::size_t anzahl) { fnv.bytes(daten, anzahl); };
    auto zahl = [&](float wert) { bytes(&wert, sizeof wert); };
    auto ganz = [&](int wert) { bytes(&wert, sizeof wert); };
    auto ort = [&](Vec3 v) {
        zahl(v.x);
        zahl(v.y);
        zahl(v.z);
    };

    const SpielerZustand& s = z_.spieler;
    ort(s.ort);
    ort(s.tempo);
    ort(s.bewegt);
    zahl(s.gier);
    zahl(s.neigung);
    zahl(s.rueckstossGier);
    zahl(s.rueckstossNeigung);
    zahl(s.zielAnteil);
    zahl(s.duckAnteil);
    zahl(s.gesundheit);
    ganz(z_.waffe.munition);
    ganz(z_.waffe.schussNummer);
    ganz(z_.waffe.feuermodus);
    ganz(z_.waffe.unterlaufAktiv ? 1 : 0);
    ganz(z_.waffe.unterlaufMunition);
    ganz(z_.waffe.zweibeinAufgelegt ? 1 : 0);
    ganz(static_cast<int>(z_.marken.size()));
    ganz(static_cast<int>(z_.granaten.size()));
    for (const Granate& granate : z_.granaten) {
        ort(granate.ort);
        ort(granate.tempo);
    }
    ganz(z_.anzeige.xpGesamt);
    ganz(z_.anzeige.kills);
    for (const SoldatZustand& soldat : z_.soldaten) {
        ort(soldat.figur.pos);
        zahl(soldat.figur.richtung);
        zahl(soldat.gesundheit);
        ganz(soldat.lebt ? 1 : 0);
    }
    // M3: Ausrüstung, Wellen, Fässer, Laufwege
    zahl(s.panzerung);
    ganz(s.ersatzPlatten);
    ganz(s.splitterGranaten);
    ganz(s.taktischeGranaten);
    ganz(z_.waffe.reserve);
    // M4
    ganz(z_.aktiveWaffe);
    ganz(z_.ruhendeWaffe.munition);
    ganz(z_.ruhendeWaffe.reserve);
    ganz(z_.wellen.welle);
    ganz(z_.wellen.uebrig);
    ganz(static_cast<int>(z_.wellen.phase));
    ganz(static_cast<int>(z_.rauch.size()));
    ganz(static_cast<int>(z_.beute.size()));
    for (const Fass& fass : z_.faesser) ganz(fass.steht ? 1 : 0);
    for (const SoldatZustand& soldat : z_.soldaten) {
        ganz(static_cast<int>(soldat.typ));
        if (soldat.typ == GegnerTyp::Schildtraeger) {
            ganz(soldat.schildFenster ? 1 : 0);
            zahl(soldat.schildOffen);
        } else if (soldat.typ == GegnerTyp::Pyromane) {
            ganz(soldat.tankIntakt ? 1 : 0);
            ganz(soldat.flammeAktiv ? 1 : 0);
        } else if (soldat.typ == GegnerTyp::Phantom) {
            zahl(soldat.katanaAnteil);
        } else if (soldat.typ == GegnerTyp::Techniker) {
            ganz(soldat.drohneAktiv ? 1 : 0);
            zahl(soldat.drohneHpAnteil);
        }
    }
    zahl(s.betaebtRest);
    zahl(s.empRest);
    ganz(s.sentryZielAktiv ? 1 : 0);
    ganz(static_cast<int>(z_.sentries.size()));
    for (const SentryZustand& sentry : z_.sentries) {
        ort(sentry.ort);
        zahl(sentry.gier);
        zahl(sentry.gesundheit);
        ganz(sentry.prioSpielerId);
        ganz(sentry.prioAktiv ? 1 : 0);
    }
    zahl(z_.wellen.bossStromausfallRest);
    ganz(static_cast<int>(s.vexBuffArt));
    ganz(static_cast<int>(s.vexBuffWellen));
    ganz(z_.vex.aktiv ? 1 : 0);
    ganz(static_cast<int>(z_.vex.soldatIndex));
    ganz(static_cast<int>(z_.vex.phase));
    ganz(static_cast<int>(z_.vex.modulMaske));
    ganz(z_.vex.ueberhitzt ? 1 : 0);
    ganz(z_.vex.schildAktiv ? 1 : 0);
    ganz(z_.vex.landungAktiv ? 1 : 0);
    ganz(z_.vex.sprungAktiv ? 1 : 0);
    zahl(z_.vex.gesundheit);
    zahl(z_.vex.schild);
    ganz(z_.vex.napalmAktiv ? 1 : 0);
    zahl(z_.vex.napalmRest);
    // Grundgerüst 29.11.2026: neue Feld-Ausrüstungen & Killserien. Über das Netz-Format der Gruppen gepackt, damit jedes
    // Feld, das eine Gruppe ins Netz schreibt, automatisch auch in der Prüfsumme steckt (Aufnahmen bleiben prüfbar).
    {
        netzbytes::Schreiber fk(0);
        schreibeFeldNeuSpieler(fk, s.feldNeu);
        schreibeKsLuftschlagSpieler(fk, s.ksLuftschlag);
        schreibeKsGeschuetzSpieler(fk, s.ksGeschuetz);
        schreibeKsJuggernautSpieler(fk, s.ksJuggernaut);
        schreibeFeldNeuWelt(fk, z_.feldKs.feld);
        schreibeKsLuftschlagWelt(fk, z_.feldKs.luftschlag);
        schreibeKsGeschuetzWelt(fk, z_.feldKs.geschuetz);
        schreibeKsJuggernautWelt(fk, z_.feldKs.juggernaut);
        bytes(fk.buf.data(), fk.buf.size());
    }
    const std::uint64_t nav = nav_.pruefsumme();
    bytes(&nav, sizeof nav);
    if (z_.vex.aktiv && navVex_.bereit()) {
        const std::uint64_t navVex = navVex_.pruefsumme();
        bytes(&navVex, sizeof navVex);
    }
    const std::uint64_t physik = physik_.pruefsumme();
    bytes(&physik, sizeof physik);
    return fnv.h;
}

} // namespace milly
