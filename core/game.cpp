#include "core/game.h"

#include "core/net_bytes.h"
#include "core/checksum.h"
#include "core/game_helpers.h"
#include "core/tick.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace milly {

using namespace spielhilfe;

namespace {

constexpr float SPRUNG_PUFFER = 0.12f;    // so lange gilt ein Sprung-Tastendruck noch
constexpr float KANTEN_GNADE = 0.10f;     // so lange nach einer Kante darf man noch springen
constexpr float SCHUSS_REICHWEITE = 400.0f;
constexpr int WECHSEL_ZIEL_MESSER = MAX_WAFFEN_PLAETZE; // Sonder-Ziel in wechsleWaffe: Kampfmesser (Taste 4)

// Großzügige Trefferzonen-Toleranz (+12 % an Kopf/Brust/Armen + Hals-Füllung), damit sichtbare
// Silhouetten-Streifschüsse trotz Treffer-Zucken und Bewegung zuverlässig registrieren.
Mat4 trefferQuader(const FigurTeil& teil) {
    switch (teil.art) {
    case TeilArt::Kopf:
        return teil.welt * verschiebung({0.0f, -0.06f, 0.0f}) * skalierung({1.12f, 1.18f, 1.12f});
    case TeilArt::Brust:
        return teil.welt * skalierung({1.12f, 1.08f, 1.12f});
    case TeilArt::OberarmLinks:
    case TeilArt::UnterarmLinks:
    case TeilArt::OberarmRechts:
    case TeilArt::UnterarmRechts:
        return teil.welt * skalierung({1.14f, 1.06f, 1.14f});
    default:
        return teil.welt;
    }
}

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
// Waffe: feuern, Rückstoß, zielen, nachladen, Feuermodi, Unterlauf-Waffen
// ---------------------------------------------------------------------------

// Waffe ansehen (M5a, Taste I, Entscheidung 6): Die Darstellung dreht die Waffe und zeigt sie. Hier läuft nur
// die Zeit. Es hält nichts auf: Schießen, Zielen, Nachladen und alles andere gehen sofort und brechen es ab.
// Es benutzt keinen Zufall und keine Physik, deshalb ändert es den Spielablauf nicht.
void Spiel::bedieneInspektion(const Eingabe& e) {
    SpielerZustand& s = z_.spieler;
    const WaffenZustand& wz = z_.waffe;
    constexpr std::uint32_t ABBRECHEN = TASTE_FEUERN | TASTE_ZIELEN | TASTE_NACHLADEN | TASTE_SPRINTEN |
                                        TASTE_FEUERMODUS | TASTE_UNTERLAUF | TASTE_MESSER | TASTE_GRANATE |
                                        TASTE_TAKTISCH | TASTE_PLATTE | TASTE_WAFFE_1 | TASTE_WAFFE_2 |
                                        TASTE_WAFFE_3 | TASTE_WAFFE_MESSER | TASTE_WAFFE_WECHSEL |
                                        TASTE_FELD_AUSRUESTUNG | TASTE_STREAK_1 | TASTE_STREAK_2 |
                                        TASTE_STREAK_3 | TASTE_C4_ZUENDEN;
    const bool beschaeftigt = s.tot || s.klettert || wz.laedtNach || s.zielAnteil > 0.05f || s.sprintAnteil > 0.05f ||
                              s.messerAnteil > 0.0f || s.granateInHand != 0 || s.plattenAnteil > 0.0f ||
                              s.wurfAnteil > 0.0f || s.wechselAnteil > 0.0f || wz.pumpAnteil > 0.0f || s.moerserZielt;
    s.inspektionZurueck = std::max(s.inspektionZurueck - DT, 0.0f);
    if (s.inspektion > 0.0f) {
        if ((e.tasten & ABBRECHEN) || beschaeftigt) {
            s.inspektionAbbruch = s.inspektion;
            s.inspektionZurueck = INSPEKTION_ZURUECK;
            s.inspektion = 0.0f;
        } else {
            s.inspektion += DT;
            if (s.inspektion >= INSPEKTION_DAUER) s.inspektion = 0.0f;
        }
    } else if (neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_INSPIZIEREN) && !beschaeftigt && !(e.tasten & ABBRECHEN)) {
        s.inspektion = DT;
    }
}

int Spiel::unterlaufMagazin() const {
    if (waffe_.unterlauf == UnterlaufArt::Granatwerfer) return werte_->granatwerfer.magazin;
    if (waffe_.unterlauf == UnterlaufArt::Schrotflinte) return werte_->schrot.magazin;
    return 0;
}

// Zustand einer frisch geladenen Waffe (Platz 0 = Primärwaffe, 1 = Sekundärwaffe, 2 = Spezialwaffe).
WaffenZustand Spiel::volleWaffe(int platz) const {
    const WaffenWerte& w = waffen_[static_cast<std::size_t>(std::clamp(platz, 0, MAX_WAFFEN_PLAETZE - 1))];
    WaffenZustand wz;
    wz.klasse = static_cast<int>(w.klasse);
    wz.magazin = wz.munition = w.magazin;
    wz.unterlaufArt = static_cast<int>(w.unterlauf);
    wz.unterlaufMagazin = wz.unterlaufMunition = w.unterlauf == UnterlaufArt::Granatwerfer
                                                     ? werte_->granatwerfer.magazin
                                                     : (w.unterlauf == UnterlaufArt::Schrotflinte ? werte_->schrot.magazin : 0);
    wz.feuermodus = w.automatisch ? FEUERMODUS_AUTO : FEUERMODUS_EINZEL;
    wz.muendungsfeuerStaerke = w.muendungsfeuerFaktor;
    // Begrenzte Reserve nur im Wellen-Modus (M3); sonst unbegrenzt wie seit M1.
    if (karte_.wellen) {
        const MunitionWerte& m = werte_->munition;
        // Spezial-/Projektilwaffen (M32 GL, Armbrust, RPG-7): Bonus-Munition über Perk „Waffenmeister“ (pro Waffe einstellbar) oder „Munitionsgurt“.
        if (istSpezial(w.klasse) || w.projektil) {
            wz.reserve = wz.reserveMax = w.magazin * w.reserveMagazine + perk_.reserveSpezialFuer(w.klasse) +
                                         (perk_.reserveMagazine > 0 ? w.magazin : 0);
        } else {
            // Perk „Munitionsgurt“ (M4b): mehr Magazine, bei der Schrotflinte einzelne Patronen.
            wz.reserve = wz.reserveMax = w.einzelnNachladen
                                             ? w.magazin * w.reserveMagazine + perk_.reservePatronenSchrot
                                             : w.magazin * (w.reserveMagazine + perk_.reserveMagazine);
        }
        const int unterlauf = w.unterlauf == UnterlaufArt::Granatwerfer
                                  ? m.granatwerferReserve
                                  : (w.unterlauf == UnterlaufArt::Schrotflinte ? m.schrotReserve : 0);
        wz.unterlaufReserve = wz.unterlaufReserveMax = unterlauf;
    } else {
        wz.reserve = wz.reserveMax = -1;
        wz.unterlaufReserve = wz.unterlaufReserveMax = -1;
    }
    return wz;
}

// Alle Waffen voll geladen, die Primärwaffe in der Hand, z. B. nach dem
// Verlassen der Werkbank. Was nur fürs Aussehen zählt, bleibt.
void Spiel::fuelleWaffe() {
    const WaffenZustand alt = z_.waffe;
    z_.aktiveWaffe = 0;
    waffe_ = waffen_[0];
    for (int i = 0; i < MAX_WAFFEN_PLAETZE; ++i) {
        z_.waffenPlaetze[static_cast<std::size_t>(i)] = volleWaffe(i);
    }
    z_.waffe = z_.waffenPlaetze[0];
    z_.waffe.schussNummer = alt.schussNummer;
    z_.waffe.streuungGrad = alt.streuungGrad;
    z_.waffe.muendungsfeuer = alt.muendungsfeuer;
    z_.waffe.laserEnde = alt.laserEnde;
    syncWaffenZustand();
    p_.schussUhr = p_.nachladeRest = 0.0f;
    p_.schussImFeuerstoss = 0;
    p_.schussWunsch = 0;
    p_.nachladeZaehler = 0;
    p_.nachladeZaehlerPlatz.fill(0);
    p_.unterlaufUhr = 0.0f;
    p_.wechselZiel = -1;
    p_.wechselZeit = 0.0f;
    z_.spieler.wechselAnteil = 0.0f;
    z_.spieler.messerAusgeruestet = false;
    z_.spieler.messerStichArt = 0;
    z_.spieler.moerserZielt = false;
    z_.spieler.moerserZielGueltig = false;
    z_.spieler.moerserDachBlockiert = false;
    p_.patronenGeladen = 0;
    p_.pumpUhr = -1.0f;
    p_.sprintSchussPuffer = 0.0f;
    p_.atemWunsch = false;
}

void Spiel::setzeBau(const Bau& bau) {
    Loadout l = loadout_;
    l.bauVon(l.primaer) = bau;
    l.rauch = bau.rauch;
    setzeLoadout(l);
}

void Spiel::setzeLoadout(const Loadout& loadout) {
    loadout_ = loadout;
    bereinige(loadout_, *werte_);
    z_.aktiveWaffe = 0;
    p_.leihwaffeAktiv = false;
    p_.hatLeihZielBau = false;
    p_.leihwaffeLeerUhr = 0.0f;
    p_.leihwaffeWelle = 0;
    z_.spieler.hatLeihwaffe = false;
    z_.spieler.leihwaffePlatz = 255;
    z_.spieler.leihwaffeSaat = 0;
    berechneWaffen();
    z_.spieler.toedlichArt = static_cast<std::uint8_t>(loadout_.toedlich);
    z_.spieler.feldArt = static_cast<std::uint8_t>(loadout_.feld);
    z_.spieler.taktischArt = loadout_.taktik == TaktikArt::Stim
                                 ? GRANATE_STIM
                                 : ((loadout_.taktik == TaktikArt::Rauch || loadout_.rauch) ? GRANATE_RAUCH : GRANATE_BLEND);
    fuelleWaffe();
    // In der Vorbereitung gelten neue Perks sofort (Platten in der Weste, Granaten).
    if (karte_.wellen && z_.wellen.phase == WellenPhase::Vorbereitung) ruesteAus();
}

// ---------------------------------------------------------------------------
// Waffenwechsel (M4): Taste 1 = Primärwaffe, Taste 2 = Pistole, Mausrad = die
// andere. Die alte Waffe geht nach unten, in der Mitte des Wechsels kommt die
// neue in die Hand und geht nach oben. Ein laufendes Nachladen bricht ab.
// ---------------------------------------------------------------------------

void Spiel::wechsleWaffe(const Eingabe& e) {
    SpielerZustand& s = z_.spieler;
    // Neuer Wechsel? (Nicht beim Klettern, mit Messer, Granate in der Hand oder beim Plattenwechsel.)
    if (p_.wechselZiel < 0) {
        s.wechselAnteil = 0.0f;
        const int anzahl = std::clamp(z_.waffenAnzahl, 2, MAX_WAFFEN_PLAETZE);
        const int aktiv = std::clamp(z_.aktiveWaffe, 0, anzahl - 1);
        const int aktuell = s.messerAusgeruestet ? WECHSEL_ZIEL_MESSER : aktiv;
        int wunsch = -1;
        if (neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_WAFFE_WECHSEL)) {
            if (s.messerAusgeruestet) wunsch = 0;
            else if (aktiv + 1 < anzahl) wunsch = aktiv + 1;
            else wunsch = WECHSEL_ZIEL_MESSER;
        }
        if (neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_WAFFE_1)) wunsch = 0;
        if (neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_WAFFE_2)) wunsch = 1;
        if (neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_WAFFE_3) && anzahl >= 3) wunsch = 2;
        if (neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_WAFFE_MESSER)) {
            wunsch = s.messerAusgeruestet ? aktiv : WECHSEL_ZIEL_MESSER;
        }
        if (wunsch < 0 || wunsch == aktuell || s.tot || s.amBodenLiegt || s.ausgeblutet || s.klettert) return;
        if (p_.messerZeit >= 0.0f || s.granateInHand != 0 || s.plattenAnteil > 0.0f || s.moerserZielt) return;

        p_.wechselZiel = wunsch;
        p_.wechselZeit = 0.0f;
        const float ziehen = (wunsch == WECHSEL_ZIEL_MESSER)
                                 ? werte_->messer.ziehen
                                 : waffen_[static_cast<std::size_t>(wunsch)].ziehen;
        p_.wechselDauer = std::max(ziehen, 2.0f * DT);
        p_.wechselGetauscht = false;
        WaffenZustand& wz = z_.waffe;
        wz.laedtNach = false;
        wz.nachladeAnteil = 0.0f;
        wz.unterlaufAktiv = false;
        p_.schussWunsch = 0;
        p_.pumpUhr = -1.0f;
        wz.pumpAnteil = 0.0f;
    }

    // Der Wechsel läuft (ab dem Takt, in dem die Taste gedrückt wurde).
    p_.wechselZeit += DT;
    const float halb = 0.5f * p_.wechselDauer;
    if (!p_.wechselGetauscht && p_.wechselZeit >= halb) {
        tauscheWaffe(p_.wechselZiel);
        p_.seitWaffenwechsel = 0.0f;
        p_.wechselGetauscht = true;
        melde(EreignisArt::WaffeZiehen, auge());
    }
    s.wechselAnteil = p_.wechselZeit < halb ? p_.wechselZeit / halb : std::max(1.0f - (p_.wechselZeit - halb) / halb, 0.0f);
    if (p_.wechselZeit >= p_.wechselDauer - 0.5f * DT || s.tot) {
        if (!p_.wechselGetauscht) {
            tauscheWaffe(p_.wechselZiel);
            p_.seitWaffenwechsel = 0.0f;
        }
        p_.wechselZiel = -1;
        s.wechselAnteil = 0.0f;
    }
}

void Spiel::tauscheWaffe(int ziel) {
    const int anzahl = std::clamp(z_.waffenAnzahl, 2, MAX_WAFFEN_PLAETZE);
    const int aktiv = std::clamp(z_.aktiveWaffe, 0, anzahl - 1);
    if (ziel == WECHSEL_ZIEL_MESSER) {
        p_.nachladeZaehlerPlatz[static_cast<std::size_t>(aktiv)] = p_.nachladeZaehler;
        z_.waffe.laserAn = false;
        z_.waffe.laedtNach = false;
        z_.waffe.nachladeAnteil = 0.0f;
        z_.waffe.unterlaufAktiv = false;
        z_.waffe.muendungsfeuer = 0.0f;
        z_.waffe.pumpAnteil = 0.0f;
        z_.waffe.zweibeinAufgelegt = false;
        z_.waffe.zweibeinAnteil = 0.0f;
        z_.waffenPlaetze[static_cast<std::size_t>(aktiv)] = z_.waffe;
        z_.spieler.messerAusgeruestet = true;
        z_.spieler.zielAnteil = 0.0f;
        z_.spieler.atemHaelt = false;
        syncWaffenZustand();
        p_.schussUhr = p_.nachladeRest = 0.0f;
        p_.schussImFeuerstoss = 0;
        p_.schussWunsch = 0;
        p_.unterlaufUhr = 0.0f;
        p_.patronenGeladen = 0;
        p_.pumpUhr = -1.0f;
        p_.sprintSchussPuffer = 0.0f;
        p_.atemWunsch = false;
        return;
    }
    z_.spieler.messerAusgeruestet = false;
    ziel = std::clamp(ziel, 0, anzahl - 1);
    p_.nachladeZaehlerPlatz[static_cast<std::size_t>(aktiv)] = p_.nachladeZaehler;
    z_.waffe.laserAn = false;
    z_.waffe.laedtNach = false;
    z_.waffe.nachladeAnteil = 0.0f;
    z_.waffe.unterlaufAktiv = false;
    z_.waffenPlaetze[static_cast<std::size_t>(aktiv)] = z_.waffe;
    z_.aktiveWaffe = ziel;
    waffe_ = waffen_[static_cast<std::size_t>(ziel)];
    z_.waffe = z_.waffenPlaetze[static_cast<std::size_t>(ziel)];
    p_.nachladeZaehler = p_.nachladeZaehlerPlatz[static_cast<std::size_t>(ziel)];
    WaffenZustand& wz = z_.waffe;
    wz.laedtNach = false;
    wz.nachladeAnteil = 0.0f;
    wz.unterlaufAktiv = false;
    wz.muendungsfeuer = 0.0f;
    wz.pumpAnteil = 0.0f;
    wz.zweibeinAufgelegt = false;
    wz.zweibeinAnteil = 0.0f;
    wz.laserAn = false;
    z_.spieler.atemHaelt = false; // Sniper-Einschub
    syncWaffenZustand();
    p_.schussUhr = p_.nachladeRest = 0.0f;
    p_.schussImFeuerstoss = 0;
    p_.schussWunsch = 0;
    p_.unterlaufUhr = 0.0f;
    p_.patronenGeladen = 0;
    p_.pumpUhr = -1.0f;
    p_.sprintSchussPuffer = 0.0f;
    p_.atemWunsch = false;
}

void Spiel::bedieneWaffe(const Eingabe& e) {
    const WaffenWerte& w = waffe_;
    SpielerZustand& s = z_.spieler;
    WaffenZustand& wz = z_.waffe;
    wz.magazin = w.magazin;
    wz.unterlaufArt = static_cast<int>(w.unterlauf);
    wz.unterlaufMagazin = unterlaufMagazin();
    wz.muendungsfeuerStaerke = w.muendungsfeuerFaktor;
    if (w.unterlauf == UnterlaufArt::Keine) wz.unterlaufAktiv = false;
    // Ohne Feuermodus-Umbau schießt die Waffe so, wie sie gebaut ist: automatisch
    // (Sturmgewehr, MP) oder ein Schuss pro Klick (Pistole, Schrotflinte).
    const int grundModus = w.automatisch ? FEUERMODUS_AUTO : FEUERMODUS_EINZEL;
    if (!w.feuermodi) wz.feuermodus = grundModus;
    wz.klasse = static_cast<int>(w.klasse);

    const bool feuer = (e.tasten & TASTE_FEUERN) != 0;
    const bool feuerNeu = neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_FEUERN);
    const bool nachladenNeu = neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_NACHLADEN);
    const bool handlungsfaehig = this->handlungsfaehig();

    // Kampfmesser, Mörser-Zielgerät oder Sentry-Aufstell-Modus aktiv: kein Schießen, Nachladen, Zielen oder Laser.
    if (s.messerAusgeruestet || s.moerserZielt || s.ksGeschuetz.sentryVorschau) {
        p_.sprintSchussPuffer = 0.0f;
        p_.atemWunsch = false;
        s.atemHaelt = false;
        s.zielAnteil = naehere(s.zielAnteil, 0.0f, DT / std::max(w.zielzeit, 0.05f));
        if (p_.sprintet && handlungsfaehig) s.sprintAnteil = std::min(s.sprintAnteil + DT / 0.15f, 1.0f);
        else s.sprintAnteil = std::max(s.sprintAnteil - DT / 0.12f, 0.0f);
        wz.laedtNach = false;
        wz.nachladeAnteil = 0.0f;
        wz.pumpAnteil = 0.0f;
        wz.zweibeinAufgelegt = false;
        wz.zweibeinAnteil = naehere(wz.zweibeinAnteil, 0.0f, DT / 0.18f);
        wz.laserAn = false;
        wz.muendungsfeuer = std::max(wz.muendungsfeuer - DT / 0.05f, 0.0f);
        p_.schussUhr = std::max(p_.schussUhr - DT, 0.0f);
        p_.feuerRuhe += DT;
        p_.schussWunsch = 0;
        p_.pumpUhr = -1.0f;
        const float faktor = std::exp(-w.rueckstossErholung * DT);
        p_.rueckZielGier *= faktor;
        p_.rueckZielNeigung *= faktor;
        if (s.wackelGier != 0.0f || s.wackelNeigung != 0.0f) {
            s.rueckstossGier -= s.wackelGier;
            s.rueckstossNeigung -= s.wackelNeigung;
            s.wackelGier = s.wackelNeigung = 0.0f;
            p_.wackelStaerke = 0.0f;
        }
        const float folge = 1.0f - std::exp(-w.rueckstossTempo * DT);
        s.rueckstossGier += (p_.rueckZielGier - s.rueckstossGier) * folge;
        s.rueckstossNeigung += (p_.rueckZielNeigung - s.rueckstossNeigung) * folge;
        if (s.atemNot > 0.0f) s.atemNot = std::max(s.atemNot - DT, 0.0f);
        else s.atem = std::min(s.atem + DT / ATEM_ERHOLUNG, 1.0f);
        syncWaffenZustand();
        return;
    }

    // --- Feuermodus (Taste V, nur mit Feuermodus-Umbau) -------------------------
    if (neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_FEUERMODUS) && handlungsfaehig && w.feuermodi) {
        // Automatische Waffen: Vollautomatik, Feuerstoß, Einzelfeuer. Sonst (Pistole
        // mit Vollautomatik-Umbau): Einzelfeuer und Dauerfeuer.
        if (w.automatisch) wz.feuermodus = (wz.feuermodus + 1) % 3;
        else wz.feuermodus = wz.feuermodus == FEUERMODUS_EINZEL ? FEUERMODUS_AUTO : FEUERMODUS_EINZEL;
        p_.schussWunsch = 0;
        melde(EreignisArt::FeuermodusWechsel, auge());
    }
    // --- Unterlauf-Waffe (Taste X, nur mit Granatwerfer oder Unterlauf-Schrotflinte) ---
    if (neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_UNTERLAUF) && handlungsfaehig && !wz.laedtNach &&
        w.unterlauf != UnterlaufArt::Keine) {
        wz.unterlaufAktiv = !wz.unterlaufAktiv;
        p_.schussWunsch = 0;
        p_.unterlaufUhr = std::max(p_.unterlaufUhr, 0.25f); // kurzer Moment zum Umgreifen
        p_.schussUhr = std::max(p_.schussUhr, 0.25f);
        melde(EreignisArt::UnterlaufWechsel, auge());
    }

    // Im Sprint ist die Waffe gesenkt. Danach dauert es kurz bis zum ersten Schuss.
    if (p_.sprintet && handlungsfaehig) s.sprintAnteil = std::min(s.sprintAnteil + DT / 0.15f, 1.0f);
    else s.sprintAnteil = std::max(s.sprintAnteil - DT / std::max(w.sprintZuSchuss, 0.01f), 0.0f);

    // --- Nachladen (immer die Waffe, die gerade gewählt ist) -------------------
    // Schrotflinte (M4): Patrone für Patrone; die Nachladezeit gilt pro Patrone.
    const bool einzeln = w.einzelnNachladen;
    auto patronenDauer = [&]() {
        const float dauer = w.nachladezeit;
        return p_.patronenGeladen < w.schnellePatronen ? dauer * w.schnellesNachladenFaktor : dauer;
    };
    auto starteNachladen = [&]() {
        float dauer = w.nachladezeit;
        if (wz.unterlaufAktiv) {
            dauer = (w.unterlauf == UnterlaufArt::Granatwerfer ? werte_->granatwerfer.nachladezeit
                                                                : werte_->schrot.nachladezeit) *
                    perk_.nachladeFaktor;
        } else if (einzeln) {
            p_.patronenGeladen = 0;
            dauer = patronenDauer();
        } else {
            // Doppelmagazin: Beim 1., 3., 5. ... Nachladen steckt das zweite Magazin schon daneben.
            ++p_.nachladeZaehler;
            if (p_.nachladeZaehler % 2 == 1) dauer *= w.schnellesNachladenFaktor;
        }
        // Chambern (M5a): Aus leer muss erst eine Patrone ins Patronenlager; das dauert länger. Sonst steckt
        // noch eine im Lauf, und sie zählt mit (+1; nicht bei Revolver-Trommeln wie dem M32 GL).
        wz.chambernAnteil = 0.0f;
        p_.nachladenMitPatrone = !wz.unterlaufAktiv && !w.ohneKammer && wz.munition > 0;
        if (!wz.unterlaufAktiv && wz.munition == 0 && w.nachladenLeer > 0.0f) {
            wz.chambernAnteil = w.nachladenLeer / (dauer + w.nachladenLeer);
            dauer += w.nachladenLeer;
        }
        wz.laedtNach = true;
        wz.nachladeAnteil = 0.0f;
        wz.nachladeZeit = 0.0f;
        p_.nachladeRest = p_.nachladeDauer = std::max(dauer, 0.02f);
        p_.nachladeUnterlauf = wz.unterlaufAktiv;
        p_.schussWunsch = 0;
        p_.pumpUhr = -1.0f;
        wz.pumpAnteil = 0.0f;
        melde(EreignisArt::NachladenStart, auge());
    };
    // Ein Klick bricht das Nachladen der Schrotflinte ab, wenn schon eine Patrone drin ist (nicht beim [C]-Spezial-Magazin).
    if (wz.laedtNach && einzeln && !p_.nachladeUnterlauf && !feldNeuLaedtSpezial() && feuerNeu && wz.munition > 0) {
        wz.laedtNach = false;
        wz.nachladeAnteil = 0.0f;
        melde(EreignisArt::NachladenEnde, auge());
    }
    if (wz.laedtNach) wz.nachladeZeit += DT;
    if (wz.laedtNach && einzeln && !p_.nachladeUnterlauf && !feldNeuLaedtSpezial()) {
        p_.nachladeRest -= DT;
        const float anteilVorher = wz.nachladeAnteil;
        wz.nachladeAnteil = std::clamp(1.0f - p_.nachladeRest / p_.nachladeDauer, 0.0f, 1.0f);
        // Chambern der Schrotflinte (M5a): Nach der ersten Patrone aus leer wird einmal gepumpt (ohne Hülse).
        const float pumpMitte = 1.0f - 0.5f * wz.chambernAnteil;
        if (wz.chambernAnteil > 0.0f && anteilVorher < pumpMitte && wz.nachladeAnteil >= pumpMitte) {
            melde(EreignisArt::Pumpen, auge());
            ereignisse_.back().wert = 1; // 1 = Chambern: keine Hülse
        }
        if (s.tot) {
            wz.laedtNach = false;
            wz.nachladeAnteil = 0.0f;
        } else if (p_.nachladeRest <= 0.0f) {
            // Eine Patrone ist drin.
            ++wz.munition;
            if (wz.reserve > 0) --wz.reserve;
            ++p_.patronenGeladen;
            melde(EreignisArt::PatroneRein, auge());
            wz.chambernAnteil = 0.0f;
            // Röhre voll und eine im Lauf (M5a: +1; bei Revolver-Trommel ohne +1).
            const int maxEinzeln = w.magazin + (w.ohneKammer ? 0 : 1);
            if (wz.munition < maxEinzeln && wz.reserve != 0) {
                p_.nachladeRest = p_.nachladeDauer = std::max(patronenDauer(), 0.02f);
                wz.nachladeAnteil = 0.0f;
            } else {
                wz.laedtNach = false;
                wz.nachladeAnteil = 0.0f;
                melde(EreignisArt::NachladenEnde, auge());
            }
        }
    } else if (wz.laedtNach) {
        p_.nachladeRest -= DT;
        const float anteilVorher = wz.nachladeAnteil;
        wz.nachladeAnteil = std::clamp(1.0f - p_.nachladeRest / p_.nachladeDauer, 0.0f, 1.0f);
        // Chambern (M5a): Klang, wenn die Hand den Spannhebel bzw. Schlitten zurückzieht und wenn er vorschnellt
        // (zur selben Zeit wie die Bewegung in der Darstellung).
        if (wz.chambernAnteil > 0.0f && !p_.nachladeUnterlauf) {
            const float ab = 1.0f - wz.chambernAnteil;
            const float zurueck = ab + 0.30f * wz.chambernAnteil, vor = ab + 0.55f * wz.chambernAnteil;
            if (anteilVorher < zurueck && wz.nachladeAnteil >= zurueck) {
                melde(EreignisArt::Durchladen, auge());
                ereignisse_.back().wert = 0;
            }
            if (anteilVorher < vor && wz.nachladeAnteil >= vor) {
                melde(EreignisArt::Durchladen, auge());
                ereignisse_.back().wert = 1;
            }
        }
        if (p_.nachladeRest <= 0.0f || s.tot) {
            wz.laedtNach = false;
            wz.nachladeAnteil = 0.0f;
            if (!s.tot) {
                if (feldNeuLaedtSpezial()) {
                    // [C] Spezial-Magazin (Ammar, 29.11.2026): volles verstärktes Gratis-Magazin einsetzen.
                    feldNeuVollendeSpezialMagazin();
                } else {
                    // Aus der Reserve nachfüllen (-1 = unbegrenzt).
                    if (p_.nachladeUnterlauf) {
                        const int fehlt = wz.unterlaufMagazin - wz.unterlaufMunition;
                        const int nimmt = wz.unterlaufReserve < 0 ? fehlt : std::min(fehlt, wz.unterlaufReserve);
                        wz.unterlaufMunition += nimmt;
                        if (wz.unterlaufReserve >= 0) wz.unterlaufReserve -= nimmt;
                    } else {
                        // Steckte noch eine Patrone im Lauf, zählt sie mit (M5a: z. B. 30 + 1; bei Revolver-Trommel ohne +1).
                        const int fehlt = w.magazin + (!w.ohneKammer && p_.nachladenMitPatrone ? 1 : 0) - wz.munition;
                        const int nimmt = wz.reserve < 0 ? fehlt : std::min(fehlt, wz.reserve);
                        wz.munition += std::max(nimmt, 0);
                        if (wz.reserve >= 0) wz.reserve -= std::max(nimmt, 0);
                    }
                    wz.chambernAnteil = 0.0f;
                    melde(EreignisArt::NachladenEnde, auge());
                }
            }
        }
    }
    // Mit einer Patrone im Lauf passt eine mehr hinein (M5a: +1; bei Revolver-Trommel ohne +1).
    const bool magazinNichtVoll = wz.unterlaufAktiv
                                      ? wz.unterlaufMunition < wz.unterlaufMagazin
                                      : wz.munition < w.magazin + (!w.ohneKammer && (einzeln || wz.munition > 0) ? 1 : 0);
    // Ohne Reserve gibt es nichts nachzuladen (nur im Wellen-Modus).
    const bool reserveDa = wz.unterlaufAktiv ? wz.unterlaufReserve != 0 : wz.reserve != 0;
    // Die Schrotflinte lädt erst nach, wenn fertig gepumpt ist.
    const bool pumpFertig = !w.pumpe || wz.unterlaufAktiv || p_.schussUhr <= 0.0f;
    if (nachladenNeu && handlungsfaehig && !wz.laedtNach && magazinNichtVoll && reserveDa && pumpFertig) starteNachladen();

    // --- Zielen -------------------------------------------------------------
    const bool zielt = (e.tasten & TASTE_ZIELEN) && handlungsfaehig && !wz.laedtNach && s.sprintAnteil < 0.5f;
    s.zielAnteil = naehere(s.zielAnteil, zielt ? 1.0f : 0.0f, DT / w.zielzeit);

    // --- Zweibein: klappt von selbst aus, wenn man geduckt zielt oder beim
    //     Zielen eine Kante direkt vor sich hat (dann liegt die Waffe darauf). ---
    bool aufgelegt = false;
    if (w.zweibein && handlungsfaehig && s.amBoden && !s.rutscht && s.zielAnteil > 0.6f &&
        laenge(waagerecht(s.bewegt)) < 1.0f) {
        if (s.duckAnteil > 0.8f) {
            aufgelegt = true;
        } else {
            const Vec3 vorn{std::sin(s.gier), 0.0f, std::cos(s.gier)};
            const StrahlTreffer auflage = physik_.strahl(auge() + vorn * 0.75f, Vec3{0.0f, -1.0f, 0.0f}, 0.5f, true);
            aufgelegt = auflage.getroffen && auflage.normale.y > 0.7f && auflage.entfernung > 0.05f;
        }
    }
    if (aufgelegt && !wz.zweibeinAufgelegt) melde(EreignisArt::ZweibeinAuf, auge());
    wz.zweibeinAufgelegt = aufgelegt;
    wz.zweibeinAnteil = naehere(wz.zweibeinAnteil, aufgelegt ? 1.0f : 0.0f, DT / 0.18f);

    // --- Streuung -----------------------------------------------------------
    const float tempoAnteil = std::clamp(laenge(waagerecht(s.bewegt)) / werte_->spieler.laufTempo, 0.0f, 1.5f);
    const float huefte = w.streuungHuefte + w.streuungBewegung * tempoAnteil + (s.amBoden ? 0.0f : w.streuungLuft);
    // Engere ADS-Konvergenz: bereits bei 80 % Visier (Quickscope-Einrasten) volle Präzision.
    wz.streuungGrad = mische(huefte, w.streuungZiel, sanft(std::clamp(s.zielAnteil / 0.80f, 0.0f, 1.0f)));
    if (wz.unterlaufAktiv && w.unterlauf == UnterlaufArt::Schrotflinte) wz.streuungGrad = werte_->schrot.streuung;

    // --- Feuern -------------------------------------------------------------
    p_.flammenFeldSperre = std::max(p_.flammenFeldSperre - DT, 0.0f);
    float abstand = 60.0f / w.feuerrate;
    if (wz.feuermodus == FEUERMODUS_FEUERSTOSS) abstand /= std::max(w.feuerstossFeuerrateFaktor, 0.05f);
    const bool schussbereit = handlungsfaehig && !wz.laedtNach && s.sprintAnteil <= 0.001f;
    // Kurzer Sprint-zu-Schuss-Eingabepuffer (~0,10 s), damit schnelle Klicks aus dem Sprint nicht verfallen.
    p_.sprintSchussPuffer = std::max(p_.sprintSchussPuffer - DT, 0.0f);
    if (!handlungsfaehig || wz.laedtNach || s.tot) p_.sprintSchussPuffer = 0.0f;
    else if (feuerNeu && s.sprintAnteil > 0.001f && !wz.unterlaufAktiv) p_.sprintSchussPuffer = 0.10f;

    if (!wz.unterlaufAktiv) {
        // Vollautomatik: solange die Taste gehalten wird. Einzelfeuer: ein Schuss
        // pro Klick. Feuerstoß: drei Schüsse pro Klick, auch wenn man gleich loslässt.
        bool will = feuer || p_.sprintSchussPuffer > 0.0f;
        if (wz.feuermodus != FEUERMODUS_AUTO) {
            const bool darfPuffern = !w.pumpe || p_.schussUhr <= 0.15f;
            if (feuerNeu && p_.schussWunsch == 0 && handlungsfaehig && !wz.laedtNach && darfPuffern) {
                p_.schussWunsch = wz.feuermodus == FEUERMODUS_FEUERSTOSS ? 3 : 1;
            }
            if (!feuer && !schussbereit && p_.sprintSchussPuffer <= 0.0f) p_.schussWunsch = 0; // Klick im Sprint verfällt
            will = p_.schussWunsch > 0;
        }
        p_.schussUhr -= DT;
        if (!(will && schussbereit)) p_.schussUhr = std::max(p_.schussUhr, 0.0f);
        int schuesseJetzt = 0;
        while (will && schussbereit && p_.schussUhr <= 0.0f && wz.munition > 0) {
            // Der Schuss fällt irgendwo innerhalb dieses Takts; der Ton wird entsprechend verzögert.
            ++schuesseJetzt;
            schiesse(std::clamp(p_.schussUhr + DT, 0.0f, DT));
            p_.schussUhr += abstand;
            --wz.munition;
            if (w.klasse == WaffenKlasse::Scharfschuetze && wz.munition == 0) {
                // Leeres Sniper-Magazin: kein sinnloses Leerrepetieren, direkt bereit für zügiges Nachladen.
                p_.pumpUhr = -1.0f;
                wz.pumpAnteil = 0.0f;
                p_.schussUhr = 0.0f;
            }
            p_.sprintSchussPuffer = 0.0f;
            if (wz.feuermodus == FEUERMODUS_AUTO) {
                if (!feuer) will = false;
            } else if (--p_.schussWunsch <= 0) {
                will = false;
            }
        }
        if (wz.munition == 0) {
            p_.schussUhr = std::max(p_.schussUhr, 0.0f);
            p_.schussWunsch = 0;
        }
        p_.feuerRuhe += DT;
        if (handlungsfaehig && wz.munition == 0 && !wz.laedtNach && pumpFertig) {
            const float autoNachladePause = w.klasse == WaffenKlasse::Scharfschuetze ? 0.30f : 0.25f;
            if (feuerNeu && schuesseJetzt == 0) {
                melde(EreignisArt::LeerKlick, auge());
                if (reserveDa) starteNachladen();
            } else if (p_.feuerRuhe > autoNachladePause && reserveDa) {
                starteNachladen(); // leeres Magazin: von selbst nachladen
            }
        }
        // Schrotflinte (M4): nach dem Schuss wird gepumpt. Das dauert so lange wie
        // der Abstand zwischen zwei Schüssen (Feuerrate).
        if (w.pumpe && p_.pumpUhr >= 0.0f) {
            p_.pumpUhr += DT;
            const float phase = p_.pumpUhr / std::max(abstand, DT);
            if (!p_.pumpGemeldet && phase >= 0.2f) {
                p_.pumpGemeldet = true;
                melde(EreignisArt::Pumpen, auge());
            }
            wz.pumpAnteil = phase < 0.2f ? 0.0f : std::sin(PI * std::clamp((phase - 0.2f) / 0.75f, 0.0f, 1.0f));
            if (phase >= 0.95f) {
                p_.pumpUhr = -1.0f;
                wz.pumpAnteil = 0.0f;
            }
        } else {
            wz.pumpAnteil = 0.0f;
        }
    } else {
        // Unterlauf-Waffe: ein Schuss pro Klick.
        p_.schussUhr = std::max(p_.schussUhr - DT, 0.0f);
        p_.unterlaufUhr = std::max(p_.unterlaufUhr - DT, 0.0f);
        bool geschossen = false;
        if (feuerNeu && schussbereit && p_.unterlaufUhr <= 0.0f) {
            if (wz.unterlaufMunition > 0) {
                feuereUnterlauf(0.0f);
                --wz.unterlaufMunition;
                p_.unterlaufUhr = w.unterlauf == UnterlaufArt::Schrotflinte ? werte_->schrot.feuerabstand : 0.3f;
                geschossen = true;
            } else {
                melde(EreignisArt::LeerKlick, auge());
                if (reserveDa) starteNachladen();
            }
        }
        p_.feuerRuhe += DT;
        if (!geschossen && handlungsfaehig && wz.unterlaufMunition == 0 && !wz.laedtNach && p_.feuerRuhe > 0.4f && reserveDa) {
            starteNachladen(); // leer: von selbst nachladen
        }
    }

    // --- Rückstoß: Stoß kommt schnell an und erholt sich dann ---------------
    // (Bei langsam feuernden Waffen wie der Schrotflinte beginnt die Erholung
    // spätestens nach 0,18 s, nicht erst kurz vor dem nächsten Schuss.)
    if (p_.feuerRuhe > std::min(1.6f * abstand, 0.18f)) {
        const float faktor = std::exp(-w.rueckstossErholung * DT);
        p_.rueckZielGier *= faktor;
        p_.rueckZielNeigung *= faktor;
    }
    if (p_.feuerRuhe > 0.30f) p_.schussImFeuerstoss = 0; // das Muster beginnt wieder von vorn
    // Sniper-Einschub: Das Wackeln im Visier steckt in rueckstossGier/-Neigung. Erst herausnehmen, dann dem
    // Rückstoß folgen, dann das neue Wackeln wieder dazu. Ohne Wackeln (alle anderen Waffen) bleibt alles bitgleich.
    if (s.wackelGier != 0.0f || s.wackelNeigung != 0.0f) {
        s.rueckstossGier -= s.wackelGier;
        s.rueckstossNeigung -= s.wackelNeigung;
    }
    const float folge = 1.0f - std::exp(-w.rueckstossTempo * DT);
    s.rueckstossGier += (p_.rueckZielGier - s.rueckstossGier) * folge;
    s.rueckstossNeigung += (p_.rueckZielNeigung - s.rueckstossNeigung) * folge;
    bedieneWackeln(e, handlungsfaehig, aufgelegt);
    if (s.wackelGier != 0.0f || s.wackelNeigung != 0.0f) {
        s.rueckstossGier += s.wackelGier;
        s.rueckstossNeigung += s.wackelNeigung;
    }

    wz.muendungsfeuer = std::max(wz.muendungsfeuer - DT / 0.05f, 0.0f);

    // --- Laser: Wo trifft der Strahl auf? (Ammar, 23.11.2026: bleibt auch beim Sprinten an; bei EMP aus!) ---
    wz.laserAn = w.laser && !s.tot && !s.amBodenLiegt && !s.ausgeblutet && !s.klettert && s.empRest <= 0.0f &&
                 p_.messerZeit < 0.0f && s.granateInHand == 0 && s.plattenAnteil <= 0.0f && s.wurfAnteil <= 0.0f &&
                 p_.wechselZiel < 0;
    if (wz.laserAn) {
        const Vec3 richtung = blickrichtung(
            s.gier + s.rueckstossGier, std::clamp(s.neigung + s.rueckstossNeigung, -MAX_NEIGUNG, MAX_NEIGUNG));
        const StrahlTreffer treffer = physik_.strahl(auge(), richtung, 150.0f);
        wz.laserEnde = treffer.getroffen ? treffer.ort : auge() + richtung * 150.0f;
        // Steht ein Soldat oder eine Puppe im Strahl, endet der Punkt dort.
        float naechste = treffer.getroffen ? treffer.entfernung : 150.0f;
        for (const SoldatZustand& soldat : z_.soldaten) {
            if (!soldat.lebt) continue;
            const Vec3 mitte = soldat.figur.pos + Vec3{0.0f, 0.9f, 0.0f};
            const float entlang = skalar(mitte - auge(), richtung);
            if (entlang < -2.0f || entlang > naechste + 2.0f || laenge(mitte - (auge() + richtung * entlang)) > 2.0f) continue;
            for (const FigurTeil& teil : berechnePose(soldat.figur)) {
                if (teil.art == TeilArt::Waffe) continue;
                const float d = strahlTrifftQuader(auge(), richtung, teil.welt);
                if (d >= 0.0f && d < naechste) naechste = d;
            }
        }
        wz.laserEnde = auge() + richtung * naechste;
    }
    syncWaffenZustand();
}

// Sniper-Einschub (PLAN.md, „Festlegungen für den Sniper-Einschub“, Entscheidung 3): Durchs Visier einer Waffe mit
// `wackeln` schwankt das Bild leicht, im Stehen am meisten, geduckt halb so viel, mit aufgelegtem Zweibein fast
// gar nicht; Laufen verstärkt es. Ein neuer Druck auf Umschalt im Visier hält den Atem an: ATEM_DAUER Sekunden
// fast ruhig, danach ATEM_NOT Sekunden stärkeres Wackeln. Das Wackeln besteht aus festen Schwingungen (keine
// Zufallszahlen) und gilt nur für Waffen mit `wackeln` > 0; für alle anderen bleibt es genau 0.
void Spiel::bedieneWackeln(const Eingabe& e, bool handlungsfaehig, bool aufgelegt) {
    const WaffenWerte& w = waffe_;
    SpielerZustand& s = z_.spieler;
    const bool wackelt = w.wackeln > 0.0f;
    const bool imVisier = wackelt && handlungsfaehig && s.zielAnteil >= 0.45f && !s.tot;

    // Atem anhalten: neuer Druck auf Umschalt beim/im Zielen (ohne aktiven Vorwärtssprint) wird gemerkt,
    // sodass Atem-Anhalten nahtlos greift, sobald das Visier bei 45 % ist; schon vor dem Zielen gehaltenes
    // Umschalt (z. B. vom Sprinten) verbraucht weiter keine Luft.
    const bool sprintTaste = (e.tasten & TASTE_SPRINTEN) != 0;
    const bool zielenTaste = (e.tasten & TASTE_ZIELEN) != 0;
    if (neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_SPRINTEN) && zielenTaste && !p_.sprintet) {
        p_.atemWunsch = true;
    }
    if (!sprintTaste || !zielenTaste || p_.sprintet || s.tot || !handlungsfaehig) {
        p_.atemWunsch = false;
    }
    if (imVisier && !s.atemHaelt && s.atemNot <= 0.0f && s.atem > 0.2f && p_.atemWunsch) {
        s.atemHaelt = true;
        p_.atemWunsch = false;
        melde(EreignisArt::AtemAnhalten, auge());
    }
    if (s.atemHaelt && (!sprintTaste || !imVisier)) {
        s.atemHaelt = false;
        melde(EreignisArt::AtemAus, auge());
    }
    if (s.atemHaelt) {
        s.atem -= DT / ATEM_DAUER;
        if (s.atem <= 0.0f) {
            s.atem = 0.0f;
            s.atemHaelt = false;
            s.atemNot = ATEM_NOT;
            melde(EreignisArt::AtemAus, auge());
            ereignisse_.back().wert = 1; // 1 = keine Luft mehr: schweres Ausatmen
        }
    } else if (s.atemNot > 0.0f) {
        s.atemNot = std::max(s.atemNot - DT, 0.0f);
    } else {
        s.atem = std::min(s.atem + DT / ATEM_ERHOLUNG, 1.0f);
    }

    // Wie stark es gerade wackeln soll.
    float ziel = 0.0f;
    if (imVisier) {
        float faktor = mische(1.0f, 0.5f, s.duckAnteil);
        const float tempo = std::clamp(laenge(waagerecht(s.bewegt)) / werte_->spieler.laufTempo, 0.0f, 1.5f);
        faktor *= 1.0f + tempo;
        if (aufgelegt) faktor = 0.1f;
        if (s.atemHaelt) faktor *= 0.05f;
        else if (s.atemNot > 0.0f) faktor *= 2.0f;
        ziel = gradZuBogen(w.wackeln) * faktor * sanft(std::clamp((s.zielAnteil - 0.45f) / 0.55f, 0.0f, 1.0f));
    }
    if (!wackelt && p_.wackelStaerke == 0.0f) {
        s.wackelGier = s.wackelNeigung = 0.0f;
        return;
    }
    p_.wackelStaerke += (ziel - p_.wackelStaerke) * (1.0f - std::exp(-6.0f * DT));
    if (ziel == 0.0f && p_.wackelStaerke < 1.0e-6f) p_.wackelStaerke = 0.0f;
    p_.wackelZeit += DT;
    const float t = p_.wackelZeit;
    // Eine langsame, liegende Acht wie bei einem echten Schützen (etwa 0,2 bis 0,5 Schwingungen pro Sekunde).
    s.wackelGier = p_.wackelStaerke * (0.65f * std::sin(1.3f * t) + 0.35f * std::sin(2.9f * t + 1.7f));
    s.wackelNeigung = p_.wackelStaerke * 0.8f * (0.6f * std::sin(1.05f * t + 0.6f) + 0.4f * std::sin(2.3f * t + 2.4f));
    if (p_.wackelStaerke == 0.0f) s.wackelGier = s.wackelNeigung = 0.0f;
}

// In welchem Quader der Map liegt die Stelle `entfernung` auf dem Strahl?
// Liefert die Nummer des Quaders und wo der Strahl ein- und austritt, sonst -1.
int Spiel::findeBlock(Vec3 start, Vec3 richtung, float entfernung, float* eintritt, float* austritt) const {
    int bester = -1;
    float besterAbstand = 1.0e9f;
    for (std::size_t i = 0; i < karte_.bloecke.size(); ++i) {
        if (karte_.bloecke[i].art == BlockArt::Gelaender) continue;
        float ein = 0.0f, aus = 0.0f;
        if (!strahlDurchQuader(start, richtung, karte_.bloecke[i].lage(), &ein, &aus)) continue;
        if (ein - 0.01f > entfernung || entfernung + 0.002f > aus) continue;
        const float abstand = std::fabs(ein - entfernung);
        if (abstand < besterAbstand) {
            besterAbstand = abstand;
            bester = static_cast<int>(i);
            *eintritt = ein;
            *austritt = aus;
        }
    }
    return bester;
}

// Schildträger-Trefferzonen TEIL_SCHILD_PLATTE / TEIL_SCHILD_FENSTER kommen aus core/figures.h.

// Verfolgt eine Kugel bis zum ersten Soldaten oder bis zur Wand. Dünne Wände
// werden durchschlagen, wenn der Durchschlag reicht; dahinter zählt der Schaden
// nur noch anteilig. Liefert, wo die Kugel endet.
Vec3 Spiel::verfolgeKugel(Vec3 start, Vec3 richtung, const KugelWerte& k, float versatz) {
    float ab = 0.0f;           // bis hierhin ist die Kugel schon geflogen
    float faktor = 1.0f;       // Schaden nach durchschlagenen Wänden (und durchschossenen Gegnern)
    float rest = k.durchschlag; // so viel Wand schafft sie noch
    bool durchWand = false;    // hat schon eine Wand durchschlagen (Medaille „Wandkill“, M5a)
    // Sniper-Einschub: Gegner, durch die die Kugel schon hindurchgegangen ist (höchstens durchschussGegner).
    std::array<int, 6> durchschossen{};
    int anzahlDurch = 0;
    for (int runde = 0; runde < 4 + k.durchschussGegner; ++runde) {
        const Vec3 von = start + richtung * ab;

        // Welcher Soldat (und welches seiner Teile) liegt als Erstes in der Schussbahn?
        int besterSoldat = -1, bestesTeil = -1;
        float besteEntfernung = SCHUSS_REICHWEITE;
        for (std::size_t i = 0; i < z_.soldaten.size(); ++i) {
            const SoldatZustand& soldat = z_.soldaten[i];
            if (!soldat.lebt) continue;
            if (std::find(durchschossen.begin(), durchschossen.begin() + anzahlDurch, static_cast<int>(i)) !=
                durchschossen.begin() + anzahlDurch) {
                continue;
            }
            // Grobe Vorauswahl: Die Schussbahn muss nah an der Figur vorbeiführen (skaliert für 5,5-m-VEX-Giganten).
            const bool istVex = soldat.typ == GegnerTyp::KommandantVex;
            const float vexSkala = istVex ? std::max(1.0f, soldat.figur.fuelle) : 1.0f;
            const Vec3 mitte = soldat.figur.pos + Vec3{0.0f, istVex ? (1.05f * vexSkala) : 0.9f, 0.0f};
            const float breitRadius = istVex ? (2.2f * vexSkala) : 2.0f;
            const float entlang = skalar(mitte - von, richtung);
            if (entlang < -breitRadius || laenge(mitte - (von + richtung * entlang)) > breitRadius) continue;

            const FigurPose pose = berechnePose(soldat.figur);
            // Der Helm des Juggernauts ist ein großer Kasten um den Kopf. Ist er weggeschossen, gibt es dort
            // nichts mehr zu treffen: Dann zählt nur noch der Kopf selbst (wie man ihn sieht).
            const bool helmWeg = soldat.typ == GegnerTyp::Juggernaut && !soldat.helm;
            for (int t = 0; t < TEILE_PRO_FIGUR; ++t) {
                if (pose[static_cast<std::size_t>(t)].art == TeilArt::Waffe) continue;
                if (helmWeg && pose[static_cast<std::size_t>(t)].art == TeilArt::Helm) continue;
                float d = strahlTrifftQuader(von, richtung, trefferQuader(pose[static_cast<std::size_t>(t)]));
                if (d < 0.0f) continue;
                d += ab;
                if (d < besteEntfernung) {
                    besteEntfernung = d;
                    besterSoldat = static_cast<int>(i);
                    bestesTeil = t;
                }
            }
            // Schildträger (Breacher): Stahlplatte (4 Rahmen-Quader) + zerstörbares Glas-Sichtfenster.
            // Liegt ein Schild-Treffer vor dem Körper, fängt der Schild die Kugel ab; ist das Fenster zerbrochen,
            // fliegt die Kugel durch den Ausschnitt direkt auf den Kopf.
            if (soldat.typ == GegnerTyp::Schildtraeger) {
                const SchildGeometrie sg = berechneSchild(soldat.figur, soldat.schildOffen);
                const Mat4 platten[4] = {sg.platteUnten, sg.platteOben, sg.platteLinks, sg.platteRechts};
                for (const Mat4& p : platten) {
                    float d = strahlTrifftQuader(von, richtung, p);
                    if (d < 0.0f) continue;
                    d += ab;
                    if (d < besteEntfernung) {
                        besteEntfernung = d;
                        besterSoldat = static_cast<int>(i);
                        bestesTeil = TEIL_SCHILD_PLATTE;
                    }
                }
                if (soldat.schildFenster) {
                    float d = strahlTrifftQuader(von, richtung, sg.fenster);
                    if (d >= 0.0f && d + ab < besteEntfernung) {
                        besteEntfernung = d + ab;
                        besterSoldat = static_cast<int>(i);
                        bestesTeil = TEIL_SCHILD_FENSTER;
                    }
                }
            }
            // Pyromane (Phase 1 Boss): Kraftstofftank auf dem Rücken (eigene Schwachstellen-Hitbox).
            if (soldat.typ == GegnerTyp::Pyromane && soldat.tankIntakt) {
                const PyroTankGeometrie tg = berechnePyroTank(soldat.figur);
                const float d = strahlTrifftQuader(von, richtung, tg.quader);
                if (d >= 0.0f && d + ab < besteEntfernung) {
                    besteEntfernung = d + ab;
                    besterSoldat = static_cast<int>(i);
                    bestesTeil = TEIL_PYRO_TANK;
                }
            }
            // Techniker (Phase 1 Boss): schwebende Schutz-Drohne über der Schulter (eigene abschießbare Hitbox).
            if (soldat.typ == GegnerTyp::Techniker && soldat.drohneAktiv) {
                const DrohneGeometrie dg = berechneTechnikerDrohne(soldat.figur);
                const float d = strahlTrifftQuader(von, richtung, dg.quader);
                if (d >= 0.0f && d + ab < besteEntfernung) {
                    besteEntfernung = d + ab;
                    besterSoldat = static_cast<int>(i);
                    bestesTeil = TEIL_TECHNIKER_DROHNE;
                }
            }
            // Kommandant VEX (Phase 2 BIG BOSS): 4 zerstörbare Exo-Module (eigene OBB-Trefferzonen).
            if (istVex) {
                const std::uint8_t maske = vexModulMaskeFuer(i);
                auto pruefeVexModul = [&](std::uint8_t bit, int teilId, const VexModulGeometrie& geom) {
                    if ((maske & bit) == 0) return;
                    const float d = strahlTrifftQuader(von, richtung, geom.quader);
                    if (d >= 0.0f && d + ab < besteEntfernung) {
                        besteEntfernung = d + ab;
                        besterSoldat = static_cast<int>(i);
                        bestesTeil = teilId;
                    }
                };
                pruefeVexModul(0x01u, TEIL_VEX_RAKETENWERFER, berechneVexRaketenwerfer(soldat.figur));
                pruefeVexModul(0x02u, TEIL_VEX_MODUL_LINKS, berechneVexEnergieModul(soldat.figur, true));
                pruefeVexModul(0x04u, TEIL_VEX_MODUL_RECHTS, berechneVexEnergieModul(soldat.figur, false));
                pruefeVexModul(0x08u, TEIL_VEX_PANZERUNG, berechneVexPanzerung(soldat.figur));
            }
        }

        const StrahlTreffer wand = physik_.strahl(von, richtung, SCHUSS_REICHWEITE - ab);
        const float wandEntfernung = wand.getroffen ? ab + wand.entfernung : SCHUSS_REICHWEITE;
        // Hardcore-Koop Friendly Fire: prüfen, ob ein anderer stehender Mitspieler in der Schussbahn liegt.
        int ffPlatz = -1, ffTeil = -1;
        float ffEntfernung = SCHUSS_REICHWEITE;
        if (istFriendlyFireAktiv()) {
            const float dFf = strahlTrifftMitspieler(von, richtung, SCHUSS_REICHWEITE - ab, aktiverSpieler_, &ffPlatz, &ffTeil);
            if (ffPlatz >= 0 && dFf >= 0.0f) ffEntfernung = ab + dFf;
        }
        // Rote Fässer (M3): Ein Treffer zählt, wenn das Fass vor Wand, Gegner und Mitspieler liegt.
        if (!z_.faesser.empty()) {
            int fass = -1;
            const float d = strahlTrifftFass(von, richtung, SCHUSS_REICHWEITE - ab, &fass);
            if (fass >= 0 && ab + d <= wandEntfernung + 0.02f && (besterSoldat < 0 || ab + d < besteEntfernung) &&
                (ffPlatz < 0 || ab + d < ffEntfernung)) {
                const Vec3 ort = start + richtung * (ab + d);
                meldeEinschlag(EreignisArt::Einschlag, ort, {}, richtung, 0.8f, versatz); // Fass: keine Fläche der Map
                schadeFass(static_cast<std::size_t>(fass), k.schaden * faktor);
                return ort;
            }
        }
        // Techniker Sentry Guns (Phase 1 Boss): zerstörbar durch Spieler-Beschuss.
        if (!z_.sentries.empty()) {
            int sentry = -1;
            const float d = strahlTrifftSentry(von, richtung, SCHUSS_REICHWEITE - ab, &sentry);
            if (sentry >= 0 && ab + d <= wandEntfernung + 0.02f && (besterSoldat < 0 || ab + d < besteEntfernung) &&
                (ffPlatz < 0 || ab + d < ffEntfernung)) {
                const Vec3 ort = start + richtung * (ab + d);
                schadeSentry(static_cast<std::size_t>(sentry), k.schaden * faktor, ort, richtung);
                return ort;
            }
        }
        // Hardcore-Koop Friendly Fire: trifft den Mitspieler, falls er vor Wand und Gegner liegt (stoppt die Kugel).
        if (ffPlatz >= 0 && ffEntfernung < wandEntfernung && (besterSoldat < 0 || ffEntfernung < besteEntfernung)) {
            const TeilArt art = static_cast<TeilArt>(ffTeil);
            const bool kopf = art == TeilArt::Kopf || art == TeilArt::Helm;
            const bool koerper = art == TeilArt::Brust || art == TeilArt::Huefte;
            const float zone = kopf ? k.kopfFaktor : (koerper ? k.koerperFaktor : k.gliederFaktor);
            float abfall = 1.0f;
            if (ffEntfernung >= k.reichweiteMin) abfall = k.schadenMinFaktor;
            else if (ffEntfernung > k.reichweiteVoll) {
                abfall = mische(1.0f, k.schadenMinFaktor,
                                (ffEntfernung - k.reichweiteVoll) / std::max(k.reichweiteMin - k.reichweiteVoll, 0.01f));
            }
            const Vec3 trefferOrt = start + richtung * ffEntfernung;
            schadeMitspielerFriendlyFire(ffPlatz, k.schaden * zone * abfall * faktor, start, trefferOrt, kopf);
            return trefferOrt;
        }
        if (besterSoldat >= 0 && besteEntfernung < wandEntfernung) {
            kugelDurchWand_ = durchWand;
            treffeSoldat(static_cast<std::size_t>(besterSoldat), bestesTeil, besteEntfernung, richtung, k, faktor);
            kugelDurchWand_ = false;
            // Stahlplatte/Fenster, Rückentank, Schutz-Drohne & VEX-Module stoppen die Kugel (kein Durchschuss dahinter).
            if (bestesTeil == TEIL_SCHILD_PLATTE || bestesTeil == TEIL_SCHILD_FENSTER ||
                bestesTeil == TEIL_PYRO_TANK || bestesTeil == TEIL_TECHNIKER_DROHNE ||
                (bestesTeil >= TEIL_VEX_RAKETENWERFER && bestesTeil <= TEIL_VEX_PANZERUNG)) {
                return start + richtung * besteEntfernung;
            }
            // Sniper-Einschub: Die Kugel geht durch den Gegner hindurch und fliegt mit weniger Schaden weiter.
            if (anzahlDurch < k.durchschussGegner && anzahlDurch < static_cast<int>(durchschossen.size())) {
                durchschossen[static_cast<std::size_t>(anzahlDurch++)] = besterSoldat;
                faktor *= k.durchschussFaktor;
                ab = besteEntfernung + 0.01f;
                continue;
            }
            return start + richtung * besteEntfernung;
        }
        if (!wand.getroffen) return start + richtung * SCHUSS_REICHWEITE;

        meldeEinschlag(EreignisArt::Einschlag, wand.ort, wand.normale, richtung, 1.0f, versatz);
        float eintritt = 0.0f, austritt = 0.0f;
        const int block = findeBlock(start, richtung, wandEntfernung, &eintritt, &austritt);
        if (block >= 0) {
            const BlockArt art = karte_.bloecke[static_cast<std::size_t>(block)].art;
            if (art == BlockArt::Zielscheibe || art == BlockArt::Zielwand) {
                z_.marken.push_back({wand.ort, wand.normale});
                if (z_.marken.size() > MAX_EINSCHUSSMARKEN) z_.marken.erase(z_.marken.begin());
            }
        }
        const float dicke = austritt - eintritt;
        if (block < 0 || rest <= 0.0f || dicke > rest) return wand.ort;

        // Durchschlagen: hinter der Wand weiterfliegen, mit weniger Schaden.
        // Die Darstellung zeigt dort ein Austrittsloch (M5).
        meldeEinschlag(EreignisArt::Austritt, start + richtung * austritt, {}, richtung, 1.0f, versatz);
        durchWand = true;
        rest -= dicke;
        faktor *= waffe_.durchschlagSchadenFaktor;
        ab = austritt + 0.005f;
    }
    return start + richtung * ab;
}

void Spiel::schiesse(float versatz) {
    const WaffenWerte& w = waffe_;
    SpielerZustand& s = z_.spieler;
    WaffenZustand& wz = z_.waffe;
    p_.trefferImSchuss = false;
    const QuellenWahl quelle(quelle_, {KillQuelle::Waffe, static_cast<int>(w.klasse)});
    const int killsVorher = z_.anzeige.kills; // Medaille „Kollateral“ (M5a)

    // Richtung: Blick plus Rückstoß plus zufällige Streuung im Kegel.
    const float streuung = gradZuBogen(wz.streuungGrad) * std::sqrt(zufall_.einheit());
    const float um = 2.0f * PI * zufall_.einheit();
    const float gier = s.gier + s.rueckstossGier + streuung * std::cos(um);
    const float neigung = std::clamp(s.neigung + s.rueckstossNeigung + streuung * std::sin(um), -MAX_NEIGUNG, MAX_NEIGUNG);
    const Vec3 richtung = blickrichtung(gier, neigung);
    const Vec3 start = auge();
    const Vec3 rechts{-std::cos(s.gier), 0.0f, std::sin(s.gier)};
    const float huefte = 1.0f - sanft(s.zielAnteil);

    if (w.klasse == WaffenKlasse::Flammenwerfer) {
        schiesseFlammenwerfer(start, richtung, versatz);
        if (z_.anzeige.kills - killsVorher >= 2) vergibMedaille(Medaille::Kollateral);
    } else if (w.projektil) {
        // Eigenständige Projektilwaffe: M32 GL (Granate) oder Taktische Armbrust (Bolzen).
        Granate g;
        g.ort = start + richtung * 0.28f;
        const StrahlTreffer wand = physik_.strahl(start, richtung, 0.35f);
        if (wand.getroffen) g.ort = start;
        g.tempo = richtung * w.projektilTempo;
        g.art = w.projektilWirkung == ProjektilWirkung::Explosion ? GRANATE_WERFER : GRANATE_BOLZEN;
        g.waffe = static_cast<int>(w.klasse);
        g.besitzer = static_cast<std::int8_t>(aktiverSpieler_);
        g.schaden = w.schaden;
        g.radius = w.explosionsRadius;
        g.schwerkraft = w.projektilSchwerkraft;
        g.eigenschadenFaktor = w.eigenschadenFaktor;
        g.brandSchaden = w.brandSchadenProSekunde;
        g.brandDauer = w.brandDauer;
        g.schadenGepanzertFaktor = w.schadenGepanzertFaktor;
        g.schadenUngepanzertFaktor = w.schadenUngepanzertFaktor;
        g.bolzenWirkung = static_cast<std::uint8_t>(w.projektilWirkung);
        g.kopfFaktor = w.kopfFaktor;
        g.koerperFaktor = w.koerperFaktor;
        g.gliederFaktor = w.gliederFaktor;
        g.helmDurchschlag = w.helmDurchschlag;
        g.zuender = w.projektilZuender;
        z_.granaten.push_back(g);
    } else {
        KugelWerte k;
        k.schaden = w.schaden;
        k.kopfFaktor = w.kopfFaktor;
        k.koerperFaktor = w.koerperFaktor;
        k.gliederFaktor = w.gliederFaktor;
        k.reichweiteVoll = w.reichweiteVoll;
        k.reichweiteMin = w.reichweiteMin;
        k.schadenMinFaktor = w.schadenMinFaktor;
        k.durchschlag = w.durchschlag;
        k.munitionGilt = true;
        feldNeuKugel(k); // Grundgerüst 29.11.2026 (Gruppe „feld“): Spezial-Magazin
        if (w.kugeln <= 1) {
            k.durchschussGegner = w.durchschussGegner; // Sniper-Einschub
            k.durchschussFaktor = w.durchschussFaktor;
            const Vec3 ende = verfolgeKugel(start, richtung, k, versatz);
            // Leuchtspur ab der Mündung (aus der Hüfte etwas rechts unten).
            if (w.leuchtspur) {
                const Vec3 muendung = start + richtung * 0.9f + rechts * (0.11f * huefte) + Vec3{0.0f, -0.05f - 0.07f * huefte, 0.0f};
                z_.spuren.push_back({muendung, ende, 0.0f, true});
            }
        } else {
            // Schrotflinte (M4): viele Kugeln, die im Kegel um die Schussrichtung auseinandergehen.
            k.wurf = SCHROT_WURF;
            const float kegel = gradZuBogen(w.schrotStreuung);
            for (int i = 0; i < w.kugeln; ++i) {
                const float weit = kegel * std::sqrt(zufall_.einheit());
                const float rund = 2.0f * PI * zufall_.einheit();
                const Vec3 r = blickrichtung(gier + weit * std::cos(rund),
                                             std::clamp(neigung + weit * std::sin(rund), -MAX_NEIGUNG, MAX_NEIGUNG));
                const Vec3 ende = verfolgeKugel(start, r, k, versatz);
                if (w.leuchtspur) {
                    const Vec3 muendung = start + r * 0.9f + rechts * (0.11f * huefte) + Vec3{0.0f, -0.05f - 0.07f * huefte, 0.0f};
                    z_.spuren.push_back({muendung, ende, 0.0f, true});
                }
            }
        }
        if (z_.anzeige.kills - killsVorher >= 2) vergibMedaille(Medaille::Kollateral);
    }
    if (w.pumpe) {
        p_.pumpUhr = 0.0f;
        p_.pumpGemeldet = false;
    }

    // Rückstoß nach dem festen Muster. Mit aufgelegtem Zweibein bleibt fast nichts übrig.
    const std::vector<RueckstossSchritt>& muster = w.rueckstossMuster;
    if (!muster.empty()) {
        const int anzahl = static_cast<int>(muster.size());
        int i = p_.schussImFeuerstoss;
        if (i >= anzahl) {
            const int schleife = std::min(4, anzahl); // die letzten Einträge wiederholen sich
            i = anzahl - schleife + (i - anzahl) % schleife;
        }
        const float faktor = mische(1.0f, w.rueckstossZielFaktor, s.zielAnteil) * (wz.zweibeinAufgelegt ? w.zweibeinFaktor : 1.0f);
        p_.rueckZielNeigung += gradZuBogen(w.rueckstossHoch * muster[static_cast<std::size_t>(i)].hoch) * faktor;
        p_.rueckZielGier -= gradZuBogen(w.rueckstossSeite * muster[static_cast<std::size_t>(i)].seite) * faktor;
    }
    ++p_.schussImFeuerstoss;
    p_.feuerRuhe = 0.0f;

    wz.muendungsfeuer = 1.0f;
    ++wz.schussNummer;
    z_.ansicht.waffenRuck = std::min(z_.ansicht.waffenRuck + 1.0f, 1.6f);
    z_.ansicht.kameraRuck = std::min(z_.ansicht.kameraRuck + w.kameraRuck, 2.5f * std::max(w.kameraRuck, 0.01f));
    z_.ansicht.kameraRolle += ((wz.schussNummer & 1) ? 0.6f : -0.6f) * w.kameraRuck;
    if (w.projektil && w.projektilWirkung == ProjektilWirkung::Explosion) melde(EreignisArt::GranatAbschuss, start, 1.0f, versatz);
    else melde(w.schalldaempfer ? EreignisArt::SchussGedaempft : EreignisArt::Schuss, start, 1.0f, versatz);
    // Gegner hören den Schuss; der Schalldämpfer macht die Hörweite klein (M3).
    geraeusch(s.ort, werte_->wahrnehmung.hoerweiteSchuss * w.lautstaerke, true);
    ++z_.wellen.schuesse;
    // M5d, Schritt 16: Schüsse je Waffe (Statistik; keine Regel).
    if (const int klasse = static_cast<int>(w.klasse); klasse >= 0 && klasse < WAFFEN_ZAEHLER) {
        ++z_.anzeige.waffen[static_cast<std::size_t>(klasse)].schuesse;
    }
}

// Schuss aus der Unterlauf-Waffe: Granate (fliegt im Bogen) oder Schrot (viele Kugeln).
void Spiel::feuereUnterlauf(float versatz) {
    SpielerZustand& s = z_.spieler;
    WaffenZustand& wz = z_.waffe;
    const QuellenWahl quelle(quelle_, {KillQuelle::Waffe, static_cast<int>(waffe_.klasse)});
    const Vec3 start = auge();
    const float gier = s.gier + s.rueckstossGier;
    const float neigung = std::clamp(s.neigung + s.rueckstossNeigung, -MAX_NEIGUNG, MAX_NEIGUNG);
    float ruck = 0.0f;

    if (waffe_.unterlauf == UnterlaufArt::Granatwerfer) {
        const GranatwerferWerte& g = werte_->granatwerfer;
        z_.granaten.push_back({start, blickrichtung(gier, neigung) * g.tempo, 0.0f});
        z_.granaten.back().waffe = static_cast<int>(waffe_.klasse); // Kills zählen für diese Waffe (M4b)
        z_.granaten.back().besitzer = static_cast<std::int8_t>(aktiverSpieler_);
        z_.granaten.back().unterlauf = true;
        ruck = g.rueckstossHoch;
        melde(EreignisArt::GranatAbschuss, start, 1.0f, versatz);
    } else {
        const SchrotWerte& sch = werte_->schrot;
        KugelWerte k;
        k.schaden = sch.schaden;
        k.kopfFaktor = k.koerperFaktor = k.gliederFaktor = 1.0f; // Schrot: jede Kugel zählt gleich
        k.reichweiteVoll = sch.reichweiteVoll;
        k.reichweiteMin = sch.reichweiteMin;
        k.schadenMinFaktor = sch.schadenMinFaktor;
        k.wurf = SCHROT_WURF;
        const Vec3 rechts{-std::cos(s.gier), 0.0f, std::sin(s.gier)};
        const int killsVorher = z_.anzeige.kills; // Medaille „Kollateral“ (M5a)
        schussUnterlauf_ = true;
        for (int i = 0; i < sch.kugeln; ++i) {
            const float streuung = gradZuBogen(sch.streuung) * std::sqrt(zufall_.einheit());
            const float um = 2.0f * PI * zufall_.einheit();
            const Vec3 richtung = blickrichtung(
                gier + streuung * std::cos(um), std::clamp(neigung + streuung * std::sin(um), -MAX_NEIGUNG, MAX_NEIGUNG));
            const Vec3 ende = verfolgeKugel(start, richtung, k, versatz);
            z_.spuren.push_back({start + richtung * 0.9f + rechts * 0.08f + Vec3{0.0f, -0.12f, 0.0f}, ende, 0.0f, true});
        }
        schussUnterlauf_ = false;
        if (z_.anzeige.kills - killsVorher >= 2) vergibMedaille(Medaille::Kollateral);
        ruck = sch.rueckstossHoch;
        wz.muendungsfeuer = 1.0f;
        wz.muendungsfeuerStaerke = 1.0f;
        melde(EreignisArt::SchrotSchuss, start, 1.0f, versatz);
    }

    p_.rueckZielNeigung += gradZuBogen(ruck) * mische(1.0f, waffe_.rueckstossZielFaktor, s.zielAnteil);
    geraeusch(s.ort, werte_->wahrnehmung.hoerweiteSchuss, true);
    p_.feuerRuhe = 0.0f;
    ++wz.schussNummer;
    z_.ansicht.waffenRuck = 1.6f;
    z_.ansicht.kameraRuck = std::min(z_.ansicht.kameraRuck + 2.0f * waffe_.kameraRuck, 3.0f * std::max(waffe_.kameraRuck, 0.01f));
}


void Spiel::helmFliegtWeg(std::size_t nummer, Vec3 ort, Vec3 richtung) {
    z_.soldaten[nummer].helm = false;
    FliegenderHelm helm;
    helm.ort = ort;
    helm.tempo = richtung * 4.0f + Vec3{zufall_.bereich(-1.0f, 1.0f), 4.5f, zufall_.bereich(-1.0f, 1.0f)};
    helm.drehTempo = zufall_.bereich(8.0f, 14.0f);
    z_.helme.push_back(helm);
    melde(EreignisArt::HelmAb, ort);
}

// Rechnet den Schaden einer Kugel aus (Trefferzone, Entfernung, Panzerung,
// Munition) und fügt ihn zu.
void Spiel::treffeSoldat(std::size_t nummer, int teil, float entfernung, Vec3 richtung, const KugelWerte& k, float faktor) {
    const WaffenWerte& w = waffe_;
    const SoldatZustand& soldat = z_.soldaten[nummer];

    const TeilArt art = static_cast<TeilArt>(teil);
    const bool kopf = art == TeilArt::Kopf || art == TeilArt::Helm;
    const bool koerper = art == TeilArt::Brust || art == TeilArt::Huefte;
    const float zone = kopf ? k.kopfFaktor : (koerper ? k.koerperFaktor : k.gliederFaktor);

    // Auf große Entfernung fällt der Schaden ab.
    float abfall = 1.0f;
    if (entfernung >= k.reichweiteMin) abfall = k.schadenMinFaktor;
    else if (entfernung > k.reichweiteVoll) {
        abfall = mische(1.0f, k.schadenMinFaktor, (entfernung - k.reichweiteVoll) / (k.reichweiteMin - k.reichweiteVoll));
    }

    if (k.munitionGilt && !p_.trefferImSchuss) {
        ++z_.wellen.treffer;
        p_.trefferImSchuss = true;
        // M5d, Schritt 16: Treffer je Waffe (Statistik; keine Regel).
        if (const int klasse = static_cast<int>(w.klasse); klasse >= 0 && klasse < WAFFEN_ZAEHLER) {
            ++z_.anzeige.waffen[static_cast<std::size_t>(klasse)].treffer;
        }
    }
    // M5d, Schritt 16: der weiteste Treffer der Runde (Übungspuppen zählen nicht).
    if (!soldat.puppe) z_.anzeige.laengsterTreffer = std::max(z_.anzeige.laengsterTreffer, entfernung);
    const Vec3 ort = auge() + richtung * entfernung;

    // Schildträger (Breacher): Ballistische Schildplatte und zerstörbares Glas-Sichtfenster.
    if (teil == TEIL_SCHILD_PLATTE) {
        SoldatIntern& intern = soldaten_[nummer];
        intern.alarm = 3.0f;
        z_.soldaten[nummer].trefferBlitz = 0.4f;
        z_.anzeige.trefferMarke = 1.0f;
        z_.anzeige.trefferMarkeKopf = false;
        z_.anzeige.trefferMarkeKill = false;
        z_.anzeige.trefferMarkePanzer = true;
        melde(EreignisArt::SchildTreffer, ort);
        if (karte_.wellen) beginneKampf(nummer, false);
        // Starke panzerbrechende Munition richtet reduzierten Schaden durch die Platte an; normale Kugeln prallen komplett ab.
        const bool starkAp = k.munitionGilt && (w.helmDurchschlag || w.schadenGepanzertFaktor > 1.05f);
        if (starkAp && werte_->schildtraeger.schildApFaktor > 0.0f) {
            const float apSchaden =
                k.schaden * k.koerperFaktor * abfall * faktor * werte_->schildtraeger.schildApFaktor * w.schadenGepanzertFaktor;
            schadeSoldat(nummer, apSchaden, static_cast<int>(TeilArt::Brust), ort, richtung * (KUGEL_STOSS * k.wurf * 0.45f),
                         TrefferArt::Kugel, true);
        } else {
            zeigeTreffer(nummer, static_cast<int>(TeilArt::Brust), ort, richtung * (KUGEL_STOSS * k.wurf * 0.35f), true, false);
            if (!ereignisse_.empty() && ereignisse_.back().art == EreignisArt::GegnerTreffer) {
                ereignisse_.back().wert |= 16; // geblockt: Metallfunken, aber kein Schmerzlaut
            }
        }
        return;
    }
    if (teil == TEIL_SCHILD_FENSTER) {
        SoldatIntern& intern = soldaten_[nummer];
        const float gegenPanzer = k.munitionGilt ? w.schadenGepanzertFaktor : 1.0f;
        intern.alarm = 3.0f;
        if (karte_.wellen) beginneKampf(nummer, false);
        // Schwerer Helm-Durchschlag (z. B. L115A3 AP): durchschlägt das Glas sofort und trifft den Kopf dahinter.
        if (k.munitionGilt && w.helmDurchschlag) {
            intern.fensterRest = 0.0f;
            z_.soldaten[nummer].schildFenster = false;
            melde(EreignisArt::SchildFensterTreffer, ort);
            ereignisse_.back().wert = 1;
            schadeSoldat(nummer, k.schaden * k.kopfFaktor * abfall * faktor * w.schadenUngepanzertFaktor,
                         static_cast<int>(TeilArt::Kopf), ort, richtung * (KUGEL_STOSS * k.wurf), TrefferArt::Kugel, false);
            return;
        }
        const float hcFaktor = (z_.wellen.hardcore && !soldat.puppe) ? werte_->hardcore.spielerSchadenFaktor : 1.0f;
        intern.fensterRest -= k.schaden * abfall * faktor * gegenPanzer * hcFaktor;
        const bool zerbrochen = intern.fensterRest <= 0.0f;
        if (zerbrochen) {
            intern.fensterRest = 0.0f;
            z_.soldaten[nummer].schildFenster = false;
        }
        z_.soldaten[nummer].trefferBlitz = 1.0f;
        z_.anzeige.trefferMarke = 1.0f;
        z_.anzeige.trefferMarkeKopf = false;
        z_.anzeige.trefferMarkeKill = false;
        z_.anzeige.trefferMarkePanzer = true;
        melde(EreignisArt::SchildFensterTreffer, ort);
        ereignisse_.back().wert = zerbrochen ? 1 : 0;
        zeigeTreffer(nummer, static_cast<int>(TeilArt::Kopf), ort, richtung * (KUGEL_STOSS * k.wurf * 0.45f), true, true);
        if (!zerbrochen && !ereignisse_.empty() && ereignisse_.back().art == EreignisArt::GegnerTreffer) {
            ereignisse_.back().wert |= 16; // Glas fängt den Treffer noch ab: Funken, kein Schmerzlaut
        }
        return;
    }
    if (teil == TEIL_PYRO_TANK) {
        const float gegenPanzer = k.munitionGilt ? w.schadenGepanzertFaktor : 1.0f;
        treffePyroTank(nummer, k.schaden * abfall * faktor * gegenPanzer, ort, richtung);
        return;
    }
    if (teil == TEIL_TECHNIKER_DROHNE) {
        const float gegenPanzer = k.munitionGilt ? w.schadenGepanzertFaktor : 1.0f;
        treffeTechnikerDrohne(nummer, k.schaden * abfall * faktor * gegenPanzer, ort, richtung);
        return;
    }
    if (teil >= TEIL_VEX_RAKETENWERFER && teil <= TEIL_VEX_PANZERUNG) {
        const float gegenPanzer = k.munitionGilt ? w.schadenGepanzertFaktor : 1.0f;
        treffeVexModul(nummer, teil, k.schaden * abfall * faktor * gegenPanzer, ort, richtung);
        return;
    }

    // Gepanzerter (M3): Der Helm fängt Kopftreffer ab, bis er wegfliegt. Der
    // Körperpanzer schwächt Treffer an Brust und Hüfte (panzerbrechende Munition nicht).
    float schutz = 1.0f;
    bool panzer = false; // M5a: Funken statt Trefferwolke, blauer Hitmarker
    if (istSchwerGepanzert(soldat.typ)) {
        // Der Juggernaut (24.11.2026) trägt dieselbe Art Rüstung, nur schwerer; auch Arme und Beine sind gepanzert.
        const bool juggernaut = soldat.typ == GegnerTyp::Juggernaut;
        const float panzerFaktor = juggernaut ? werte_->juggernaut.panzerFaktor : werte_->gepanzerter.panzerFaktor;
        const float gegenPanzer = k.munitionGilt ? w.schadenGepanzertFaktor : 1.0f;
        // Sniper-Einschub (Entscheidung 4): Mit panzerbrechender Munition geht der Schuss der L115A3 durch den
        // Helm. Der Helm fliegt weg, und der Kopf bekommt den vollen Treffer (weiter unten).
        if (kopf && soldat.helm && ((k.munitionGilt && w.helmDurchschlag) || k.helmDurchschlag >= 0.999f)) {
            melde(EreignisArt::HelmTreffer, ort);
            helmFliegtWeg(nummer, ort, richtung);
        } else if (kopf && soldat.helm) {
            SoldatIntern& intern = soldaten_[nummer];
            const float hcFaktor = (z_.wellen.hardcore && !soldat.puppe) ? werte_->hardcore.spielerSchadenFaktor : 1.0f;
            intern.helmRest -= k.schaden * zone * abfall * faktor * panzerFaktor * gegenPanzer * hcFaktor;
            intern.alarm = 3.0f;
            z_.soldaten[nummer].trefferBlitz = 1.0f;
            z_.anzeige.trefferMarke = 1.0f;
            z_.anzeige.trefferMarkeKopf = false;
            z_.anzeige.trefferMarkeKill = false;
            z_.anzeige.trefferMarkePanzer = true;
            melde(EreignisArt::HelmTreffer, ort);
            zeigeTreffer(nummer, teil, ort, richtung * (KUGEL_STOSS * k.wurf), true, true);
            if (karte_.wellen) beginneKampf(nummer, false);
            if (intern.helmRest <= 0.0f) helmFliegtWeg(nummer, ort, richtung);
            return;
        }
        const bool glieder = juggernaut && !kopf && !koerper;
        if (koerper) schutz = panzerFaktor * gegenPanzer;
        else if (glieder) schutz = std::min(werte_->juggernaut.gliederFaktor * gegenPanzer, 1.0f);
        else if (k.munitionGilt) schutz = w.schadenUngepanzertFaktor;
        panzer = koerper || glieder;
    } else if (soldat.typ == GegnerTyp::Pyromane && koerper) {
        schutz = werte_->pyromane.panzerFaktor * (k.munitionGilt ? w.schadenGepanzertFaktor : 1.0f);
        panzer = true;
    } else if (soldat.typ == GegnerTyp::KommandantVex) {
        const KommandantVexWerte& kv = werte_->kommandantVex;
        const float gegenPanzer = k.munitionGilt ? w.schadenGepanzertFaktor : 1.0f;
        if (koerper) {
            schutz = kv.panzerFaktor * gegenPanzer;
            panzer = true;
        } else if (!kopf) {
            schutz = std::min(kv.gliederFaktor * gegenPanzer, 1.0f);
            panzer = true;
        } else {
            schutz = kv.kopfFaktor * (k.munitionGilt ? w.schadenUngepanzertFaktor : 1.0f);
        }
    } else {
        // Panzerung schützt Kopf und Körper. Die Munition entscheidet, wie gut
        // die Kugel gegen gepanzerte und ungepanzerte Stellen wirkt.
        const bool gepanzerteStelle = soldat.gepanzert && (kopf || koerper);
        if (gepanzerteStelle) schutz = werte_->puppe.panzerFaktor;
        if (k.munitionGilt) schutz *= gepanzerteStelle ? w.schadenGepanzertFaktor : w.schadenUngepanzertFaktor;
        panzer = gepanzerteStelle;
    }
    // Grundgerüst 29.11.2026 (Gruppe „feld“, Spezial-Magazin): panzerbrechend -> Panzer-Schutz schwindet.
    if (panzer && k.panzerDurchschlag > 0.0f && schutz < 1.0f) {
        schutz = mische(schutz, 1.0f, std::clamp(k.panzerDurchschlag, 0.0f, 1.0f));
    }

    schadeSoldat(nummer, k.schaden * zone * abfall * faktor * schutz, teil, ort, richtung * (KUGEL_STOSS * k.wurf), TrefferArt::Kugel,
                 panzer);

    // Brandmunition: Das Ziel brennt nach.
    if (k.munitionGilt && w.brandDauer > 0.0f && z_.soldaten[nummer].lebt) {
        soldaten_[nummer].brandRest = w.brandDauer;
        soldaten_[nummer].brandSchaden = w.brandSchadenProSekunde;
        soldaten_[nummer].brandQuelle = quelle_;
        soldaten_[nummer].brandSpieler = aktiverSpieler_;
        z_.soldaten[nummer].brennt = w.brandDauer;
    }
}

// Merkt sich den Treffer für die Reaktion der Figur und meldet ihn für Trefferwolke bzw. Funken (M5a).
// Beides ist nur fürs Aussehen: Trefferzonen, Laufen und Schießen des Gegners bleiben, wie sie sind.
void Spiel::zeigeTreffer(std::size_t nummer, int teil, Vec3 ort, Vec3 stoss, bool panzer, bool kopf, bool kill) {
    SoldatZustand& soldat = z_.soldaten[nummer];
    const float wucht = laenge(stoss);
    // Wucht 0..1: ein Gewehrtreffer etwa 0,45, Schrot 1, eine Explosion etwa 0,7.
    const float staerke = std::clamp(wucht / (KUGEL_STOSS * SCHROT_WURF), 0.3f, 1.0f);
    const Vec3 richtung = wucht > 1.0e-4f ? stoss * (1.0f / wucht) : normiert(ort - auge());
    if (soldat.reaktionAlter <= 0.0f) {
        // Mehrere Treffer im selben Takt (Schrot): der erste bestimmt die Stelle, der stärkste die Wucht.
        soldat.reaktionStaerke = std::max(soldat.reaktionStaerke, staerke);
    } else {
        soldat.reaktionTeil = static_cast<std::int8_t>(teil);
        soldat.reaktionRichtung = richtung;
        soldat.reaktionStaerke = staerke;
        soldat.reaktionAlter = 0.0f;
    }
    // Höchstens 24 Meldungen pro Takt (Schrot auf mehrere Gegner).
    int schon = 0;
    for (const Ereignis& e : ereignisse_) schon += e.art == EreignisArt::GegnerTreffer ? 1 : 0;
    if (schon >= 24) return;
    melde(EreignisArt::GegnerTreffer, ort, staerke);
    ereignisse_.back().richtung = richtung;
    ereignisse_.back().wert = (panzer ? 1 : 0) | (kopf ? 2 : 0) | (soldat.puppe ? 4 : 0) | (kill ? 8 : 0);
}

// Zieht einem Soldaten Gesundheit ab und kümmert sich um alles, was daraus
// folgt: Hitmarker, Töne, Schadenszahl, Kill, XP und der umfallende Körper.
void Spiel::schadeSoldat(std::size_t nummer, float schaden, int teil, Vec3 ort, Vec3 stoss, TrefferArt trefferArt,
                         bool panzer) {
    const SoldatWerte& g = werte_->soldat;
    SoldatZustand& soldat = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
    if (!soldat.lebt || schaden <= 0.0f) return;
    if (z_.wellen.hardcore && !soldat.puppe) {
        schaden *= werte_->hardcore.spielerSchadenFaktor;
    }
    // Techniker Schutz-Drohne: reduziert jeglichen Schaden am Techniker, solange die Drohne aktiv schwebt.
    if (soldat.typ == GegnerTyp::Techniker && soldat.drohneAktiv) {
        schaden *= std::clamp(werte_->techniker.drohneSchutzFaktor, 0.05f, 1.0f);
        panzer = true;
    }

    // Kommandant VEX Schild-Überladung: fängt eingehenden Schaden ab, bis Schild oder Energie-Module brechen.
    if (soldat.typ == GegnerTyp::KommandantVex && z_.vex.aktiv && z_.vex.soldatIndex == static_cast<int>(nummer) &&
        z_.vex.schildAktiv && z_.vex.schild > 0.0f && !vexSchildUmgehen_) {
        panzer = true;
        if (verarbeiteVexSchildTreffer(nummer, schaden, ort)) {
            intern.alarm = 3.0f;
            if (karte_.wellen) beginneKampf(nummer, false);
            soldat.trefferBlitz = 1.0f;
            zeigeTreffer(nummer, teil, ort, stoss, true, false, false);
            z_.anzeige.trefferMarke = 1.0f;
            z_.anzeige.trefferMarkeKopf = false;
            z_.anzeige.trefferMarkeKill = false;
            z_.anzeige.trefferMarkePanzer = true;
            melde(EreignisArt::TrefferKoerper, ort);
            return;
        }
    }

    const TeilArt art = static_cast<TeilArt>(teil);
    const bool kopf = trefferArt == TrefferArt::Kugel && (art == TeilArt::Kopf || art == TeilArt::Helm);
    const bool brand = trefferArt == TrefferArt::Brand;

    // M5d, Schritt 16: Schaden der Runde (höchstens so viel, wie der Gegner noch hatte; Puppen zählen nicht).
    const float wirksamerSchaden = std::min(schaden, std::max(soldat.gesundheit, 0.0f));
    const bool warVoll = soldat.gesundheit >= intern.maxGesundheit - 0.5f;
    if (!soldat.puppe) {
        z_.anzeige.schadenSumme += wirksamerSchaden;
        if (koopAktiv_ && aktiverSpieler_ >= 0 && aktiverSpieler_ < MAX_KOOP_SPIELER) {
            intern.schadenVonSpieler[static_cast<std::size_t>(aktiverSpieler_)] += wirksamerSchaden;
        }
    }
    soldat.gesundheit -= schaden;
    if (soldat.typ == GegnerTyp::KommandantVex && z_.vex.aktiv && z_.vex.soldatIndex == static_cast<int>(nummer)) {
        z_.vex.gesundheit = std::max(soldat.gesundheit, 0.0f);
    }
    const bool kill = soldat.gesundheit <= 0.0f;
    trefferWarVoll_ = kill && warVoll;
    intern.alarm = 3.0f; // er weiß jetzt, dass jemand auf ihn schießt
    // Im Wellen-Modus weiß ein getroffener Gegner, woher es kam (außer bei Explosion und Brand).
    if (karte_.wellen && !kill && trefferArt != TrefferArt::Brand && trefferArt != TrefferArt::Explosion) {
        beginneKampf(nummer, false);
    }
    if (!brand) {
        soldat.trefferBlitz = 1.0f;
        if (soldat.typ != GegnerTyp::Juggernaut && soldat.typ != GegnerTyp::KommandantVex) {
            soldat.figur.zucken = 1.0f; // Juggernaut & Kommandant VEX wirft kein normaler Treffer zurück
        }
        if (soldat.typ == GegnerTyp::Sniper) {
            // Treffer wirft den Sniper aus dem Anschlag: Zielfortschritt und Eck-Halt verfallen.
            intern.zielUhr = 0.0f;
            intern.eckHaltRest = 0.0f;
        }
        if (soldat.typ == GegnerTyp::Infiltrator && !kill && karte_.wellen &&
            abstandWaagerecht(soldat.figur.pos, z_.spieler.ort) >= 3.5f) {
            // Unter Beschuss zündet der Infiltrator einmalig taktischen Rauch und bricht zur Gegenflanke aus.
            infiltratorWirftRauch(nummer);
        }
        if (soldat.typ == GegnerTyp::Phantom && !kill && karte_.wellen &&
            (trefferArt == TrefferArt::Kugel || trefferArt == TrefferArt::Messer)) {
            // Phantom Signatur-Fähigkeit: bei Treffer sofort Teleport hinter Schützen + Rauch + 0,5 s Betäubung + Katana!
            loesePhantomTeleportKonterAus(nummer, aktiverSpieler_);
        }
        zeigeTreffer(nummer, teil, ort, stoss, panzer, kopf, kill);
    }

    AnzeigeZustand& anzeige = z_.anzeige;
    if (!brand || kill) {
        anzeige.trefferMarke = 1.0f;
        anzeige.trefferMarkeKopf = kopf;
        anzeige.trefferMarkeKill = false;
        anzeige.trefferMarkePanzer = panzer && !brand;
    }
    if (!brand) {
        // Höchstens drei Treffer-Töne pro Takt (Schrot trifft mit vielen Kugeln zugleich).
        int toene = 0;
        for (const Ereignis& e : ereignisse_) {
            toene += (e.art == EreignisArt::TrefferKoerper || e.art == EreignisArt::TrefferKopf) ? 1 : 0;
        }
        if (trefferArt == TrefferArt::Messer) melde(EreignisArt::MesserTreffer, ort);
        else if (toene < 3) melde(kopf ? EreignisArt::TrefferKopf : EreignisArt::TrefferKoerper, ort);
    }

    // Schadenszahl (im Schießstand immer, im Wellen-Modus nur wenn in den Einstellungen an; Entscheidung 3).
    // Brandschaden wird halbe Sekunden lang gesammelt.
    if (karte_.schadenszahlen || schadenszahlenAn_) {
        if (brand) {
            intern.brandSumme += schaden;
            intern.brandUhr += DT;
            if (intern.brandUhr >= 0.5f || kill || intern.brandRest <= 0.0f) {
                anzeige.zahlen.push_back({soldat.figur.pos + Vec3{0.0f, 1.9f, 0.0f}, intern.brandSumme, 0.0f, false, kill,
                                          true, static_cast<int>(nummer)});
                intern.brandSumme = intern.brandUhr = 0.0f;
            }
        } else {
            // Treffen mehrere Kugeln im selben Takt dasselbe Ziel (Schrot), steht dort eine Zahl mit der Summe.
            SchadenZahl* gleiche = nullptr;
            for (SchadenZahl& zahl : anzeige.zahlen) {
                if (zahl.alter == 0.0f && !zahl.brand && zahl.ziel == static_cast<int>(nummer)) gleiche = &zahl;
            }
            if (gleiche) {
                gleiche->schaden += schaden;
                gleiche->kopf = gleiche->kopf || kopf;
                gleiche->kill = gleiche->kill || kill;
            } else {
                anzeige.zahlen.push_back({ort, schaden, 0.0f, kopf, kill, false, static_cast<int>(nummer)});
            }
        }
        if (anzeige.zahlen.size() > 40) anzeige.zahlen.erase(anzeige.zahlen.begin());
    }
    if (!kill) return;

    // Kill: Die Figur fällt physikalisch um (auf dem Koop-Server melden wir es an die Clients).
    soldat.gesundheit = 0.0f;
    soldat.lebt = false;
    soldat.brennt = 0.0f;
    soldat.flammeAktiv = false;
    soldat.drohneAktiv = false;
    soldat.schildFeldAktiv = false;
    soldat.taumelt = false;
    soldat.katanaAnteil = 0.0f;
    soldat.teleportEffekt = 0.0f;
    soldat.leichenAlter = 0.0f;
    intern.brandRest = 0.0f;
    if (ohneLeichenPhysik_) {
        soldat.leiche = false;
        intern.leiche = 0;
        melde(EreignisArt::GegnerGestorben, soldat.figur.pos, soldat.figur.richtung, soldat.figur.ducken);
        ereignisse_.back().richtung = stoss;
        ereignisse_.back().normale = intern.tempo;
        ereignisse_.back().wert = (static_cast<int>(soldat.typ) & 0xF) | ((teil & 0xFF) << 4) | (soldat.helm ? (1 << 12) : 0);
        ereignisse_.back().spieler = -1;
    } else {
        soldat.leiche = true;
        intern.leiche = physik_.erzeugeLeiche(berechnePose(soldat.figur), intern.tempo, teil, stoss);
        physik_.leseLeiche(intern.leiche, soldat.teile);
    }
    intern.kampf = false;
    intern.wiederkehr = intern.puppe ? werte_->puppe.wiederkehrNach : g.wiederkehrNach;
    if (karte_.wellen) {
        // Wellen-Modus: Der Körper bleibt eine Weile liegen, dann wird der Platz frei.
        intern.wiederkehr = 12.0f;
        navFuerSoldat(nummer).entferneLaeufer(intern.laeufer);
        intern.laeufer = -1;
        if (intern.deckung >= 0) deckungen_[static_cast<std::size_t>(intern.deckung)].belegt = -1;
        intern.deckung = -1;
        soldat.geblendet = 0.0f;
        lasseBeuteFallen(nummer);
        z_.wellen.uebrig = std::max(z_.wellen.uebrig - 1, 0);
    }

    // XP je nach Gegnertyp.
    int xp = g.xpKill;
    if (soldat.typ == GegnerTyp::Stuermer) xp = werte_->stuermer.xpKill;
    if (soldat.typ == GegnerTyp::Gepanzerter) xp = werte_->gepanzerter.xpKill;
    if (soldat.typ == GegnerTyp::Juggernaut) xp = werte_->juggernaut.xpKill;
    if (soldat.typ == GegnerTyp::Infiltrator) xp = werte_->infiltrator.xpKill;
    if (soldat.typ == GegnerTyp::Grenadier) xp = werte_->grenadier.xpKill;
    if (soldat.typ == GegnerTyp::Sniper) xp = werte_->sniper.xpKill;
    if (soldat.typ == GegnerTyp::Bomber) xp = werte_->bomber.xpKill;
    if (soldat.typ == GegnerTyp::Schildtraeger) xp = werte_->schildtraeger.xpKill;
    if (soldat.typ == GegnerTyp::Pyromane) xp = werte_->pyromane.xpKill;
    if (soldat.typ == GegnerTyp::Phantom) xp = werte_->phantom.xpKill;
    if (soldat.typ == GegnerTyp::Techniker) xp = werte_->techniker.xpKill;
    if (soldat.typ == GegnerTyp::KommandantVex) xp = werte_->kommandantVex.xpKill;
    const int kopfXp = soldat.typ == GegnerTyp::KommandantVex ? werte_->kommandantVex.xpKopfschuss : g.xpKopfschuss;
    ++anzeige.kills;
    if (!soldat.puppe) {
        if (trefferArt == TrefferArt::Explosion || quelle_.art == KillQuelle::Granate || quelle_.art == KillQuelle::Fass ||
            (quelle_.art == KillQuelle::Waffe && quelle_.waffe == static_cast<int>(WaffenKlasse::Granatwerfer))) {
            ++anzeige.explosionsKills;
        }
        if (istSpezialistGegner(soldat.typ)) {
            ++anzeige.spezialistenKills;
        }
    }
    anzeige.trefferMarkeKill = true;
    anzeige.xpGesamt += xp;
    const XpArt killXpArt = (soldat.typ == GegnerTyp::KommandantVex && !soldat.puppe)
                                ? XpArt::BossKill
                                : (trefferArt == TrefferArt::Messer ? XpArt::Messer : XpArt::Kill);
    anzeige.xp.push_back({killXpArt, xp, 0.0f});
    if (kopf) {
        ++anzeige.kopfschuesse;
        anzeige.xpGesamt += kopfXp;
        anzeige.xp.push_back({XpArt::Kopfschuss, kopfXp, 0.0f});
    }
    // Wellenrisiko-Bonus-XP (zählt für Spieler- und Waffenlevel).
    int risikoExtraXp = 0;
    const float risikoBonus = soldat.puppe ? 0.0f : wellenRisikoXpBonus();
    if (risikoBonus > 0.0f) {
        risikoExtraXp = static_cast<int>(std::lround(static_cast<float>(xp + (kopf ? kopfXp : 0)) * risikoBonus));
        if (risikoExtraXp > 0) {
            anzeige.xpGesamt += risikoExtraXp;
            anzeige.xp.push_back({XpArt::WellenRisiko, risikoExtraXp, 0.0f});
        }
    }
    // Hardcore-Bonus-XP (+200 %, zählt für Spieler- und Waffenlevel).
    int hardcoreExtraXp = 0;
    if (!soldat.puppe && z_.wellen.hardcore && werte_->hardcore.xpBonus > 0.0f) {
        const int basisKillXp = xp + (kopf ? kopfXp : 0) + risikoExtraXp;
        hardcoreExtraXp = static_cast<int>(std::lround(static_cast<float>(basisKillXp) * werte_->hardcore.xpBonus));
        if (hardcoreExtraXp > 0) {
            anzeige.xpGesamt += hardcoreExtraXp;
            anzeige.xp.push_back({XpArt::HardcoreBonus, hardcoreExtraXp, 0.0f});
        }
    }
    // Für den Fortschritt (M4b): womit getötet, welcher Gegner, wie viele XP.
    FortschrittsEreignis fe;
    fe.art = FortschrittsEreignis::Art::Kill;
    fe.gegner = soldat.typ;
    fe.quelle = trefferArt == TrefferArt::Messer ? KillQuelle::Messer : quelle_.art;
    fe.waffe = fe.quelle == KillQuelle::Waffe ? quelle_.waffe : -1;
    fe.kopf = kopf || (trefferArt == TrefferArt::Explosion && explosionDirekt_);
    fe.xp = xp + (kopf ? kopfXp : 0) + risikoExtraXp + hardcoreExtraXp;
    fe.spieler = static_cast<std::int8_t>(aktiverSpieler_);
    fe.hardcore = z_.wellen.hardcore;
    fortschritt_.push_back(fe);
    melde(EreignisArt::Kill, ort, 1.0f, 0.025f);
    ereignisse_.back().wert = kopf ? 1 : 0; // M5a, Schritt 6: Kopfschuss-Kill (Kamera-Ruck, eigener Ton)

    // Koop: Vorlagen (Assists) und Retter-Belohnungen vergeben.
    if (koopAktiv_ && !soldat.puppe && aktiverSpieler_ >= 0 && aktiverSpieler_ < MAX_KOOP_SPIELER) {
        const KoopWerte& kw = werte_->koop;
        const float assistSchwelle = std::max(intern.maxGesundheit * kw.assistMinSchadenAnteil, 1.0f);
        const int schuetze = aktiverSpieler_;
        for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
            if (p == schuetze) continue;
            SpielerSlot& helfer = slots_[static_cast<std::size_t>(p)];
            if (!helfer.belegt) continue;
            if (intern.schadenVonSpieler[static_cast<std::size_t>(p)] < assistSchwelle) continue;
            ++helfer.anzeige.vorlagen;
            if (kw.assistXp > 0) {
                helfer.anzeige.xpGesamt += kw.assistXp;
                helfer.anzeige.xp.push_back({XpArt::Vorlage, kw.assistXp, 0.0f});
                FortschrittsEreignis afe;
                afe.art = FortschrittsEreignis::Art::TeamBonus;
                afe.xp = kw.assistXp;
                afe.spieler = static_cast<std::int8_t>(p);
                fortschritt_.push_back(afe);
            }
            aktiverSpieler_ = p;
            melde(EreignisArt::Vorlage, ort, 0.8f, 0.05f);
            aktiverSpieler_ = schuetze;
        }
        bool hatGerettet = false;
        for (int q = 0; q < MAX_KOOP_SPIELER; ++q) {
            if (q == schuetze) continue;
            if (!slots_[static_cast<std::size_t>(q)].belegt) continue;
            if (intern.zuletztBedroht[static_cast<std::size_t>(q)] <= kw.retterFenster) {
                hatGerettet = true;
                break;
            }
        }
        if (hatGerettet) {
            ++anzeige.retterKills;
            if (kw.retterXp > 0) {
                anzeige.xpGesamt += kw.retterXp;
                anzeige.xp.push_back({XpArt::Retter, kw.retterXp, 0.0f});
                FortschrittsEreignis rfe;
                rfe.art = FortschrittsEreignis::Art::TeamBonus;
                rfe.xp = kw.retterXp;
                rfe.spieler = static_cast<std::int8_t>(schuetze);
                fortschritt_.push_back(rfe);
            }
            melde(EreignisArt::Retter, ort, 0.9f, 0.08f);
        }
    }

    werteKillAus(nummer, kopf, trefferArt); // M5a: Kill-Feed, Serie, Medaillen

    // Spieler-Profil (30.11.2026): Ein Boss-Sieg zählt für alle im Team, nicht nur für den Schützen (ohne XP –
    // die XP kommen wie bisher über den Kill bzw. den VEX-Team-Bonus).
    if (istBossGegner(soldat.typ) && !intern.puppe) {
        FortschrittsEreignis bfe;
        bfe.art = FortschrittsEreignis::Art::BossSieg;
        bfe.gegner = soldat.typ;
        bfe.welle = z_.wellen.welle;
        bfe.spieler = koopAktiv_ ? static_cast<std::int8_t>(-1) : static_cast<std::int8_t>(0);
        bfe.hardcore = z_.wellen.hardcore;
        fortschritt_.push_back(bfe);
    }

    if (soldat.typ == GegnerTyp::KommandantVex && !intern.puppe) {
        verarbeiteVexTod(nummer);
    }

    // Sprengläufer (Bomber): Beim Tod geht seine Sprengstoffweste hoch – mit größerem Radius,
    // sodass umliegende Gegner (und Fässer / weitere Bomber) in einer Kettenreaktion mitsterben.
    if (soldat.typ == GegnerTyp::Bomber && !intern.puppe) {
        const BomberWerte& bm = werte_->bomber;
        const Vec3 explOrt = soldat.figur.pos + Vec3{0.0f, 1.0f, 0.0f};
        const SchadenQuelle vorherQuelle = quelle_;
        const bool vorherDirekt = explosionDirekt_;
        const int killsVorher = z_.anzeige.kills;
        quelle_ = {KillQuelle::Sonstiges, -1};
        explodiere(explOrt, bm.todRadius, bm.todSchaden, 1.0f, false);
        quelle_ = vorherQuelle;
        explosionDirekt_ = vorherDirekt;
        if (z_.anzeige.kills > killsVorher && (quelle_.art == KillQuelle::Waffe || quelle_.art == KillQuelle::Messer ||
                                                quelle_.art == KillQuelle::Granate || quelle_.art == KillQuelle::Fass)) {
            vergibMedaille(Medaille::Kettenreaktion);
        }
    }
}

// ---------------------------------------------------------------------------
// Soldaten (einfach: feste Wege, sehen, schießen; die richtige KI kommt in M3)
// ---------------------------------------------------------------------------

void Spiel::stelleSoldatAuf(std::size_t nummer, bool zuBeginn) {
    const SoldatWerte& g = werte_->soldat;
    SoldatIntern& intern = soldaten_[nummer];
    // Puppen stehen auf (ihr Körper verschwindet); ein Soldat erscheint neu, sein alter Körper bleibt liegen (M5a).
    if (intern.leiche != 0) {
        if (!karte_.puppen.empty()) physik_.entferneLeiche(intern.leiche);
        else lasseKoerperLiegen(nummer);
    }

    // Übungspuppe: steht immer am selben Platz.
    if (!karte_.puppen.empty()) {
        const PuppenPlatz& platz = karte_.puppen[nummer];
        intern = SoldatIntern{};
        intern.puppe = true;
        SoldatZustand& puppe = z_.soldaten[nummer];
        puppe = SoldatZustand{};
        puppe.puppe = true;
        puppe.gepanzert = platz.gepanzert;
        puppe.figur.pos = platz.ort;
        puppe.figur.richtung = platz.richtung;
        puppe.figur.schrittWeite = 0.0f;
        puppe.gesundheit = werte_->puppe.gesundheit;
        return;
    }

    const int wege = static_cast<int>(karte_.patrouillen.size());
    int weg = static_cast<int>(nummer) % wege;
    int start = (static_cast<int>(nummer) / wege) %
                static_cast<int>(karte_.patrouillen[static_cast<std::size_t>(weg)].size());
    if (!zuBeginn) {
        // An anderer Stelle neu erscheinen: auf einem Weg, den gerade kein anderer
        // Soldat benutzt (sonst stehen zwei aufeinander), und möglichst nicht
        // direkt beim Spieler.
        std::vector<int> frei, freiUndFern;
        for (int w = 0; w < wege; ++w) {
            bool besetzt = false;
            for (std::size_t i = 0; i < soldaten_.size(); ++i) {
                if (i != nummer && z_.soldaten[i].lebt && soldaten_[i].weg == w) besetzt = true;
            }
            if (besetzt) continue;
            frei.push_back(w);
            if (laenge(karte_.patrouillen[static_cast<std::size_t>(w)][0] - z_.spieler.ort) >= 14.0f) {
                freiUndFern.push_back(w);
            }
        }
        const std::vector<int>& auswahl = !freiUndFern.empty() ? freiUndFern : frei;
        if (!auswahl.empty()) {
            weg = auswahl[zufall_.ganzzahl(static_cast<std::uint32_t>(auswahl.size()))];
        } else {
            // Mehr Soldaten als Wege: dann müssen sich zwei einen Weg teilen.
            weg = static_cast<int>(zufall_.ganzzahl(static_cast<std::uint32_t>(wege)));
        }
        start = static_cast<int>(zufall_.ganzzahl(
            static_cast<std::uint32_t>(karte_.patrouillen[static_cast<std::size_t>(weg)].size())));
    }
    const std::vector<Vec3>& punkte = karte_.patrouillen[static_cast<std::size_t>(weg)];
    const int anzahl = static_cast<int>(punkte.size());

    intern = SoldatIntern{};
    intern.weg = weg;
    intern.wegpunkt = anzahl > 1 ? (start + 1) % anzahl : 0;
    intern.warten = zuBeginn ? 0.5f * static_cast<float>(nummer % 4) : 0.5f;

    SoldatZustand& soldat = z_.soldaten[nummer];
    soldat = SoldatZustand{};
    soldat.figur.pos = punkte[static_cast<std::size_t>(start)];
    soldat.figur.richtung = anzahl > 1 ? gierZu(soldat.figur.pos, punkte[static_cast<std::size_t>(intern.wegpunkt)])
                                       : gierZu(soldat.figur.pos, karte_.spielerStart);
    soldat.figur.schrittWeite = 0.0f;
    soldat.gesundheit = g.gesundheit;
    soldat.maxGesundheit = g.gesundheit;
    intern.maxGesundheit = g.gesundheit;
}

void Spiel::lasseKoerperLiegen(std::size_t nummer) {
    SoldatIntern& intern = soldaten_[nummer];
    SoldatZustand& g = z_.soldaten[nummer];
    if (intern.leiche == 0) return;
    if (g.leichenAlter >= LEICHE_LIEGT) {
        physik_.entferneLeiche(intern.leiche);
    } else {
        LiegenderKoerper k;
        k.nummer = intern.leiche;
        k.teile = g.teile;
        k.alter = g.leichenAlter;
        k.typ = g.typ;
        k.gepanzert = g.gepanzert;
        k.helm = g.helm;
        z_.koerper.push_back(k);
    }
    intern.leiche = 0;
    g.leiche = false;
}

void Spiel::pflegeKoerper() {
    std::vector<LiegenderKoerper>& liste = z_.koerper;
    for (LiegenderKoerper& k : liste) {
        k.alter += DT;
        physik_.leseLeiche(k.nummer, k.teile);
    }
    // Abgelaufene Körper verschwinden.
    for (std::size_t i = 0; i < liste.size();) {
        if (liste[i].alter < LEICHE_LIEGT) {
            ++i;
            continue;
        }
        physik_.entferneLeiche(liste[i].nummer);
        liste.erase(liste.begin() + static_cast<std::ptrdiff_t>(i));
    }
    // Zu viele: Die ältesten (vorn in der Liste) beginnen früher mit dem Ausblenden.
    int bleiben = 0;
    for (const LiegenderKoerper& k : liste) bleiben += k.alter < LEICHE_LIEGT - LEICHE_AUSBLENDEN ? 1 : 0;
    for (LiegenderKoerper& k : liste) {
        if (bleiben <= LEICHEN_MAX) break;
        if (k.alter >= LEICHE_LIEGT - LEICHE_AUSBLENDEN) continue;
        k.alter = LEICHE_LIEGT - LEICHE_AUSBLENDEN;
        --bleiben;
    }
}

void Spiel::bewegeSoldaten() {
    const SoldatWerte& g = werte_->soldat;
    const SpielerZustand& spieler = z_.spieler;
    const Vec3 zielPunkt = spieler.ort + Vec3{0.0f, spieler.augenhoehe * 0.75f, 0.0f};

    for (std::size_t i = 0; i < soldaten_.size(); ++i) {
        SoldatIntern& intern = soldaten_[i];
        SoldatZustand& soldat = z_.soldaten[i];
        soldat.trefferBlitz = std::max(soldat.trefferBlitz - DT / 0.12f, 0.0f);

        if (!soldat.lebt) {
            intern.wiederkehr -= DT;
            if (intern.wiederkehr <= 0.0f) stelleSoldatAuf(i, false);
            continue;
        }

        Figur& f = soldat.figur;
        f.zucken = std::max(f.zucken - DT / 0.25f, 0.0f);
        intern.alarm = std::max(intern.alarm - DT, 0.0f);

        // Brandmunition: Das Ziel brennt nach und verliert weiter Gesundheit.
        if (intern.brandRest > 0.0f) {
            const float schaden = intern.brandSchaden * std::min(DT, intern.brandRest);
            intern.brandRest = std::max(intern.brandRest - DT, 0.0f);
            soldat.brennt = intern.brandRest;
            const QuellenWahl quelle(quelle_, intern.brandQuelle);
            schadeSoldat(i, schaden, static_cast<int>(TeilArt::Brust), f.pos + Vec3{0.0f, 1.2f, 0.0f}, Vec3{},
                         TrefferArt::Brand);
            if (!soldat.lebt) continue;
        }
        if (intern.puppe) continue; // Puppen stehen still und schießen nicht

        // --- Sieht er den Spieler? ------------------------------------------
        const Vec3 augeSoldat = f.pos + Vec3{0.0f, SOLDAT_AUGENHOEHE, 0.0f};
        const Vec3 zumSpieler = zielPunkt - augeSoldat;
        const float entfernung = laenge(zumSpieler);
        bool sieht = false;
        if (!spieler.tot && entfernung < g.sichtweite && entfernung > 0.01f) {
            const float winkel = std::fabs(winkelUnterschied(f.richtung, gierZu(f.pos, spieler.ort)));
            const bool imBlick = entfernung < g.nahbereich || intern.alarm > 0.0f || intern.kampf ||
                                 winkel < 0.5f * gradZuBogen(g.sichtwinkel);
            if (imBlick) sieht = !physik_.strahl(augeSoldat, normiert(zumSpieler), entfernung).getroffen;
        }
        if (sieht) {
            intern.ohneSicht = 0.0f;
            if (!intern.kampf) {
                intern.kampf = true;
                intern.reaktion = g.reaktionszeit;
                intern.imFeuerstoss = 0;
                intern.pause = 0.0f;
                intern.schussUhr = 0.0f;
            }
        } else {
            intern.ohneSicht += DT;
            if (intern.kampf && intern.ohneSicht > g.vergessenNach) intern.kampf = false;
        }
        if (spieler.tot) intern.kampf = false;

        if (intern.kampf) {
            // --- Kampf: stehen bleiben, zum Spieler drehen, Feuerstöße schießen ---
            intern.tempo = {};
            f.schrittWeite = naehere(f.schrittWeite, 0.0f, 5.0f * DT);
            f.anschlag = naehere(f.anschlag, 1.0f, 5.0f * DT);
            if (!sieht) continue;

            const float fehlt = winkelUnterschied(f.richtung, gierZu(f.pos, spieler.ort));
            const float drehung = gradZuBogen(g.drehTempo) * DT;
            f.richtung += std::clamp(fehlt, -drehung, drehung);
            if (std::fabs(fehlt) > 0.2f) continue; // noch nicht auf den Spieler ausgerichtet

            if (intern.reaktion > 0.0f) {
                intern.reaktion -= DT;
            } else if (intern.pause > 0.0f) {
                intern.pause -= DT;
            } else {
                intern.schussUhr -= DT;
                while (intern.schussUhr <= 0.0f && !z_.spieler.tot) {
                    soldatSchiesst(i, std::clamp(intern.schussUhr + DT, 0.0f, DT));
                    intern.schussUhr += 60.0f / g.feuerrate;
                    if (++intern.imFeuerstoss >= g.feuerstoss) {
                        intern.imFeuerstoss = 0;
                        intern.pause = g.feuerstossPause * zufall_.bereich(0.8f, 1.3f);
                        intern.schussUhr = 0.0f;
                        break;
                    }
                }
            }
            continue;
        }

        // --- Patrouille: festen Weg ablaufen ---------------------------------
        f.anschlag = naehere(f.anschlag, 0.0f, 3.0f * DT);
        const std::vector<Vec3>& punkte = karte_.patrouillen[static_cast<std::size_t>(intern.weg)];
        if (punkte.size() < 2 || intern.warten > 0.0f) {
            intern.warten = std::max(intern.warten - DT, 0.0f);
            intern.tempo = {};
            f.schrittWeite = naehere(f.schrittWeite, 0.0f, 5.0f * DT);
            continue;
        }
        const Vec3 ziel = punkte[static_cast<std::size_t>(intern.wegpunkt)];
        const Vec3 weg = waagerecht(ziel - f.pos);
        const float rest = laenge(weg);
        const float schritt = g.laufTempo * DT;
        if (rest <= schritt) {
            f.pos = ziel;
            intern.tempo = {};
            intern.warten = 1.5f + zufall_.bereich(0.0f, 1.5f);
            const int anzahl = static_cast<int>(punkte.size());
            if (intern.wegpunkt + intern.wegRichtung < 0 || intern.wegpunkt + intern.wegRichtung >= anzahl) {
                intern.wegRichtung = -intern.wegRichtung;
            }
            intern.wegpunkt += intern.wegRichtung;
        } else {
            const Vec3 richtung = weg * (1.0f / rest);
            f.pos = f.pos + richtung * schritt;
            f.pos.y = ziel.y;
            intern.tempo = richtung * g.laufTempo;
            const float fehlt = winkelUnterschied(f.richtung, std::atan2(richtung.x, richtung.z));
            const float drehung = gradZuBogen(g.drehTempo) * DT;
            f.richtung += std::clamp(fehlt, -drehung, drehung);
            f.laufPhase += 2.0f * PI * g.laufTempo / SCHRITT_ZYKLUS * DT;
            f.schrittWeite = naehere(f.schrittWeite, 1.0f, 5.0f * DT);
        }
    }
}

void Spiel::soldatSchiesst(std::size_t nummer, float versatz) {
    const SoldatWerte& g = werte_->soldat;
    const SpielerZustand& spieler = z_.spieler;
    const Figur& f = z_.soldaten[nummer].figur;

    const FigurPose pose = berechnePose(f);
    const Vec3 muendung = transformierePunkt(pose[static_cast<std::size_t>(TeilArt::Waffe)].welt, {0.0f, 0.0f, 0.5f});
    const Vec3 ziel = spieler.ort + Vec3{0.0f, spieler.augenhoehe * 0.7f, 0.0f};
    const float entfernung = laenge(ziel - muendung);

    // Fairness: Gegner zielen nicht perfekt. Die Trefferchance sinkt mit der
    // Entfernung und wenn der Spieler rennt.
    float chance = mische(g.trefferNah, g.trefferFern, std::clamp((entfernung - 10.0f) / 40.0f, 0.0f, 1.0f));
    if (laenge(waagerecht(spieler.bewegt)) > 1.15f * werte_->spieler.laufTempo) chance *= g.trefferBewegung;
    const bool trifft = zufall_.einheit() < chance;

    Vec3 ende = ziel;
    if (trifft) {
        schadeSpieler(g.schaden, f.pos);
    } else {
        // Knapp vorbei: seitlich oder über den Spieler hinweg.
        const Vec3 richtung = normiert(ziel - muendung);
        const Vec3 seite = normiert(kreuz(richtung, Vec3{0.0f, 1.0f, 0.0f}));
        const float seitlich = zufall_.bereich(0.5f, 1.4f) * (zufall_.ganzzahl(2) == 0 ? 1.0f : -1.0f);
        const float hoch = zufall_.bereich(-0.4f, 0.9f);
        const Vec3 vorbei = normiert(ziel + seite * seitlich + Vec3{0.0f, hoch, 0.0f} - muendung);
        const StrahlTreffer wand = physik_.strahl(muendung, vorbei, 200.0f);
        ende = wand.getroffen ? wand.ort : muendung + vorbei * 200.0f;
        if (wand.getroffen) meldeEinschlag(EreignisArt::Einschlag, ende, wand.normale, vorbei, 0.6f, versatz);
    }
    z_.spuren.push_back({muendung, ende, 0.0f, false});
    melde(EreignisArt::GegnerSchuss, muendung, 1.0f, versatz);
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

// ---------------------------------------------------------------------------
// Serien, Kill-Feed und Medaillen (M5a)
// ---------------------------------------------------------------------------

void Spiel::werteKillAus(std::size_t nummer, bool kopf, TrefferArt art) {
    const SoldatZustand& soldat = z_.soldaten[nummer];
    const SpielerZustand& s = z_.spieler;
    AnzeigeZustand& anzeige = z_.anzeige;
    const MedaillenWerte& mw = werte_->medaillen;
    const bool kugel = art == TrefferArt::Kugel;

    // Kill-Feed: höchstens fünf Zeilen, die älteste geht zuerst.
    KillMeldung k;
    k.quelle = art == TrefferArt::Messer ? KillQuelle::Messer : quelle_.art;
    // Bei Killserien-Kills trägt `waffe` die KillstreakArt (Kill-Feed-Symbol; Integration 29.11.2026, kein neues Byte).
    k.waffe = (k.quelle == KillQuelle::Waffe || k.quelle == KillQuelle::Killstreak) ? quelle_.waffe : -1;
    k.gegner = soldat.typ;
    k.puppe = soldat.puppe;
    k.kopf = kopf;
    k.durchWand = kugel && kugelDurchWand_;
    if (koopAktiv_ && aktiverSpieler_ >= 0 && aktiverSpieler_ < MAX_KOOP_SPIELER) {
        k.spielerName = slots_[static_cast<std::size_t>(aktiverSpieler_)].name;
        if (!soldat.puppe) {
            const SoldatIntern& intern = soldaten_[nummer];
            const float schwelle = std::max(intern.maxGesundheit * werte_->koop.assistMinSchadenAnteil, 1.0f);
            int besterAssister = -1;
            float besterSchaden = schwelle - 0.001f;
            for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
                if (p == aktiverSpieler_ || !slots_[static_cast<std::size_t>(p)].belegt) continue;
                const float ds = intern.schadenVonSpieler[static_cast<std::size_t>(p)];
                if (ds >= schwelle && ds > besterSchaden) {
                    besterSchaden = ds;
                    besterAssister = p;
                }
            }
            if (besterAssister >= 0) {
                k.vorlageName = slots_[static_cast<std::size_t>(besterAssister)].name;
            }
        }
    }
    anzeige.killFeed.push_back(k);
    if (anzeige.killFeed.size() > 5) anzeige.killFeed.erase(anzeige.killFeed.begin());
    if (koopAktiv_) {
        for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
            if (p == aktiverSpieler_ || !slots_[static_cast<std::size_t>(p)].belegt) continue;
            auto& kf = slots_[static_cast<std::size_t>(p)].anzeige.killFeed;
            kf.push_back(k);
            if (kf.size() > 5) kf.erase(kf.begin());
        }
    }

    // Serie: Liegen höchstens „fenster“ Sekunden zwischen zwei Kills, zählt der nächste dazu.
    anzeige.serie = p_.seitKill <= werte_->serien.fenster ? anzeige.serie + 1 : 1;
    p_.seitKill = 0.0f;
    anzeige.besteSerie = std::max(anzeige.besteSerie, anzeige.serie);
    if (anzeige.serie >= 2) vergibSerie(anzeige.serie);

    // Medaillen (Kollateral, Feuerwerk und Volltreffer zählen dort, wo der Schuss oder die Explosion fertig ist).
    const SoldatIntern& soldatIntern = soldaten_[nummer];
    if (kugel && laenge(soldat.figur.pos - s.ort) >= mw.weitschussAb) vergibMedaille(Medaille::Weitschuss);
    if (kugel && kugelDurchWand_) vergibMedaille(Medaille::Wandkill);
    p_.kopfSerie = kopf ? p_.kopfSerie + 1 : 0;
    if (p_.kopfSerie >= 3) {
        vergibMedaille(Medaille::Kopfjaeger);
        p_.kopfSerie = 0;
    }
    if (art == TrefferArt::Messer && stichLautlos_) vergibMedaille(Medaille::Lautlos);
    if (!s.tot && s.gesundheit < mw.messersSchneideUnter) vergibMedaille(Medaille::MessersSchneide);
    // Im Sprung heißt: mindestens 0,1 s in der Luft (eine Treppenstufe hinunter zählt nicht).
    const bool imSprung = !s.amBoden && p_.luftZeit >= 0.1f;
    if ((kugel || art == TrefferArt::Messer) && (s.rutscht || imSprung)) vergibMedaille(Medaille::InBewegung);
    if (kopf && istSchwerGepanzert(soldat.typ)) vergibMedaille(Medaille::Dosenoeffner);

    // Neue Medaillen (30.11.2026)
    if (kugel && !schussUnterlauf_ && waffe_.magazin > 1 && z_.waffe.munition == 1) {
        vergibMedaille(Medaille::LetztePatrone);
    }
    if (kugel && !soldat.puppe && trefferWarVoll_ && soldatIntern.maxGesundheit >= 50.0f) {
        vergibMedaille(Medaille::EinSchussWunder);
    }
    if (kugel && !schussUnterlauf_ && waffe_.klasse == WaffenKlasse::Scharfschuetze && s.zielAnteil >= 0.85f &&
        p_.zielZeit <= mw.blitzschussBis) {
        vergibMedaille(Medaille::Blitzschuss);
    }
    if ((kugel || art == TrefferArt::Messer) && p_.seitWaffenwechsel <= mw.schnellzieherBis) {
        vergibMedaille(Medaille::Schnellzieher);
    }
    if (kugel && rauchDazwischen(s.ort, soldat.figur.pos)) {
        vergibMedaille(Medaille::Rauchgeist);
    }
    if (schussUnterlauf_) {
        vergibMedaille(Medaille::UnterlaufAss);
    }
    if (soldat.typ == GegnerTyp::Bomber && laenge(soldat.figur.pos - s.ort) < mw.entschaerftUnter) {
        vergibMedaille(Medaille::Entschaerft);
    }
    if (kopf && soldat.typ == GegnerTyp::Schildtraeger && !soldat.schildFenster) {
        vergibMedaille(Medaille::DurchsVisier);
    }
    if (soldat.typ == GegnerTyp::Sniper && soldatIntern.zielUhr > 0.0f) {
        vergibMedaille(Medaille::Gegensniper);
    }
    if ((kugel || art == TrefferArt::Messer) && (s.ort.y - soldat.figur.pos.y) >= mw.todVonObenAb) {
        vergibMedaille(Medaille::TodVonOben);
    }
    if ((kugel || art == TrefferArt::Messer) && p_.seitKlettern <= mw.parkourBis) {
        vergibMedaille(Medaille::Parkour);
    }
    if (soldat.geblendet > 0.0f && !soldat.puppe) {
        vergibMedaille(Medaille::Geblendet);
    }
    if (art == TrefferArt::Brand ||
        (quelle_.art == KillQuelle::Waffe && quelle_.waffe == static_cast<int>(WaffenKlasse::Flammenwerfer))) {
        p_.feuerKillSerie = (p_.seitFeuerKill <= mw.feuertaufeFenster) ? p_.feuerKillSerie + 1 : 1;
        p_.seitFeuerKill = 0.0f;
        if (p_.feuerKillSerie >= 2) {
            vergibMedaille(Medaille::Feuerteufel);
            p_.feuerKillSerie = 0;
        }
    }
    if (karte_.wellen && istStromausfallAktiv(z_)) {
        ++p_.stromausfallKills;
        if (p_.stromausfallKills >= mw.nachtjaegerKills) {
            vergibMedaille(Medaille::Nachtjaeger);
            p_.stromausfallKills = 0;
        }
    }
    if (s.amBodenLiegt && !soldat.puppe) {
        vergibMedaille(Medaille::LetzterAtemzug);
    }
}

void Spiel::vergibSerie(int kills) {
    const SerienWerte& w = werte_->serien;
    int xp = w.xpUnaufhaltsam;
    if (kills == 2) xp = w.xpDoppel;
    else if (kills == 3) xp = w.xpDreifach;
    else if (kills == 4) xp = w.xpVierfach;
    else if (kills == 5) xp = w.xpRampage;
    if (z_.wellen.hardcore && werte_->hardcore.xpBonus > 0.0f && xp > 0) {
        xp = static_cast<int>(std::lround(static_cast<float>(xp) * (1.0f + werte_->hardcore.xpBonus)));
    }
    AnzeigeZustand& anzeige = z_.anzeige;
    anzeige.xpGesamt += xp;
    if (xp > 0) anzeige.xp.push_back({XpArt::Serie, xp, 0.0f});
    Auszeichnung a;
    a.serie = true;
    a.kills = kills;
    a.xp = xp;
    anzeige.auszeichnungen.push_back(a);
    FortschrittsEreignis fe;
    fe.art = FortschrittsEreignis::Art::Serie;
    fe.quelle = quelle_.art;
    fe.waffe = (quelle_.art == KillQuelle::Waffe) ? quelle_.waffe : -1;
    fe.serie = kills;
    fe.xp = xp;
    fe.spieler = static_cast<std::int8_t>(aktiverSpieler_);
    fe.hardcore = z_.wellen.hardcore;
    fortschritt_.push_back(fe);
    melde(EreignisArt::Serie, z_.spieler.ort, 1.0f, 0.07f);
    ereignisse_.back().wert = kills;
}

void Spiel::vergibMedaille(Medaille medaille) {
    const MedaillenWerte& w = werte_->medaillen;
    int xp = w.xpFuer(medaille);
    if (z_.wellen.hardcore && werte_->hardcore.xpBonus > 0.0f && xp > 0) {
        xp = static_cast<int>(std::lround(static_cast<float>(xp) * (1.0f + werte_->hardcore.xpBonus)));
    }
    AnzeigeZustand& anzeige = z_.anzeige;
    anzeige.xpGesamt += xp;
    ++anzeige.medaillen[static_cast<std::size_t>(medaille)];
    if (xp > 0) anzeige.xp.push_back({XpArt::Medaille, xp, 0.0f});
    Auszeichnung a;
    a.medaille = medaille;
    a.xp = xp;
    anzeige.auszeichnungen.push_back(a);
    if (anzeige.auszeichnungen.size() > 24) anzeige.auszeichnungen.erase(anzeige.auszeichnungen.begin());
    FortschrittsEreignis fe;
    fe.art = FortschrittsEreignis::Art::Medaille;
    fe.quelle = quelle_.art;
    fe.waffe = (quelle_.art == KillQuelle::Waffe) ? quelle_.waffe : -1;
    fe.medaille = medaille;
    fe.xp = xp;
    fe.spieler = static_cast<std::int8_t>(aktiverSpieler_);
    fe.hardcore = z_.wellen.hardcore;
    fortschritt_.push_back(fe);
    melde(EreignisArt::Medaille, z_.spieler.ort, 1.0f, 0.07f);
    ereignisse_.back().wert = static_cast<int>(medaille);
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
