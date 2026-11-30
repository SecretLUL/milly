#include "kern/spielzustand.h"

#include <cmath>

namespace milly {

const char* medaillenName(Medaille m) {
    switch (m) {
    case Medaille::Kollateral: return "Kollateral";
    case Medaille::Weitschuss: return "Weitschuss";
    case Medaille::Wandkill: return "Wandkill";
    case Medaille::Kopfjaeger: return "Kopfjäger";
    case Medaille::Lautlos: return "Lautlos";
    case Medaille::Feuerwerk: return "Feuerwerk";
    case Medaille::Volltreffer: return "Volltreffer";
    case Medaille::MessersSchneide: return "Auf Messers Schneide";
    case Medaille::InBewegung: return "In Bewegung";
    case Medaille::Dosenoeffner: return "Dosenöffner";
    case Medaille::LetztePatrone: return "Letzte Patrone";
    case Medaille::EinSchussWunder: return "Ein-Schuss-Wunder";
    case Medaille::Blitzschuss: return "Blitzschuss";
    case Medaille::Schnellzieher: return "Schnellzieher";
    case Medaille::Rauchgeist: return "Rauchgeist";
    case Medaille::UnterlaufAss: return "Unterlauf-Ass";
    case Medaille::Entschaerft: return "Entschärft";
    case Medaille::Kettenreaktion: return "Kettenreaktion";
    case Medaille::DurchsVisier: return "Durchs Visier";
    case Medaille::Gegensniper: return "Gegensniper";
    case Medaille::TankKnacker: return "Tank-Knacker";
    case Medaille::Kurzschluss: return "Kurzschluss";
    case Medaille::Demontiert: return "Demontiert";
    case Medaille::TodVonOben: return "Tod von oben";
    case Medaille::Parkour: return "Parkour-Kill";
    case Medaille::Geblendet: return "Geblendet!";
    case Medaille::Falle: return "Falle zugeschnappt";
    case Medaille::Feuerteufel: return "Feuerteufel";
    case Medaille::Unantastbar: return "Unantastbar";
    case Medaille::Nachtjaeger: return "Nachtjäger";
    case Medaille::RisikoSieger: return "Risiko-Sieger";
    case Medaille::Schutzengel: return "Schutzengel";
    case Medaille::LetzterAtemzug: return "Im letzten Atemzug";
    }
    return "?";
}

const char* medaillenKennung(Medaille m) {
    switch (m) {
    case Medaille::Kollateral: return "kollateral";
    case Medaille::Weitschuss: return "weitschuss";
    case Medaille::Wandkill: return "wandkill";
    case Medaille::Kopfjaeger: return "kopfjaeger";
    case Medaille::Lautlos: return "lautlos";
    case Medaille::Feuerwerk: return "feuerwerk";
    case Medaille::Volltreffer: return "volltreffer";
    case Medaille::MessersSchneide: return "messers_schneide";
    case Medaille::InBewegung: return "in_bewegung";
    case Medaille::Dosenoeffner: return "dosenoeffner";
    case Medaille::LetztePatrone: return "letzte_patrone";
    case Medaille::EinSchussWunder: return "ein_schuss_wunder";
    case Medaille::Blitzschuss: return "blitzschuss";
    case Medaille::Schnellzieher: return "schnellzieher";
    case Medaille::Rauchgeist: return "rauchgeist";
    case Medaille::UnterlaufAss: return "unterlauf_ass";
    case Medaille::Entschaerft: return "entschaerft";
    case Medaille::Kettenreaktion: return "kettenreaktion";
    case Medaille::DurchsVisier: return "durchs_visier";
    case Medaille::Gegensniper: return "gegensniper";
    case Medaille::TankKnacker: return "tank_knacker";
    case Medaille::Kurzschluss: return "kurzschluss";
    case Medaille::Demontiert: return "demontiert";
    case Medaille::TodVonOben: return "tod_von_oben";
    case Medaille::Parkour: return "parkour";
    case Medaille::Geblendet: return "geblendet";
    case Medaille::Falle: return "falle";
    case Medaille::Feuerteufel: return "feuerteufel";
    case Medaille::Unantastbar: return "unantastbar";
    case Medaille::Nachtjaeger: return "nachtjaeger";
    case Medaille::RisikoSieger: return "risiko_sieger";
    case Medaille::Schutzengel: return "schutzengel";
    case Medaille::LetzterAtemzug: return "letzter_atemzug";
    }
    return "?";
}

MedaillenStufe medaillenStufe(Medaille m) {
    switch (m) {
    case Medaille::Kollateral:
    case Medaille::Kopfjaeger:
    case Medaille::Kettenreaktion:
    case Medaille::TankKnacker:
    case Medaille::Demontiert:
    case Medaille::Unantastbar:
    case Medaille::RisikoSieger:
    case Medaille::LetzterAtemzug:
        return MedaillenStufe::Gold;
    case Medaille::Weitschuss:
    case Medaille::Wandkill:
    case Medaille::Lautlos:
    case Medaille::Feuerwerk:
    case Medaille::Volltreffer:
    case Medaille::Dosenoeffner:
    case Medaille::Blitzschuss:
    case Medaille::Rauchgeist:
    case Medaille::Entschaerft:
    case Medaille::DurchsVisier:
    case Medaille::Gegensniper:
    case Medaille::Kurzschluss:
    case Medaille::Feuerteufel:
    case Medaille::Nachtjaeger:
    case Medaille::Schutzengel:
        return MedaillenStufe::Silber;
    default:
        return MedaillenStufe::Bronze;
    }
}

const char* torName(int tor) {
    switch (tor) {
    case 0: return "Nordtor";
    case 1: return "Osttor";
    case 2: return "Südtor";
    case 3: return "Westtor";
    }
    return "";
}

const char* serienName(int kills) {
    if (kills <= 1) return "";
    if (kills == 2) return "Doppel-Kill";
    if (kills == 3) return "Dreifach-Kill";
    if (kills == 4) return "Vierfach-Kill";
    if (kills == 5) return "Rampage";
    return "Unaufhaltsam";
}

std::vector<RundenAuszeichnung> berechneRundenAuszeichnungen(const std::vector<RundenAuszeichnungSpieler>& spieler,
                                                             bool koop, int maxKarten) {
    std::vector<RundenAuszeichnung> ergebnis;
    if (spieler.empty() || maxKarten <= 0) return ergebnis;

    struct Kandidat {
        RundenAuszeichnung auszeichnung;
        std::size_t spielerIndex = 0;
    };
    std::vector<Kandidat> kandidaten;

    auto fuegeBesterHinzu = [&](RundenAuszeichnungArt art, auto wertFn, auto nebenFn, int minWert) {
        std::size_t besterIdx = spieler.size();
        int besterWert = minWert - 1;
        int besterTie = -1;
        for (std::size_t i = 0; i < spieler.size(); ++i) {
            const int w = wertFn(spieler[i]);
            if (w < minWert) continue;
            const int tie = spieler[i].kills;
            if (besterIdx == spieler.size() || w > besterWert || (w == besterWert && tie > besterTie)) {
                besterIdx = i;
                besterWert = w;
                besterTie = tie;
            }
        }
        if (besterIdx < spieler.size()) {
            RundenAuszeichnung a;
            a.art = art;
            a.spielerName = spieler[besterIdx].name;
            a.wert = besterWert;
            a.nebenWert = nebenFn(spieler[besterIdx]);
            kandidaten.push_back({std::move(a), besterIdx});
        }
    };

    if (koop) {
        fuegeBesterHinzu(
            RundenAuszeichnungArt::Sanitaeter,
            [](const RundenAuszeichnungSpieler& p) { return p.wiederbelebungen; },
            [](const RundenAuszeichnungSpieler& p) { return p.retterKills; }, 1);
        // Teamplayer: bewertet Vorlagen + Retter-Kills zusammen, zeigt aber Vorlagen als Haupt- und Retter als Nebenwert.
        {
            std::size_t besterIdx = spieler.size();
            int besterPunkte = 0;
            int besterTie = -1;
            for (std::size_t i = 0; i < spieler.size(); ++i) {
                const int punkte = spieler[i].vorlagen + spieler[i].retterKills;
                if (punkte < 1) continue;
                const int tie = spieler[i].kills;
                if (besterIdx == spieler.size() || punkte > besterPunkte || (punkte == besterPunkte && tie > besterTie)) {
                    besterIdx = i;
                    besterPunkte = punkte;
                    besterTie = tie;
                }
            }
            if (besterIdx < spieler.size()) {
                RundenAuszeichnung a;
                a.art = RundenAuszeichnungArt::Teamplayer;
                a.spielerName = spieler[besterIdx].name;
                a.wert = spieler[besterIdx].vorlagen;
                a.nebenWert = spieler[besterIdx].retterKills;
                kandidaten.push_back({std::move(a), besterIdx});
            }
        }
    }
    fuegeBesterHinzu(
        RundenAuszeichnungArt::Kopfjaeger,
        [](const RundenAuszeichnungSpieler& p) { return p.kopfschuesse; },
        [](const RundenAuszeichnungSpieler& p) { return p.kills; }, 1);
    fuegeBesterHinzu(
        RundenAuszeichnungArt::Sprengmeister,
        [](const RundenAuszeichnungSpieler& p) { return p.explosionsKills; },
        [](const RundenAuszeichnungSpieler&) { return 0; }, 1);
    fuegeBesterHinzu(
        RundenAuszeichnungArt::SpezialistenJaeger,
        [](const RundenAuszeichnungSpieler& p) { return p.spezialistenKills; },
        [](const RundenAuszeichnungSpieler&) { return 0; }, 1);

    // Unkaputtbar: wenigster erlittener Schaden unter aktiv kämpfenden Spielern.
    {
        std::size_t besterIdx = spieler.size();
        int besterSchaden = 0;
        int besteKills = -1;
        for (std::size_t i = 0; i < spieler.size(); ++i) {
            const RundenAuszeichnungSpieler& p = spieler[i];
            if (p.kills <= 0 && p.schaden < 100) continue;
            if (!koop && p.welle < 2) continue;
            if (besterIdx == spieler.size() || p.erlittenerSchaden < besterSchaden ||
                (p.erlittenerSchaden == besterSchaden && p.kills > besteKills)) {
                besterIdx = i;
                besterSchaden = p.erlittenerSchaden;
                besteKills = p.kills;
            }
        }
        if (besterIdx < spieler.size()) {
            RundenAuszeichnung a;
            a.art = RundenAuszeichnungArt::Unkaputtbar;
            a.spielerName = spieler[besterIdx].name;
            a.wert = std::max(spieler[besterIdx].erlittenerSchaden, 0);
            a.nebenWert = spieler[besterIdx].welle;
            kandidaten.push_back({std::move(a), besterIdx});
        }
    }

    fuegeBesterHinzu(
        RundenAuszeichnungArt::SchadenSpitzenreiter,
        [](const RundenAuszeichnungSpieler& p) { return p.schaden; },
        [](const RundenAuszeichnungSpieler&) { return 0; }, 100);

    // Im Koop zuerst verschiedene Spieler hervorheben, dann bis maxKarten auffüllen.
    std::vector<bool> vergeben(kandidaten.size(), false);
    if (koop && spieler.size() > 1) {
        std::vector<bool> spielerGesehen(spieler.size(), false);
        for (std::size_t i = 0; i < kandidaten.size() && static_cast<int>(ergebnis.size()) < maxKarten; ++i) {
            if (spielerGesehen[kandidaten[i].spielerIndex]) continue;
            spielerGesehen[kandidaten[i].spielerIndex] = true;
            vergeben[i] = true;
            ergebnis.push_back(kandidaten[i].auszeichnung);
        }
    }
    for (std::size_t i = 0; i < kandidaten.size() && static_cast<int>(ergebnis.size()) < maxKarten; ++i) {
        if (vergeben[i]) continue;
        ergebnis.push_back(kandidaten[i].auszeichnung);
    }
    return ergebnis;
}

namespace {

SpielerZustand mischeSpieler(const SpielerZustand& a, const SpielerZustand& b, float t) {
    SpielerZustand s = b; // Schalter (am Boden, tot ...) gelten vom neuen Takt
    // Nach einem Sprung an einen anderen Ort (Neustart) nicht dazwischen zeichnen.
    if (laenge(b.ort - a.ort) < 3.0f) s.ort = mische(a.ort, b.ort, t);
    s.tempo = mische(a.tempo, b.tempo, t);
    s.bewegt = mische(a.bewegt, b.bewegt, t);
    s.augenhoehe = mische(a.augenhoehe, b.augenhoehe, t);
    s.gier = mische(a.gier, b.gier, t);
    s.neigung = mische(a.neigung, b.neigung, t);
    s.rueckstossGier = mische(a.rueckstossGier, b.rueckstossGier, t);
    s.rueckstossNeigung = mische(a.rueckstossNeigung, b.rueckstossNeigung, t);
    s.wackelGier = mische(a.wackelGier, b.wackelGier, t);
    s.wackelNeigung = mische(a.wackelNeigung, b.wackelNeigung, t);
    s.atem = mische(a.atem, b.atem, t);
    s.duckAnteil = mische(a.duckAnteil, b.duckAnteil, t);
    s.zielAnteil = mische(a.zielAnteil, b.zielAnteil, t);
    s.sprintAnteil = mische(a.sprintAnteil, b.sprintAnteil, t);
    s.wechselAnteil = mische(a.wechselAnteil, b.wechselAnteil, t);
    if (a.klettert && b.klettert) s.kletterAnteil = mische(a.kletterAnteil, b.kletterAnteil, t);
    s.gesundheit = mische(a.gesundheit, b.gesundheit, t);
    if (b.aufhebSchutzRest <= a.aufhebSchutzRest) s.aufhebSchutzRest = mische(a.aufhebSchutzRest, b.aufhebSchutzRest, t);
    if (a.inspektion > 0.0f && b.inspektion >= a.inspektion) s.inspektion = mische(a.inspektion, b.inspektion, t);
    if (b.inspektionZurueck <= a.inspektionZurueck) s.inspektionZurueck = mische(a.inspektionZurueck, b.inspektionZurueck, t);
    if (a.stimAnteil > 0.0f && b.stimAnteil <= a.stimAnteil) s.stimAnteil = mische(a.stimAnteil, b.stimAnteil, t);
    if (b.overdriveRest <= a.overdriveRest) s.overdriveRest = mische(a.overdriveRest, b.overdriveRest, t);
    if (b.betaebtRest <= a.betaebtRest) s.betaebtRest = mische(a.betaebtRest, b.betaebtRest, t);
    if (b.empRest <= a.empRest) s.empRest = mische(a.empRest, b.empRest, t);
    if (a.moerserZielt && b.moerserZielt && a.moerserZielGueltig && b.moerserZielGueltig) {
        s.moerserZielOrt = mische(a.moerserZielOrt, b.moerserZielOrt, t);
    }
    return s;
}

AnsichtZustand mischeAnsicht(const AnsichtZustand& a, const AnsichtZustand& b, float t) {
    AnsichtZustand r;
    r.wippPhase = mische(a.wippPhase, b.wippPhase, t);
    r.wippStaerke = mische(a.wippStaerke, b.wippStaerke, t);
    r.schwankGier = mische(a.schwankGier, b.schwankGier, t);
    r.schwankNeigung = mische(a.schwankNeigung, b.schwankNeigung, t);
    // Stöße (Schuss, Landung) setzen sofort ein und klingen dann weich ab.
    r.waffenRuck = b.waffenRuck > a.waffenRuck ? b.waffenRuck : mische(a.waffenRuck, b.waffenRuck, t);
    r.kameraRuck = b.kameraRuck > a.kameraRuck ? b.kameraRuck : mische(a.kameraRuck, b.kameraRuck, t);
    r.kameraRolle = mische(a.kameraRolle, b.kameraRolle, t);
    r.landung = b.landung > a.landung ? b.landung : mische(a.landung, b.landung, t);
    return r;
}

void mischeWaffePov(WaffenZustand& wz, const WaffenZustand& a, const WaffenZustand& b, float t) {
    wz.nachladeAnteil = b.laedtNach && a.laedtNach
                            ? mische(a.nachladeAnteil, b.nachladeAnteil, t)
                            : b.nachladeAnteil;
    wz.streuungGrad = mische(a.streuungGrad, b.streuungGrad, t);
    if (a.laedtNach && b.laedtNach && b.nachladeZeit >= a.nachladeZeit) {
        wz.nachladeZeit = mische(a.nachladeZeit, b.nachladeZeit, t);
    }
    wz.zweibeinAnteil = mische(a.zweibeinAnteil, b.zweibeinAnteil, t);
    if (a.klasse == b.klasse) wz.pumpAnteil = mische(a.pumpAnteil, b.pumpAnteil, t);
    if (a.laserAn && b.laserAn && laenge(b.laserEnde - a.laserEnde) < 3.0f) {
        wz.laserEnde = mische(a.laserEnde, b.laserEnde, t);
    }
    wz.muendungsfeuer = b.muendungsfeuer > a.muendungsfeuer
                            ? b.muendungsfeuer
                            : mische(a.muendungsfeuer, b.muendungsfeuer, t);
}

} // namespace

SpielZustand mische(const SpielZustand& a, const SpielZustand& b, float t) {
    if (t >= 1.0f) return b; // exakt der neue Takt, ohne Rundungsreste
    if (t <= 0.0f) return a;

    SpielZustand z = b;
    z.spieler = mischeSpieler(a.spieler, b.spieler, t);
    z.ansicht = mischeAnsicht(a.ansicht, b.ansicht, t);
    mischeWaffePov(z.waffe, a.waffe, b.waffe, t);

    const std::size_t anzahl = std::min(a.soldaten.size(), b.soldaten.size());
    for (std::size_t i = 0; i < anzahl; ++i) {
        const SoldatZustand& sa = a.soldaten[i];
        const SoldatZustand& sb = b.soldaten[i];
        SoldatZustand& s = z.soldaten[i];
        if (sa.lebt && sb.lebt && laenge(sb.figur.pos - sa.figur.pos) < 3.0f) {
            s.figur = mische(sa.figur, sb.figur, t);
            s.wurfAnteil = sb.wurfAnteil > sa.wurfAnteil ? sb.wurfAnteil : mische(sa.wurfAnteil, sb.wurfAnteil, t);
            s.schildOffen = mische(sa.schildOffen, sb.schildOffen, t);
            s.lauf = mische(sa.lauf, sb.lauf, t);
            s.katanaAnteil = sb.katanaAnteil >= sa.katanaAnteil ? mische(sa.katanaAnteil, sb.katanaAnteil, t) : sb.katanaAnteil;
            s.teleportEffekt = sb.teleportEffekt > sa.teleportEffekt ? sb.teleportEffekt : mische(sa.teleportEffekt, sb.teleportEffekt, t);
            if (sa.typ == sb.typ && std::fabs(sb.maxGesundheit - sa.maxGesundheit) < 1.0f) {
                s.gesundheit = mische(sa.gesundheit, sb.gesundheit, t);
            }
        } else if (sa.leiche && sb.leiche && !sa.lebt && !sb.lebt) {
            for (std::size_t k = 0; k < s.teile.size(); ++k) s.teile[k] = mische(sa.teile[k], sb.teile[k], t);
            s.leichenAlter = mische(sa.leichenAlter, sb.leichenAlter, t);
        }
        s.trefferBlitz = sb.trefferBlitz > sa.trefferBlitz ? sb.trefferBlitz : mische(sa.trefferBlitz, sb.trefferBlitz, t);
        // Treffer-Reaktion (M5a): ein neuer Treffer gilt sofort, sonst läuft die Zeit weich weiter.
        if (sb.reaktionAlter >= sa.reaktionAlter) s.reaktionAlter = mische(sa.reaktionAlter, sb.reaktionAlter, t);
    }

    // Liegende Körper (M5a): über ihre Nummer zuordnen (die Liste kann sich verschieben).
    for (LiegenderKoerper& k : z.koerper) {
        for (const LiegenderKoerper& ka : a.koerper) {
            if (ka.nummer != k.nummer) continue;
            for (std::size_t j = 0; j < k.teile.size(); ++j) k.teile[j] = mische(ka.teile[j], k.teile[j], t);
            k.alter = mische(ka.alter, k.alter, t);
            break;
        }
    }

    // Einblendungen: Alter weich weiterzählen, wenn es dieselben Einträge sind.
    if (a.anzeige.xp.size() == b.anzeige.xp.size()) {
        for (std::size_t i = 0; i < z.anzeige.xp.size(); ++i) {
            z.anzeige.xp[i].alter = mische(a.anzeige.xp[i].alter, b.anzeige.xp[i].alter, t);
        }
    }
    if (a.anzeige.killFeed.size() == b.anzeige.killFeed.size()) {
        for (std::size_t i = 0; i < z.anzeige.killFeed.size(); ++i) {
            z.anzeige.killFeed[i].alter = mische(a.anzeige.killFeed[i].alter, b.anzeige.killFeed[i].alter, t);
        }
    }
    if (a.anzeige.auszeichnungen.size() == b.anzeige.auszeichnungen.size()) {
        for (std::size_t i = 0; i < z.anzeige.auszeichnungen.size(); ++i) {
            z.anzeige.auszeichnungen[i].alter = mische(a.anzeige.auszeichnungen[i].alter, b.anzeige.auszeichnungen[i].alter, t);
        }
    }
    if (a.anzeige.schaden.size() == b.anzeige.schaden.size()) {
        for (std::size_t i = 0; i < z.anzeige.schaden.size(); ++i) {
            z.anzeige.schaden[i].alter = mische(a.anzeige.schaden[i].alter, b.anzeige.schaden[i].alter, t);
        }
    }
    if (a.anzeige.zahlen.size() == b.anzeige.zahlen.size()) {
        for (std::size_t i = 0; i < z.anzeige.zahlen.size(); ++i) {
            z.anzeige.zahlen[i].alter = mische(a.anzeige.zahlen[i].alter, b.anzeige.zahlen[i].alter, t);
        }
    }
    // Granaten und Explosionen: weich weiterzeichnen, solange es dieselben sind.
    if (a.granaten.size() == b.granaten.size()) {
        for (std::size_t i = 0; i < z.granaten.size(); ++i) {
            z.granaten[i].ort = mische(a.granaten[i].ort, b.granaten[i].ort, t);
        }
    }
    if (a.explosionen.size() == b.explosionen.size()) {
        for (std::size_t i = 0; i < z.explosionen.size(); ++i) {
            z.explosionen[i].alter = mische(a.explosionen[i].alter, b.explosionen[i].alter, t);
        }
    }
    if (a.helme.size() == b.helme.size()) {
        for (std::size_t i = 0; i < z.helme.size(); ++i) {
            z.helme[i].ort = mische(a.helme[i].ort, b.helme[i].ort, t);
            z.helme[i].drehung = mische(a.helme[i].drehung, b.helme[i].drehung, t);
        }
    }
    if (a.rauch.size() == b.rauch.size()) {
        for (std::size_t i = 0; i < z.rauch.size(); ++i) z.rauch[i].alter = mische(a.rauch[i].alter, b.rauch[i].alter, t);
    }
    if (a.vex.aktiv && b.vex.aktiv) {
        z.vex.gesundheit = mische(a.vex.gesundheit, b.vex.gesundheit, t);
        z.vex.schild = mische(a.vex.schild, b.vex.schild, t);
        if (b.vex.napalmRest <= a.vex.napalmRest) z.vex.napalmRest = mische(a.vex.napalmRest, b.vex.napalmRest, t);
    }
    // Sentry Guns (Phase 1 Boss): nach ID zuordnen und Kopf-Drehung/Laser weich interpolieren.
    for (SentryZustand& sb : z.sentries) {
        for (const SentryZustand& sa : a.sentries) {
            if (sa.id != sb.id) continue;
            sb.gier = sa.gier + winkelUnterschied(sa.gier, sb.gier) * t;
            sb.neigung = mische(sa.neigung, sb.neigung, t);
            sb.aufbauAnteil = mische(sa.aufbauAnteil, sb.aufbauAnteil, t);
            sb.trefferBlitz = sb.trefferBlitz > sa.trefferBlitz ? sb.trefferBlitz : mische(sa.trefferBlitz, sb.trefferBlitz, t);
            sb.muendungsfeuer = sb.muendungsfeuer > sa.muendungsfeuer ? sb.muendungsfeuer : mische(sa.muendungsfeuer, sb.muendungsfeuer, t);
            if (sa.laserAn && sb.laserAn && laenge(sb.laserEnde - sa.laserEnde) < 4.0f) {
                sb.laserEnde = mische(sa.laserEnde, sb.laserEnde, t);
            }
            break;
        }
    }
    if (a.anzeige.entdeckt.size() == b.anzeige.entdeckt.size()) {
        for (std::size_t i = 0; i < z.anzeige.entdeckt.size(); ++i) {
            z.anzeige.entdeckt[i].alter = mische(a.anzeige.entdeckt[i].alter, b.anzeige.entdeckt[i].alter, t);
        }
    }
    z.anzeige.blendung = mische(a.anzeige.blendung, b.anzeige.blendung, t);
    z.spieler.plattenAnteil = mische(a.spieler.plattenAnteil, b.spieler.plattenAnteil, t);
    z.spieler.messerAnteil = b.spieler.messerAnteil > a.spieler.messerAnteil
                                 ? mische(a.spieler.messerAnteil, b.spieler.messerAnteil, t)
                                 : b.spieler.messerAnteil;
    z.spieler.wurfAnteil = mische(a.spieler.wurfAnteil, b.spieler.wurfAnteil, t);
    if (b.anzeige.trefferMarke <= a.anzeige.trefferMarke) {
        z.anzeige.trefferMarke = mische(a.anzeige.trefferMarke, b.anzeige.trefferMarke, t);
    }
    if (b.anzeige.schadenBlitz <= a.anzeige.schadenBlitz) {
        z.anzeige.schadenBlitz = mische(a.anzeige.schadenBlitz, b.anzeige.schadenBlitz, t);
    }
    // Koop: Mitspieler nach Platz zuordnen und weich interpolieren.
    for (MitspielerZustand& mb : z.mitspieler) {
        for (const MitspielerZustand& ma : a.mitspieler) {
            if (ma.platz != mb.platz) continue;
            if (laenge(mb.ort - ma.ort) < 4.0f) mb.ort = mische(ma.ort, mb.ort, t);
            mb.tempo = mische(ma.tempo, mb.tempo, t);
            mb.gier = ma.gier + std::remainder(mb.gier - ma.gier, 2.0f * PI) * t;
            mb.neigung = mische(ma.neigung, mb.neigung, t);
            mb.duckAnteil = mische(ma.duckAnteil, mb.duckAnteil, t);
            mb.sprintAnteil = mische(ma.sprintAnteil, mb.sprintAnteil, t);
            mb.zielAnteil = mische(ma.zielAnteil, mb.zielAnteil, t);
            mb.schrittPhase = mische(ma.schrittPhase, mb.schrittPhase, t);
            mb.gesundheit = mische(ma.gesundheit, mb.gesundheit, t);
            mb.aufhebeFortschritt = mische(ma.aufhebeFortschritt, mb.aufhebeFortschritt, t);
            mb.muendungsfeuer = mb.muendungsfeuer > ma.muendungsfeuer
                                    ? mb.muendungsfeuer
                                    : mische(ma.muendungsfeuer, mb.muendungsfeuer, t);
            break;
        }
    }
    if (a.zuschauer.aktiv && b.zuschauer.aktiv && a.zuschauer.platz == b.zuschauer.platz) {
        z.zuschauer.spieler = mischeSpieler(a.zuschauer.spieler, b.zuschauer.spieler, t);
        z.zuschauer.spieler.gier = a.zuschauer.spieler.gier +
                                   std::remainder(b.zuschauer.spieler.gier - a.zuschauer.spieler.gier, 2.0f * PI) * t;
        z.zuschauer.spieler.plattenAnteil = mische(a.zuschauer.spieler.plattenAnteil, b.zuschauer.spieler.plattenAnteil, t);
        z.zuschauer.spieler.messerAnteil =
            b.zuschauer.spieler.messerAnteil > a.zuschauer.spieler.messerAnteil
                ? mische(a.zuschauer.spieler.messerAnteil, b.zuschauer.spieler.messerAnteil, t)
                : b.zuschauer.spieler.messerAnteil;
        z.zuschauer.spieler.wurfAnteil = mische(a.zuschauer.spieler.wurfAnteil, b.zuschauer.spieler.wurfAnteil, t);
        z.zuschauer.spieler.granateKochen = mische(a.zuschauer.spieler.granateKochen, b.zuschauer.spieler.granateKochen, t);
        z.zuschauer.spieler.hebeAufAnteil = mische(a.zuschauer.spieler.hebeAufAnteil, b.zuschauer.spieler.hebeAufAnteil, t);
        z.zuschauer.spieler.aufhebeFortschritt =
            mische(a.zuschauer.spieler.aufhebeFortschritt, b.zuschauer.spieler.aufhebeFortschritt, t);
        z.zuschauer.ansicht = mischeAnsicht(a.zuschauer.ansicht, b.zuschauer.ansicht, t);
        mischeWaffePov(z.zuschauer.waffe, a.zuschauer.waffe, b.zuschauer.waffe, t);
        if (z.zuschauer.aktiveWaffe >= 0 && z.zuschauer.aktiveWaffe < ZUSTAND_WAFFEN_PLAETZE) {
            z.zuschauer.waffenPlaetze[static_cast<std::size_t>(z.zuschauer.aktiveWaffe)] = z.zuschauer.waffe;
        }
    }
    return z;
}

} // namespace milly
