// Gegner-KI im Wellen-Modus (M3, PLAN.md Abschnitt 6 und „Festlegungen für M3“):
//   - Suchen: Gegner kennen nur ungefähr die Gegend, in der der Spieler ist.
//   - Sehen: Sichtkegel und Sichtweite; Entdecken dauert je nach Entfernung,
//     Ducken und Stillstehen länger, mit Laser kürzer. Rauch und Blendung verhindern es.
//   - Hören: Schüsse (Schalldämpfer: kleine Hörweite), Schritte, Explosionen.
//   - Kampf: Soldaten laufen in Deckung und schießen abwechselnd daraus, manche
//     flankieren, und wer sich lange versteckt, bekommt eine Granate. Stürmer
//     rennen auf den Spieler zu. Gepanzerte gehen langsam vor und schießen lange Stöße.
//   - Spezialisten (Juggernaut, Infiltrator, Grenadier, Sniper, Bomber, Schildträger)
//     liegen in core/game_enemies_specialists.cpp.
//   - Fairness: Reaktionszeit, Trefferchance statt perfektem Zielen.
#include "core/game.h"

#include "core/game_enemies_internal.h"
#include "core/game_helpers.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

namespace milly {

using namespace spielhilfe;
using namespace gegner_intern;

namespace {

constexpr float DECKUNG_ABSTAND = 0.65f; // so weit vor der Hindernis-Seite steht der Gegner
constexpr float DECKUNG_RASTER = 1.6f;   // Abstand der Deckungspunkte entlang einer Seite
constexpr float LUG_SEITE = 0.95f;       // so weit tritt er neben eine hohe Deckung, um zu schießen

} // namespace

// ---------------------------------------------------------------------------
// Deckungspunkte: einmal beim Laden aus den Quadern der Map berechnet
// ---------------------------------------------------------------------------

void Spiel::berechneDeckungen() {
    deckungen_.clear();
    if (!nav_.bereit()) return;
    for (const Block& block : karte_.bloecke) {
        if (block.art == BlockArt::Boden || block.art == BlockArt::Gelaender || block.art == BlockArt::Markierung) continue;
        if (block.kippen != 0.0f) continue; // Rampen sind keine Deckung
        const Mat4 lage = block.ortUndDrehung();
        const float unten = block.mitte.y - 0.5f * block.groesse.y;
        const float oben = block.mitte.y + 0.5f * block.groesse.y;
        // Die vier senkrechten Seiten: Normale und Richtung entlang der Seite (in Quader-Koordinaten).
        const Vec3 normalen[4] = {{1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}};
        for (const Vec3& nl : normalen) {
            const float halbNormal = nl.x != 0.0f ? 0.5f * block.groesse.x : 0.5f * block.groesse.z;
            const float halbLaenge = nl.x != 0.0f ? 0.5f * block.groesse.z : 0.5f * block.groesse.x;
            const Vec3 entlangLokal = nl.x != 0.0f ? Vec3{0, 0, 1} : Vec3{1, 0, 0};
            const Vec3 aussen = normiert(transformiereRichtung(lage, nl));
            const Vec3 entlang = normiert(transformiereRichtung(lage, entlangLokal));
            const int anzahl = std::max(1, static_cast<int>((2.0f * halbLaenge - 0.6f) / DECKUNG_RASTER) + 1);
            for (int k = 0; k < anzahl; ++k) {
                const float t = anzahl == 1 ? 0.0f
                                            : -halbLaenge + 0.3f + (2.0f * halbLaenge - 0.6f) * static_cast<float>(k) /
                                                                       static_cast<float>(anzahl - 1);
                const Vec3 lokal = nl * halbNormal + entlangLokal * t;
                // Punkt vor der Seite, auf Höhe des Bodens, auf dem der Quader steht.
                Vec3 punkt = transformierePunkt(lage, lokal) + aussen * DECKUNG_ABSTAND;
                punkt.y = unten + 0.2f;
                const auto boden = nav_.naechsterPunkt(punkt, 0.35f);
                if (!boden) continue;
                if (std::fabs(boden->y - unten) > 0.7f) continue; // steht nicht auf dem Boden dieses Quaders
                const float hoehe = oben - boden->y;
                if (hoehe < 0.9f) continue; // zu niedrig, um dahinter in Deckung zu gehen
                bool doppelt = false;
                for (const Deckung& d : deckungen_) {
                    if (laenge(d.ort - *boden) < 0.9f) {
                        doppelt = true;
                        break;
                    }
                }
                if (doppelt) continue;
                Deckung d;
                d.ort = *boden;
                d.aussen = normiert(waagerecht(aussen));
                d.entlang = normiert(waagerecht(entlang));
                d.hoch = hoehe >= 1.65f;
                deckungen_.push_back(d);
            }
        }
    }
}

// Erhöhte, zu Fuß erreichbare Sniper-Stellungen außerhalb von Gebäuden (z. B. Rohrbrücke, Containerstapel,
// Verladerampe oder erhöhte Plattformen mit Treppe/Rampe). Einmal beim Laden deterministisch bestimmt.
void Spiel::berechneSniperPunkte() {
    sniperHoehen_.clear();
    if (!nav_.bereit()) return;
    const bool startDraussen = !imGebaeude(karte_.spielerStart);
    constexpr float RAND = 0.5f;
    constexpr float RASTER = 2.5f;
    for (const Block& block : karte_.bloecke) {
        if (block.art == BlockArt::Boden || block.art == BlockArt::Gelaender || block.art == BlockArt::Markierung ||
            block.art == BlockArt::Rampe) {
            continue;
        }
        if (block.kippen != 0.0f) continue;
        const float oben = block.mitte.y + 0.5f * block.groesse.y;
        if (oben < 0.85f || block.groesse.x < 0.9f || block.groesse.z < 0.9f) continue;
        const Mat4 lage = block.ortUndDrehung();
        const float halbX = std::max(0.0f, 0.5f * block.groesse.x - RAND);
        const float halbZ = std::max(0.0f, 0.5f * block.groesse.z - RAND);
        const int nx = halbX > 0.25f ? std::max(1, static_cast<int>(std::floor(2.0f * halbX / RASTER)) + 1) : 1;
        const int nz = halbZ > 0.25f ? std::max(1, static_cast<int>(std::floor(2.0f * halbZ / RASTER)) + 1) : 1;
        for (int ix = 0; ix < nx; ++ix) {
            const float lx = nx == 1 ? 0.0f : -halbX + 2.0f * halbX * static_cast<float>(ix) / static_cast<float>(nx - 1);
            for (int iz = 0; iz < nz; ++iz) {
                const float lz = nz == 1 ? 0.0f : -halbZ + 2.0f * halbZ * static_cast<float>(iz) / static_cast<float>(nz - 1);
                Vec3 p = transformierePunkt(lage, {lx, 0.5f * block.groesse.y, lz});
                p.y = oben + 0.1f;
                const auto boden = nav_.naechsterPunkt(p, 0.55f);
                if (!boden) continue;
                if (std::fabs(boden->y - oben) > 0.35f || boden->y < 0.85f) continue;
                if (imSpawn(*boden) || imGebaeudeMitRand(*boden, 1.0f)) continue;
                if (startDraussen && nav_.weg(karte_.spielerStart, *boden, true).empty()) continue;
                bool doppelt = false;
                for (const Vec3& q : sniperHoehen_) {
                    if (abstandWaagerecht(q, *boden) < 2.2f && std::fabs(q.y - boden->y) < 0.6f) {
                        doppelt = true;
                        break;
                    }
                }
                if (!doppelt) sniperHoehen_.push_back(*boden);
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Sehen und hören
// ---------------------------------------------------------------------------

Vec3 Spiel::gegnerAuge(std::size_t nummer) const {
    const Figur& f = z_.soldaten[nummer].figur;
    const float skala = f.fuelle > 1.0f ? std::clamp(f.fuelle, 1.0f, VEX_SKALA_MAX) : 1.0f;
    const float stehend = (SOLDAT_AUGENHOEHE + 0.22f * std::clamp(f.fuelle, 0.0f, 1.0f)) * skala;
    return f.pos + Vec3{0.0f, mische(stehend, GEGNER_AUGE_GEDUCKT * skala, std::clamp(f.ducken, 0.0f, 1.0f)), 0.0f};
}

bool Spiel::sichtFrei(Vec3 von, Vec3 nach) const {
    const Vec3 d = nach - von;
    const float l = laenge(d);
    if (l < 0.01f) return true;
    const StrahlTreffer wand = physik_.strahl(von, d * (1.0f / l), l);
    if (wand.getroffen && wand.entfernung < l - 0.15f) return false;
    return !rauchDazwischen(von, nach);
}

bool Spiel::gegnerSiehtSpieler(std::size_t nummer, float* entfernung) const {
    const SpielerZustand& s = z_.spieler;
    const SoldatZustand& g = z_.soldaten[nummer];
    const SoldatIntern& intern = soldaten_[nummer];
    const SoldatWerte& sw = werte_->soldat;
    const Vec3 a = gegnerAuge(nummer);
    *entfernung = laenge(auge() - a);
    if (s.tot || s.amBodenLiegt || s.ausgeblutet || (g.geblendet > 0.0f && intern.lampenZeit <= 0.0f)) return false;
    if (koopAktiv_ && aktiverSpieler_ >= 0 && !istSpielerZielbar(aktiverSpieler_)) return false;
    if (*entfernung > gegnerSichtweite(g.typ)) return false; // der Sniper sieht viel weiter
    // Sichtkegel. Wer den Spieler schon kennt oder getroffen wurde, schaut sich um.
    float halb = 0.5f * gradZuBogen(sw.sichtwinkel);
    if (z_.waffe.laserAn) halb = std::max(halb, 0.5f * gradZuBogen(werte_->wahrnehmung.laserSichtwinkel));
    const bool rundum = intern.ki == Ki::Kampf || intern.alarm > 0.0f || *entfernung < sw.nahbereich;
    if (!rundum && std::fabs(winkelUnterschied(g.figur.richtung, gierZu(g.figur.pos, s.ort))) > halb) return false;
    // Brust oder Kopf frei sichtbar?
    const Vec3 brust = s.ort + Vec3{0.0f, s.augenhoehe * 0.6f, 0.0f};
    return sichtFrei(a, brust) || sichtFrei(a, auge());
}

void Spiel::geraeusch(Vec3 ort, float reichweite, bool schuss) {
    if (!karte_.wellen || reichweite <= 0.0f) return;
    // Koop: Schüsse und Geräusche eines am Boden liegenden/toten Spielers (z. B. Last-Stand-Pistole)
    // ziehen keine Gegner auf den Körper zurück, solange noch mindestens ein Mitspieler steht.
    if (koopAktiv_ && aktiverSpieler_ >= 0 && !istSpielerZielbar(aktiverSpieler_)) {
        const KoopBodenLage lage = leseKoopBodenLage(koopAktiv_, slots_);
        if (lage.hatStehende()) return;
    }
    geraeusche_.push_back({ort, reichweite, schuss, aktiverSpieler_});
}

void Spiel::hoereGeraeusche() {
    const KoopBodenLage lage = leseKoopBodenLage(koopAktiv_, slots_);

    // Koop: Sobald ein Spieler am Boden liegt und noch mindestens ein Mitspieler steht,
    // Aggro, Wegpunkte, Deckungen und Sniper-Stellungen rund um den Downed-Spieler sofort räumen
    // und die Gegner aktiv auf einen stehenden Mitspieler umlenken (verhindert Body-Camping).
    if (koopAktiv_ && lage.hatStehende()) {
        for (std::size_t i = 0; i < z_.soldaten.size(); ++i) {
            const SoldatZustand& g = z_.soldaten[i];
            SoldatIntern& intern = soldaten_[i];
            if (!g.lebt || intern.frei) continue;

            if (!istSpielerZielbar(intern.zielSpieler)) {
                const int neu = waehleGegnerZielKoop(i);
                if (neu >= 0) {
                    const Vec3 stehOrt = slots_[static_cast<std::size_t>(neu)].spieler.ort;
                    intern.zielSpieler = neu;
                    if (intern.deckung >= 0) {
                        deckungen_[static_cast<std::size_t>(intern.deckung)].belegt = -1;
                        intern.deckung = -1;
                    }
                    intern.sieht = false;
                    intern.eckHaltRest = 0.0f;
                    intern.seitDirektSicht = 999.0f;
                    intern.ohneSchussfeld = 0.0f;
                    intern.zielUhr = 0.0f;
                    intern.messerUhr = -1.0f;
                    intern.hatStellung = false;
                    intern.stellungWeg.clear();
                    intern.ausweichen = false;
                    if (g.typ == GegnerTyp::Bomber && intern.zuendUhr >= 0.0f &&
                        !lage.stehenderNahAn(g.figur.pos, werte_->bomber.zuendAbstand + 2.5f, 2.5f)) {
                        intern.zuendUhr = -1.0f;
                    }
                    intern.letzterOrt = stehOrt;
                    intern.letzterSichtOrt = stehOrt;
                    intern.suchMitte = stehOrt;
                    intern.ohneSicht = 0.0f;
                    intern.ki = Ki::Nachsehen;
                    intern.nachsehenRest = werte_->verhalten.nachKontaktSuchen;
                    intern.entdeckung = std::max(intern.entdeckung, 0.99f);
                    intern.kiUhr = 0.0f;
                    if (g.typ != GegnerTyp::Sniper && !gegnerStehen_) {
                        const int bodenIdx = lage.hatIsolierte()
                                                 ? lage.nahAnIsoliertemBoden(g.figur.pos, DOWNED_ANTI_CAMP_RADIUS)
                                                 : -1;
                        if (bodenIdx >= 0 && !lage.stehenderNahAn(g.figur.pos, DOWNED_KAMPF_NAH)) {
                            const float minSteh =
                                g.typ == GegnerTyp::Grenadier ? werte_->grenadier.reichweiteMin + 2.0f : 0.0f;
                            if (const auto ausweich = findeAusweichZielVonBoden(
                                    nav_, lage, g.figur.pos, stehOrt,
                                    lage.isoliertBoden[static_cast<std::size_t>(bodenIdx)], false, minSteh,
                                    karte_.gebaeude, karte_.eingaenge, zufall_, i)) {
                                setzeLaufziel(i, *ausweich, true);
                            } else {
                                laufeZumKontakt(i, stehOrt, true);
                            }
                        } else {
                            laufeZumKontakt(i, stehOrt, true);
                        }
                    }
                }
                continue;
            }

            if (!lage.hatIsolierte()) continue;
            const Vec3 stehOrt = slots_[static_cast<std::size_t>(intern.zielSpieler)].spieler.ort;
            if (g.typ == GegnerTyp::Bomber && intern.zuendUhr >= 0.0f &&
                !lage.stehenderNahAn(g.figur.pos, werte_->bomber.zuendAbstand + 2.5f, 2.5f)) {
                intern.zuendUhr = -1.0f;
            }
            if (intern.deckung >= 0 &&
                lage.nahAnIsoliertemBoden(deckungen_[static_cast<std::size_t>(intern.deckung)].ort, DOWNED_HALT_MIN) >= 0) {
                deckungen_[static_cast<std::size_t>(intern.deckung)].belegt = -1;
                intern.deckung = -1;
                intern.kiUhr = 0.0f;
            }
            if (g.typ == GegnerTyp::Sniper && intern.hatStellung &&
                lage.nahAnIsoliertemBoden(intern.stellung, DOWNED_DECKUNG_MIN) >= 0) {
                intern.hatStellung = false;
                intern.stellungWeg.clear();
                intern.kiUhr = 0.0f;
            }
            const int letzterBoden = lage.nahAnIsoliertemBoden(intern.letzterOrt, DOWNED_MEIDE_RADIUS);
            if (letzterBoden >= 0 &&
                abstandWaagerecht(stehOrt, lage.isoliertBoden[static_cast<std::size_t>(letzterBoden)]) >
                    DOWNED_MEIDE_RADIUS) {
                intern.letzterOrt = stehOrt;
                intern.letzterSichtOrt = stehOrt;
                if (intern.ki == Ki::Kampf && !intern.sieht) {
                    intern.ki = Ki::Nachsehen;
                    intern.nachsehenRest = werte_->verhalten.nachKontaktSuchen;
                    intern.ohneSicht = 0.0f;
                }
                intern.kiUhr = 0.0f;
                if (g.typ != GegnerTyp::Sniper && !gegnerStehen_) {
                    laufeZumKontakt(i, stehOrt, true);
                }
            }
            if (lage.nahAnIsoliertemBoden(intern.suchMitte, DOWNED_MEIDE_RADIUS) >= 0) {
                intern.suchMitte = stehOrt;
            }
        }
    }

    for (const Geraeusch& ger : geraeusche_) {
        if (koopAktiv_ && lage.hatStehende()) {
            // Geräusche (inkl. Last-Stand-Pistole) von Downed-/toten Spielern ignorieren.
            if (ger.spieler >= 0 && !istSpielerZielbar(ger.spieler)) continue;
            // Welt-Explosionen direkt an einem isolierten Downed-Spieler ziehen keine Bots zum Körper.
            if (ger.spieler < 0 && lage.nahAnIsoliertemBoden(ger.ort, DOWNED_MEIDE_RADIUS) >= 0) continue;
        }
        for (std::size_t i = 0; i < z_.soldaten.size(); ++i) {
            const SoldatZustand& g = z_.soldaten[i];
            SoldatIntern& intern = soldaten_[i];
            if (!g.lebt || intern.frei) continue;
            const float d = laenge(g.figur.pos - ger.ort);
            if (d > ger.reichweite) continue;
            if (ger.schuss) {
                // Ein Schuss verrät den Schützen: Der Gegner weiß jetzt, wo der Spieler ist.
                if (koopAktiv_) {
                    if (ger.spieler >= 0 && istSpielerZielbar(ger.spieler)) {
                        intern.zielSpieler = ger.spieler;
                    } else if (lage.hatStehende()) {
                        continue;
                    }
                }
                if (intern.ki == Ki::Kampf) {
                    if (!intern.sieht) intern.letzterOrt = ger.ort;
                } else {
                    beginneKampf(i, false);
                    intern.letzterOrt = ger.ort;
                }
                continue;
            }
            if (intern.ki == Ki::Kampf) continue;
            // Schritte und Explosionen: Er geht nachsehen, weiß aber nur ungefähr, wo.
            const float fehler = std::min(0.15f * d, 4.0f);
            Vec3 nachsehOrt = ger.ort + Vec3{zufall_.bereich(-fehler, fehler), 0.0f, zufall_.bereich(-fehler, fehler)};
            if (koopAktiv_ && lage.hatIsolierte() && lage.nahAnIsoliertemBoden(nachsehOrt, DOWNED_MEIDE_RADIUS) >= 0) {
                if (lage.nahAnIsoliertemBoden(ger.ort, DOWNED_MEIDE_RADIUS) >= 0) continue;
                nachsehOrt = ger.ort;
            }
            intern.letzterOrt = nachsehOrt;
            intern.ki = Ki::Nachsehen;
            intern.nachsehenRest = werte_->verhalten.nachKontaktSuchen;
            intern.kiUhr = 1.0f;
            laufeZumKontakt(i, intern.letzterOrt, d < 20.0f);
        }
    }
}

// Der Gegner weiß jetzt, wo der Spieler ist. gesehen: Er hat ihn selbst entdeckt
// (dann gibt es die gelbe Marke am Bildschirmrand).
void Spiel::beginneKampf(std::size_t nummer, bool gesehen) {
    if (!karte_.wellen) return;
    SoldatZustand& g = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
    if (!g.lebt) return;

    Vec3 zielOrt = z_.spieler.ort;
    int zielPlatz = aktiverSpieler_;
    if (koopAktiv_) {
        if (gesehen) {
            if (aktiverSpieler_ < 0 || !istSpielerZielbar(aktiverSpieler_)) return;
            zielPlatz = aktiverSpieler_;
            zielOrt = z_.spieler.ort;
            intern.zielSpieler = zielPlatz;
        } else if (aktiverSpieler_ >= 0 && aktiverSpieler_ < MAX_KOOP_SPIELER) {
            if (!istSpielerZielbar(aktiverSpieler_)) {
                // Treffer von einem am Boden liegenden Spieler (Last-Stand-Pistole):
                // Nie Aggro zurück auf den Downed-Spieler ziehen! Stehende Mitspieler haben immer Vorrang.
                const int steh = waehleGegnerZielKoop(nummer);
                if (steh < 0) return;
                if (intern.ki == Ki::Kampf && istSpielerZielbar(intern.zielSpieler)) return;
                intern.zielSpieler = steh;
                intern.letzterOrt = slots_[static_cast<std::size_t>(steh)].spieler.ort;
                intern.ki = Ki::Nachsehen;
                intern.nachsehenRest = werte_->verhalten.nachKontaktSuchen;
                intern.kiUhr = 0.0f;
                laufeZumKontakt(nummer, intern.letzterOrt, true);
                return;
            }
            zielPlatz = aktiverSpieler_;
            zielOrt = z_.spieler.ort;
            intern.zielSpieler = zielPlatz;
        } else {
            // Aufruf ohne aktiven Spielerkontext (z. B. aus hoereGeraeusche): stehenden Ziel-Spieler aus slots_ lesen.
            const int steh = istSpielerZielbar(intern.zielSpieler) ? intern.zielSpieler : waehleGegnerZielKoop(nummer);
            if (steh < 0) return;
            zielPlatz = steh;
            zielOrt = slots_[static_cast<std::size_t>(steh)].spieler.ort;
            intern.zielSpieler = zielPlatz;
        }
    }

    intern.letzterOrt = zielOrt;
    intern.entdeckung = 1.0f;
    if (intern.ki == Ki::Kampf) return;
    intern.ki = Ki::Kampf;
    const float reaktFaktor = (z_.wellen.phase == WellenPhase::Kampf && z_.wellen.risikoAktiv == WellenRisiko::Aggressiv)
                                  ? werte_->wellenRisiko.aggressivReaktionFaktor
                                  : 1.0f;
    intern.reaktion = werte_->soldat.reaktionszeit * reaktFaktor;
    intern.imFeuerstoss = 0;
    intern.pause = 0.0f;
    intern.schussUhr = 0.0f;
    intern.kiUhr = 0.0f; // gleich entscheiden (Deckung suchen)
    intern.zielUhr = 0.0f;
    intern.ohneSicht = gesehen ? 0.0f : intern.ohneSicht;
    if (gesehen) {
        intern.seitDirektSicht = 0.0f;
        intern.letzterSichtOrt = zielOrt;
        z_.anzeige.entdeckt.push_back({gierZu(zielOrt, g.figur.pos), 0.0f});
        melde(EreignisArt::Entdeckt, g.figur.pos);
    }
    // Kameraden in der Nähe werden aufmerksam und kommen nachsehen.
    for (std::size_t k = 0; k < z_.soldaten.size(); ++k) {
        if (k == nummer || !z_.soldaten[k].lebt || soldaten_[k].frei) continue;
        SoldatIntern& anderer = soldaten_[k];
        if (anderer.ki != Ki::Suchen) continue;
        if (laenge(z_.soldaten[k].figur.pos - g.figur.pos) > 20.0f) continue;
        if (koopAktiv_ && zielPlatz >= 0 && istSpielerZielbar(zielPlatz)) anderer.zielSpieler = zielPlatz;
        anderer.ki = Ki::Nachsehen;
        anderer.letzterOrt = zielOrt;
        anderer.nachsehenRest = werte_->verhalten.nachKontaktSuchen;
        anderer.kiUhr = 1.0f;
        laufeZumKontakt(k, anderer.letzterOrt, true);
    }
}

// Zum vermuteten Ort des Spielers laufen (Geräusch gehört, ein Kamerad hat ihn entdeckt, lange kein Kontakt).
// Der Sniper läuft nicht hin (Ammar, 25.11.2026): Er entscheidet sofort neu und sucht sich draußen eine Stellung
// auf Abstand (denkeSniper).
void Spiel::laufeZumKontakt(std::size_t nummer, Vec3 ort, bool eilig) {
    if (z_.soldaten[nummer].typ == GegnerTyp::Sniper) {
        soldaten_[nummer].kiUhr = 0.0f;
        return;
    }
    setzeLaufziel(nummer, ort, eilig);
}

// ---------------------------------------------------------------------------
// Bewegen
// ---------------------------------------------------------------------------

bool Spiel::imSpawn(Vec3 ort) const {
    for (const Vec3& tor : karte_.eingaenge) {
        if (abstandWaagerecht(ort, tor) < 6.0f) return true;
    }
    return false;
}

Navigation& Spiel::navFuer(GegnerTyp typ) {
    return (typ == GegnerTyp::KommandantVex && navVex_.bereit()) ? navVex_ : nav_;
}

const Navigation& Spiel::navFuer(GegnerTyp typ) const {
    return (typ == GegnerTyp::KommandantVex && navVex_.bereit()) ? navVex_ : nav_;
}

Navigation& Spiel::navFuerSoldat(std::size_t nummer) {
    return nummer < z_.soldaten.size() ? navFuer(z_.soldaten[nummer].typ) : nav_;
}

const Navigation& Spiel::navFuerSoldat(std::size_t nummer) const {
    return nummer < z_.soldaten.size() ? navFuer(z_.soldaten[nummer].typ) : nav_;
}

std::optional<Vec3> Spiel::verteileAufKarte(bool meideGebaeude, const Navigation* zielNav) {
    const Navigation& n = zielNav ? *zielNav : nav_;
    std::optional<Vec3> notfall;
    for (int versuch = 0; versuch < 8; ++versuch) {
        const auto p = n.zufallsPunktAufKarte(zufall_, meideGebaeude);
        if (!p) break;
        notfall = p;
        if (!imSpawn(*p)) return p;
    }
    return notfall;
}

void Spiel::setzeLaufziel(std::size_t nummer, Vec3 ziel, bool eilig) {
    const SoldatZustand& g = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
    float tempo = eilig ? werte_->soldat.rennTempo : werte_->soldat.laufTempo;
    if (g.typ == GegnerTyp::Stuermer) tempo = eilig ? werte_->stuermer.rennTempo : werte_->stuermer.laufTempo;
    if (g.typ == GegnerTyp::Gepanzerter) tempo = werte_->gepanzerter.laufTempo;
    if (g.typ == GegnerTyp::Juggernaut) tempo = werte_->juggernaut.laufTempo; // rennt nie
    if (g.typ == GegnerTyp::Infiltrator) tempo = eilig ? werte_->infiltrator.rennTempo : werte_->infiltrator.laufTempo;
    if (g.typ == GegnerTyp::Grenadier) tempo = eilig ? werte_->grenadier.rennTempo : werte_->grenadier.laufTempo;
    if (g.typ == GegnerTyp::Sniper) tempo = eilig ? werte_->sniper.rennTempo : werte_->sniper.laufTempo;
    if (g.typ == GegnerTyp::Bomber) tempo = eilig ? werte_->bomber.rennTempo : werte_->bomber.laufTempo;
    if (g.typ == GegnerTyp::Schildtraeger) tempo = werte_->schildtraeger.laufTempo; // rückt langsam hinter dem Schild vor
    if (g.typ == GegnerTyp::Pyromane) tempo = eilig ? werte_->pyromane.rennTempo : werte_->pyromane.laufTempo;
    if (g.typ == GegnerTyp::Phantom) tempo = eilig ? werte_->phantom.rennTempo : werte_->phantom.laufTempo;
    if (g.typ == GegnerTyp::Techniker) tempo = eilig ? werte_->techniker.rennTempo : werte_->techniker.laufTempo;
    if (g.typ == GegnerTyp::KommandantVex) {
        const KommandantVexWerte& kv = werte_->kommandantVex;
        const std::uint8_t ph = (z_.vex.aktiv && z_.vex.soldatIndex == static_cast<int>(nummer)) ? z_.vex.phase : 1;
        tempo = ph >= 3 ? kv.phase3Tempo : (ph == 2 ? kv.phase2Tempo : kv.laufTempo);
    }
    if (z_.wellen.phase == WellenPhase::Kampf && z_.wellen.risikoAktiv == WellenRisiko::Aggressiv) {
        tempo *= werte_->wellenRisiko.aggressivTempoFaktor;
    }
    tempo *= ksStoerImpulsTempoFaktor(nummer); // Grundgerüst 29.11.2026 (Gruppe „luftschlag“): Stör-Impuls
    intern.eilig = eilig;
    intern.hatStellung = false; // Sniper: jedes neue Laufziel ersetzt die Stellung (sucheSniperStellung setzt sie neu)
    Navigation& n = navFuerSoldat(nummer);
    const bool meideGeb = g.typ == GegnerTyp::Sniper || g.typ == GegnerTyp::KommandantVex;
    if (gegnerStehen_ || intern.taumelUhr > 0.0f || (g.geblendet > 0.0f && intern.lampenZeit <= 0.0f)) {
        n.halteAn(intern.laeufer); // geblendet, taumelnd oder Test-Gegner: bleibt stehen
        return;
    }
    n.setzeTempo(intern.laeufer, tempo);
    const bool direktOk = !(g.typ == GegnerTyp::KommandantVex && imGebaeude(ziel)) && n.setzeZiel(intern.laeufer, ziel);
    if (!direktOk && !n.unterwegs(intern.laeufer)) {
        // Kommandant VEX betritt nie Gebäude: steht das Ziel im Gebäude oder auf einem Dach/Laufsteg,
        // steuert er stattdessen den nächsten freien Außenpunkt auf seiner Groß-Lauffläche an.
        if (g.typ == GegnerTyp::KommandantVex) {
            std::optional<Vec3> aussen = n.naechsterPunkt(ziel, 24.0f, false, true);
            if (!aussen) {
                aussen = n.naechsterPunkt({ziel.x, karte_.spielerStart.y, ziel.z}, 28.0f, false, true);
            }
            if (aussen) {
                if (abstandWaagerecht(g.figur.pos, *aussen) > 1.5f) {
                    n.setzeZiel(intern.laeufer, *aussen);
                } else {
                    n.halteAn(intern.laeufer);
                }
                return;
            }
        }
        // Kletterfähige Gegner prüfen zuerst den nächsten kletterbaren Punkt am Ziel (z. B. Kante/Container),
        // bevor sie sich bei wirklich unerreichbaren Zielen (z. B. 9-m-Hallendach) auf der Map verteilen.
        const bool kannKlettern = g.typ == GegnerTyp::Stuermer || g.typ == GegnerTyp::Soldat ||
                                  g.typ == GegnerTyp::Infiltrator || g.typ == GegnerTyp::Bomber ||
                                  g.typ == GegnerTyp::Phantom;
        bool gesetzt = false;
        if (kannKlettern) {
            if (const auto nah = n.naechsterPunkt(ziel, 4.0f, true)) {
                gesetzt = n.setzeZiel(intern.laeufer, *nah);
            }
        }
        if (!gesetzt) {
            // Das Ziel liegt auf keiner begehbaren Fläche (z. B. der Spieler steht auf einem Dach ohne Treppe):
            // Statt am Spawn stehen zu bleiben, verteilt sich der Gegner auf der Map (Ammar, 25.11.2026).
            if (const auto verteilt = verteileAufKarte(meideGeb, &n)) {
                n.setzeZiel(intern.laeufer, *verteilt);
            }
        }
    }
}

// Festgefahren? Wer laufen will und seit über 2,5 s nicht vorankommt (etwa Kopf an Kopf mit einem anderen in einer
// Tür), macht kurz Platz: Er läuft ein paar Meter zur Seite und entscheidet danach neu. Wer den Spieler aus der Nähe
// sieht, steht nicht im Stau, sondern im Gefecht und bleibt (Ammar, 24.11.2026: „klumpen und kommen nicht voran“).
void Spiel::loeseStau(std::size_t nummer, float entfernung) {
    SoldatIntern& intern = soldaten_[nummer];
    Navigation& n = navFuerSoldat(nummer);
    intern.platzSperre = std::max(intern.platzSperre - DT, 0.0f);
    if (n.klettert(intern.laeufer)) return;

    // Fairer Re-Peek-Schutz: Verliert ein direkt feuernder Gegner (ohne Sniper/Grenadier) im Kampf länger
    // die Sichtlinie, braucht er beim Wiederauftauchen eine kurze Reaktionszeit statt 0-ms-Soforttreffer.
    const GegnerTyp gegnerTyp = z_.soldaten[nummer].typ;
    const bool meideGeb = gegnerTyp == GegnerTyp::Sniper || gegnerTyp == GegnerTyp::KommandantVex;
    if (intern.ki == Ki::Kampf && !intern.sieht && intern.ohneSicht >= 0.65f &&
        gegnerTyp != GegnerTyp::Sniper && gegnerTyp != GegnerTyp::Grenadier) {
        const float reaktFaktor =
            (z_.wellen.phase == WellenPhase::Kampf && z_.wellen.risikoAktiv == WellenRisiko::Aggressiv)
                ? werte_->wellenRisiko.aggressivReaktionFaktor
                : 1.0f;
        intern.reaktion = std::max(intern.reaktion, 0.55f * werte_->soldat.reaktionszeit * reaktFaktor);
    }

    // Koop Anti-Camp-Push (jeden Takt): Steht ein Gegner im Radius eines isolierten am Boden liegenden Spielers
    // (und kämpft nicht direkt neben einem stehenden Spieler), rückt er aktiv >= 10,5 m ab Richtung stehender Mitspieler.
    const KoopBodenLage lage = leseKoopBodenLage(koopAktiv_, slots_);
    if (lage.hatIsolierte() && !gegnerStehen_ && intern.taumelUhr <= 0.0f && !gegnerGeblendet(nummer)) {
        const Vec3 pos = z_.soldaten[nummer].figur.pos;
        const bool kaempftNah = intern.sieht && abstandWaagerecht(pos, z_.spieler.ort) < DOWNED_KAMPF_NAH;
        const int bodenIdx = kaempftNah ? -1 : lage.nahAnIsoliertemBoden(pos, DOWNED_ANTI_CAMP_RADIUS);
        if (bodenIdx >= 0) {
            const Vec3 bodenOrt = lage.isoliertBoden[static_cast<std::size_t>(bodenIdx)];
            const bool mussAbruecken = !n.unterwegs(intern.laeufer) || intern.deckung >= 0 ||
                                       n.stauZeit(intern.laeufer) > 1.0f ||
                                       laeuftAufBodenZu(pos, intern.tempo, bodenOrt);
            if (mussAbruecken) {
                if (intern.deckung >= 0) {
                    deckungen_[static_cast<std::size_t>(intern.deckung)].belegt = -1;
                    intern.deckung = -1;
                }
                const GegnerTyp typ = z_.soldaten[nummer].typ;
                if (typ == GegnerTyp::Sniper) {
                    sucheSniperStellung(nummer, z_.spieler.ort, true);
                    if (!intern.hatStellung) {
                        if (const auto ausweich = findeAusweichZielVonBoden(
                                n, lage, pos, z_.spieler.ort, bodenOrt, true, werte_->sniper.halteAbstand,
                                karte_.gebaeude, karte_.eingaenge, zufall_, nummer)) {
                            setzeLaufziel(nummer, *ausweich, true);
                        }
                    }
                } else {
                    const float minSteh = typ == GegnerTyp::Grenadier ? werte_->grenadier.reichweiteMin + 2.0f : 0.0f;
                    if (const auto ausweich = findeAusweichZielVonBoden(
                            n, lage, pos, z_.spieler.ort, bodenOrt, meideGeb, minSteh,
                            karte_.gebaeude, karte_.eingaenge, zufall_, nummer)) {
                        setzeLaufziel(nummer, *ausweich, true);
                    }
                }
                intern.kiUhr = std::max(intern.kiUhr, 0.45f);
                return;
            }
        }
    }

    if (intern.platzSperre > 0.0f || gegnerStehen_ || n.stauZeit(intern.laeufer) <= 2.5f) return;
    if (!n.unterwegs(intern.laeufer)) return; // steht an seinem Ziel (z. B. in der Deckung): kein Stau
    if (intern.sieht && entfernung < 10.0f) return;
    if (const auto platz = n.zufallsPunkt(z_.soldaten[nummer].figur.pos, 4.0f, zufall_)) {
        if (meideGeb && imGebaeude(*platz)) return;
        // Der Sniper macht nicht in ein Gebäude hinein und nicht auf den Spieler zu Platz.
        if (z_.soldaten[nummer].typ == GegnerTyp::Sniper &&
            abstandWaagerecht(*platz, z_.spieler.ort) <
                abstandWaagerecht(z_.soldaten[nummer].figur.pos, z_.spieler.ort) - 1.0f) {
            return;
        }
        if (lage.hatIsolierte() && lage.nahAnIsoliertemBoden(*platz, DOWNED_ANTI_CAMP_RADIUS) >= 0 &&
            lage.minAbstandZuIsoliertemBoden(*platz) < lage.minAbstandZuIsoliertemBoden(z_.soldaten[nummer].figur.pos)) {
            return;
        }
        // Eine gewählte Deckung gibt er dabei auf: Sonst wartete er nach dem Ausweichen im Freien, weil die KI
        // glaubt, er sei noch auf dem Weg dorthin.
        if (intern.deckung >= 0) deckungen_[static_cast<std::size_t>(intern.deckung)].belegt = -1;
        intern.deckung = -1;
        setzeLaufziel(nummer, *platz, true);
        intern.kiUhr = zufall_.bereich(1.0f, 1.8f);
        intern.platzSperre = 4.0f;
    }
}

// Stehen bleiben, um zu schießen. Aber nicht mitten auf einer Treppe, in einer Tür oder direkt davor: Dort versperrt
// er allen hinter ihm den Weg (Ammar, 24.11.2026: „klumpen und kommen nicht voran“). Will dort gerade ein anderer
// vorbei, geht er erst langsam weiter auf den Spieler zu, bis er Platz gemacht hat. Ist niemand hinter ihm (etwa
// allein auf dem Laufsteg), bleibt er wie bisher stehen.
void Spiel::bleibeStehen(std::size_t nummer) {
    SoldatIntern& intern = soldaten_[nummer];
    Navigation& n = navFuerSoldat(nummer);
    const GegnerTyp typ = z_.soldaten[nummer].typ;
    const bool meideGeb = typ == GegnerTyp::Sniper || typ == GegnerTyp::KommandantVex;
    // Koop: Nie innerhalb der Schutz-Zone eines isolierten am Boden liegenden Spielers stehen bleiben und abcampen!
    if (koopAktiv_ && !gegnerStehen_ && intern.taumelUhr <= 0.0f && !gegnerGeblendet(nummer)) {
        const KoopBodenLage lage = leseKoopBodenLage(koopAktiv_, slots_);
        const Vec3 pos = z_.soldaten[nummer].figur.pos;
        const bool kaempftNah = intern.sieht && abstandWaagerecht(pos, z_.spieler.ort) < DOWNED_KAMPF_NAH;
        if (lage.hatIsolierte() && !kaempftNah) {
            const int bodenIdx = lage.nahAnIsoliertemBoden(pos, DOWNED_HALT_MIN);
            if (bodenIdx >= 0) {
                const Vec3 bodenOrt = lage.isoliertBoden[static_cast<std::size_t>(bodenIdx)];
                if (intern.deckung >= 0) {
                    deckungen_[static_cast<std::size_t>(intern.deckung)].belegt = -1;
                    intern.deckung = -1;
                }
                if (n.unterwegs(intern.laeufer) && laeuftVomBodenWeg(pos, intern.tempo, bodenOrt)) {
                    return;
                }
                const bool sniper = typ == GegnerTyp::Sniper;
                const float minSteh = sniper ? werte_->sniper.halteAbstand
                                             : (typ == GegnerTyp::Grenadier ? werte_->grenadier.reichweiteMin + 2.0f : 0.0f);
                if (const auto ausweich = findeAusweichZielVonBoden(
                        n, lage, pos, z_.spieler.ort, bodenOrt, meideGeb, minSteh,
                        karte_.gebaeude, karte_.eingaenge, zufall_, nummer)) {
                    setzeLaufziel(nummer, *ausweich, true);
                    return;
                }
            }
        }
    }
    const bool imWeg = n.istEng(intern.laeufer) && n.andereWollenVorbei(intern.laeufer, 3.5f) &&
                       abstandWaagerecht(z_.soldaten[nummer].figur.pos, intern.letzterOrt) > 1.5f;
    // Der Sniper geht nie auf den Spieler zu, auch nicht, um Platz zu machen.
    if (!imWeg || typ == GegnerTyp::Sniper) {
        n.halteAn(intern.laeufer);
        intern.hatStellung = false; // Sniper: Er bleibt hier; den Rest seines Wegs läuft er nicht von selbst weiter
        return;
    }
    setzeLaufziel(nummer, intern.letzterOrt, false); // hält selbst an, wenn der Gegner geblendet ist
    // Soldaten schießen nicht im vollen Lauf (über 1,5 m/s): Hier gehen sie langsam genug, um weiterzuschießen.
    if (typ == GegnerTyp::Soldat && !gegnerStehen_) n.setzeTempo(intern.laeufer, 1.4f);
}

void Spiel::bewegeGegnerFigur(std::size_t nummer) {
    SoldatZustand& g = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
    const Navigation& n = navFuerSoldat(nummer);
    Figur& f = g.figur;
    if (z_.vex.aktiv && z_.vex.soldatIndex == static_cast<int>(nummer) && (z_.vex.landungAktiv || z_.vex.sprungAktiv)) {
        intern.tempo = {};
        f.schrittWeite = 0.0f;
        g.lauf = {};
        return;
    }
    const Vec3 ort = n.ort(intern.laeufer);
    intern.tempo = n.tempo(intern.laeufer);
    const float tempo = laenge(waagerecht(intern.tempo));
    f.pos = ort;

    if (n.klettert(intern.laeufer)) {
        // Beim Klettern keinen Aufwärtsschwung in eine eventuelle Leiche übernehmen: Stirbt er an der Wand, fällt er runter!
        if (intern.tempo.y > 0.0f) intern.tempo.y = 0.0f;
        // Flüssige Kletter-Animation: zur Wand/Kletterrichtung drehen, Hände/Beine im Klettertakt bewegen.
        const float kletterZiel = n.klettertHoch(intern.laeufer) ? 1.0f : 0.45f;
        f.klettern = naehere(f.klettern, kletterZiel, 8.0f * DT);
        f.anschlag = naehere(f.anschlag, 0.0f, 8.0f * DT);
        f.ducken = naehere(f.ducken, 0.0f, 8.0f * DT);
        g.lauf = mische(g.lauf, Vec3{}, 0.35f);
        const float fehlt = winkelUnterschied(f.richtung, n.kletterRichtung(intern.laeufer));
        const float drehung = gradZuBogen(540.0f) * DT;
        f.richtung += std::clamp(fehlt, -drehung, drehung);
        f.laufPhase += 2.0f * PI * 1.45f * DT;
        f.schrittWeite = naehere(f.schrittWeite, 1.0f, 6.0f * DT);
        return;
    }
    f.klettern = naehere(f.klettern, 0.0f, 8.0f * DT);

    // Nur fürs Aussehen (M5e): wohin er wirklich läuft, leicht geglättet (die Laufwege ruckeln sonst).
    g.lauf = mische(g.lauf, waagerecht(intern.tempo), 0.3f);

    // Blickrichtung: im Kampf zum Spieler (dreht gegnerKampf), sonst in Laufrichtung.
    // Ein Soldat, der im Kampf rennt (über 1,5 m/s, etwa in eine Deckung), schießt nicht, und gegnerKampf dreht
    // ihn dann nicht. Vorher drehte ihn in diesem Fall niemand: Er lief mit eingefrorener Blickrichtung seitwärts
    // oder rückwärts (Ammar, 24.11.2026: „komisch rückwärts“). Jetzt schaut er dabei in Laufrichtung.
    // Dasselbe gilt für Grenadier und Sniper: Auch sie schießen nur im Stehen.
    const bool schiesstNurImStehen =
        g.typ == GegnerTyp::Soldat || g.typ == GegnerTyp::Grenadier || g.typ == GegnerTyp::Sniper;
    const bool renntImKampf = schiesstNurImStehen && tempo > 1.5f;
    const bool schautZumSpieler = intern.ki == Ki::Kampf && (intern.sieht || tempo < 0.5f) && !renntImKampf;
    if (!schautZumSpieler && tempo > 0.3f && intern.taumelUhr <= 0.0f) {
        const float fehlt = winkelUnterschied(f.richtung, std::atan2(intern.tempo.x, intern.tempo.z));
        const float dreh = g.typ == GegnerTyp::Schildtraeger ? werte_->schildtraeger.drehTempo : werte_->soldat.drehTempo;
        const float drehung = gradZuBogen(dreh) * DT;
        f.richtung += std::clamp(fehlt, -drehung, drehung);
    }
    f.laufPhase += 2.0f * PI * tempo / SCHRITT_ZYKLUS * DT;
    f.schrittWeite = naehere(f.schrittWeite, std::clamp(tempo / 2.0f, 0.0f, 1.0f), 5.0f * DT);
    // Schritte der Gegner (nur in der Nähe des Spielers hörbar machen).
    // Der Juggernaut stampft (schwer und weit zu hören), der Infiltrator schleicht (nur ganz nah und leise).
    intern.schrittStrecke += tempo * DT;
    if (intern.schrittStrecke >= (g.typ == GegnerTyp::Juggernaut ? 0.75f : 0.9f)) {
        intern.schrittStrecke = 0.0f;
        const float zumSpieler = laenge(f.pos - z_.spieler.ort);
        if (g.typ == GegnerTyp::Juggernaut) {
            if (zumSpieler < werte_->juggernaut.schrittHoerweite) melde(EreignisArt::GegnerSchrittSchwer, f.pos, 1.0f);
        } else if (g.typ == GegnerTyp::Infiltrator) {
            if (zumSpieler < 8.0f) melde(EreignisArt::GegnerSchritt, f.pos, 0.3f);
        } else if (zumSpieler < 30.0f) {
            melde(EreignisArt::GegnerSchritt, f.pos, std::clamp(tempo / 5.0f, 0.3f, 1.0f));
        }
    }
    if (g.typ == GegnerTyp::Sniper) folgeSniperWeg(nummer);
}

// ---------------------------------------------------------------------------
// Deckung wählen
// ---------------------------------------------------------------------------

int Spiel::waehleDeckung(std::size_t nummer) {
    const SoldatZustand& g = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
    const VerhaltenWerte& v = werte_->verhalten;
    const Vec3 spieler = intern.letzterOrt;
    const Vec3 spielerAuge = spieler + Vec3{0.0f, z_.spieler.augenhoehe, 0.0f};
    const Vec3 spielerBrust = spieler + Vec3{0.0f, 1.1f, 0.0f};
    const Vec3 vomSpieler = normiert(waagerecht(g.figur.pos - spieler));
    const float aktAbstand = abstandWaagerecht(g.figur.pos, spieler);
    const bool flanke = zufall_.einheit() < v.flankeChance;
    const KoopBodenLage lage = leseKoopBodenLage(koopAktiv_, slots_);

    // Vorauswahl nach Entfernung (billig), dann die besten Kandidaten genau prüfen.
    struct Kandidat {
        int nummer;
        float wert;
    };
    std::vector<Kandidat> kandidaten;
    for (std::size_t c = 0; c < deckungen_.size(); ++c) {
        const Deckung& d = deckungen_[c];
        if (d.belegt >= 0 && d.belegt != static_cast<int>(nummer)) continue;
        if (lage.hatIsolierte() && lage.nahAnIsoliertemBoden(d.ort, DOWNED_DECKUNG_MIN) >= 0) continue;
        const float zumGegner = laenge(d.ort - g.figur.pos);
        if (zumGegner > v.deckungRadius || std::fabs(d.ort.y - g.figur.pos.y) > 6.0f) continue;
        const float zumSpieler = abstandWaagerecht(d.ort, spieler);
        if (zumSpieler < 5.0f || zumSpieler > 26.0f) continue;
        // Die Deckung muss zwischen Punkt und Spieler liegen: Die Seite zeigt vom Spieler weg.
        const Vec3 zurDeckung = normiert(waagerecht(d.ort - spieler));
        if (skalar(d.aussen, zurDeckung) < 0.3f) continue;
        float wert = -std::fabs(zumSpieler - 11.5f) - 0.5f * zumGegner;
        // Nicht feige vor dem Spieler weglaufen: Rückzugs-Deckungen stark abwerten!
        if (zumSpieler > aktAbstand + 3.0f) wert -= 22.0f;
        if (flanke) {
            // Flankieren: Punkte seitlich des Spielers, quer zur bisherigen Richtung.
            const float quer = std::fabs(skalar(zurDeckung, Vec3{-vomSpieler.z, 0.0f, vomSpieler.x}));
            wert += quer > 0.7f ? 15.0f : -10.0f;
        }
        kandidaten.push_back({static_cast<int>(c), wert});
    }
    const std::size_t pruefen = std::min<std::size_t>(kandidaten.size(), 10);
    std::partial_sort(kandidaten.begin(), kandidaten.begin() + static_cast<std::ptrdiff_t>(pruefen), kandidaten.end(),
                      [](const Kandidat& a, const Kandidat& b) { return a.wert > b.wert; });

    int beste = -1;
    float besterWert = -1.0e9f;
    Vec3 besterLugOrt;
    for (std::size_t k = 0; k < pruefen; ++k) {
        const Deckung& d = deckungen_[static_cast<std::size_t>(kandidaten[k].nummer)];
        // Geschützt: Vom Spieler aus ist der Gegner dort (geduckt bzw. stehend) nicht zu sehen.
        const bool geschuetzt = !sichtFrei(d.ort + Vec3{0.0f, d.hoch ? 1.5f : GEGNER_AUGE_GEDUCKT, 0.0f}, spielerAuge);
        if (!geschuetzt) continue;
        // Schussfeld: über die niedrige Deckung hinweg oder neben der hohen.
        Vec3 lugOrt = d.ort;
        bool schuss = false;
        if (!d.hoch) {
            schuss = sichtFrei(d.ort + Vec3{0.0f, SOLDAT_AUGENHOEHE, 0.0f}, spielerBrust);
        } else {
            for (float seite : {1.0f, -1.0f}) {
                const Vec3 neben = d.ort + d.entlang * (seite * LUG_SEITE);
                const auto boden = nav_.naechsterPunkt(neben, 0.4f);
                if (!boden) continue;
                if (sichtFrei(*boden + Vec3{0.0f, SOLDAT_AUGENHOEHE, 0.0f}, spielerBrust)) {
                    lugOrt = *boden;
                    schuss = true;
                    break;
                }
            }
        }
        const float wert = kandidaten[k].wert + (schuss ? 10.0f : 0.0f);
        if (wert > besterWert) {
            besterWert = wert;
            beste = kandidaten[k].nummer;
            besterLugOrt = lugOrt;
        }
    }
    if (beste >= 0) {
        if (intern.deckung >= 0 && intern.deckung != beste) deckungen_[static_cast<std::size_t>(intern.deckung)].belegt = -1;
        intern.deckung = beste;
        intern.lugOrt = besterLugOrt;
        intern.flanke = flanke;
        intern.lugt = false;
        intern.phaseUhr = 0.0f;
        intern.ohneSchussfeld = 0.0f;
        deckungen_[static_cast<std::size_t>(beste)].belegt = static_cast<int>(nummer);
    }
    return beste;
}

// ---------------------------------------------------------------------------
// Entscheiden (reihum, nicht jeden Takt)
// ---------------------------------------------------------------------------

void Spiel::denkeGegner(std::size_t nummer) {
    SoldatZustand& g = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
    const WahrnehmungWerte& wa = werte_->wahrnehmung;
    const VerhaltenWerte& v = werte_->verhalten;
    Navigation& n = navFuerSoldat(nummer);
    const bool meideGeb = g.typ == GegnerTyp::Sniper || g.typ == GegnerTyp::KommandantVex;
    intern.kiUhr = zufall_.bereich(0.6f, 1.4f);
    if (intern.taumelUhr > 0.0f || (g.geblendet > 0.0f && intern.lampenZeit <= 0.0f)) return; // taumelnd oder geblendet
    if (n.klettert(intern.laeufer)) {
        intern.kiUhr = 0.2f;
        return;
    }

    const KoopBodenLage lage = leseKoopBodenLage(koopAktiv_, slots_);
    if (lage.hatIsolierte() && !gegnerStehen_) {
        const Vec3 pos = g.figur.pos;
        const bool kaempftNah = intern.sieht && abstandWaagerecht(pos, z_.spieler.ort) < DOWNED_KAMPF_NAH;
        const int bodenIdx = kaempftNah ? -1 : lage.nahAnIsoliertemBoden(pos, DOWNED_ANTI_CAMP_RADIUS);
        if (bodenIdx >= 0) {
            if (intern.deckung >= 0) {
                deckungen_[static_cast<std::size_t>(intern.deckung)].belegt = -1;
                intern.deckung = -1;
            }
            const Vec3 bodenOrt = lage.isoliertBoden[static_cast<std::size_t>(bodenIdx)];
            if (g.typ == GegnerTyp::Sniper) {
                sucheSniperStellung(nummer, z_.spieler.ort, true);
                if (!intern.hatStellung) {
                    if (const auto ausweich = findeAusweichZielVonBoden(
                            n, lage, pos, z_.spieler.ort, bodenOrt, true, werte_->sniper.halteAbstand,
                            karte_.gebaeude, karte_.eingaenge, zufall_, nummer)) {
                        setzeLaufziel(nummer, *ausweich, true);
                    }
                }
            } else {
                const float minSteh = g.typ == GegnerTyp::Grenadier ? werte_->grenadier.reichweiteMin + 2.0f : 0.0f;
                if (const auto ausweich = findeAusweichZielVonBoden(
                        n, lage, pos, z_.spieler.ort, bodenOrt, meideGeb, minSteh,
                        karte_.gebaeude, karte_.eingaenge, zufall_, nummer)) {
                    setzeLaufziel(nummer, *ausweich, true);
                }
            }
            intern.kiUhr = 0.55f;
            return;
        }
    }

    // Der Sniper entscheidet in allen drei Zuständen selbst: Er sucht sich draußen eine Stellung auf Abstand,
    // statt wie die anderen zum Spieler zu laufen (Ammar, 25.11.2026).
    if (g.typ == GegnerTyp::Sniper) {
        denkeSniper(nummer);
        return;
    }

    switch (intern.ki) {
    case Ki::Suchen: {
        if (n.unterwegs(intern.laeufer)) return;
        // Ab und zu erfährt er, wo ungefähr der Spieler gerade ist (Funk), damit der Druck bleibt.
        // Ist der Spieler auf keiner begehbaren Fläche, verteilt sich der Gegner über die ganze Map.
        if (zufall_.einheit() < 0.3f) {
            if (const auto mitte = n.zufallsPunkt(z_.spieler.ort, wa.suchradius, zufall_);
                mitte && (!meideGeb || !imGebaeude(*mitte))) {
                intern.suchMitte = *mitte;
            } else if (const auto verteilt = verteileAufKarte(meideGeb, &n)) {
                intern.suchMitte = *verteilt;
            }
        }
        if (lage.hatIsolierte() && lage.nahAnIsoliertemBoden(intern.suchMitte, DOWNED_DECKUNG_MIN) >= 0) {
            intern.suchMitte = z_.spieler.ort;
        }
        std::optional<Vec3> ziel;
        const int versuche = lage.hatIsolierte() ? 4 : 1;
        for (int k = 0; k < versuche; ++k) {
            const auto kandidat = n.zufallsPunkt(intern.suchMitte, 12.0f, zufall_);
            if (!kandidat) break;
            if (meideGeb && imGebaeude(*kandidat)) continue;
            if (!lage.hatIsolierte() || lage.nahAnIsoliertemBoden(*kandidat, DOWNED_DECKUNG_MIN) < 0) {
                ziel = kandidat;
                break;
            }
        }
        if (ziel) {
            setzeLaufziel(nummer, *ziel, false);
        } else if (lage.hatIsolierte()) {
            const int bIdx = lage.nahAnIsoliertemBoden(g.figur.pos, 1.0e8f);
            const Vec3 bOrt = bIdx >= 0 ? lage.isoliertBoden[static_cast<std::size_t>(bIdx)] : lage.isoliertBoden[0];
            if (const auto ausweich = findeAusweichZielVonBoden(
                    n, lage, g.figur.pos, z_.spieler.ort, bOrt, meideGeb, 0.0f,
                    karte_.gebaeude, karte_.eingaenge, zufall_, nummer)) {
                intern.suchMitte = *ausweich;
                setzeLaufziel(nummer, *ausweich, false);
            }
        } else if (const auto verteilt = verteileAufKarte(meideGeb, &n)) {
            intern.suchMitte = *verteilt;
            setzeLaufziel(nummer, *verteilt, false);
        }
        intern.kiUhr = zufall_.bereich(2.0f, 4.0f); // kurz umsehen, dann weiter
        break;
    }
    case Ki::Nachsehen: {
        if (n.unterwegs(intern.laeufer)) return;
        intern.nachsehenRest -= intern.kiUhr;
        if (intern.nachsehenRest <= 0.0f) {
            intern.ki = Ki::Suchen;
            intern.suchMitte = intern.letzterOrt;
            return;
        }
        std::optional<Vec3> ziel;
        const int versuche = lage.hatIsolierte() ? 4 : 1;
        for (int k = 0; k < versuche; ++k) {
            const auto kandidat = n.zufallsPunkt(intern.letzterOrt, 6.0f, zufall_);
            if (!kandidat) break;
            if (meideGeb && imGebaeude(*kandidat)) continue;
            if (!lage.hatIsolierte() || lage.nahAnIsoliertemBoden(*kandidat, DOWNED_DECKUNG_MIN) < 0) {
                ziel = kandidat;
                break;
            }
        }
        if (ziel) {
            setzeLaufziel(nummer, *ziel, false);
        } else if (lage.hatIsolierte()) {
            const int bIdx = lage.nahAnIsoliertemBoden(g.figur.pos, 1.0e8f);
            const Vec3 bOrt = bIdx >= 0 ? lage.isoliertBoden[static_cast<std::size_t>(bIdx)] : lage.isoliertBoden[0];
            if (const auto ausweich = findeAusweichZielVonBoden(
                    n, lage, g.figur.pos, z_.spieler.ort, bOrt, meideGeb, 0.0f,
                    karte_.gebaeude, karte_.eingaenge, zufall_, nummer)) {
                setzeLaufziel(nummer, *ausweich, false);
            }
        } else if (const auto verteilt = verteileAufKarte(meideGeb, &n)) {
            setzeLaufziel(nummer, *verteilt, false);
        }
        break;
    }
    case Ki::Kampf: {
        // So lange bleibt er im Kampf, ohne den Spieler zu sehen (lang genug für eine Granate).
        float vergessen = std::max(werte_->soldat.vergessenNach + 3.0f, werte_->gegnerGranate.versteckt + 4.0f);
        // Der Grenadier schießt noch eine Weile hinter die Deckung. (Der Sniper lauert 30 s: denkeSniper.)
        if (g.typ == GegnerTyp::Grenadier) vergessen = std::max(vergessen, werte_->grenadier.ohneSichtBis + 6.0f);
        if (!intern.sieht && intern.ohneSicht > vergessen) {
            // Aus den Augen verloren: zum letzten bekannten Ort und dort suchen.
            intern.ki = Ki::Nachsehen;
            intern.nachsehenRest = v.nachKontaktSuchen;
            if (intern.deckung >= 0) deckungen_[static_cast<std::size_t>(intern.deckung)].belegt = -1;
            intern.deckung = -1;
            g.figur.ducken = std::min(g.figur.ducken, 1.0f);
            setzeLaufziel(nummer, intern.letzterOrt, true);
            return;
        }
        if (g.typ == GegnerTyp::Stuermer) {
            // Rennt auf den Spieler zu (und klettert auf Container/Podeste hoch); erst auf gleicher Höhe nah dran stehen bleiben.
            const float d = abstandWaagerecht(g.figur.pos, intern.letzterOrt);
            const bool andereHoehe = std::fabs(g.figur.pos.y - intern.letzterOrt.y) > 1.0f;
            if (d > 3.5f || andereHoehe || !intern.sieht) setzeLaufziel(nummer, intern.letzterOrt, true);
            else bleibeStehen(nummer);
            intern.kiUhr = 0.4f;
            return;
        }
        if (g.typ == GegnerTyp::Gepanzerter) {
            // Geht langsam vor, bis er nah genug ist und freie Sicht hat.
            const float d = abstandWaagerecht(g.figur.pos, intern.letzterOrt);
            if (!intern.sieht || d > werte_->gepanzerter.kampfAbstand) setzeLaufziel(nummer, intern.letzterOrt, false);
            else bleibeStehen(nummer);
            intern.kiUhr = 0.6f;
            return;
        }
        // Neue Gegner (24.11.2026): eigene Regeln je Typ.
        if (g.typ == GegnerTyp::Juggernaut) {
            denkeJuggernaut(nummer);
            return;
        }
        if (g.typ == GegnerTyp::Infiltrator) {
            denkeInfiltrator(nummer);
            return;
        }
        if (g.typ == GegnerTyp::Grenadier) {
            denkeGrenadier(nummer);
            return;
        }
        if (g.typ == GegnerTyp::Bomber) {
            denkeBomber(nummer);
            return;
        }
        if (g.typ == GegnerTyp::Schildtraeger) {
            denkeSchildtraeger(nummer);
            return;
        }
        if (g.typ == GegnerTyp::Pyromane) {
            denkePyromane(nummer);
            return;
        }
        if (g.typ == GegnerTyp::Phantom) {
            denkePhantom(nummer);
            return;
        }
        if (g.typ == GegnerTyp::Techniker) {
            denkeTechniker(nummer);
            return;
        }
        if (g.typ == GegnerTyp::KommandantVex) {
            denkeVex(nummer);
            return;
        }
        // Soldat: Granate, wenn sich der Spieler lange versteckt.
        if (gegnerWirftGranate(nummer)) return;
        const float aktAbstand = abstandWaagerecht(g.figur.pos, z_.spieler.ort);
        // Soldaten greifen nicht aus absurder Sniper-Distanz an: über 28 m erst näher heranrücken!
        if (aktAbstand > 28.0f) {
            if (intern.deckung >= 0) deckungen_[static_cast<std::size_t>(intern.deckung)].belegt = -1;
            intern.deckung = -1;
            setzeLaufziel(nummer, intern.letzterOrt, true);
            intern.kiUhr = zufall_.bereich(0.6f, 1.1f);
            break;
        }
        // Gegen Campen: Wenn der Soldat den Spieler länger nicht im Schussfeld hat (z. B. Spieler campt im Gebäude/oben),
        // nicht feige außen in neuer Deckung bleiben, sondern aktiv vorrücken und stürmen!
        if ((!intern.sieht && intern.ohneSicht > 5.5f) || intern.ohneSchussfeld > 2.6f) {
            if (intern.deckung >= 0) deckungen_[static_cast<std::size_t>(intern.deckung)].belegt = -1;
            intern.deckung = -1;
            intern.ohneSchussfeld = 0.0f;
            setzeLaufziel(nummer, intern.letzterOrt, true);
            intern.kiUhr = zufall_.bereich(0.8f, 1.4f);
            break;
        }
        // Im Nahkampf nicht umdrehen und wegrennen, sondern Stellung halten und schießen!
        if (intern.sieht && aktAbstand < 8.5f) {
            if (intern.deckung >= 0) deckungen_[static_cast<std::size_t>(intern.deckung)].belegt = -1;
            intern.deckung = -1;
            if (aktAbstand > 5.5f) setzeLaufziel(nummer, intern.letzterOrt, false);
            else bleibeStehen(nummer);
            intern.kiUhr = zufall_.bereich(0.7f, 1.2f);
            break;
        }
        // Deckung prüfen: Ist sie noch gut? Sonst eine neue suchen.
        bool neueDeckung = intern.deckung < 0;
        if (intern.deckung >= 0) {
            const Deckung& d = deckungen_[static_cast<std::size_t>(intern.deckung)];
            const float zumSpieler = abstandWaagerecht(d.ort, z_.spieler.ort);
            const bool angekommen = abstandWaagerecht(g.figur.pos, d.ort) < 0.7f;
            // Der Spieler sieht ihn hinter der Deckung (umgangen) oder ist zu nah dran.
            const bool umgangen = angekommen && !intern.lugt &&
                                  sichtFrei(d.ort + Vec3{0.0f, d.hoch ? 1.5f : GEGNER_AUGE_GEDUCKT, 0.0f}, auge());
            const bool zuNahAmBoden = lage.hatIsolierte() && lage.nahAnIsoliertemBoden(d.ort, DOWNED_HALT_MIN) >= 0;
            if (zumSpieler < 5.0f || umgangen || zuNahAmBoden) neueDeckung = true;
        }
        if (neueDeckung) {
            if (waehleDeckung(nummer) >= 0) {
                setzeLaufziel(nummer, deckungen_[static_cast<std::size_t>(intern.deckung)].ort, true);
            } else if (intern.sieht) {
                bleibeStehen(nummer); // keine Deckung: stehen bleiben und schießen
            } else {
                setzeLaufziel(nummer, intern.letzterOrt, true);
            }
        }
        intern.kiUhr = zufall_.bereich(0.9f, 1.6f);
        break;
    }
    }
}

// ---------------------------------------------------------------------------
// Kämpfen (jeden Takt): drehen, lugen, schießen
// ---------------------------------------------------------------------------

void Spiel::gegnerKampf(std::size_t nummer, float entfernung) {
    SoldatZustand& g = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
    Figur& f = g.figur;
    if (navFuerSoldat(nummer).klettert(intern.laeufer)) {
        // Während des Kletterns sind beide Hände belegt (kein Schießen/Stechen; Gegner bleibt aber voll treffbar).
        f.anschlag = naehere(f.anschlag, 0.0f, 8.0f * DT);
        f.ducken = naehere(f.ducken, 0.0f, 8.0f * DT);
        return;
    }
    const VerhaltenWerte& v = werte_->verhalten;
    const SoldatWerte& sw = werte_->soldat;
    // Neue Gegner (24.11.2026) kämpfen nach eigenen Regeln.
    switch (g.typ) {
    case GegnerTyp::Juggernaut: kaempfeJuggernaut(nummer, entfernung); return;
    case GegnerTyp::Infiltrator: kaempfeInfiltrator(nummer, entfernung); return;
    case GegnerTyp::Grenadier: kaempfeGrenadier(nummer); return;
    case GegnerTyp::Sniper: kaempfeSniper(nummer, entfernung); return;
    case GegnerTyp::Bomber: kaempfeBomber(nummer, entfernung); return;
    case GegnerTyp::Schildtraeger: kaempfeSchildtraeger(nummer, entfernung); return;
    case GegnerTyp::Pyromane: kaempfePyromane(nummer, entfernung); return;
    case GegnerTyp::Phantom: kaempfePhantom(nummer, entfernung); return;
    case GegnerTyp::Techniker: kaempfeTechniker(nummer, entfernung); return;
    case GegnerTyp::KommandantVex: (void)entfernung; bewegeVex(nummer); return;
    default: break;
    }
    f.anschlag = naehere(f.anschlag, 1.0f, 5.0f * DT);

    // In der Deckung: abwechselnd lugen (aufstehen bzw. zur Seite treten und schießen)
    // und verstecken (ducken).
    float duckZiel = 0.0f;
    if (g.typ == GegnerTyp::Soldat && intern.deckung >= 0) {
        const Deckung& d = deckungen_[static_cast<std::size_t>(intern.deckung)];
        const bool amPlatz = abstandWaagerecht(f.pos, d.ort) < 0.7f || abstandWaagerecht(f.pos, intern.lugOrt) < 0.7f;
        if (amPlatz) {
            intern.phaseUhr -= DT;
            if (intern.phaseUhr <= 0.0f) {
                intern.lugt = !intern.lugt;
                intern.phaseUhr = intern.lugt ? zufall_.bereich(v.lugenMin, v.lugenMax)
                                              : zufall_.bereich(v.versteckenMin, v.versteckenMax);
                if (d.hoch) setzeLaufziel(nummer, intern.lugt ? intern.lugOrt : d.ort, false);
            }
            if (!intern.lugt) duckZiel = d.hoch ? 0.3f : 1.0f;
            if (intern.lugt && !intern.sieht) intern.ohneSchussfeld += DT;
            if (intern.lugt && intern.sieht) intern.ohneSchussfeld = 0.0f;
        }
    }
    f.ducken = naehere(f.ducken, duckZiel, 4.0f * DT);

    if (!intern.sieht || z_.spieler.tot || z_.spieler.amBodenLiegt || z_.spieler.ausgeblutet) return;
    const float tempo = laenge(waagerecht(intern.tempo));
    // Soldaten schießen nicht im vollen Lauf und nicht aus dem Versteck.
    if (g.typ == GegnerTyp::Soldat && (tempo > 1.5f || (intern.deckung >= 0 && f.ducken > 0.5f))) return;
    if (g.geblendet > 0.0f && intern.lampenZeit <= 0.0f) return; // von der Blendgranate geblendet

    const float fehlt = winkelUnterschied(f.richtung, gierZu(f.pos, z_.spieler.ort));
    const float drehung = gradZuBogen(sw.drehTempo) * DT;
    f.richtung += std::clamp(fehlt, -drehung, drehung);
    if (std::fabs(fehlt) > 0.25f) return;

    if (intern.reaktion > 0.0f) {
        intern.reaktion -= DT;
        return;
    }
    if (g.typ == GegnerTyp::Stuermer) {
        const StuermerWerte& st = werte_->stuermer;
        if (entfernung > st.reichweite) return;
        intern.schussUhr -= DT;
        if (intern.schussUhr <= 0.0f) {
            gegnerSchiesst(nummer, 0.0f);
            intern.schussUhr = st.schussAbstand * zufall_.bereich(0.9f, 1.2f);
        }
        return;
    }
    const bool gepanzert = g.typ == GegnerTyp::Gepanzerter;
    // Soldaten und Gepanzerte schießen nur in realistischer Kampf-Reichweite (große Distanz bleibt für künftigen Sniper-Gegner).
    if (entfernung > (gepanzert ? 32.0f : 30.0f)) return;
    const float feuerrate = gepanzert ? werte_->gepanzerter.feuerrate : sw.feuerrate;
    const int stoss = gepanzert ? werte_->gepanzerter.feuerstoss : sw.feuerstoss;
    const float pause = gepanzert ? werte_->gepanzerter.feuerstossPause : sw.feuerstossPause;
    if (intern.pause > 0.0f) {
        intern.pause -= DT;
        return;
    }
    intern.schussUhr -= DT;
    while (intern.schussUhr <= 0.0f && !z_.spieler.tot && !z_.spieler.amBodenLiegt && !z_.spieler.ausgeblutet) {
        gegnerSchiesst(nummer, std::clamp(intern.schussUhr + DT, 0.0f, DT));
        intern.schussUhr += 60.0f / feuerrate;
        if (++intern.imFeuerstoss >= stoss) {
            intern.imFeuerstoss = 0;
            intern.pause = pause * zufall_.bereich(0.8f, 1.3f);
            intern.schussUhr = 0.0f;
            break;
        }
    }
}

void Spiel::gegnerSchiesst(std::size_t nummer, float versatz) {
    // Welle 2 geschuetz: Gegner können ein Spieler-Geschütz beschießen (core/game_ks_turret.cpp).
    if (ksGeschuetzGegnerSchuss(nummer, versatz)) return;
    const SoldatZustand& g = z_.soldaten[nummer];
    const SoldatIntern& intern = soldaten_[nummer];
    const SpielerZustand& spieler = z_.spieler;
    if (spieler.tot || spieler.amBodenLiegt || spieler.ausgeblutet) return;
    const Figur& f = g.figur;
    const FigurPose pose = berechnePose(f);
    Vec3 muendung = transformierePunkt(pose[static_cast<std::size_t>(TeilArt::Waffe)].welt, {0.0f, 0.0f, 0.5f});
    if (g.typ == GegnerTyp::Schildtraeger) {
        // Pistole wird an der rechten Schildkante vorbeigeführt (identisch zur Darstellung).
        const SchildGeometrie sg = berechneSchild(f, g.schildOffen);
        muendung = transformierePunkt(sg.rahmen, {-0.35f, 0.24f, 0.16f});
    }
    Vec3 ziel = spieler.ort + Vec3{0.0f, spieler.augenhoehe * 0.7f, 0.0f};
    const float entfernung = laenge(ziel - muendung);
    const Vec3 spielerBewegFlach = waagerecht(spieler.bewegt);
    const float spielerTempo = laenge(spielerBewegFlach);
    const float laufBasis = std::max(werte_->spieler.laufTempo, 0.1f);
    const float tempoVerhaeltnis = spielerTempo / laufBasis;
    const bool rennt = tempoVerhaeltnis > 1.15f;
    // Von der Lampe geblendet: trifft schlechter.
    const WahrnehmungWerte& wa = werte_->wahrnehmung;
    // Grundgerüst 29.11.2026 (Gruppe „luftschlag“): Der Stör-Impuls macht Gegner zusätzlich ungenauer.
    const float lampe = (intern.lampenZeit > 0.0f && intern.lampenZeit < wa.lampeMax ? wa.lampeTrefferFaktor : 1.0f) *
                        ksStoerImpulsTrefferFaktor(nummer);

    // Faire Bewegungs-, Strafe-, Rutsch-, Sprung-, Duck- und Lauf-Streuung (für Nicht-Sniper):
    // Belohnt Ausweichen, seitliches Strafen, Rutschen und Deckung statt Laser-Genauigkeit.
    const Vec3 sichtFlach = waagerecht(ziel - muendung);
    const float sichtFlachL = laenge(sichtFlach);
    float querAnteil = 0.0f; // 0 = gerade auf Gegner zu/weg, 1 = reines seitliches Strafen
    if (spielerTempo > 0.25f && sichtFlachL > 0.25f) {
        const float laengs =
            std::fabs(skalar(spielerBewegFlach * (1.0f / spielerTempo), sichtFlach * (1.0f / sichtFlachL)));
        querAnteil = std::sqrt(std::max(0.0f, 1.0f - laengs * laengs));
    }
    const float sprintFaktor = std::clamp(werte_->soldat.trefferBewegung, 0.2f, 1.0f);
    float bewegFaktor = 1.0f;
    if (rennt) {
        bewegFaktor = sprintFaktor;
        if (tempoVerhaeltnis > 1.45f) {
            bewegFaktor *= mische(1.0f, 0.85f, std::clamp((tempoVerhaeltnis - 1.45f) / 0.6f, 0.0f, 1.0f));
        }
    } else if (tempoVerhaeltnis > 0.25f) {
        const float laufAnteil = std::clamp((tempoVerhaeltnis - 0.25f) / 0.90f, 0.0f, 1.0f);
        bewegFaktor = mische(1.0f, mische(1.0f, sprintFaktor, 0.55f), laufAnteil);
    }
    if (tempoVerhaeltnis > 0.45f) bewegFaktor *= (1.0f - 0.22f * querAnteil);
    if (spieler.rutscht) bewegFaktor *= 0.68f;
    else if (spieler.duckAnteil > 0.5f) bewegFaktor *= 0.88f;
    if (!spieler.amBoden) bewegFaktor *= 0.78f;

    // Schützen-Bewegung: Wer im vollen Lauf feuert (z. B. Stürmer, Infiltrator), streut spürbar stärker.
    const float gegnerTempo = laenge(waagerecht(intern.tempo));
    const float gegnerBewegFaktor =
        gegnerTempo > 0.8f ? mische(1.0f, 0.75f, std::clamp((gegnerTempo - 0.8f) / 4.5f, 0.0f, 1.0f)) : 1.0f;

    auto vorbei = [&](float streuung) {
        const Vec3 richtung = normiert(ziel - muendung);
        const Vec3 seite = normiert(kreuz(richtung, Vec3{0.0f, 1.0f, 0.0f}));
        const float seitlich = zufall_.bereich(0.5f, 1.4f) * streuung * (zufall_.ganzzahl(2) == 0 ? 1.0f : -1.0f);
        const float hoch = zufall_.bereich(-0.4f, 0.9f) * streuung;
        const Vec3 r = normiert(ziel + seite * seitlich + Vec3{0.0f, hoch, 0.0f} - muendung);
        const StrahlTreffer wand = physik_.strahl(muendung, r, 200.0f);
        const Vec3 ende = wand.getroffen ? wand.ort : muendung + r * 200.0f;
        if (wand.getroffen) meldeEinschlag(EreignisArt::Einschlag, ende, wand.normale, r, 0.6f, versatz);
        return ende;
    };

    float schadenFaktor = (z_.wellen.phase == WellenPhase::Kampf && z_.wellen.risikoAktiv == WellenRisiko::OhneRegeneration)
                              ? werte_->wellenRisiko.ohneRegenSchadenFaktor
                              : 1.0f;
    if (z_.wellen.hardcore) schadenFaktor *= werte_->hardcore.gegnerSchadenFaktor;
    auto treffeSpielerVonGegner = [&](float menge) {
        schadeSpieler(menge * schadenFaktor, f.pos);
        if (koopAktiv_ && aktiverSpieler_ >= 0 && aktiverSpieler_ < MAX_KOOP_SPIELER) {
            soldaten_[nummer].zuletztBedroht[static_cast<std::size_t>(aktiverSpieler_)] = 0.0f;
            if (z_.spieler.amBodenLiegt) {
                soldaten_[nummer].sieht = false;
                soldaten_[nummer].kiUhr = 0.0f;
            }
        }
    };

    // Teil-/Voll-Deckungsprüfung für direkte Schusswaffen (Sniper hat eigene Durchschlag-Logik unten):
    // Steckt die Brust hinter Deckung und nur der Kopf schaut hervor, halbiert sich die Trefferchance;
    // bei kompletter Deckung (oder Rauch) schlägt der Schuss harmlos ein statt durch Wände zu treffen.
    float deckungFaktor = 1.0f;
    bool komplettGedeckt = false;
    if (g.typ != GegnerTyp::Sniper) {
        const Vec3 augeGegner = gegnerAuge(nummer);
        const bool brustFrei = sichtFrei(muendung, ziel) || sichtFrei(augeGegner, ziel);
        if (!brustFrei) {
            const Vec3 spielerKopf = auge();
            const bool kopfFrei = sichtFrei(muendung, spielerKopf) || sichtFrei(augeGegner, spielerKopf);
            if (kopfFrei) {
                ziel = spielerKopf;
                deckungFaktor = 0.55f;
            } else {
                deckungFaktor = 0.0f;
                komplettGedeckt = true;
            }
        }
    }

    if (g.typ == GegnerTyp::Stuermer) {
        const StuermerWerte& st = werte_->stuermer;
        float chance = mische(st.trefferNah, st.trefferFern,
                              std::clamp((entfernung - 3.0f) / std::max(st.reichweite - 3.0f, 1.0f), 0.0f, 1.0f));
        chance *= bewegFaktor * gegnerBewegFaktor * deckungFaktor * lampe;
        int treffer = 0;
        if (!komplettGedeckt) {
            for (int k = 0; k < st.kugeln; ++k) treffer += zufall_.einheit() < chance ? 1 : 0;
            if (treffer > 0) treffeSpielerVonGegner(st.schaden * static_cast<float>(treffer));
        }
        for (int k = 0; k < 3; ++k) z_.spuren.push_back({muendung, k < treffer ? ziel : vorbei(0.6f), 0.0f, false});
        melde(EreignisArt::GegnerSchrot, muendung, 1.0f, versatz);
        return;
    }
    if (g.typ == GegnerTyp::Sniper) {
        // Ein starker Schuss. Wer stillsteht, wird fast sicher getroffen; wer läuft oder rennt, viel seltener.
        // Ist der Spieler gerade erst hinter leichte Holzdeckung (Kisten) abgetaucht, durchschlägt das schwere
        // Kaliber die Deckung mit verringertem Schaden (durchschlag_faktor).
        const SniperWerte& sn = werte_->sniper;
        float chance = sn.trefferStill;
        if (spieler.rutscht) chance = sn.trefferSprint * 0.75f;
        else if (rennt) chance = sn.trefferSprint;
        else if (spielerTempo > 0.6f * werte_->spieler.laufTempo) chance = sn.trefferBewegung; // geduckt schleichen zählt als still
        if (!spieler.amBoden) chance *= 0.75f;
        chance *= lampe;

        DurchschlagInfo ds;
        const bool direktFrei = sichtFrei(muendung, ziel) || sichtFrei(gegnerAuge(nummer), ziel);
        bool durchschlag = false;
        if (!direktFrei) {
            durchschlag = sniperDurchschlagFrei(muendung, ziel, &ds) || sniperDurchschlagFrei(gegnerAuge(nummer), ziel, &ds);
        }

        const Vec3 schussRichtung = normiert(ziel - muendung);
        Vec3 ende = ziel;
        if (!direktFrei && !durchschlag) {
            // Harte Deckung ist dazwischen: Schuss schlägt harmlos in die Wand ein.
            const StrahlTreffer wand = physik_.strahl(muendung, schussRichtung, entfernung);
            ende = wand.getroffen ? wand.ort : ziel;
            if (wand.getroffen) meldeEinschlag(EreignisArt::Einschlag, ende, wand.normale, schussRichtung, 0.9f, versatz);
        } else {
            float schaden = sn.schaden;
            if (durchschlag) {
                schaden *= sn.durchschlagFaktor;
                meldeEinschlag(EreignisArt::Einschlag, ds.eintrittOrt, ds.eintrittNormale, schussRichtung, 0.9f, versatz);
                meldeEinschlag(EreignisArt::Austritt, ds.austrittOrt, {}, schussRichtung, 0.9f, versatz);
            }
            if (zufall_.einheit() < chance) {
                treffeSpielerVonGegner(schaden);
            } else if (durchschlag) {
                // Fehlschuss nach Durchschlag: Kugel tritt aus der Kiste aus und fliegt dahinter weiter.
                const Vec3 seite = normiert(kreuz(schussRichtung, Vec3{0.0f, 1.0f, 0.0f}));
                const float seitlich = zufall_.bereich(0.5f, 1.4f) * 0.8f * (zufall_.ganzzahl(2) == 0 ? 1.0f : -1.0f);
                const float hoch = zufall_.bereich(-0.4f, 0.9f) * 0.8f;
                const Vec3 r = normiert(ziel + seite * seitlich + Vec3{0.0f, hoch, 0.0f} - muendung);
                const Vec3 weiterStart = ds.austrittOrt + r * 0.03f;
                const StrahlTreffer wand = physik_.strahl(weiterStart, r, 150.0f);
                ende = wand.getroffen ? wand.ort : weiterStart + r * 150.0f;
                if (wand.getroffen) meldeEinschlag(EreignisArt::Einschlag, ende, wand.normale, r, 0.6f, versatz);
            } else {
                ende = vorbei(0.8f);
            }
        }
        z_.spuren.push_back({muendung, ende, 0.0f, false});
        melde(EreignisArt::GegnerSniper, muendung, 1.0f, versatz);
        return;
    }
    // Gewehr, MG, LMG und MP: ein Schuss, Trefferchance je nach Entfernung (nah bei nahBei, fern bei fernBei Metern).
    float nah = werte_->soldat.trefferNah, fern = werte_->soldat.trefferFern, schaden = werte_->soldat.schaden;
    float nahBei = 10.0f, fernBei = 50.0f;
    EreignisArt klang = EreignisArt::GegnerSchuss;
    if (g.typ == GegnerTyp::Gepanzerter) {
        nah = werte_->gepanzerter.trefferNah;
        fern = werte_->gepanzerter.trefferFern;
        schaden = werte_->gepanzerter.schaden;
        klang = EreignisArt::GegnerMg;
    } else if (g.typ == GegnerTyp::Juggernaut) {
        nah = werte_->juggernaut.trefferNah;
        fern = werte_->juggernaut.trefferFern;
        schaden = werte_->juggernaut.schaden;
        klang = EreignisArt::GegnerLmg;
    } else if (g.typ == GegnerTyp::Infiltrator) {
        nah = werte_->infiltrator.trefferNah;
        fern = werte_->infiltrator.trefferFern;
        schaden = werte_->infiltrator.schaden;
        nahBei = 3.0f;
        fernBei = werte_->infiltrator.reichweite;
        klang = EreignisArt::GegnerMp;
    } else if (g.typ == GegnerTyp::Schildtraeger) {
        nah = werte_->schildtraeger.trefferNah;
        fern = werte_->schildtraeger.trefferFern;
        schaden = werte_->schildtraeger.schaden;
        nahBei = 5.0f;
        fernBei = werte_->schildtraeger.reichweite;
        klang = EreignisArt::GegnerPistole;
    } else if (g.typ == GegnerTyp::Pyromane) {
        nah = werte_->pyromane.reserveTrefferNah;
        fern = werte_->pyromane.reserveTrefferFern;
        schaden = werte_->pyromane.reserveSchaden;
        nahBei = 6.0f;
        fernBei = werte_->pyromane.reserveReichweite;
        klang = EreignisArt::GegnerPistole;
    } else if (g.typ == GegnerTyp::Techniker) {
        nah = werte_->techniker.trefferNah;
        fern = werte_->techniker.trefferFern;
        schaden = werte_->techniker.schaden;
        nahBei = 8.0f;
        fernBei = werte_->techniker.reichweite;
        klang = EreignisArt::GegnerSchuss;
    } else if (g.typ == GegnerTyp::KommandantVex) {
        nah = werte_->kommandantVex.trefferNah;
        fern = werte_->kommandantVex.trefferFern;
        schaden = werte_->kommandantVex.schaden;
        nahBei = 10.0f;
        fernBei = werte_->kommandantVex.reichweite;
        klang = EreignisArt::GegnerMg;
    }
    // Sanfter Eröffnungs-/Einziel-Schuss: Der 1. Schuss einer Salve streut etwas weiter als Warnschuss,
    // bevor der Gegner sich einschießt (verhindert unfaires Sofort-Lasern).
    float salvenAnlauf = 1.0f;
    if (intern.imFeuerstoss == 0) {
        salvenAnlauf = 0.65f;
    } else if (intern.imFeuerstoss == 1 &&
               (g.typ == GegnerTyp::Gepanzerter || g.typ == GegnerTyp::Juggernaut || g.typ == GegnerTyp::Infiltrator)) {
        salvenAnlauf = 0.85f;
    }
    float chance = mische(nah, fern, std::clamp((entfernung - nahBei) / std::max(fernBei - nahBei, 1.0f), 0.0f, 1.0f));
    chance *= bewegFaktor * gegnerBewegFaktor * deckungFaktor * salvenAnlauf * lampe;
    Vec3 ende = ziel;
    if (komplettGedeckt) {
        const Vec3 richtung = normiert(ziel - muendung);
        const StrahlTreffer wand = physik_.strahl(muendung, richtung, entfernung);
        ende = wand.getroffen ? wand.ort : vorbei(1.0f);
        if (wand.getroffen) meldeEinschlag(EreignisArt::Einschlag, ende, wand.normale, richtung, 0.6f, versatz);
    } else if (zufall_.einheit() < chance) {
        treffeSpielerVonGegner(schaden);
    } else {
        ende = vorbei(1.0f);
    }
    z_.spuren.push_back({muendung, ende, 0.0f, false});
    melde(klang, muendung, 1.0f, versatz);
}

// Wirft eine Splittergranate dorthin, wo er den Spieler zuletzt gesehen hat,
// wenn der sich lange versteckt.
bool Spiel::gegnerWirftGranate(std::size_t nummer) {
    SoldatZustand& g = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
    const GegnerGranatenWerte& gg = werte_->gegnerGranate;
    if (g.typ != GegnerTyp::Soldat || intern.granatenSperre > 0.0f || gegnerGranatUhr_ < gg.abstandGlobal) return false;
    if (intern.sieht || intern.ohneSicht < gg.versteckt || z_.spieler.tot || z_.spieler.amBodenLiegt || z_.spieler.ausgeblutet) {
        return false;
    }
    const KoopBodenLage lage = leseKoopBodenLage(koopAktiv_, slots_);
    if (lage.hatIsolierte() && lage.nahAnIsoliertemBoden(intern.letzterOrt, DOWNED_DECKUNG_MIN) >= 0) return false;
    const Vec3 start = g.figur.pos + Vec3{0.0f, 1.7f, 0.0f};
    const Vec3 ziel = intern.letzterOrt + Vec3{zufall_.bereich(-1.5f, 1.5f), 0.0f, zufall_.bereich(-1.5f, 1.5f)};
    const Vec3 flach = waagerecht(ziel - start);
    const float weite = laenge(flach);
    if (weite < gg.wurfMin || weite > gg.wurfMax) return false;
    // Wurf im Bogen (40°): nötiges Tempo für Weite und Höhenunterschied.
    const float winkel = gradZuBogen(40.0f);
    const float hoehe = ziel.y - start.y;
    const float schwer = werte_->handgranate.schwerkraft;
    const float nenner = 2.0f * std::cos(winkel) * std::cos(winkel) * (weite * std::tan(winkel) - hoehe);
    if (nenner <= 0.01f) return false;
    const float tempo = std::sqrt(schwer * weite * weite / nenner);
    if (tempo > 30.0f) return false;
    Granate gr;
    gr.ort = start;
    gr.tempo = flach * (tempo * std::cos(winkel) / weite) + Vec3{0.0f, tempo * std::sin(winkel), 0.0f};
    gr.art = GRANATE_SPLITTER;
    gr.zuender = gg.zuender;
    gr.vomGegner = true;
    gr.besitzer = -1;
    z_.granaten.push_back(gr);
    intern.granatenSperre = gg.sperre;
    gegnerGranatUhr_ = 0.0f;
    g.wurfAnteil = 1.0f; // M5b: sichtbares Ausholen/Nachschwingen
    melde(EreignisArt::GranateWurf, start);
    return true;
}

// ---------------------------------------------------------------------------
// Neue Gegner (24.11.2026, PLAN.md Abschnitt 6): Juggernaut, Infiltrator, Grenadier, Sniper
// ---------------------------------------------------------------------------

float Spiel::gegnerSichtweite(GegnerTyp typ) const {
    if (typ == GegnerTyp::Sniper) return werte_->sniper.sichtweite;
    if (typ == GegnerTyp::KommandantVex) return werte_->kommandantVex.sichtweite;
    return werte_->soldat.sichtweite;
}

bool Spiel::gegnerGeblendet(std::size_t nummer) const {
    return z_.soldaten[nummer].geblendet > 0.0f && soldaten_[nummer].lampenZeit <= 0.0f;
}

bool Spiel::dreheGegnerZu(std::size_t nummer, Vec3 ziel, float gradProSekunde) {
    Figur& f = z_.soldaten[nummer].figur;
    const float fehlt = winkelUnterschied(f.richtung, gierZu(f.pos, ziel));
    const float drehung = gradZuBogen(gradProSekunde) * DT;
    f.richtung += std::clamp(fehlt, -drehung, drehung);
    return std::fabs(fehlt) <= 0.25f;
}

// Sniper und Grenadier, wenn der Spieler zu nah kommt: geradeaus weg, sonst schräg links oder rechts.
bool Spiel::weicheZurueck(std::size_t nummer, float strecke) {
    if (gegnerStehen_) return false; // Test-Gegner bleiben stehen (und zielen dann von dort)
    SoldatIntern& intern = soldaten_[nummer];
    const Vec3 ort = z_.soldaten[nummer].figur.pos;
    Vec3 weg = waagerecht(ort - intern.letzterOrt);
    weg = laenge(weg) > 0.1f ? normiert(weg) : Vec3{0.0f, 0.0f, 1.0f};
    const Vec3 quer{-weg.z, 0.0f, weg.x};
    const Vec3 richtungen[3] = {weg, normiert(weg + quer), normiert(weg - quer)};
    const float jetzt = abstandWaagerecht(ort, intern.letzterOrt);
    const bool sniper = z_.soldaten[nummer].typ == GegnerTyp::Sniper;
    const KoopBodenLage lage = leseKoopBodenLage(koopAktiv_, slots_);
    for (const Vec3& r : richtungen) {
        const auto platz = nav_.naechsterPunkt(ort + r * strecke, 3.0f);
        if (!platz || abstandWaagerecht(*platz, intern.letzterOrt) < jetzt + 2.0f) continue;
        if (sniper && imGebaeude(*platz)) continue; // der Sniper weicht nicht in ein Gebäude aus
        if (lage.hatIsolierte() && lage.nahAnIsoliertemBoden(*platz, DOWNED_HALT_MIN) >= 0) continue;
        setzeLaufziel(nummer, *platz, true);
        return true;
    }
    return false;
}


// ---------------------------------------------------------------------------
// Alle Gegner einen Takt weiter
// ---------------------------------------------------------------------------

void Spiel::tickeGegnerStatus(std::size_t nummer) {
    SoldatZustand& g = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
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
}

bool Spiel::pruefeGegnerLampeVon(Vec3 spielerAuge, Vec3 blick, Vec3 gegnerKopf) const {
    const WahrnehmungWerte& wa = werte_->wahrnehmung;
    const float d = laenge(gegnerKopf - spielerAuge);
    return d < wa.lampeReichweite && d > 0.1f &&
           skalar(blick, (gegnerKopf - spielerAuge) * (1.0f / d)) > std::cos(gradZuBogen(wa.lampeWinkel)) &&
           sichtFrei(spielerAuge, gegnerKopf);
}

void Spiel::aktualisiereGegnerLampe(std::size_t nummer, bool angeleuchtet) {
    SoldatZustand& g = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
    if (angeleuchtet) {
        intern.lampenZeit += DT;
        if (intern.lampenZeit < werte_->wahrnehmung.lampeMax) g.geblendet = std::max(g.geblendet, 2.0f * DT);
    } else {
        intern.lampenZeit = std::max(intern.lampenZeit - 0.5f * DT, 0.0f);
    }
}

bool Spiel::schrittGegnerSichtUndKampf(std::size_t nummer, bool sieht, float entfernung, int koopZielPlatz) {
    const SpielerZustand& s = z_.spieler;
    const WahrnehmungWerte& wa = werte_->wahrnehmung;
    const SoldatWerte& sw = werte_->soldat;
    SoldatZustand& g = z_.soldaten[nummer];
    SoldatIntern& intern = soldaten_[nummer];
    Figur& f = g.figur;

    intern.sieht = sieht;
    if (intern.sieht) {
        intern.ohneSicht = 0.0f;
        intern.seitDirektSicht = 0.0f;
        intern.letzterSichtOrt = s.ort;
        if (intern.ki == Ki::Kampf) {
            intern.letzterOrt = s.ort;
            intern.entdeckung = 1.0f;
            if (koopZielPlatz >= 0 && entfernung < 8.0f && (s.gesundheit < 0.7f * s.gesundheitMax || s.amBodenLiegt)) {
                intern.zuletztBedroht[static_cast<std::size_t>(koopZielPlatz)] = 0.0f;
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
            if (intern.entdeckung >= 1.0f) beginneKampf(nummer, true);
        }
    } else {
        intern.ohneSicht += DT;
        intern.seitDirektSicht += DT;
        if (intern.ki != Ki::Kampf) intern.entdeckung = std::max(intern.entdeckung - 0.4f * DT, 0.0f);
    }

    loeseStau(nummer, entfernung);
    intern.kiUhr -= DT;
    if (intern.kiUhr <= 0.0f) denkeGegner(nummer);
    if (intern.ki == Ki::Kampf) {
        gegnerKampf(nummer, entfernung);
    } else {
        f.anschlag = naehere(f.anschlag, 0.0f, 3.0f * DT);
        f.ducken = naehere(f.ducken, 0.0f, 4.0f * DT);
        if (g.typ == GegnerTyp::Sniper) sniperSchautZurStelle(nummer);
    }
    return sieht;
}

void Spiel::bewegeGegner() {
    const SpielerZustand& s = z_.spieler;
    const WahrnehmungWerte& wa = werte_->wahrnehmung;
    raeumeGegnerAuf();
    hoereGeraeusche();
    gegnerGranatUhr_ += DT;

    // Lampe des Spielers: blendet Gegner im Lichtkegel auf kurze Entfernung (bei EMP aus).
    const bool lampeAn = waffe_.lampe && !s.tot && s.empRest <= 0.0f;
    const Vec3 blick = blickrichtung(s.gier + s.rueckstossGier, s.neigung + s.rueckstossNeigung);

    bool irgendwerSieht = false;
    const std::size_t anzahl = z_.soldaten.size();
    for (std::size_t i = 0; i < anzahl; ++i) {
        SoldatZustand& g = z_.soldaten[i];
        SoldatIntern& intern = soldaten_[i];
        if (intern.frei) continue;
        g.trefferBlitz = std::max(g.trefferBlitz - DT / 0.12f, 0.0f);
        if (!g.lebt) continue;
        tickeGegnerStatus(i);

        // Brandmunition: Das Ziel brennt nach und verliert weiter Gesundheit.
        if (intern.brandRest > 0.0f) {
            const float schaden = intern.brandSchaden * std::min(DT, intern.brandRest);
            intern.brandRest = std::max(intern.brandRest - DT, 0.0f);
            g.brennt = intern.brandRest;
            const QuellenWahl quelle(quelle_, intern.brandQuelle);
            schadeSoldat(i, schaden, static_cast<int>(TeilArt::Brust), g.figur.pos + Vec3{0.0f, 1.2f, 0.0f}, Vec3{},
                         TrefferArt::Brand);
            if (!g.lebt) continue;
        }

        // Lampe
        const bool angeleuchtet = lampeAn && pruefeGegnerLampeVon(auge(), blick, gegnerAuge(i));
        aktualisiereGegnerLampe(i, angeleuchtet);

        // Sehen, Entdecken, Entscheiden und Kämpfen
        float entfernung = 0.0f;
        const bool sieht = gegnerSiehtSpieler(i, &entfernung);
        if (schrittGegnerSichtUndKampf(i, sieht, entfernung, -1)) irgendwerSieht = true;
    }

    // Lange kein Kontakt: Alle erfahren, wo der Spieler ist (niemand versteckt sich ewig).
    ohneKontakt_ = irgendwerSieht || s.tot ? 0.0f : ohneKontakt_ + DT;
    if (ohneKontakt_ > wa.kontaktNach) {
        ohneKontakt_ = 0.0f;
        for (std::size_t i = 0; i < anzahl; ++i) {
            if (!z_.soldaten[i].lebt || soldaten_[i].frei) continue;
            SoldatIntern& intern = soldaten_[i];
            intern.letzterOrt = s.ort;
            if (intern.ki != Ki::Kampf) {
                intern.ki = Ki::Nachsehen;
                intern.nachsehenRest = werte_->verhalten.nachKontaktSuchen;
            }
            laufeZumKontakt(i, s.ort, true);
        }
    }

    // Laufwege: Der Spieler ist ein Hindernis, um das die Gegner herumlaufen.
    nav_.setzeHindernis(s.ort, s.bewegt, !s.tot);
    nav_.schritt(DT);
    if (navVex_.bereit()) {
        navVex_.setzeHindernis(s.ort, s.bewegt, !s.tot);
        navVex_.schritt(DT);
    }
    for (std::size_t i = 0; i < anzahl; ++i) {
        if (z_.soldaten[i].lebt && !soldaten_[i].frei && soldaten_[i].laeufer >= 0) bewegeGegnerFigur(i);
    }
    aktualisiereVexWelt();
}

bool Spiel::sichtbarVomSpieler(Vec3 punkt) const {
    return sichtFrei(auge(), punkt);
}

bool Spiel::gegnerImKampf(int nummer) const {
    if (nummer < 0 || nummer >= static_cast<int>(soldaten_.size())) return false;
    return soldaten_[static_cast<std::size_t>(nummer)].ki == Ki::Kampf;
}

bool Spiel::gegnerInDeckung(int nummer) const {
    if (nummer < 0 || nummer >= static_cast<int>(soldaten_.size())) return false;
    const SoldatIntern& intern = soldaten_[static_cast<std::size_t>(nummer)];
    if (intern.deckung < 0) return false;
    const Vec3 ort = z_.soldaten[static_cast<std::size_t>(nummer)].figur.pos;
    return abstandWaagerecht(ort, deckungen_[static_cast<std::size_t>(intern.deckung)].ort) < 0.8f ||
           abstandWaagerecht(ort, intern.lugOrt) < 0.8f;
}

bool Spiel::gegnerUnterwegs(int nummer) const {
    if (nummer < 0 || nummer >= static_cast<int>(soldaten_.size())) return false;
    const SoldatIntern& intern = soldaten_[static_cast<std::size_t>(nummer)];
    return !intern.frei && intern.laeufer >= 0 && navFuerSoldat(static_cast<std::size_t>(nummer)).unterwegs(intern.laeufer);
}


} // namespace milly
