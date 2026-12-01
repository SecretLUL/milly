// Track A (Mega-Update v9): Molotov-Feuerfelder, C4, Claymore, Stim-Spritze,
// Feld-Ausrüstung (Munitionskiste / Plattenkiste) und vereinheitlichte [E]-Interaktion.
#include "core/game.h"

#include "core/game_helpers.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace milly {

using namespace spielhilfe;

namespace {

constexpr std::size_t MAX_FEUERFELDER = 8;
constexpr std::size_t MAX_WELT_OBJEKTE = 24;

std::uint16_t spielerBit(int platz) {
    return static_cast<std::uint16_t>(1u << std::clamp(platz, 0, MAX_KOOP_SPIELER - 1));
}

} // namespace

void Spiel::erzeugeFeuerfeld(Vec3 ort, std::int8_t besitzer) {
    const MolotovWerte& mw = werte_->molotov;
    erzeugeFeuerfeldMitWerten(ort, besitzer, mw.radius, mw.dauer, mw.schadenProSek);
}

void Spiel::erzeugeFeuerfeldMitWerten(Vec3 ort, std::int8_t besitzer, float radius, float dauer, float schadenProSek) {
    if (z_.feuerfelder.size() >= MAX_FEUERFELDER) {
        z_.feuerfelder.erase(z_.feuerfelder.begin());
    }
    Feuerfeld ff;
    ff.ort = ort;
    ff.radius = std::max(radius, 0.5f);
    ff.alter = 0.0f;
    ff.dauer = std::max(dauer, 0.5f);
    ff.schadenProSek = std::max(schadenProSek, 0.0f);
    ff.besitzer = besitzer;
    z_.feuerfelder.push_back(ff);
}

void Spiel::ladeFeldUmSekunden(float sekunden) {
    if (sekunden <= 0.0f || z_.spieler.feldLadung >= 1.0f) return;
    const auto art = static_cast<FeldAusruestungArt>(
        std::clamp(static_cast<int>(z_.spieler.feldArt), 0, FELD_ANZAHL - 1));
    const float cd = feldCooldownSekunden(werte_->feld, art);
    z_.spieler.feldLadung = std::clamp(z_.spieler.feldLadung + sekunden / cd, 0.0f, 1.0f);
}

void Spiel::bedieneFeldAusruestung(const Eingabe& e) {
    SpielerZustand& s = z_.spieler;
    const FeldAusruestungWerte& fw = werte_->feld;

    // Zeit-Cooldown tickt ausschließlich während aktiver Kampfwellen (nicht in Vorbereitung/Pause).
    if (karte_.wellen && z_.wellen.phase == WellenPhase::Kampf && !wellenPausiert_ && !s.tot && !s.ausgeblutet) {
        ladeFeldUmSekunden(DT);
    }

    const bool frei = !s.tot && !s.amBodenLiegt && !s.ausgeblutet && !s.klettert && s.empRest <= 0.0f &&
                      s.hebeAufAnteil <= 0.0f && s.granateInHand == 0 && p_.messerZeit < 0.0f && s.plattenAnteil <= 0.0f &&
                      s.stimAnteil <= 0.0f;
    if (!frei || s.feldLadung < 0.999f) return;
    if (!neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_FELD_AUSRUESTUNG)) return;

    if (s.moerserZielt) {
        s.moerserZielt = false;
        s.moerserZielGueltig = false;
        s.moerserDachBlockiert = false;
    }
    if (s.ksGeschuetz.sentryVorschau) {
        s.ksGeschuetz.sentryVorschau = false;
        s.ksGeschuetz.vorschauFrei = false;
    }

    // Grundgerüst 29.11.2026: Sanitäter-Station, Spezial-Magazin und Notfall-Adrenalin stellen keine Kiste auf;
    // sie gehören der Gruppe „feld“ (core/game_field_new.cpp). Ohne Wirkung bleibt die Ladung voll.
    {
        const auto art = static_cast<FeldAusruestungArt>(std::clamp(static_cast<int>(s.feldArt), 0, FELD_ANZAHL - 1));
        if (!istFeldKiste(art)) {
            (void)feldNeuAktiviere(art);
            return;
        }
    }

    // Platzierungspunkt ca. 1,15 m vor dem Spieler auf dem Boden suchen.
    const Vec3 vorn{std::sin(s.gier), 0.0f, std::cos(s.gier)};
    const Vec3 start = s.ort + Vec3{0.0f, 0.85f, 0.0f};
    const StrahlTreffer wand = physik_.strahl(start, vorn, 1.30f);
    const float abstand = wand.getroffen ? std::max(wand.entfernung - 0.35f, 0.35f) : 1.15f;
    Vec3 ziel = s.ort + vorn * abstand;
    const StrahlTreffer boden = physik_.strahl(ziel + Vec3{0.0f, 1.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, 3.5f);
    if (boden.getroffen) {
        ziel.y = boden.ort.y;
    }

    // Maximal 1 aktives Exemplar pro Spieler: alte eigene Kiste vorher entfernen.
    const std::int8_t besitzerId = static_cast<std::int8_t>(aktiverSpieler_);
    std::erase_if(z_.weltObjekte, [besitzerId](const WeltObjekt& o) {
        return o.besitzer == besitzerId &&
               (o.art == WeltObjektArt::Munitionskiste || o.art == WeltObjektArt::Plattenkiste);
    });

    if (z_.weltObjekte.size() >= MAX_WELT_OBJEKTE) {
        auto it = std::find_if(z_.weltObjekte.begin(), z_.weltObjekte.end(),
                               [](const WeltObjekt& o) { return o.art != WeltObjektArt::NachschubKiste; });
        if (it != z_.weltObjekte.end()) z_.weltObjekte.erase(it);
        else z_.weltObjekte.erase(z_.weltObjekte.begin());
    }

    const FeldAusruestungArt feldArt = static_cast<FeldAusruestungArt>(
        std::clamp(static_cast<int>(s.feldArt), 0, FELD_ANZAHL - 1));
    WeltObjekt obj;
    obj.art = feldArt == FeldAusruestungArt::Plattenkiste ? WeltObjektArt::Plattenkiste : WeltObjektArt::Munitionskiste;
    obj.besitzer = besitzerId;
    obj.ort = ziel;
    obj.gier = s.gier;
    obj.alter = 0.0f;
    obj.dauer = fw.dauer;
    obj.ladungen = std::max(fw.ladungen, koopAktiv_ ? anzahlKoopSpieler() : 1);
    obj.benutztMaske = 0;
    z_.weltObjekte.push_back(obj);

    s.feldLadung = 0.0f;
    s.wurfAnteil = 0.75f;
    p_.ausruestungSperre = 0.25f;
    z_.waffe.laedtNach = false;
    z_.waffe.nachladeAnteil = 0.0f;

    melde(EreignisArt::FeldKistePlatz, obj.ort);
    ereignisse_.back().wert = static_cast<int>(feldArt);
}

void Spiel::bedieneStim(const Eingabe& e) {
    SpielerZustand& s = z_.spieler;
    const StimWerte& sw = werte_->stim;

    // Laufende Stim-Injektionsanimation & Temposchub herunterzählen.
    if (s.stimAnteil > 0.0f) {
        s.stimAnteil = std::max(s.stimAnteil - DT / std::max(sw.anwendungDauer, 0.10f), 0.0f);
    }
    if (s.stimRest > 0.0f) {
        if (s.tot || s.amBodenLiegt || s.ausgeblutet) {
            s.stimRest = 0.0f;
            s.stimAnteil = 0.0f;
        } else {
            // Der Temposchub selbst wirkt als sauberer Multiplikator direkt in bewegeSpieler() (1 Physik-Schritt).
            s.stimRest = std::max(s.stimRest - DT, 0.0f);
        }
    }

    if (s.taktischArt != GRANATE_STIM) return;
    const bool frei = !s.tot && !s.amBodenLiegt && !s.ausgeblutet && !s.klettert &&
                      s.hebeAufAnteil <= 0.0f && s.granateInHand == 0 && p_.messerZeit < 0.0f && s.plattenAnteil <= 0.0f &&
                      s.stimAnteil <= 0.0f;
    if (!frei || s.taktischeGranaten <= 0) return;
    if (!neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_TAKTISCH)) return;

    --s.taktischeGranaten;
    s.gesundheit = std::min(s.gesundheit + sw.heilung, s.gesundheitMax);
    s.stimRest = sw.speedDauer;
    s.stimAnteil = 1.0f;
    p_.ausruestungSperre = std::min(sw.anwendungDauer, 0.45f);
    z_.waffe.laedtNach = false;
    z_.waffe.nachladeAnteil = 0.0f;
    melde(EreignisArt::StimNutzen, auge());
}

void Spiel::aktualisiereInteraktionHinweis() {
    SpielerZustand& s = z_.spieler;
    s.kannInteragieren = false;
    s.interaktionArt = 0;
    if (s.tot || s.amBodenLiegt || s.ausgeblutet || s.kannAufheben || s.hebeAufZiel >= 0) return;

    // Priorität 2 (nach Koop-Aufheben): aktive Nachschub-Kiste sichern ([E] halten).
    if (karte_.wellen && z_.wellen.auftragAktiv && z_.wellen.auftragArt == MiniAuftragArt::Nachschub &&
        abstandWaagerecht(s.ort, z_.wellen.auftragOrt) <= 2.8f &&
        std::fabs(s.ort.y - z_.wellen.auftragOrt.y) <= 2.2f) {
        s.kannInteragieren = true;
        s.interaktionArt = 3;
        return;
    }

    // Priorität 3: Feld-Ausrüstungs-Kisten (Munitionskiste / Plattenkiste).
    const float reichweite = std::max(werte_->feld.reichweite, 0.5f);
    const std::uint16_t bit = spielerBit(aktiverSpieler_);
    float beste = reichweite + 0.001f;
    std::uint8_t besteArt = 0;

    for (const WeltObjekt& obj : z_.weltObjekte) {
        if (obj.art != WeltObjektArt::Munitionskiste && obj.art != WeltObjektArt::Plattenkiste) continue;
        if (obj.ladungen <= 0 || (obj.benutztMaske & bit) != 0) continue;
        if (std::fabs(obj.ort.y - s.ort.y) > 1.8f) continue;
        const float d = abstandWaagerecht(obj.ort, s.ort);
        if (d < beste) {
            beste = d;
            besteArt = obj.art == WeltObjektArt::Munitionskiste ? 1 : 2;
        }
    }
    if (besteArt != 0) {
        s.kannInteragieren = true;
        s.interaktionArt = besteArt;
        return;
    }

    // Priorität 4: Seltene Beute-Drops & legendäre Leih-Waffen.
    if (karte_.wellen && !z_.beute.empty()) {
        for (const Beute& b : z_.beute) {
            if (b.art < BEUTE_BUFF_SCHADEN) continue;
            if (std::fabs(b.ort.y - s.ort.y) > 1.8f) continue;
            if (abstandWaagerecht(b.ort, s.ort) < 2.4f) {
                s.kannInteragieren = true;
                s.interaktionArt = 4;
                return;
            }
        }
    }
}

bool Spiel::versucheInteraktionE(const Eingabe& e) {
    SpielerZustand& s = z_.spieler;
    if (!neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_PLATTE)) return false;
    if (s.tot || s.amBodenLiegt || s.ausgeblutet || s.klettert || s.hebeAufAnteil > 0.0f || s.kannAufheben ||
        s.interaktionArt == 3) {
        return false;
    }

    const float reichweite = std::max(werte_->feld.reichweite, 0.5f);
    const std::uint16_t bit = spielerBit(aktiverSpieler_);
    int besterIdx = -1;
    float beste = reichweite + 0.001f;

    for (std::size_t i = 0; i < z_.weltObjekte.size(); ++i) {
        const WeltObjekt& obj = z_.weltObjekte[i];
        if (obj.art != WeltObjektArt::Munitionskiste && obj.art != WeltObjektArt::Plattenkiste) continue;
        if (obj.ladungen <= 0 || (obj.benutztMaske & bit) != 0) continue;
        if (std::fabs(obj.ort.y - s.ort.y) > 1.8f) continue;
        const float d = abstandWaagerecht(obj.ort, s.ort);
        if (d < beste) {
            beste = d;
            besterIdx = static_cast<int>(i);
        }
    }
    if (besterIdx < 0) return false;

    WeltObjekt& obj = z_.weltObjekte[static_cast<std::size_t>(besterIdx)];
    const WeltObjektArt art = obj.art;
    const Vec3 kistenOrt = obj.ort;
    obj.benutztMaske = static_cast<std::uint16_t>(obj.benutztMaske | bit);
    --obj.ladungen;

    if (art == WeltObjektArt::Munitionskiste) {
        // Munition aller Waffenplätze + Unterlauf + Granaten auffüllen.
        fuelleMunitionUndGranaten();
        melde(EreignisArt::FeldKisteNutzen, kistenOrt);
        ereignisse_.back().wert = static_cast<int>(FeldAusruestungArt::Munitionskiste);
    } else {
        // Plattenkiste: Weste voll + Ersatzplatten-Bonus (vorhandene Titan-Bonusplatten bleiben erhalten).
        s.panzerung = s.panzerungMax;
        const int maxPlatten = std::max(s.ersatzPlatten, werte_->panzer.ersatzMax);
        s.ersatzPlatten = std::min(s.ersatzPlatten + werte_->feld.plattenBonus, maxPlatten);
        s.plattenAnteil = 0.0f;
        melde(EreignisArt::FeldKisteNutzen, kistenOrt);
        ereignisse_.back().wert = static_cast<int>(FeldAusruestungArt::Plattenkiste);
    }

    if (obj.ladungen <= 0) {
        z_.weltObjekte.erase(z_.weltObjekte.begin() + besterIdx);
    }
    s.kannInteragieren = false;
    s.interaktionArt = 0;
    p_.ePlattenSperre = true;
    return true;
}

void Spiel::zuendeAlleC4(int spielerPlatz) {
    std::vector<Vec3> orte;
    for (std::size_t i = 0; i < z_.weltObjekte.size();) {
        const WeltObjekt& obj = z_.weltObjekte[i];
        if (obj.art == WeltObjektArt::C4 && static_cast<int>(obj.besitzer) == spielerPlatz) {
            orte.push_back(obj.ort);
            z_.weltObjekte.erase(z_.weltObjekte.begin() + static_cast<std::ptrdiff_t>(i));
        } else {
            ++i;
        }
    }
    if (orte.empty()) return;

    const SpielerKontextWechsel kontext(*this, spielerPlatz);

    melde(EreignisArt::C4Zuenden, auge());
    const QuellenWahl quelle(quelle_, {KillQuelle::Granate, -1});
    const C4Werte& c4 = werte_->c4;
    const int killsVorher = z_.anzeige.kills;
    for (const Vec3& ort : orte) {
        const std::size_t evStart = ereignisse_.size();
        explodiere(ort + Vec3{0.0f, 0.14f, 0.0f}, c4.radius, c4.schaden, c4.eigenschadenFaktor, false, 0.0f, 0.0f,
                   c4.panzerFaktor, 1.0f, false);
        for (std::size_t k = evStart; k < ereignisse_.size(); ++k) {
            if (ereignisse_[k].art == EreignisArt::Explosion) {
                ereignisse_[k].wert = EXPLOSION_C4;
                break;
            }
        }
    }
    if (z_.anzeige.kills > killsVorher) vergibMedaille(Medaille::Falle);
    z_.spieler.hatC4Aktiv = false;
}

void Spiel::bewegeFeuerfelder() {
    const MolotovWerte& mw = werte_->molotov;
    for (std::size_t i = 0; i < z_.feuerfelder.size();) {
        Feuerfeld& ff = z_.feuerfelder[i];
        ff.alter += DT;
        if (ff.alter > ff.dauer) {
            z_.feuerfelder.erase(z_.feuerfelder.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }

        {
            const float tickSchaden = ff.schadenProSek * DT;
            if (ff.besitzer < 0) {
                // Gegner-Feuerfeld (Pyromane: Flammenwerfer / Brandgranate): verletzt alle stehenden Spieler, schont Gegner.
                float sf = (z_.wellen.phase == WellenPhase::Kampf && z_.wellen.risikoAktiv == WellenRisiko::OhneRegeneration)
                               ? werte_->wellenRisiko.ohneRegenSchadenFaktor
                               : 1.0f;
                if (z_.wellen.hardcore) sf *= werte_->hardcore.gegnerSchadenFaktor;
                if (!koopAktiv_) {
                    if (!z_.spieler.tot && !z_.spieler.amBodenLiegt && !z_.spieler.ausgeblutet &&
                        std::fabs(z_.spieler.ort.y - ff.ort.y) <= 1.6f &&
                        abstandWaagerecht(z_.spieler.ort, ff.ort) <= ff.radius) {
                        schadeSpieler(tickSchaden * sf, ff.ort);
                    }
                } else {
                    for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
                        if (!istSpielerZielbar(p)) continue;
                        const SpielerKontextWechsel kontext(*this, p);
                        if (std::fabs(z_.spieler.ort.y - ff.ort.y) <= 1.6f &&
                            abstandWaagerecht(z_.spieler.ort, ff.ort) <= ff.radius) {
                            schadeSpieler(tickSchaden * sf, ff.ort);
                        }
                    }
                }
            } else {
                const SpielerKontextWechsel kontext(*this, ff.besitzer);

                const QuellenWahl quelle(quelle_, {KillQuelle::Granate, -1});

                // Gegner im Feuerfeld erleiden laufend Brandschaden.
                for (std::size_t si = 0; si < z_.soldaten.size(); ++si) {
                    SoldatZustand& g = z_.soldaten[si];
                    if (!g.lebt) continue;
                    if (std::fabs(g.figur.pos.y - ff.ort.y) > 1.8f) continue;
                    if (abstandWaagerecht(g.figur.pos, ff.ort) > ff.radius) continue;
                    g.brennt = std::max(g.brennt, 0.35f);
                    schadeSoldat(si, tickSchaden, static_cast<int>(TeilArt::Brust), g.figur.pos + Vec3{0.0f, 0.85f, 0.0f}, {},
                                 TrefferArt::Brand, false);
                }

                // Eigenschaden für den Werfer (und im Hardcore-Koop Friendly Fire auf Mitspieler).
                if (!z_.spieler.tot && !z_.spieler.amBodenLiegt && !z_.spieler.ausgeblutet &&
                    std::fabs(z_.spieler.ort.y - ff.ort.y) <= 1.6f && abstandWaagerecht(z_.spieler.ort, ff.ort) <= ff.radius) {
                    schadeSpieler(tickSchaden * mw.eigenschadenFaktor, ff.ort);
                }
                if (istFriendlyFireAktiv()) {
                    for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
                        if (p == aktiverSpieler_ || !istSpielerZielbar(p)) continue;
                        const Vec3 pOrt = slots_[static_cast<std::size_t>(p)].spieler.ort;
                        if (std::fabs(pOrt.y - ff.ort.y) <= 1.6f && abstandWaagerecht(pOrt, ff.ort) <= ff.radius) {
                            schadeMitspielerFriendlyFire(p, tickSchaden * mw.eigenschadenFaktor, ff.ort,
                                                         pOrt + Vec3{0.0f, 0.9f, 0.0f}, false);
                        }
                    }
                }
            }
        }
        ++i;
    }
}

void Spiel::bewegeWeltObjekte() {
    const ClaymoreWerte& cw = werte_->claymore;
    const float cosKegel = std::cos(gradZuBogen(cw.winkelGrad));
    std::array<bool, MAX_KOOP_SPIELER> hatC4{};

    for (std::size_t i = 0; i < z_.weltObjekte.size();) {
        WeltObjekt& obj = z_.weltObjekte[i];
        obj.alter += DT;
        if (obj.art != WeltObjektArt::NachschubKiste && obj.dauer > 0.0f && obj.alter >= obj.dauer) {
            z_.weltObjekte.erase(z_.weltObjekte.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }

        if (obj.art == WeltObjektArt::C4) {
            if (obj.besitzer >= 0 && obj.besitzer < MAX_KOOP_SPIELER) {
                hatC4[static_cast<std::size_t>(obj.besitzer)] = true;
            }
            ++i;
            continue;
        }

        if (obj.art == WeltObjektArt::Munitionskiste || obj.art == WeltObjektArt::Plattenkiste) {
            if (obj.ladungen <= 0) {
                z_.weltObjekte.erase(z_.weltObjekte.begin() + static_cast<std::ptrdiff_t>(i));
                continue;
            }
            ++i;
            continue;
        }

        if (obj.art == WeltObjektArt::Claymore) {
            if (obj.armRest > 0.0f) {
                obj.armRest = std::max(obj.armRest - DT, 0.0f);
                ++i;
                continue;
            }
            if (obj.ausloeseRest >= 0.0f) {
                obj.ausloeseRest -= DT;
                if (obj.ausloeseRest <= 0.0f) {
                    const WeltObjekt kopie = obj;
                    z_.weltObjekte.erase(z_.weltObjekte.begin() + static_cast<std::ptrdiff_t>(i));

                    // Gerichtete Claymore-Explosion im vorderen Kegel.
                    {
                    const SpielerKontextWechsel kontext(*this, kopie.besitzer);

                    const QuellenWahl quelle(quelle_, {KillQuelle::Granate, -1});
                    const Vec3 explOrt = kopie.ort + Vec3{0.0f, 0.25f, 0.0f};
                    const Vec3 vorn{std::sin(kopie.gier), 0.0f, std::cos(kopie.gier)};

                    z_.explosionen.push_back({explOrt, cw.radius, 0.0f});
                    melde(EreignisArt::Explosion, explOrt, cw.radius);
                    ereignisse_.back().wert = EXPLOSION_CLAYMORE;
                    geraeusch(explOrt, werte_->wahrnehmung.hoerweiteExplosion, false);

                    auto imKegel = [&](Vec3 punkt, float* anteil) -> bool {
                        const float d = laenge(punkt - explOrt);
                        if (d >= cw.radius) return false;
                        const Vec3 flach = waagerecht(punkt - kopie.ort);
                        const float df = laenge(flach);
                        if (df > 0.85f && skalar(flach * (1.0f / df), vorn) < cosKegel) return false;
                        if (d > 0.3f) {
                            const StrahlTreffer sicht = physik_.strahl(explOrt, normiert(punkt - explOrt), d);
                            if (sicht.getroffen && sicht.entfernung < d - 0.3f) return false;
                        }
                        *anteil = 1.0f - d / cw.radius;
                        return true;
                    };

                    const int killsVorher = z_.anzeige.kills;
                    for (std::size_t si = 0; si < z_.soldaten.size(); ++si) {
                        if (!z_.soldaten[si].lebt) continue;
                        const Vec3 mitte = z_.soldaten[si].figur.pos + Vec3{0.0f, 0.9f, 0.0f};
                        float anteil = 0.0f;
                        if (!imKegel(mitte, &anteil)) continue;
                        float typFaktor =
                            z_.soldaten[si].typ == GegnerTyp::Juggernaut ? werte_->juggernaut.explosionFaktor : 1.0f;
                        if (z_.soldaten[si].typ == GegnerTyp::Schildtraeger) {
                            const float winkel = std::fabs(
                                winkelUnterschied(z_.soldaten[si].figur.richtung, gierZu(z_.soldaten[si].figur.pos, explOrt)));
                            if (winkel < gradZuBogen(90.0f) && z_.soldaten[si].schildOffen < 0.5f) {
                                typFaktor = werte_->schildtraeger.explosionFaktor;
                            }
                            if (karte_.wellen) {
                                soldaten_[si].taumelUhr =
                                    std::max(soldaten_[si].taumelUhr, werte_->schildtraeger.taumelExplosion);
                                navFuerSoldat(si).halteAn(soldaten_[si].laeufer);
                            }
                            z_.soldaten[si].schildOffen = std::max(z_.soldaten[si].schildOffen, 0.85f);
                        }
                        const bool schildGedaempft = z_.soldaten[si].typ == GegnerTyp::Schildtraeger && typFaktor < 0.99f;
                        schadeSoldat(si, cw.schaden * anteil * typFaktor, static_cast<int>(TeilArt::Brust), mitte,
                                     normiert(mitte - explOrt) * (1.5f * KUGEL_STOSS), TrefferArt::Explosion,
                                     schildGedaempft);
                    }
                    if (z_.anzeige.kills > killsVorher) {
                        vergibMedaille(Medaille::Falle);
                    }
                    if (z_.anzeige.kills - killsVorher >= 2) {
                        vergibMedaille(Medaille::Volltreffer);
                    }
                    // Eigenschaden für Besitzer im vorderen Kegel (und im Hardcore-Koop Friendly Fire auf Mitspieler).
                    if (istFriendlyFireAktiv()) {
                        for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
                            if (p == aktiverSpieler_ || !istSpielerZielbar(p)) continue;
                            const Vec3 mitte = slots_[static_cast<std::size_t>(p)].spieler.ort + Vec3{0.0f, 0.9f, 0.0f};
                            float ffAnteil = 0.0f;
                            if (imKegel(mitte, &ffAnteil)) {
                                schadeMitspielerFriendlyFire(p, cw.schaden * ffAnteil, explOrt, mitte, false);
                            }
                        }
                    }
                    float eigenAnteil = 0.0f;
                    if (!z_.spieler.tot && !z_.spieler.amBodenLiegt &&
                        imKegel(z_.spieler.ort + Vec3{0.0f, 0.9f, 0.0f}, &eigenAnteil)) {
                        schadeSpieler(cw.schaden * eigenAnteil * cw.eigenschadenFaktor, explOrt);
                    }
                    // Fässer im Sprengkegel mitzünden (Besitzer für Koop-Kill-Gutschrift weitergeben).
                    for (Fass& fass : z_.faesser) {
                        if (!fass.steht || fass.zuendung >= 0.0f) continue;
                        float a = 0.0f;
                        if (imKegel(fass.ort + Vec3{0.0f, 0.5f * FASS_HOEHE, 0.0f}, &a)) {
                            fass.zuendung = werte_->fass.kettenVerzoegerung;
                            if (kopie.besitzer >= 0 && kopie.besitzer < MAX_KOOP_SPIELER) {
                                fass.besitzer = kopie.besitzer;
                            }
                        }
                    }

                    }
                    continue;
                }
                ++i;
                continue;
            }

            // Scharf & wartend: prüft, ob ein lebender Gegner die Laser-Stolperdrähte im vorderen Kegel betritt.
            const Vec3 vorn{std::sin(obj.gier), 0.0f, std::cos(obj.gier)};
            const Vec3 sensor = obj.ort + Vec3{0.0f, 0.25f, 0.0f};
            for (const SoldatZustand& g : z_.soldaten) {
                if (!g.lebt) continue;
                if (std::fabs(g.figur.pos.y - obj.ort.y) > 1.6f) continue;
                const Vec3 flach = waagerecht(g.figur.pos - obj.ort);
                const float d = laenge(flach);
                if (d > cw.ausloeseReichweite) continue;
                if (d > 0.25f && skalar(flach * (1.0f / d), vorn) < cosKegel) continue;
                if (!sichtFrei(sensor, g.figur.pos + Vec3{0.0f, 0.9f, 0.0f})) continue;
                obj.ausloeseRest = cw.ausloeseZeit;
                melde(EreignisArt::ClaymoreAusloesen, obj.ort);
                break;
            }
            ++i;
            continue;
        }

        ++i;
    }

    // hatC4Aktiv für Solo / Koop sauber nachführen.
    if (!koopAktiv_) {
        z_.spieler.hatC4Aktiv = hatC4[static_cast<std::size_t>(std::clamp(aktiverSpieler_, 0, MAX_KOOP_SPIELER - 1))];
    } else {
        for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
            if (!slots_[static_cast<std::size_t>(p)].belegt) continue;
            slots_[static_cast<std::size_t>(p)].spieler.hatC4Aktiv = hatC4[static_cast<std::size_t>(p)];
        }
    }

    // Kills aus diesem Takt (Waffen, Granaten, Feuerfelder, Claymores) verkürzen den Feld-Ausrüstungs-Cooldown.
    for (const FortschrittsEreignis& fe : fortschritt_) {
        if (fe.art != FortschrittsEreignis::Art::Kill) continue;
        if (!koopAktiv_) {
            ladeFeldUmSekunden(werte_->feld.killBonus);
        } else if (fe.spieler >= 0 && fe.spieler < MAX_KOOP_SPIELER &&
                   slots_[static_cast<std::size_t>(fe.spieler)].belegt) {
            const SpielerKontextWechsel kontext(*this, fe.spieler);
            ladeFeldUmSekunden(werte_->feld.killBonus);
        }
    }
}

} // namespace milly
