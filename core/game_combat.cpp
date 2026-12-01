// Kampf- & Trefferlogik der Spielregeln: Soldaten-Schaden, Trefferzonen, Helme,
// Testmap-Soldaten, liegende Körper sowie Kill-Auswertung, Serien und Medaillen.
#include "core/game.h"

#include "core/game_helpers.h"

#include <algorithm>
#include <cmath>

namespace milly {

using namespace spielhilfe;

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


} // namespace milly
