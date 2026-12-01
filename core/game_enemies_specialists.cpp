// Gegner-Spezialisten im Wellen-Modus: Juggernaut, Infiltrator, Grenadier,
// Sniper, Sprengläufer (Bomber) und Schildträger.
#include "core/game.h"

#include "core/game_enemies_internal.h"
#include "core/game_helpers.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

namespace milly {

using namespace spielhilfe;
using namespace gegner_intern;

// --- Juggernaut: geht langsam auf den Spieler zu und hält mit dem LMG drauf ---------------

void Spiel::denkeJuggernaut(std::size_t nummer) {
    SoldatIntern& intern = soldaten_[nummer];
    const float d = abstandWaagerecht(z_.soldaten[nummer].figur.pos, intern.letzterOrt);
    if (!intern.sieht || d > werte_->juggernaut.kampfAbstand) setzeLaufziel(nummer, intern.letzterOrt, false);
    else bleibeStehen(nummer);
    intern.kiUhr = 0.6f;
}

// Dauerfeuer in langen, gnadenlosen Stößen aus der Rotary-Minigun.
// Vor jedem Feuerstoß läuft der Lauf hör- und sichtbar an (anlauf); dazwischen liegen die zwei Fenster,
// in denen man ihn angehen kann: Abkühlen der glühenden Läufe (kurz) und Nachladen des Gurts (lang).
// f.anschlag zeigt der Darstellung (auch über Koop-Snapshots) sauber seinen Zustand:
//   ~0.25 = Nachladen, ~0.45 = Abkühlen, ~0.50 = Anrücken, 0.60..0.90 = Minigun-Anlauf, 1.0 = Dauerfeuer.
void Spiel::kaempfeJuggernaut(std::size_t nummer, float entfernung) {
    SoldatZustand& g = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
    Figur& f = g.figur;
    const JuggernautWerte& j = werte_->juggernaut;
    f.ducken = naehere(f.ducken, 0.0f, 4.0f * DT);
    // Abkühlen und Nachladen laufen weiter, auch wenn er den Spieler gerade nicht sieht.
    intern.pause = std::max(intern.pause - DT, 0.0f);
    if (intern.nachladen > 0.0f) {
        intern.nachladen -= DT;
        if (intern.nachladen <= 0.0f) {
            intern.nachladen = 0.0f;
            intern.gurt = j.gurt;
        }
    }
    if (intern.nachladen > 0.0f) {
        intern.zielUhr = 0.0f;
        f.anschlag = naehere(f.anschlag, 0.25f, 3.0f * DT);
        return;
    }
    if (intern.pause > 0.0f) {
        intern.zielUhr = 0.0f;
        f.anschlag = naehere(f.anschlag, 0.45f, 3.0f * DT);
        if (intern.sieht && !gegnerGeblendet(nummer) && !z_.spieler.tot && !z_.spieler.amBodenLiegt &&
            !z_.spieler.ausgeblutet) {
            dreheGegnerZu(nummer, z_.spieler.ort, j.drehTempo);
        }
        return;
    }
    if (!intern.sieht || gegnerGeblendet(nummer) || entfernung > j.reichweite || z_.spieler.tot || z_.spieler.amBodenLiegt ||
        z_.spieler.ausgeblutet) {
        intern.zielUhr = std::max(intern.zielUhr - 1.5f * DT, 0.0f);
        f.anschlag = naehere(f.anschlag, 0.50f, 3.0f * DT);
        return;
    }
    // Er dreht sich schwerfällig: Wer um ihn herumläuft, ist kurz aus der Schusslinie.
    if (!dreheGegnerZu(nummer, z_.spieler.ort, j.drehTempo)) {
        intern.zielUhr = std::max(intern.zielUhr - 1.2f * DT, 0.0f);
        f.anschlag = naehere(f.anschlag, 0.52f, 3.0f * DT);
        return;
    }
    if (intern.reaktion > 0.0f) {
        intern.reaktion -= DT;
        f.anschlag = naehere(f.anschlag, 0.55f, 4.0f * DT);
        return;
    }
    // Hör- und sichtbarer Anlauf der Rotary-Minigun vor dem Feuerstoß.
    if (intern.zielUhr < j.anlauf) {
        intern.zielUhr += DT;
        const float anlaufAnteil = j.anlauf > 0.001f ? std::clamp(intern.zielUhr / j.anlauf, 0.0f, 1.0f) : 1.0f;
        f.anschlag = 0.60f + 0.30f * anlaufAnteil;
        if (intern.zielUhr < j.anlauf) return;
    }
    f.anschlag = 1.0f;
    intern.schussUhr -= DT;
    while (intern.schussUhr <= 0.0f && !z_.spieler.tot && !z_.spieler.amBodenLiegt && !z_.spieler.ausgeblutet) {
        gegnerSchiesst(nummer, std::clamp(intern.schussUhr + DT, 0.0f, DT));
        intern.schussUhr += 60.0f / j.feuerrate;
        if (--intern.gurt <= 0) {
            intern.nachladen = j.nachladen;
            intern.imFeuerstoss = 0;
            intern.zielUhr = 0.0f;
            intern.schussUhr = 0.0f;
            break;
        }
        if (++intern.imFeuerstoss >= j.feuerstoss) {
            intern.imFeuerstoss = 0;
            intern.pause = j.abkuehlen * zufall_.bereich(0.85f, 1.2f);
            intern.zielUhr = 0.0f;
            intern.schussUhr = 0.0f;
            break;
        }
    }
}

// --- Infiltrator: sehr schnell und lautlos, umläuft das Sichtfeld in den Rücken, taktischer Rauch, Haken-Sprint, MP & Messer ---

bool Spiel::infiltratorWirftRauch(std::size_t nummer) {
    SoldatZustand& g = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
    const InfiltratorWerte& in = werte_->infiltrator;
    if (intern.rauchVerbraucht || gegnerStehen_ || !g.lebt) return false;
    if (z_.spieler.tot || z_.spieler.amBodenLiegt || z_.spieler.ausgeblutet) return false;
    if (koopAktiv_ && aktiverSpieler_ >= 0 && !istSpielerZielbar(aktiverSpieler_)) return false;
    if (in.rauchDauer <= 0.0f || in.rauchRadius <= 0.0f) return false;
    const Vec3 ort = g.figur.pos;
    const Vec3 zumSpieler = normiert(waagerecht(z_.spieler.ort - ort));
    const Vec3 rauchOrt = ort + zumSpieler * 1.2f + Vec3{0.0f, 0.25f, 0.0f};
    Rauchwolke wolke;
    wolke.ort = rauchOrt;
    wolke.dauer = in.rauchDauer;
    wolke.radius = in.rauchRadius;
    wolke.alter = std::min(werte_->rauch.aufbau * 0.45f, in.rauchDauer * 0.1f);
    z_.rauch.push_back(wolke);
    melde(EreignisArt::RauchStart, rauchOrt);
    intern.rauchVerbraucht = true;
    intern.flankenSeite = -intern.flankenSeite; // sofort zur Gegenflanke ausbrechen
    intern.rauchFluchtRest = 3.2f;
    intern.kiUhr = 0.0f;
    g.wurfAnteil = 1.0f;
    return true;
}

void Spiel::denkeInfiltrator(std::size_t nummer) {
    SoldatIntern& intern = soldaten_[nummer];
    const InfiltratorWerte& in = werte_->infiltrator;
    const SpielerZustand& s = z_.spieler;
    const Vec3 ort = z_.soldaten[nummer].figur.pos;
    const float d = abstandWaagerecht(ort, intern.letzterOrt);
    const Vec3 spielerVorn{std::sin(s.gier), 0.0f, std::cos(s.gier)};
    const Vec3 spielerHinten{-spielerVorn.x, 0.0f, -spielerVorn.z};
    const Vec3 spielerQuer{-spielerVorn.z, 0.0f, spielerVorn.x};
    const Vec3 vomSpieler = normiert(waagerecht(ort - s.ort));
    const float vorSpieler = laenge(vomSpieler) > 0.1f ? skalar(vomSpieler, spielerVorn) : 1.0f;

    // Frontal auf mittlere/große Distanz entdeckt: einmalig taktischen Rauch zünden und auf die Gegenseite ausbrechen.
    if (!intern.rauchVerbraucht && intern.sieht && vorSpieler > 0.72f && d >= 8.0f && d <= 26.0f) {
        infiltratorWirftRauch(nummer);
    }

    // Nah genug (<= flanke_bis) oder der Spieler steht erhöht auf einem Container/Podest: direkt vorstoßen & hochklettern.
    const bool andereHoehe = std::fabs(ort.y - intern.letzterOrt.y) > 1.0f;
    if (d <= in.flankeBis || (andereHoehe && d <= 14.0f) || in.flankeAbstand <= 0.0f) {
        if (d > 0.75f * in.messerReichweite || andereHoehe || !intern.sieht) setzeLaufziel(nummer, intern.letzterOrt, true);
        else bleibeStehen(nummer);
        intern.kiUhr = 0.25f;
        return;
    }

    // Echtes Rücken-Flankieren anhand der aktuellen Blickrichtung des Spielers:
    // Vor dem Spieler -> scharf seitlich aus dem Sichtfeld ausbrechen; seitlich -> in den Rücken eindrehen;
    // bereits hinter dem Spieler -> direkt in den Rücken aufschließen.
    auto flankenWunsch = [&](float seite) {
        if (vorSpieler > 0.20f || intern.rauchFluchtRest > 0.0f) {
            const float weite = intern.rauchFluchtRest > 0.0f ? in.flankeAbstand * 1.1f : in.flankeAbstand;
            return intern.letzterOrt + spielerQuer * (seite * weite) + spielerHinten * 3.5f;
        }
        if (vorSpieler >= -0.35f) {
            const float seiteRest = std::clamp((d - in.flankeBis) / std::max(in.flankeAbstand, 1.0f), 0.25f, 0.75f);
            return intern.letzterOrt + spielerHinten * std::clamp(d * 0.45f, 3.0f, 5.5f) +
                   spielerQuer * (seite * in.flankeAbstand * seiteRest);
        }
        return intern.letzterOrt + spielerHinten * std::min(1.4f, 0.3f * d);
    };

    const KoopBodenLage lage = leseKoopBodenLage(koopAktiv_, slots_);
    auto punktFreiVonBoden = [&](Vec3 p) {
        return !lage.hatIsolierte() || lage.nahAnIsoliertemBoden(p, DOWNED_ANTI_CAMP_RADIUS) < 0;
    };

    Vec3 basisZiel = intern.letzterOrt;
    if (const auto p = nav_.naechsterPunkt(flankenWunsch(intern.flankenSeite), 4.0f); p && punktFreiVonBoden(*p)) {
        basisZiel = *p;
    } else if (const auto gegen = nav_.naechsterPunkt(flankenWunsch(-intern.flankenSeite), 4.0f);
               gegen && punktFreiVonBoden(*gegen)) {
        intern.flankenSeite = -intern.flankenSeite;
        basisZiel = *gegen;
    }

    // Deterministische Ausweich-Haken (Zickzack) im Sprint, sauber auf der Lauffläche.
    if (in.hakenWeite > 0.0f && d > in.messerReichweite + 1.5f && d < 28.0f) {
        const Vec3 zuZiel = waagerecht(basisZiel - ort);
        const float strecke = laenge(zuZiel);
        if (strecke > 3.0f) {
            const Vec3 vor = zuZiel * (1.0f / strecke);
            const Vec3 quer{-vor.z, 0.0f, vor.x};
            const float staerke = (vorSpieler > 0.25f || intern.alarm > 0.0f) ? 1.0f : 0.65f;
            const float schritt = std::min(strecke * 0.7f, 6.5f);
            auto versucheHaken = [&](float seite) -> std::optional<Vec3> {
                const Vec3 etappe = ort + vor * schritt + quer * (seite * in.hakenWeite * staerke);
                const auto p = nav_.naechsterPunkt(etappe, 2.0f);
                if (p && punktFreiVonBoden(*p) && nav_.geradeFrei(ort, *p)) return p;
                return std::nullopt;
            };
            if (const auto haken = versucheHaken(intern.hakenSeite)) {
                setzeLaufziel(nummer, *haken, true);
                intern.kiUhr = 0.28f;
                return;
            }
            if (const auto gegenHaken = versucheHaken(-intern.hakenSeite)) {
                intern.hakenSeite = -intern.hakenSeite;
                setzeLaufziel(nummer, *gegenHaken, true);
                intern.kiUhr = 0.28f;
                return;
            }
        }
    }

    setzeLaufziel(nummer, basisZiel, true);
    intern.kiUhr = 0.35f;
}

void Spiel::kaempfeInfiltrator(std::size_t nummer, float entfernung) {
    SoldatZustand& g = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
    Figur& f = g.figur;
    const InfiltratorWerte& in = werte_->infiltrator;
    const SpielerZustand& s = z_.spieler;
    f.ducken = naehere(f.ducken, 0.0f, 4.0f * DT);
    intern.messerSperre = std::max(intern.messerSperre - DT, 0.0f);
    intern.rauchFluchtRest = std::max(intern.rauchFluchtRest - DT, 0.0f);
    if (s.tot || s.amBodenLiegt || s.ausgeblutet) {
        intern.messerUhr = -1.0f;
        f.anschlag = naehere(f.anschlag, 0.0f, 3.0f * DT);
        return;
    }
    f.anschlag = naehere(f.anschlag, 1.0f, 5.0f * DT);
    intern.hakenUhr -= DT;
    if (intern.hakenUhr <= 0.0f) {
        intern.hakenSeite = -intern.hakenSeite;
        intern.hakenUhr = in.hakenTakt * zufall_.bereich(0.85f, 1.20f);
        intern.kiUhr = std::min(intern.kiUhr, 0.05f);
    }
    const float nah = laenge(f.pos - s.ort);
    const bool gleicheHoehe = std::fabs(f.pos.y - s.ort.y) < 1.5f;

    // Ein Stich läuft: erst ausholen (sichtbar), dann trifft er, wenn der Spieler noch in Reichweite ist.
    // Von hinten (±messer_ruecken_winkel hinter dem Rücken des Spielers): starker Rückenstich!
    if (intern.messerUhr >= 0.0f) {
        intern.messerUhr += DT;
        dreheGegnerZu(nummer, s.ort, werte_->soldat.drehTempo);
        if (intern.messerUhr >= in.messerAusholen) {
            intern.messerUhr = -1.0f;
            intern.messerSperre = in.messerPause;
            const bool trifft = !s.tot && !s.amBodenLiegt && !s.ausgeblutet && gleicheHoehe && nah < in.messerReichweite + 0.6f;
            melde(EreignisArt::GegnerMesser, f.pos + Vec3{0.0f, 1.2f, 0.0f});
            ereignisse_.back().wert = trifft ? 1 : 0;
            if (trifft) {
                float sf = (z_.wellen.phase == WellenPhase::Kampf && z_.wellen.risikoAktiv == WellenRisiko::OhneRegeneration)
                               ? werte_->wellenRisiko.ohneRegenSchadenFaktor
                               : 1.0f;
                if (z_.wellen.hardcore) sf *= werte_->hardcore.gegnerSchadenFaktor;
                const Vec3 spielerVorn{std::sin(s.gier), 0.0f, std::cos(s.gier)};
                const Vec3 diff = waagerecht(f.pos - s.ort);
                const float diffL = laenge(diff);
                const bool vonHinten = diffL > 0.05f &&
                                       skalar(diff * (1.0f / diffL), Vec3{-spielerVorn.x, 0.0f, -spielerVorn.z}) >=
                                           std::cos(gradZuBogen(in.messerRueckenWinkel));
                schadeSpieler((vonHinten ? in.messerRueckenSchaden : in.messerSchaden) * sf, f.pos);
                if (koopAktiv_ && aktiverSpieler_ >= 0 && aktiverSpieler_ < MAX_KOOP_SPIELER) {
                    intern.zuletztBedroht[static_cast<std::size_t>(aktiverSpieler_)] = 0.0f;
                    if (z_.spieler.amBodenLiegt) {
                        intern.sieht = false;
                        intern.kiUhr = 0.0f;
                    }
                }
            }
        }
        return;
    }
    if (!intern.sieht || gegnerGeblendet(nummer)) return;
    if (!dreheGegnerZu(nummer, s.ort, werte_->soldat.drehTempo)) return;
    if (intern.reaktion > 0.0f) {
        intern.reaktion -= DT;
        return;
    }
    if (gleicheHoehe && nah < in.messerReichweite && intern.messerSperre <= 0.0f) {
        intern.messerUhr = 0.0f;
        g.wurfAnteil = 1.0f; // sichtbares Ausholen (die Armbewegung des Granatwurfs)
        return;
    }
    // Kurze Feuerstöße aus der gedämpften MP, auch im Laufen.
    if (entfernung > in.reichweite) return;
    if (intern.pause > 0.0f) {
        intern.pause -= DT;
        return;
    }
    intern.schussUhr -= DT;
    while (intern.schussUhr <= 0.0f && !s.tot && !s.amBodenLiegt && !s.ausgeblutet) {
        gegnerSchiesst(nummer, std::clamp(intern.schussUhr + DT, 0.0f, DT));
        intern.schussUhr += 60.0f / in.feuerrate;
        if (++intern.imFeuerstoss >= in.feuerstoss) {
            intern.imFeuerstoss = 0;
            intern.pause = in.feuerstossPause * zufall_.bereich(0.8f, 1.3f);
            intern.schussUhr = 0.0f;
            break;
        }
    }
}

// --- Grenadier: hält Abstand und schießt Granaten im Bogen, auch hinter die Deckung --------

void Spiel::denkeGrenadier(std::size_t nummer) {
    SoldatIntern& intern = soldaten_[nummer];
    const GrenadierWerte& gr = werte_->grenadier;
    const float d = abstandWaagerecht(z_.soldaten[nummer].figur.pos, intern.letzterOrt);
    intern.kiUhr = zufall_.bereich(0.8f, 1.3f);
    intern.ausweichen = false;
    if (d < gr.reichweiteMin + 2.0f) {
        // Zu nah für den Granatwerfer: Abstand gewinnen.
        intern.ausweichen = weicheZurueck(nummer, 9.0f);
        if (!intern.ausweichen) bleibeStehen(nummer);
        return;
    }
    // Zu weit weg, den Spieler zu lange nicht gesehen oder keine freie Flugbahn: näher heran.
    if (d > gr.reichweiteMax - 4.0f || (!intern.sieht && intern.ohneSicht > gr.ohneSichtBis) || intern.ohneSchussfeld >= 3.0f) {
        intern.ohneSchussfeld = 0.0f;
        setzeLaufziel(nummer, intern.letzterOrt, true);
        return;
    }
    bleibeStehen(nummer); // in Reichweite: stehen und schießen (kaempfeGrenadier)
}

void Spiel::kaempfeGrenadier(std::size_t nummer) {
    SoldatZustand& g = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
    Figur& f = g.figur;
    const GrenadierWerte& gr = werte_->grenadier;
    f.ducken = naehere(f.ducken, 0.0f, 4.0f * DT);
    intern.pause = std::max(intern.pause - DT, 0.0f);
    const float tempo = laenge(waagerecht(intern.tempo));
    // Er schießt auch noch eine Weile auf die Stelle, an der er den Spieler zuletzt gesehen hat (hinter die Deckung).
    const bool kennt = intern.sieht || intern.ohneSicht <= gr.ohneSichtBis;
    const KoopBodenLage lage = leseKoopBodenLage(koopAktiv_, slots_);
    const bool zielAufBoden = lage.hatIsolierte() && lage.nahAnIsoliertemBoden(intern.letzterOrt, DOWNED_DECKUNG_MIN) >= 0;
    const bool bereit = kennt && !zielAufBoden && !intern.ausweichen && tempo <= 1.5f && !gegnerGeblendet(nummer) &&
                        !z_.spieler.tot && !z_.spieler.amBodenLiegt && !z_.spieler.ausgeblutet;
    // Das Anlegen sieht man: Er hebt den Granatwerfer erst kurz vor dem Schuss.
    f.anschlag = naehere(f.anschlag, bereit && intern.pause <= 0.0f ? 1.0f : 0.3f, 4.0f * DT);
    if (!bereit) {
        intern.zielUhr = 0.0f;
        return;
    }
    const Vec3 zielOrt = intern.letzterOrt;
    if (!dreheGegnerZu(nummer, zielOrt, werte_->soldat.drehTempo)) return;
    if (intern.reaktion > 0.0f) {
        intern.reaktion -= DT;
        return;
    }
    if (intern.pause > 0.0f) return;
    const float d = abstandWaagerecht(f.pos, zielOrt);
    if (d < gr.reichweiteMin || d > gr.reichweiteMax) {
        intern.zielUhr = 0.0f;
        return;
    }
    intern.zielUhr += DT;
    if (intern.zielUhr < gr.anlegen) return;
    intern.zielUhr = 0.0f;
    if (!gegnerFeuertGranate(nummer, zielOrt)) {
        intern.pause = 1.0f; // keine freie Flugbahn: gleich noch einmal versuchen, sonst rückt er näher (denkeGrenadier)
        intern.ohneSchussfeld += 1.0f;
        return;
    }
    intern.ohneSchussfeld = 0.0f;
    intern.pause = gr.pause * zufall_.bereich(0.9f, 1.25f);
    // Nach dem Schuss ein paar Schritte zur Seite, damit er nicht wie angewurzelt steht.
    if (const auto platz = nav_.zufallsPunkt(f.pos, 5.0f, zufall_);
        platz && (!lage.hatIsolierte() || lage.nahAnIsoliertemBoden(*platz, DOWNED_HALT_MIN) < 0)) {
        setzeLaufziel(nummer, *platz, false);
        intern.kiUhr = std::max(intern.kiUhr, 2.0f);
    }
}

bool Spiel::gegnerFeuertGranate(std::size_t nummer, Vec3 zielOrt) {
    const SoldatZustand& g = z_.soldaten[nummer];
    const GrenadierWerte& gr = werte_->grenadier;
    const FigurPose pose = berechnePose(g.figur);
    const Vec3 start = transformierePunkt(pose[static_cast<std::size_t>(TeilArt::Waffe)].welt, {0.0f, 0.0f, 0.5f});
    // Er zielt nicht genau; wer läuft, rennt, rutscht oder springt, ist schwerer zu treffen.
    const float spielerTempo = laenge(waagerecht(z_.spieler.bewegt));
    const float laufBasis = std::max(werte_->spieler.laufTempo, 0.1f);
    float streuFaktor = 1.0f;
    if (z_.spieler.rutscht || !z_.spieler.amBoden) streuFaktor = 2.0f;
    else if (spielerTempo > 1.15f * laufBasis) streuFaktor = 1.8f;
    else if (spielerTempo > 0.5f * laufBasis) streuFaktor = 1.35f;
    const float streu = gr.streuung * streuFaktor;
    const Vec3 ziel = zielOrt + Vec3{zufall_.bereich(-streu, streu), 0.1f, zufall_.bereich(-streu, streu)};
    const Vec3 flach = waagerecht(ziel - start);
    const float weite = laenge(flach);
    if (weite < 2.0f) return false;
    const Vec3 vorn = flach * (1.0f / weite);
    const float hoehe = ziel.y - start.y;
    const float v = gr.tempo, schwer = gr.schwerkraft;
    // Mit festem Tempo treffen zwei Bögen das Ziel: ein flacher (schnell) und ein hoher (über die Deckung hinweg).
    const float unterWurzel = v * v * v * v - schwer * (schwer * weite * weite + 2.0f * hoehe * v * v);
    if (unterWurzel < 0.0f) return false; // zu weit weg
    const float wurzel = std::sqrt(unterWurzel);
    auto tempoFuer = [&](float winkel) { return vorn * (v * std::cos(winkel)) + Vec3{0.0f, v * std::sin(winkel), 0.0f}; };
    // Ist die Flugbahn frei? In zwölf geraden Stücken abgetastet. Ein Aufprall nah am Ziel ist gewollt, aber nur,
    // wenn von dort freie Sicht aufs Ziel ist: Sonst schlägt die Granate vor der Deckung ein, und die schützt.
    const Vec3 zielBrust = ziel + Vec3{0.0f, 0.8f, 0.0f};
    auto bahnFrei = [&](float winkel) {
        const Vec3 tempo = tempoFuer(winkel);
        const float dauer = weite / std::max(v * std::cos(winkel), 0.1f);
        Vec3 p = start;
        for (int i = 1; i <= 12; ++i) {
            const float t = dauer * static_cast<float>(i) / 12.0f;
            const Vec3 q = start + tempo * t + Vec3{0.0f, -0.5f * schwer * t * t, 0.0f};
            const Vec3 stueck = q - p;
            const float l = laenge(stueck);
            if (l > 1.0e-4f) {
                const Vec3 flug = stueck * (1.0f / l);
                const StrahlTreffer wand = physik_.strahl(p, flug, l);
                if (wand.getroffen) {
                    if (laenge(wand.ort - ziel) > 0.6f * gr.radius) return false;
                    const Vec3 einschlag = wand.ort - flug * 0.15f;
                    const Vec3 zumZiel = zielBrust - einschlag;
                    const float weit = laenge(zumZiel);
                    if (weit < 0.3f) return true;
                    const StrahlTreffer deckung = physik_.strahl(einschlag, zumZiel * (1.0f / weit), weit);
                    return !(deckung.getroffen && deckung.entfernung < weit - 0.3f);
                }
            }
            p = q;
        }
        return true;
    };
    float winkel = std::atan((v * v - wurzel) / (schwer * weite));
    if (!bahnFrei(winkel)) {
        winkel = std::atan((v * v + wurzel) / (schwer * weite));
        if (!bahnFrei(winkel)) return false;
    }
    Granate granate;
    granate.ort = start;
    granate.tempo = tempoFuer(winkel);
    granate.art = GRANATE_WERFER;
    granate.vomGegner = true;
    granate.besitzer = -1;
    granate.schaden = gr.schaden * (z_.wellen.hardcore ? werte_->hardcore.gegnerSchadenFaktor : 1.0f);
    granate.radius = gr.radius;
    granate.schwerkraft = gr.schwerkraft;
    granate.eigenschadenFaktor = 1.0f;
    z_.granaten.push_back(granate);
    melde(EreignisArt::GegnerGranatwerfer, start);
    return true;
}

// --- Sniper: lauert aus der Ferne, zielt (das Zielfernrohr blitzt) und schießt dann einmal ---

// Er läuft dem Spieler nie hinterher und geht in kein Gebäude (Ammar, 25.11.2026: „nicht rein rushen“, „auf
// Distanz bleiben und von weitem snipen“). In allen drei Zuständen (Suchen, Nachsehen, Kampf) sucht er sich
// draußen eine Stellung, mindestens halte_abstand entfernt, möglichst mit Sicht auf die Stelle, an der er den
// Spieler vermutet. Findet er keine bessere, bleibt er, wo er ist, und sucht beim nächsten Mal wieder.

bool Spiel::imGebaeude(Vec3 ort) const {
    for (const Gebaeude& geb : karte_.gebaeude) {
        if (geb.enthaelt(ort)) return true;
    }
    return false;
}

bool Spiel::imGebaeudeMitRand(Vec3 ort, float rand) const {
    for (const Gebaeude& geb : karte_.gebaeude) {
        if (ort.x >= geb.x0 - rand && ort.x <= geb.x1 + rand && ort.z >= geb.z0 - rand && ort.z <= geb.z1 + rand) {
            return true;
        }
    }
    return false;
}

// Prüft, ob zwischen `von` und `nach` ausschließlich durchschlagbare leichte Deckung (Holzkisten, Kabeltrommeln
// oder sehr dünne Trennwände <= 16 cm) bis zur erlaubten Gesamtdicke liegt — keine dicken Betonwände, Container
// oder Rauch.
bool Spiel::sniperDurchschlagFrei(Vec3 von, Vec3 nach, DurchschlagInfo* info) const {
    if (info) *info = {};
    const SniperWerte& sn = werte_->sniper;
    if (sn.durchschlagFaktor <= 0.0f || sn.durchschlagDicke <= 0.0f) return false;
    if (rauchDazwischen(von, nach)) return false;
    const Vec3 d = nach - von;
    const float l = laenge(d);
    if (l < 0.05f) return false;
    const Vec3 richtung = d * (1.0f / l);
    float ab = 0.0f;
    float gesamtDicke = 0.0f;
    bool durchWand = false;
    DurchschlagInfo ergebnis;
    for (int runde = 0; runde < 3; ++runde) {
        const float rest = l - ab;
        if (rest <= 0.15f) break;
        const StrahlTreffer wand = physik_.strahl(von + richtung * ab, richtung, rest);
        if (!wand.getroffen || ab + wand.entfernung >= l - 0.15f) {
            if (info) *info = ergebnis;
            return durchWand;
        }
        const float treffer = ab + wand.entfernung;
        float ein = 0.0f, aus = 0.0f;
        const int blockIdx = findeBlock(von, richtung, treffer, &ein, &aus);
        if (blockIdx < 0) return false;
        const Block& b = karte_.bloecke[static_cast<std::size_t>(blockIdx)];
        const float dicke = std::max(0.0f, aus - ein);
        const bool leichteKiste = b.art == BlockArt::Kiste;
        const bool duenneTrennwand = (b.art == BlockArt::Wand || b.art == BlockArt::Metall) && dicke <= 0.16f;
        if ((!leichteKiste && !duenneTrennwand) || dicke <= 0.0f || gesamtDicke + dicke > sn.durchschlagDicke) {
            return false;
        }
        if (!durchWand) {
            ergebnis.eintrittOrt = wand.ort;
            ergebnis.eintrittNormale = wand.normale;
        }
        ergebnis.austrittOrt = von + richtung * aus;
        gesamtDicke += dicke;
        ergebnis.dicke = gesamtDicke;
        ergebnis.durchWand = true;
        durchWand = true;
        ab = aus + 0.01f;
    }
    if (durchWand && ab < l - 0.15f) {
        const StrahlTreffer wand = physik_.strahl(von + richtung * ab, richtung, l - ab);
        if (wand.getroffen && ab + wand.entfernung < l - 0.15f) return false;
    }
    if (info) *info = ergebnis;
    return durchWand;
}

// Draußen, außerhalb der Spawn-Schleusen und weit genug weg von der vermuteten Stelle und vom Spieler selbst.
bool Spiel::sniperPlatzTaugt(Vec3 platz, Vec3 um) const {
    const float halten = werte_->sniper.halteAbstand;
    if (imGebaeude(platz) || imSpawn(platz) || abstandWaagerecht(platz, um) < halten ||
        abstandWaagerecht(platz, z_.spieler.ort) < halten) {
        return false;
    }
    const KoopBodenLage lage = leseKoopBodenLage(koopAktiv_, slots_);
    if (lage.hatIsolierte() && lage.nahAnIsoliertemBoden(platz, DOWNED_DECKUNG_MIN) >= 0) return false;
    return true;
}

// Wie gut sieht man von diesem Platz aus die Stelle `um`? 5: Brust oder Kopf dort sind frei zu sehen.
// Sonst 0 bis 4: so viele Stellen 4 m daneben sieht man (etwa durch eine Tür oder ein Fenster ins Gebäude).
int Spiel::sniperSichtStufe(Vec3 platz, Vec3 um) const {
    const Vec3 a = platz + Vec3{0.0f, SOLDAT_AUGENHOEHE, 0.0f};
    if (sichtFrei(a, um + Vec3{0.0f, 1.1f, 0.0f}) || sichtFrei(a, um + Vec3{0.0f, 1.6f, 0.0f})) return 5;
    int stufe = 0;
    const Vec3 daneben[4] = {{4.0f, 1.3f, 0.0f}, {-4.0f, 1.3f, 0.0f}, {0.0f, 1.3f, 4.0f}, {0.0f, 1.3f, -4.0f}};
    for (const Vec3& v : daneben) stufe += sichtFrei(a, um + v) ? 1 : 0;
    return stufe;
}

bool Spiel::sniperStellungBelegt(std::size_t nummer, Vec3 platz) const {
    for (std::size_t i = 0; i < z_.soldaten.size(); ++i) {
        if (i == nummer || !z_.soldaten[i].lebt || soldaten_[i].frei) continue;
        if (z_.soldaten[i].typ != GegnerTyp::Sniper) continue;
        if (abstandWaagerecht(z_.soldaten[i].figur.pos, platz) < 2.5f &&
            std::fabs(z_.soldaten[i].figur.pos.y - platz.y) < 1.2f) {
            return true;
        }
        if (soldaten_[i].hatStellung && abstandWaagerecht(soldaten_[i].stellung, platz) < 2.5f &&
            std::fabs(soldaten_[i].stellung.y - platz.y) < 1.2f) {
            return true;
        }
    }
    return false;
}

float Spiel::sniperStellungWert(std::size_t nummer, Vec3 platz, Vec3 um, float wegLaenge, int* stufeAus) const {
    const int stufe = sniperSichtStufe(platz, um);
    if (stufeAus) *stufeAus = stufe;
    float wert = static_cast<float>(stufe) * 30.0f;
    // Erhöhte Aussichtspunkte (Container-Deck, Rohrbrücke, Verladerampe, Plattformen) klar bevorzugen,
    // wenn sie Schussfeld über niedrige Deckungen bieten.
    if (platz.y >= 0.85f && stufe >= 1) {
        const float hoehe = std::min(platz.y, 6.5f);
        wert += stufe >= 5 ? (48.0f + 4.0f * hoehe) : (20.0f + 2.5f * hoehe);
    }
    wert -= 0.70f * wegLaenge;
    const float abstand = abstandWaagerecht(platz, um);
    if (abstand > 55.0f) wert -= 0.5f * (abstand - 55.0f);
    // Seitliches Flankieren um Container/Deckungen herum leicht bevorzugen.
    const Vec3 ort = z_.soldaten[nummer].figur.pos;
    const Vec3 altRichtung = normiert(waagerecht(ort - um));
    const Vec3 neuRichtung = normiert(waagerecht(platz - um));
    if (laenge(altRichtung) > 0.1f && laenge(neuRichtung) > 0.1f && wegLaenge > 1.0f) {
        const float quer = 1.0f - std::clamp(skalar(altRichtung, neuRichtung), -1.0f, 1.0f);
        wert += 10.0f * std::min(quer, 1.0f);
    }
    return wert;
}

bool Spiel::sniperWegErlaubt(const std::vector<Vec3>& weg, bool ausGebaeude, float nieNaeher, float* laengeAus) const {
    const KoopBodenLage lage = leseKoopBodenLage(koopAktiv_, slots_);
    const bool meideBoden =
        lage.hatIsolierte() && !weg.empty() && lage.nahAnIsoliertemBoden(weg.front(), DOWNED_ANTI_CAMP_RADIUS) < 0;
    float summe = 0.0f;
    for (std::size_t e = 1; e < weg.size(); ++e) {
        const Vec3 von = weg[e - 1], bis = weg[e];
        const float l = laenge(bis - von);
        const int stuecke = std::max(1, static_cast<int>(std::ceil(l / 0.75f)));
        for (int s = 1; s <= stuecke; ++s) {
            const Vec3 p = von + (bis - von) * (static_cast<float>(s) / static_cast<float>(stuecke));
            if (abstandWaagerecht(p, z_.spieler.ort) < nieNaeher) return false;
            if (meideBoden && lage.nahAnIsoliertemBoden(p, 6.5f) >= 0) return false;
            // Wer (ausnahmsweise) schon in einem Gebäude steht, darf hinauslaufen.
            if (!ausGebaeude && imGebaeude(p)) return false;
        }
        summe += l;
    }
    *laengeAus = summe;
    return true;
}

void Spiel::sucheSniperStellung(std::size_t nummer, Vec3 um, bool erzwingeWechsel) {
    SoldatIntern& intern = soldaten_[nummer];
    const SniperWerte& sn = werte_->sniper;
    const Vec3 ort = z_.soldaten[nummer].figur.pos;
    // Schon unterwegs zu einer Stellung, die noch taugt und Sicht verspricht: weiterlaufen.
    if (intern.hatStellung && sniperPlatzTaugt(intern.stellung, um) &&
        abstandWaagerecht(intern.stellung, um) <= sn.sichtweite - 4.0f &&
        (sniperSichtStufe(intern.stellung, um) >= 1 || intern.stellung.y >= 0.85f)) {
        return;
    }
    intern.hatStellung = false;
    // Wie gut steht er jetzt? -1: zu nah oder in einem Gebäude (dann muss er weg).
    // Bei erzwingeWechsel (im Kampf lange ohne Sicht trotz bisheriger Stellung): nicht auf die leere
    // letzte Stelle starren, sondern aktiv zu einem neuen Winkel oder Hochpunkt flankieren!
    const bool hierGut = sniperPlatzTaugt(ort, um);
    int hierStufe = -1;
    const float hierWert =
        (hierGut && !erzwingeWechsel) ? sniperStellungWert(nummer, ort, um, 0.0f, &hierStufe) : -1.0e9f;
    // Steht er bereits auf einem Hochpunkt mit direkter Sicht (und muss nicht wechseln): dort bleiben und lauern!
    if (hierGut && !erzwingeWechsel && hierStufe >= 5 && ort.y >= 0.85f) {
        nav_.halteAn(intern.laeufer);
        return;
    }

    const float ringInnen = sn.halteAbstand + 1.0f;
    const float ringAussen = std::max(ringInnen + 6.0f, std::min(0.65f * sn.sichtweite, sn.halteAbstand + 28.0f));
    // Auf dem Weg dorthin kommt er dem Spieler nicht näher als halte_abstand. Wer schon näher ist, kommt nicht
    // näher als jetzt (2 m Spielraum, um sich überhaupt wegdrehen zu können). Und er läuft durch kein Gebäude.
    const float nieNaeher = std::min(abstandWaagerecht(ort, z_.spieler.ort) - 2.0f, sn.halteAbstand);
    const bool binDrin = imGebaeude(ort);
    const float maxSicht = sn.sichtweite - 4.0f;

    float besterWert = (hierGut && !erzwingeWechsel) ? hierWert + 12.0f : -1.0e9f;
    std::vector<Vec3> besterWeg;

    const float minAbstandNeu = erzwingeWechsel ? 6.0f : 2.0f;
    auto pruefeKandidat = [&](Vec3 platz) {
        if (!sniperPlatzTaugt(platz, um)) return;
        if (abstandWaagerecht(platz, um) > maxSicht) return;
        if (abstandWaagerecht(platz, ort) < minAbstandNeu && std::fabs(platz.y - ort.y) < 0.7f) return;
        if (sniperStellungBelegt(nummer, platz)) return;
        // Billige Obergrenze (Luftlinie <= Weglänge), bevor wir die Wegsuche bemühen.
        int stufe = 0;
        const float obergrenze = sniperStellungWert(nummer, platz, um, laenge(platz - ort), &stufe);
        if (obergrenze <= besterWert && ((hierGut && !erzwingeWechsel) || !besterWeg.empty())) return;
        float wegLaenge = 0.0f;
        std::vector<Vec3> weg = nav_.weg(ort, platz, !binDrin); // nur Wege außen um die Gebäude herum
        if (weg.size() < 2 || !sniperWegErlaubt(weg, binDrin, nieNaeher, &wegLaenge)) return;
        const float wert = sniperStellungWert(nummer, platz, um, wegLaenge, &stufe);
        if (hierGut && !erzwingeWechsel && wert <= besterWert) return;
        if ((!hierGut || erzwingeWechsel) && !besterWeg.empty() && wert <= besterWert) return;
        besterWert = wert;
        besterWeg = std::move(weg);
    };

    // 1. Erreichbare erhöhte Aussichtspunkte zuerst prüfen (Hochpunkte über Deckungen hinweg).
    for (const Vec3& hoch : sniperHoehen_) pruefeKandidat(hoch);

    // 2. Gezielte seitliche Flankenwinkel relativ zur aktuellen Blickachse (um Container & Deckungen herum).
    const float basisWinkel = gierZu(um, ort);
    const float flanken[8] = {0.45f, -0.45f, 0.90f, -0.90f, 1.35f, -1.35f, 1.85f, -1.85f};
    for (int k = 0; k < 8; ++k) {
        const float winkel = basisWinkel + flanken[k];
        const float r = std::clamp(ringInnen + ((k & 1) == 0 ? 2.5f : 10.0f), ringInnen, ringAussen);
        const auto platz = nav_.naechsterPunkt({um.x + std::sin(winkel) * r, 0.0f, um.z + std::cos(winkel) * r}, 3.0f);
        if (platz) pruefeKandidat(*platz);
    }

    // 3. Zufällige Ringpunkte für breite Abdeckung über die gesamte Karte.
    for (int versuch = 0; versuch < 12; ++versuch) {
        const float winkel = zufall_.bereich(0.0f, 2.0f * PI);
        const float r = zufall_.bereich(ringInnen, ringAussen);
        const auto platz = nav_.naechsterPunkt({um.x + std::sin(winkel) * r, ort.y, um.z + std::cos(winkel) * r}, 3.0f);
        if (platz) pruefeKandidat(*platz);
    }

    if (besterWeg.empty() && imSpawn(ort)) {
        // Im Spawn soll der Sniper nie bleiben (Ammar, 25.11.2026): einen erreichbaren Platz draußen auf der Map
        // auf Abstand suchen.
        for (int versuch = 0; versuch < 12; ++versuch) {
            const auto platz = verteileAufKarte(true);
            if (!platz || abstandWaagerecht(*platz, z_.spieler.ort) < sn.halteAbstand) continue;
            float wegLaenge = 0.0f;
            std::vector<Vec3> weg = nav_.weg(ort, *platz, !binDrin);
            if (weg.size() < 2 || !sniperWegErlaubt(weg, binDrin, nieNaeher, &wegLaenge)) continue;
            besterWeg = std::move(weg);
            break;
        }
    }
    if (besterWeg.empty()) {
        nav_.halteAn(intern.laeufer); // nichts Besseres gefunden: hier bleiben, beim nächsten Mal wieder suchen
        return;
    }
    // Im Kampf und wenn er wegmuss, rennt er; sonst geht er. Er läuft den geprüften Weg Ecke für Ecke ab
    // (folgeSniperWeg): Zu einem fernen Ziel sucht sich die Laufweg-Bibliothek sonst einen eigenen Weg, und der
    // kann näher am Spieler vorbeiführen als der geprüfte.
    intern.stellung = besterWeg.back();
    intern.stellungWeg = std::move(besterWeg);
    intern.wegStufe = 1;
    setzeLaufziel(nummer, intern.stellungWeg[1], intern.ki == Ki::Kampf || !hierGut);
    intern.hatStellung = !gegnerStehen_ && !gegnerGeblendet(nummer);
    if (intern.hatStellung) intern.eckHaltRest = 0.0f;
}

void Spiel::folgeSniperWeg(std::size_t nummer) {
    SoldatIntern& intern = soldaten_[nummer];
    if (!intern.hatStellung) return;
    if (intern.wegStufe >= intern.stellungWeg.size() || gegnerStehen_ || gegnerGeblendet(nummer)) {
        intern.hatStellung = false;
        return;
    }
    const bool letzte = intern.wegStufe + 1 >= intern.stellungWeg.size();
    const Vec3 pos = z_.soldaten[nummer].figur.pos;
    const Vec3 ecke = intern.stellungWeg[intern.wegStufe];
    // An der Ecke: knapp davor (damit er nicht an jeder Ecke abbremst) oder er kommt dort nicht weiter.
    // Auf Treppen und Rampen auch den Höhenunterschied prüfen, damit er erst oben zur nächsten Ecke wechselt.
    const bool da = !nav_.unterwegs(intern.laeufer) ||
                    (!letzte && abstandWaagerecht(pos, ecke) < 1.5f && std::fabs(pos.y - ecke.y) < 1.0f);
    if (!da) return;
    if (letzte) {
        intern.hatStellung = false; // angekommen
        return;
    }
    ++intern.wegStufe;
    setzeLaufziel(nummer, intern.stellungWeg[intern.wegStufe], intern.eilig);
    intern.hatStellung = true;
}

void Spiel::denkeSniper(std::size_t nummer) {
    SoldatIntern& intern = soldaten_[nummer];
    const SniperWerte& sn = werte_->sniper;
    const Vec3 ort = z_.soldaten[nummer].figur.pos;
    intern.ausweichen = false;
    if (intern.ki == Ki::Suchen) {
        // Wie die anderen erfährt er ab und zu über Funk, wo ungefähr der Spieler ist.
        if (!nav_.unterwegs(intern.laeufer) && zufall_.einheit() < 0.3f) {
            if (const auto mitte = nav_.zufallsPunkt(z_.spieler.ort, werte_->wahrnehmung.suchradius, zufall_)) {
                intern.suchMitte = *mitte;
            } else if (const auto verteilt = verteileAufKarte(true)) {
                intern.suchMitte = *verteilt;
            }
        }
        sucheSniperStellung(nummer, intern.suchMitte);
        intern.kiUhr = zufall_.bereich(1.8f, 2.8f);
        return;
    }
    if (intern.ki == Ki::Nachsehen) {
        intern.kiUhr = 1.8f;
        if (!nav_.unterwegs(intern.laeufer)) {
            intern.nachsehenRest -= intern.kiUhr;
            if (intern.nachsehenRest <= 0.0f) {
                intern.ki = Ki::Suchen;
                intern.suchMitte = intern.letzterOrt;
            }
        }
        sucheSniperStellung(nummer, intern.letzterOrt);
        return;
    }
    // --- Kampf ---
    intern.kiUhr = 0.4f;
    const bool steigtNochHoch = intern.hatStellung && intern.stellung.y >= 0.85f && ort.y < intern.stellung.y - 0.45f;
    if (intern.sieht) {
        // Kommt ihm der Spieler zu nah, weicht er zurück; steigt er gerade auf einen Hochpunkt,
        // läuft er die letzten Stufen sauber bis oben fertig statt mitten auf der Treppe anzuhalten.
        if (abstandWaagerecht(ort, intern.letzterOrt) < sn.fluchtAbstand && weicheZurueck(nummer, 12.0f)) {
            intern.ausweichen = true;
            intern.eckHaltRest = 0.0f;
            intern.kiUhr = 1.4f;
            return;
        }
        if (!steigtNochHoch) bleibeStehen(nummer);
        return;
    }
    // Er lauert lange (mindestens 30 s). Danach ist er nicht mehr im Kampf; er läuft aber nicht nachsehen,
    // sondern sucht weiter von draußen.
    const float vergessen =
        std::max({werte_->soldat.vergessenNach + 3.0f, werte_->gegnerGranate.versteckt + 4.0f, 30.0f});
    if (intern.ohneSicht > vergessen) {
        intern.ki = Ki::Nachsehen;
        intern.nachsehenRest = werte_->verhalten.nachKontaktSuchen;
        intern.kiUhr = 0.0f;
        return;
    }
    if (intern.ohneSicht < sn.stellungswechsel) {
        bleibeStehen(nummer); // kurz die Ecke halten, ob der Spieler wieder auftaucht
        intern.kiUhr = std::clamp(sn.stellungswechsel - intern.ohneSicht, 0.08f, 0.35f);
        return;
    }
    // Neue Stellung (bevorzugt Hochpunkt oder seitliche Flanke) suchen — auch wenn der alte leere Punkt
    // noch sichtbar war, weil der Spieler dahinter in Deckung gegangen ist.
    sucheSniperStellung(nummer, intern.letzterOrt, true);
    intern.kiUhr = 1.2f;
}

// Außerhalb des Kampfs sieht ein Gegner nur nach vorn. Steht der Sniper und wartet, schaut er deshalb dorthin, wo
// er den Spieler vermutet; sonst bemerkte er ihn von seiner Stellung aus nie.
void Spiel::sniperSchautZurStelle(std::size_t nummer) {
    const SoldatIntern& intern = soldaten_[nummer];
    const Vec3 stelle = intern.ki == Ki::Suchen ? intern.suchMitte : intern.letzterOrt;
    if (laenge(waagerecht(intern.tempo)) > 0.3f) return; // im Gehen schaut er in Laufrichtung
    if (abstandWaagerecht(z_.soldaten[nummer].figur.pos, stelle) < 2.0f) return;
    dreheGegnerZu(nummer, stelle, werte_->soldat.drehTempo);
}

void Spiel::kaempfeSniper(std::size_t nummer, float entfernung) {
    SoldatZustand& g = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
    Figur& f = g.figur;
    const SniperWerte& sn = werte_->sniper;
    f.ducken = naehere(f.ducken, 0.0f, 4.0f * DT);
    intern.pause = std::max(intern.pause - DT, 0.0f); // Repetieren
    const float tempo = laenge(waagerecht(intern.tempo));
    const bool handlungsfaehig = !intern.ausweichen && !gegnerGeblendet(nummer) && !z_.spieler.tot &&
                                 !z_.spieler.amBodenLiegt && !z_.spieler.ausgeblutet;
    const bool steigtNochHoch = intern.hatStellung && intern.stellung.y >= 0.85f && f.pos.y < intern.stellung.y - 0.45f;
    const bool kannZielen = intern.sieht && handlungsfaehig && !steigtNochHoch;
    // Sieht er den Spieler, bleibt er stehen und legt an (außer er steigt gerade die letzten Stufen auf einen Hochpunkt).
    if (kannZielen && tempo > 0.3f) bleibeStehen(nummer);

    // Durchschlag durch leichte Deckung: Duckt sich der Spieler direkt nach Sichtkontakt hinter eine Holzkiste
    // oder dünne Trennwand (innerhalb des Eck-Halt-Fensters und nah am letzten Sichtpunkt), verfolgt der Sniper
    // ihn weiter und durchschlägt die Deckung.
    bool kannDurchschlag = false;
    if (!intern.sieht && handlungsfaehig && intern.pause <= 0.0f && tempo <= 1.5f && !intern.hatStellung &&
        intern.eckHaltRest > 0.0f && intern.seitDirektSicht <= sn.eckHalt && entfernung <= sn.sichtweite &&
        abstandWaagerecht(z_.spieler.ort, intern.letzterSichtOrt) <= 3.5f) {
        const Vec3 augeGegner = gegnerAuge(nummer);
        const Vec3 brust = z_.spieler.ort + Vec3{0.0f, z_.spieler.augenhoehe * 0.6f, 0.0f};
        kannDurchschlag = sniperDurchschlagFrei(augeGegner, brust) || sniperDurchschlagFrei(augeGegner, auge());
    }

    const bool zieltDirekt = kannZielen && tempo <= 1.5f && intern.pause <= 0.0f;
    if (zieltDirekt) intern.eckHaltRest = sn.eckHalt;

    // Eck-Halt (Corner-Hold): Bei kurzem Sichtverlust hält der Sniper Anschlag und Zielfortschritt für `eck_halt`
    // Sekunden auf die letzte Kante; beim Umpositionieren, Repetieren oder nach Treffer verfällt der Halt sofort.
    const bool bewegtOderPause = intern.pause > 0.0f || tempo > 1.5f || intern.hatStellung || !handlungsfaehig;
    if (bewegtOderPause) intern.eckHaltRest = 0.0f;
    const bool haeltEcke = !zieltDirekt && !bewegtOderPause && intern.eckHaltRest > 0.0f;
    if (haeltEcke) intern.eckHaltRest = std::max(intern.eckHaltRest - DT, 0.0f);

    const bool imAnschlag = zieltDirekt || kannDurchschlag || haeltEcke;
    // Im Anschlag blitzt das Zielfernrohr (die Darstellung zeigt es ab etwa 0,8): die Vorwarnung vor dem Schuss.
    // Beim Repetieren und beim Laufen nimmt er das Gewehr herunter, dann blitzt nichts.
    f.anschlag = naehere(f.anschlag, imAnschlag ? 1.0f : 0.3f, (imAnschlag ? 4.0f : 3.0f) * DT);

    if (!zieltDirekt && !kannDurchschlag) {
        if (haeltEcke) {
            dreheGegnerZu(nummer, intern.letzterSichtOrt, werte_->soldat.drehTempo);
            // Zielfortschritt bleibt erhalten (mit kurzem Reaktionspuffer, damit er beim Wieder-Lugen sofort ansetzt).
            intern.zielUhr = std::min(intern.zielUhr, std::max(0.0f, sn.zielzeit - 0.15f));
        } else {
            intern.zielUhr = std::max(intern.zielUhr - 2.0f * DT, 0.0f);
        }
        return;
    }

    if (!dreheGegnerZu(nummer, z_.spieler.ort, werte_->soldat.drehTempo)) return;
    if (intern.reaktion > 0.0f) {
        intern.reaktion -= DT;
        return;
    }
    if (f.anschlag < 0.9f) return;
    intern.zielUhr += DT;
    // Ganz nah zielt er kürzer (ein hastiger Schuss).
    const float noetig = sn.zielzeit * (entfernung < sn.fluchtAbstand ? 0.6f : 1.0f);
    if (intern.zielUhr < noetig) return;
    intern.zielUhr = 0.0f;
    intern.eckHaltRest = 0.0f;
    intern.pause = sn.repetieren * zufall_.bereich(0.9f, 1.2f);
    gegnerSchiesst(nummer, 0.0f);
}


// --- Sprengläufer (Bomber): stürmt schreiend mit erhobenen Armen an und explodiert beim Spieler ---

void Spiel::denkeBomber(std::size_t nummer) {
    SoldatIntern& intern = soldaten_[nummer];
    intern.kiUhr = 0.25f;
    setzeLaufziel(nummer, intern.letzterOrt, true);
}

void Spiel::sprengeBomber(std::size_t nummer) {
    SoldatZustand& g = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
    if (!g.lebt) return;

    const Vec3 explOrt = g.figur.pos + Vec3{0.0f, 1.0f, 0.0f};
    const BomberWerte& b = werte_->bomber;
    const Vec3 stoss{0.0f, 5.5f, 0.0f};

    g.gesundheit = 0.0f;
    g.lebt = false;
    g.brennt = 0.0f;
    g.leichenAlter = 0.0f;
    intern.brandRest = 0.0f;
    intern.kampf = false;
    if (ohneLeichenPhysik_) {
        g.leiche = false;
        intern.leiche = 0;
        melde(EreignisArt::GegnerGestorben, g.figur.pos, g.figur.richtung, g.figur.ducken);
        ereignisse_.back().richtung = stoss;
        ereignisse_.back().normale = intern.tempo;
        ereignisse_.back().wert = (static_cast<int>(g.typ) & 0xF) | ((static_cast<int>(TeilArt::Brust) & 0xFF) << 4);
        ereignisse_.back().spieler = -1;
    } else {
        g.leiche = true;
        intern.leiche = physik_.erzeugeLeiche(berechnePose(g.figur), intern.tempo, static_cast<int>(TeilArt::Brust), stoss);
        physik_.leseLeiche(intern.leiche, g.teile);
    }
    if (karte_.wellen) {
        intern.wiederkehr = 12.0f;
        navFuerSoldat(nummer).entferneLaeufer(intern.laeufer);
        intern.laeufer = -1;
        if (intern.deckung >= 0) deckungen_[static_cast<std::size_t>(intern.deckung)].belegt = -1;
        intern.deckung = -1;
        g.geblendet = 0.0f;
        z_.wellen.uebrig = std::max(z_.wellen.uebrig - 1, 0);
    }

    const SchadenQuelle vorher = quelle_;
    quelle_ = {KillQuelle::Sonstiges, -1};
    // Schont andere Gegner (wie Gegnergranaten), macht aber vollen Schaden an nahen Spielern.
    const float hcFaktor = z_.wellen.hardcore ? werte_->hardcore.gegnerSchadenFaktor : 1.0f;
    explodiere(explOrt, b.radius, b.schaden * hcFaktor, 1.0f, true);
    quelle_ = vorher;
}

void Spiel::kaempfeBomber(std::size_t nummer, float entfernung) {
    (void)entfernung;
    SoldatZustand& g = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
    Figur& f = g.figur;
    const BomberWerte& b = werte_->bomber;
    const SpielerZustand& s = z_.spieler;

    // Arme im Ansturm hochreißen (anschlag -> 1) und nie ducken.
    f.anschlag = naehere(f.anschlag, 1.0f, 6.0f * DT);
    f.ducken = naehere(f.ducken, 0.0f, 5.0f * DT);
    intern.schreiUhr = std::max(intern.schreiUhr - DT, 0.0f);

    const float nah = laenge(f.pos - s.ort);
    const bool gleicheHoehe = std::fabs(f.pos.y - s.ort.y) < 2.2f;
    const bool zielUngueltig = s.tot || s.amBodenLiegt || s.ausgeblutet;

    // Zünder läuft bereits: noch kurz weiterstürmen, dann Bumm!
    // Im Koop abbrechen, falls kein stehender Spieler mehr in Explosionsnähe ist (z. B. Ziel ging gerade down).
    if (intern.zuendUhr >= 0.0f) {
        if (koopAktiv_) {
            const KoopBodenLage lage = leseKoopBodenLage(koopAktiv_, slots_);
            if (lage.hatStehende() && !lage.stehenderNahAn(f.pos, b.zuendAbstand + 2.5f, 2.5f)) {
                intern.zuendUhr = -1.0f;
                return;
            }
        }
        intern.zuendUhr += DT;
        dreheGegnerZu(nummer, s.ort, werte_->soldat.drehTempo);
        if (intern.zuendUhr >= b.zuendZeit) {
            sprengeBomber(nummer);
        }
        return;
    }

    if (zielUngueltig) return;
    dreheGegnerZu(nummer, s.ort, werte_->soldat.drehTempo);

    // Kampfschrei beim Ansturm: „AAAAAAAA!“ (wert 0) oder „FOR OUR LEADER!“ (wert 1).
    if (nah <= b.schreiAbstand && intern.schreiUhr <= 0.0f && !gegnerGeblendet(nummer)) {
        intern.schreiUhr = b.schreiPause * zufall_.bereich(0.82f, 1.25f);
        melde(EreignisArt::GegnerSchrei, f.pos + Vec3{0.0f, 1.55f, 0.0f});
        ereignisse_.back().wert = static_cast<int>(zufall_.ganzzahl(2)); // 0 = AAAAAAAA, 1 = FOR OUR LEADER
        ereignisse_.back().spieler = -1;
    }

    // Nah genug am stehenden Spieler: Zünder auslösen!
    if (gleicheHoehe && nah <= b.zuendAbstand && !gegnerGeblendet(nummer)) {
        intern.zuendUhr = 0.0f;
        melde(EreignisArt::GegnerSchrei, f.pos + Vec3{0.0f, 1.35f, 0.0f});
        ereignisse_.back().wert = 2; // schnelles Zünder-Piepen vor der Detonation
        ereignisse_.back().spieler = -1;
    }
}

// --- Schildträger (Breacher): rückt langsam hinter dem ballistischen Schild vor und feuert mit der Pistole ---

void Spiel::denkeSchildtraeger(std::size_t nummer) {
    SoldatIntern& intern = soldaten_[nummer];
    const float d = abstandWaagerecht(z_.soldaten[nummer].figur.pos, intern.letzterOrt);
    if (!intern.sieht || d > werte_->schildtraeger.kampfAbstand) {
        setzeLaufziel(nummer, intern.letzterOrt, false);
    } else {
        bleibeStehen(nummer);
    }
    intern.kiUhr = 0.5f;
}

void Spiel::kaempfeSchildtraeger(std::size_t nummer, float entfernung) {
    SoldatZustand& g = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
    Figur& f = g.figur;
    const SchildtraegerWerte& st = werte_->schildtraeger;
    f.ducken = naehere(f.ducken, 0.0f, 4.0f * DT);
    // Beim Taumeln (Explosion/Blendgranate) ist seine Deckung offen und er kann weder zielen noch sich drehen.
    if (intern.taumelUhr > 0.0f || gegnerGeblendet(nummer) || z_.spieler.tot || z_.spieler.amBodenLiegt ||
        z_.spieler.ausgeblutet) {
        f.anschlag = naehere(f.anschlag, 0.0f, 5.0f * DT);
        return;
    }
    f.anschlag = naehere(f.anschlag, 1.0f, 4.0f * DT);
    if (!intern.sieht) return;
    // Begrenztes Drehtempo: Wer ihn zügig umläuft oder im Koop von zwei Seiten angreift, flankiert den Schild!
    if (!dreheGegnerZu(nummer, z_.spieler.ort, st.drehTempo)) return;
    if (intern.reaktion > 0.0f) {
        intern.reaktion -= DT;
        return;
    }
    if (entfernung > st.reichweite) return;
    if (intern.pause > 0.0f) {
        intern.pause -= DT;
        return;
    }
    intern.schussUhr -= DT;
    while (intern.schussUhr <= 0.0f && !z_.spieler.tot && !z_.spieler.amBodenLiegt && !z_.spieler.ausgeblutet) {
        gegnerSchiesst(nummer, std::clamp(intern.schussUhr + DT, 0.0f, DT));
        intern.schussUhr += 60.0f / st.feuerrate;
        if (++intern.imFeuerstoss >= st.feuerstoss) {
            intern.imFeuerstoss = 0;
            intern.pause = st.feuerstossPause * zufall_.bereich(0.85f, 1.25f);
            intern.schussUhr = 0.0f;
            break;
        }
    }
}

} // namespace milly
