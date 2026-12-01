// Ausrüstung des Spielers und Dinge in der Welt (M3): Panzerplatten, Messer,
// Handgranaten (Splitter, Blend, Rauch), Granaten des Granatwerfers,
// explodierende Fässer, Beute von Gegnern, weggeschossene Helme, Rauchwolken.
#include "core/game.h"

#include "core/game_helpers.h"

#include <algorithm>
#include <cmath>

namespace milly {

using namespace spielhilfe;

namespace {

Mat4 fassLage(const Fass& fass) {
    return verschiebung(fass.ort + Vec3{0.0f, 0.5f * FASS_HOEHE, 0.0f}) *
           skalierung({2.0f * FASS_RADIUS, FASS_HOEHE, 2.0f * FASS_RADIUS});
}

struct MesserAngriff {
    float dauer = 0.5f;
    float trefferNach = 0.15f;
    float schaden = 150.0f;
    float reichweite = 2.0f;
    float ausfallReichweite = 3.0f;
    float kegelGrad = 55.0f;
    float schildTaumel = 0.65f;
    float sperreNach = 0.08f;
};

MesserAngriff messerAngriff(const MesserWerte& m, std::uint8_t art) {
    if (art == 1 || art == 2) {
        return {std::max(m.schnellDauer, 0.05f), m.schnellTrefferNach, m.schnellSchaden, m.schnellReichweite,
                std::max(m.schnellReichweite, 2.3f), 60.0f, 0.65f, 0.02f};
    }
    if (art == 3) {
        return {std::max(m.schwerDauer, 0.05f), m.schwerTrefferNach, m.schwerSchaden, m.schwerReichweite,
                m.schwerReichweite + 0.3f, 50.0f, 1.15f, 0.06f};
    }
    return {std::max(m.dauer, 0.05f), m.trefferNach, m.schaden, m.reichweite, m.ausfallReichweite, 55.0f, 0.65f, 0.08f};
}

} // namespace

void Spiel::setzeRauch(Vec3 ort) {
    Rauchwolke wolke;
    wolke.ort = ort;
    wolke.dauer = werte_->rauch.dauer;
    wolke.radius = werte_->rauch.radius;
    wolke.alter = werte_->rauch.aufbau; // schon voll aufgebaut
    z_.rauch.push_back(wolke);
}

void Spiel::setzeTaktischeGranate(int art) {
    loadout_.taktik = art == GRANATE_STIM ? TaktikArt::Stim
                                          : (art == GRANATE_RAUCH ? TaktikArt::Rauch : TaktikArt::Blend);
    loadout_.rauch = loadout_.taktik == TaktikArt::Rauch;
    z_.spieler.taktischArt = art == GRANATE_STIM ? GRANATE_STIM
                                                 : (art == GRANATE_RAUCH ? GRANATE_RAUCH : GRANATE_BLEND);
}

// ---------------------------------------------------------------------------
// Tasten E (Platte), F (Messer), G und Q (Granaten)
// ---------------------------------------------------------------------------

void Spiel::bedieneAusruestung(const Eingabe& e) {
    SpielerZustand& s = z_.spieler;
    WaffenZustand& wz = z_.waffe;
    s.wurfAnteil = std::max(s.wurfAnteil - DT / 0.35f, 0.0f);
    p_.ausruestungSperre = std::max(p_.ausruestungSperre - DT, 0.0f);
    p_.doppelGUhr = std::max(p_.doppelGUhr - DT, 0.0f);
    const bool frei = !s.tot && !s.amBodenLiegt && !s.ausgeblutet && !s.klettert && s.hebeAufAnteil <= 0.0f;

    // --- Messer (F = Schnellstich; ausgerüstet: LMB = Hieb-Kombo, RMB = schwerer Stich) ---
    const MesserWerte& m = werte_->messer;
    if (p_.messerZeit >= 0.0f) {
        if (s.tot || s.amBodenLiegt || s.ausgeblutet) {
            p_.messerZeit = -1.0f;
            p_.messerZiel = -1;
            p_.messerGetroffen = false;
            s.messerAnteil = 0.0f;
            s.messerStichArt = 0;
            p_.ausfallTempo = {};
        } else {
            const MesserAngriff angriff = messerAngriff(m, s.messerStichArt);
            p_.messerZeit += DT;
            s.messerAnteil = std::clamp(p_.messerZeit / angriff.dauer, 0.0f, 1.0f);
            if (!p_.messerGetroffen && p_.messerZeit >= angriff.trefferNach) {
                p_.messerGetroffen = true;
                p_.ausfallTempo = {};
                stichPruefen();
            }
            if (p_.messerZeit >= angriff.dauer) {
                p_.messerZeit = -1.0f;
                p_.messerZiel = -1;
                s.messerAnteil = 0.0f;
                s.messerStichArt = 0;
                p_.ausfallTempo = {};
                p_.ausruestungSperre = angriff.sperreNach;
            }
        }
    } else {
        // Struktureller Schutz: ohne laufenden Messer-Timer ist der sichtbare Anteil immer exakt 0.
        s.messerAnteil = 0.0f;
        s.messerStichArt = 0;
        if (frei && s.granateInHand == 0 && s.stimAnteil <= 0.0f && !s.moerserZielt) {
            int startArt = -1;
            if (s.messerAusgeruestet && p_.wechselZiel < 0) {
                if ((e.tasten & TASTE_FEUERN) != 0 || neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_MESSER)) {
                    p_.messerWechselHand = !p_.messerWechselHand;
                    startArt = p_.messerWechselHand ? 1 : 2;
                } else if (neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_ZIELEN)) {
                    startArt = 3;
                }
            } else if (!s.messerAusgeruestet && neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_MESSER)) {
                startArt = 0;
            }
            if (startArt >= 0) {
                s.messerStichArt = static_cast<std::uint8_t>(startArt);
                const MesserAngriff angriff = messerAngriff(m, s.messerStichArt);
                s.plattenAnteil = 0.0f;
                wz.laedtNach = false;
                wz.nachladeAnteil = 0.0f;
                p_.messerZeit = 0.0f;
                p_.messerGetroffen = false;
                p_.messerZiel = -1;
                p_.ausfallTempo = {};
                // Ziel suchen: der nächste lebende Gegner vor dem Spieler, in Reichweite des Ausfallschritts.
                const Vec3 vorn{std::sin(s.gier), 0.0f, std::cos(s.gier)};
                float besteEntfernung = angriff.ausfallReichweite + 0.01f;
                for (std::size_t i = 0; i < z_.soldaten.size(); ++i) {
                    const SoldatZustand& g = z_.soldaten[i];
                    if (!g.lebt) continue;
                    const Vec3 d = waagerecht(g.figur.pos - s.ort);
                    const float entfernung = laenge(d);
                    if (entfernung > besteEntfernung || std::fabs(g.figur.pos.y - s.ort.y) > 1.2f) continue;
                    if (entfernung > 0.2f && skalar(d * (1.0f / entfernung), vorn) < std::cos(gradZuBogen(40.0f))) continue;
                    if (!sichtFrei(auge(), g.figur.pos + Vec3{0.0f, 1.2f, 0.0f})) continue;
                    besteEntfernung = entfernung;
                    p_.messerZiel = static_cast<int>(i);
                }
                if (p_.messerZiel >= 0 && besteEntfernung > angriff.reichweite * 0.7f && angriff.trefferNach > 0.0f) {
                    const Vec3 d = waagerecht(z_.soldaten[static_cast<std::size_t>(p_.messerZiel)].figur.pos - s.ort);
                    const float weg = besteEntfernung - angriff.reichweite * 0.6f;
                    p_.ausfallTempo = normiert(d) * std::min(weg / angriff.trefferNach, 14.0f);
                }
                melde(EreignisArt::MesserSchwung, auge());
                ereignisse_.back().wert = startArt;
            }
        }
    }

    // --- Panzerplatte einsetzen (Taste E halten setzt nacheinander weitere ein; geht auch im Sprint) ---
    const PanzerWerte& p = werte_->panzer;
    if (s.plattenAnteil > 0.0f) {
        if (s.tot || s.amBodenLiegt || s.ausgeblutet || s.klettert || p_.messerZeit >= 0.0f) {
            s.plattenAnteil = 0.0f;
        } else {
            s.plattenAnteil += DT / std::max(p.einsetzenDauer * perk_.platteFaktor, 0.05f);
            if (s.plattenAnteil >= 1.0f) {
                const float pzFaktor = z_.wellen.hardcore ? werte_->hardcore.spielerPanzerFaktor : 1.0f;
                s.panzerung = std::min(s.panzerung + p.punkteProPlatte * pzFaktor, s.panzerungMax);
                s.ersatzPlatten = std::max(s.ersatzPlatten - 1, 0);
                s.plattenAnteil = 0.0f;
                melde(EreignisArt::PlatteFertig, s.ort);
            }
        }
    } else if ((e.tasten & TASTE_PLATTE) && !p_.ePlattenSperre && frei && s.ersatzPlatten > 0 &&
               s.panzerung < s.panzerungMax - 0.01f && p_.messerZeit < 0.0f && s.granateInHand == 0) {
        s.plattenAnteil = 1.0e-4f;
        wz.laedtNach = false;
        wz.nachladeAnteil = 0.0f;
        melde(EreignisArt::PlatteStart, s.ort);
    }

    // --- C4-Fernzünder (Taste H / TASTE_C4_ZUENDEN, jederzeit wenn eigenes C4 aktiv ist und keine EMP stört) ---
    if (frei && s.empRest <= 0.0f && s.hatC4Aktiv && p_.messerZeit < 0.0f && s.granateInHand == 0 &&
        s.plattenAnteil <= 0.0f && neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_C4_ZUENDEN)) {
        p_.doppelGUhr = 0.0f;
        p_.ausruestungSperre = 0.25f;
        zuendeAlleC4(aktiverSpieler_);
        return;
    }

    // --- Granaten & tödliche/taktische Ausrüstung -------------------------------
    const HandgranatenWerte& h = werte_->handgranate;
    if (s.granateInHand != 0) {
        s.granateKochen += DT;
        const std::uint32_t taste = s.granateInHand == GRANATE_SPLITTER ? TASTE_GRANATE : TASTE_TAKTISCH;
        if (s.granateKochen >= h.zuender) {
            // Zu lange gehalten: Die Granate geht in der Hand los.
            Granate g;
            g.ort = auge() + Vec3{0.0f, -0.3f, 0.0f};
            g.art = s.granateInHand;
            g.besitzer = static_cast<std::int8_t>(aktiverSpieler_);
            s.granateInHand = 0;
            s.granateKochen = 0.0f;
            zuendeGranate(g);
        } else if (!(e.tasten & taste) || s.tot) {
            if (!s.tot) werfeGranate(s.granateInHand, s.granateKochen);
            s.granateInHand = 0;
            s.granateKochen = 0.0f;
        }
    } else if (frei && p_.messerZeit < 0.0f && s.plattenAnteil <= 0.0f && s.stimAnteil <= 0.0f) {
        int art = 0;
        const ToedlichArt toedlich =
            static_cast<ToedlichArt>(std::clamp(static_cast<int>(s.toedlichArt), 0, TOEDLICH_ANZAHL - 1));
        if (neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_GRANATE)) {
            if (toedlich == ToedlichArt::Splitter) {
                if (s.splitterGranaten > 0) {
                    art = GRANATE_SPLITTER;
                    --s.splitterGranaten;
                }
            } else if (toedlich == ToedlichArt::Molotov) {
                if (s.splitterGranaten > 0) {
                    --s.splitterGranaten;
                    wz.laedtNach = false;
                    wz.nachladeAnteil = 0.0f;
                    werfeGranate(GRANATE_MOLOTOV, 0.0f);
                }
            } else if (toedlich == ToedlichArt::C4) {
                if (s.empRest <= 0.0f && s.hatC4Aktiv && (s.splitterGranaten <= 0 || p_.doppelGUhr > 0.0f)) {
                    p_.doppelGUhr = 0.0f;
                    p_.ausruestungSperre = 0.25f;
                    zuendeAlleC4(aktiverSpieler_);
                } else if (s.splitterGranaten > 0) {
                    --s.splitterGranaten;
                    p_.doppelGUhr = 0.35f;
                    wz.laedtNach = false;
                    wz.nachladeAnteil = 0.0f;
                    werfeGranate(GRANATE_C4, 0.0f);
                } else if (s.empRest <= 0.0f && s.hatC4Aktiv) {
                    p_.doppelGUhr = 0.0f;
                    zuendeAlleC4(aktiverSpieler_);
                }
            } else if (toedlich == ToedlichArt::Claymore) {
                if (s.splitterGranaten > 0 && s.amBoden) {
                    const Vec3 vorn{std::sin(s.gier), 0.0f, std::cos(s.gier)};
                    const Vec3 start = s.ort + Vec3{0.0f, 0.75f, 0.0f};
                    const StrahlTreffer wand = physik_.strahl(start, vorn, 1.15f);
                    const float abstand = wand.getroffen ? std::max(wand.entfernung - 0.30f, 0.30f) : 1.00f;
                    Vec3 ziel = s.ort + vorn * abstand;
                    const StrahlTreffer boden = physik_.strahl(ziel + Vec3{0.0f, 0.9f, 0.0f}, {0.0f, -1.0f, 0.0f}, 3.0f);
                    if (boden.getroffen) ziel.y = boden.ort.y;

                    // Begrenzung auf maxAktiv Claymores pro Spieler (älteste entfernen).
                    const int maxAktiv = std::max(werte_->claymore.maxAktiv, 1);
                    int eigene = 0;
                    int aeltesteIdx = -1;
                    for (std::size_t idx = 0; idx < z_.weltObjekte.size(); ++idx) {
                        if (z_.weltObjekte[idx].art == WeltObjektArt::Claymore &&
                            static_cast<int>(z_.weltObjekte[idx].besitzer) == aktiverSpieler_) {
                            if (aeltesteIdx < 0) aeltesteIdx = static_cast<int>(idx);
                            ++eigene;
                        }
                    }
                    if (eigene >= maxAktiv && aeltesteIdx >= 0) {
                        z_.weltObjekte.erase(z_.weltObjekte.begin() + aeltesteIdx);
                    }
                    if (z_.weltObjekte.size() >= 16) {
                        auto it = std::find_if(z_.weltObjekte.begin(), z_.weltObjekte.end(),
                                               [](const WeltObjekt& o) { return o.art != WeltObjektArt::NachschubKiste; });
                        if (it != z_.weltObjekte.end()) z_.weltObjekte.erase(it);
                        else z_.weltObjekte.erase(z_.weltObjekte.begin());
                    }

                    WeltObjekt cm;
                    cm.art = WeltObjektArt::Claymore;
                    cm.besitzer = static_cast<std::int8_t>(aktiverSpieler_);
                    cm.ort = ziel;
                    cm.gier = s.gier;
                    cm.alter = 0.0f;
                    cm.dauer = 120.0f;
                    cm.ladungen = 1;
                    cm.armRest = werte_->claymore.armZeit;
                    cm.ausloeseRest = -1.0f;
                    z_.weltObjekte.push_back(cm);

                    --s.splitterGranaten;
                    s.wurfAnteil = 0.8f;
                    p_.ausruestungSperre = 0.30f;
                    wz.laedtNach = false;
                    wz.nachladeAnteil = 0.0f;
                    melde(EreignisArt::ClaymorePlatz, cm.ort);
                }
            }
        } else if (s.taktischArt != GRANATE_STIM && neuGedrueckt(e.tasten, p_.tastenVorher, TASTE_TAKTISCH) &&
                   s.taktischeGranaten > 0) {
            art = s.taktischArt;
            --s.taktischeGranaten;
        }
        if (art != 0) {
            s.granateInHand = art;
            s.granateKochen = 0.0f;
            wz.laedtNach = false;
            wz.nachladeAnteil = 0.0f;
            melde(EreignisArt::GranateStift, auge());
        }
    }
}

void Spiel::werfeGranate(int art, float gekocht) {
    const SpielerZustand& s = z_.spieler;
    const HandgranatenWerte& h = werte_->handgranate;
    const float neigung = std::clamp(s.neigung + s.rueckstossNeigung + gradZuBogen(h.wurfAnheben), -1.4f, 1.4f);
    const Vec3 richtung = blickrichtung(s.gier + s.rueckstossGier, neigung);
    const Vec3 rechts{-std::cos(s.gier), 0.0f, std::sin(s.gier)};
    Granate g;
    g.ort = auge() + richtung * 0.3f + rechts * 0.15f;
    // Liegt direkt vor dem Gesicht eine Wand, startet die Granate vor der Wand.
    const StrahlTreffer wand = physik_.strahl(auge(), normiert(g.ort - auge()), laenge(g.ort - auge()) + 0.1f);
    if (wand.getroffen) g.ort = auge();
    const float wurfTempo = art == GRANATE_C4 ? werte_->c4.wurfTempo : h.wurfTempo;
    g.tempo = richtung * wurfTempo + waagerecht(s.bewegt);
    g.art = art;
    g.zuender = (art == GRANATE_MOLOTOV || art == GRANATE_C4) ? 0.0f : std::max(h.zuender - gekocht, 0.05f);
    g.besitzer = static_cast<std::int8_t>(aktiverSpieler_);
    z_.granaten.push_back(g);
    z_.spieler.wurfAnteil = 1.0f;
    p_.ausruestungSperre = 0.35f;
    melde(EreignisArt::GranateWurf, auge());
}

// Granaten bewegen: Die Granate des Granatwerfers explodiert beim ersten
// Aufprall. Handgranaten prallen ab, rollen aus und gehen nach dem Zünder los.
void Spiel::bewegeGranaten() {
    const GranatwerferWerte& gw = werte_->granatwerfer;
    const HandgranatenWerte& h = werte_->handgranate;
    for (std::size_t i = 0; i < z_.granaten.size();) {
        Granate& g = z_.granaten[i];
        g.alter += DT;
        bool los = false;
        bool entferntOhneZuendung = false;

        // RPG-7 feuert in game.cpp mit bolzenWirkung == Rakete -> sofort als GRANATE_RAKETE übernehmen.
        if (g.art == GRANATE_BOLZEN && static_cast<ProjektilWirkung>(g.bolzenWirkung) == ProjektilWirkung::Rakete) {
            g.art = GRANATE_RAKETE;
            melde(EreignisArt::RaketeAbschuss, g.ort);
        }

        if (g.art == GRANATE_RAKETE) {
            bewegeRakete(g, los);
        } else if (g.art == GRANATE_MOLOTOV) {
            bewegeMolotov(g, h, los);
        } else if (g.art == GRANATE_C4) {
            bewegeC4(g, h, entferntOhneZuendung);
        } else if (g.art == GRANATE_SHURIKEN) {
            bewegeShuriken(g, entferntOhneZuendung);
        } else if (g.art == GRANATE_BOLZEN) {
            bewegeBolzen(g, los);
        } else if (g.art == GRANATE_WERFER) {
            bewegeWerferGranate(g, gw, los);
        } else {
            bewegeHandgranate(g, h, los);
        }

        if (entferntOhneZuendung) {
            z_.granaten.erase(z_.granaten.begin() + static_cast<std::ptrdiff_t>(i));
        } else if (los) {
            const Granate kopie = g;
            z_.granaten.erase(z_.granaten.begin() + static_cast<std::ptrdiff_t>(i));
            zuendeGranate(kopie);
        } else {
            ++i;
        }
    }
}

// Rakete (RPG): ein Takt Flug; los = Aufprall auf Welt, Spieler, Gegner, Fass oder Sentry.
void Spiel::bewegeRakete(Granate& g, bool& los) {
    const float grav = g.schwerkraft > 0.0f ? g.schwerkraft : werte_->rpg.projektilSchwerkraft;
    g.tempo.y -= grav * DT;
    const Vec3 weg = g.tempo * DT;
    const float strecke = laenge(weg);
    Vec3 ort = g.ort + weg;
    if (strecke > 1.0e-5f) {
        const Vec3 richtung = weg * (1.0f / strecke);
        float naechste = strecke;
        const StrahlTreffer wand = physik_.strahl(g.ort, richtung, strecke);
        if (wand.getroffen) {
            naechste = wand.entfernung;
            los = true;
        }
        if (g.vomGegner || istFriendlyFireAktiv()) {
            auto pruefeSpieler = [&](const SpielerZustand& ps) {
                if (ps.tot || ps.amBodenLiegt || ps.ausgeblutet) return;
                const Vec3 mitte = ps.ort + Vec3{0.0f, 0.9f, 0.0f};
                const float entlang = std::clamp(skalar(mitte - g.ort, richtung), 0.0f, naechste);
                if (laenge(mitte - (g.ort + richtung * entlang)) > 0.6f) return;
                naechste = entlang;
                los = true;
            };
            if (!koopAktiv_) {
                if (g.vomGegner) pruefeSpieler(z_.spieler);
            } else {
                for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
                    if (!g.vomGegner && p == g.besitzer) continue;
                    if (istSpielerZielbar(p)) pruefeSpieler(slots_[static_cast<std::size_t>(p)].spieler);
                }
            }
        }
        for (std::size_t si = 0; si < z_.soldaten.size(); ++si) {
            const SoldatZustand& soldat = z_.soldaten[si];
            if (!soldat.lebt || g.vomGegner) continue;
            const bool istVex = soldat.typ == GegnerTyp::KommandantVex;
            const float vexSkala = istVex ? std::max(1.0f, soldat.figur.fuelle) : 1.0f;
            const Vec3 sMitte = soldat.figur.pos + Vec3{0.0f, istVex ? (1.05f * vexSkala) : 0.9f, 0.0f};
            if (laenge(sMitte - g.ort) > strecke + (istVex ? (2.2f * vexSkala) : 2.0f)) continue;
            for (const FigurTeil& teil : berechnePose(soldat.figur)) {
                if (teil.art == TeilArt::Waffe) continue;
                const float d = strahlTrifftQuader(g.ort, richtung, teil.welt);
                if (d >= 0.0f && d < naechste) {
                    naechste = d;
                    los = true;
                    g.direktTreffer = true;
                }
            }
            if (soldat.typ == GegnerTyp::Schildtraeger) {
                const SchildGeometrie sg = berechneSchild(soldat.figur, soldat.schildOffen);
                const Mat4 teile[5] = {sg.platteUnten, sg.platteOben, sg.platteLinks, sg.platteRechts, sg.fenster};
                for (int sIdx = 0; sIdx < (soldat.schildFenster ? 5 : 4); ++sIdx) {
                    const float d = strahlTrifftQuader(g.ort, richtung, teile[sIdx]);
                    if (d >= 0.0f && d < naechste) {
                        naechste = d;
                        los = true;
                        g.direktTreffer = true;
                    }
                }
            }
            if (istVex) {
                const std::uint8_t maske = vexModulMaskeFuer(si);
                const Mat4 module[4] = {
                    berechneVexRaketenwerfer(soldat.figur).quader,
                    berechneVexEnergieModul(soldat.figur, true).quader,
                    berechneVexEnergieModul(soldat.figur, false).quader,
                    berechneVexPanzerung(soldat.figur).quader,
                };
                for (int m = 0; m < 4; ++m) {
                    if ((maske & static_cast<std::uint8_t>(1u << m)) == 0) continue;
                    const float d = strahlTrifftQuader(g.ort, richtung, module[m]);
                    if (d >= 0.0f && d < naechste) {
                        naechste = d;
                        los = true;
                        g.direktTreffer = true;
                    }
                }
            }
        }
        if (!z_.faesser.empty()) {
            int fass = -1;
            const float d = strahlTrifftFass(g.ort, richtung, strecke, &fass);
            if (fass >= 0 && d < naechste) {
                naechste = d;
                los = true;
            }
        }
        if (!z_.sentries.empty() && !g.vomGegner) {
            int sentry = -1;
            const float d = strahlTrifftSentry(g.ort, richtung, strecke, &sentry);
            if (sentry >= 0 && d < naechste) {
                naechste = d;
                los = true;
            }
        }
        if (los) ort = g.ort + richtung * std::max(naechste - 0.05f, 0.0f);
    }
    g.ort = ort;
    if (g.alter > 10.0f) los = true;
}

// Molotov: ein Takt Flug; los = zerschellt an Welt, Gegner oder Spieler.
void Spiel::bewegeMolotov(Granate& g, const HandgranatenWerte& h, bool& los) {
    // Molotov-Cocktail: zerschellt beim ersten Aufprall auf Welt oder Gegner und erzeugt ein Feuerfeld.
    g.tempo.y -= h.schwerkraft * DT;
    const Vec3 weg = g.tempo * DT;
    const float strecke = laenge(weg);
    Vec3 ort = g.ort + weg;
    if (strecke > 1.0e-5f) {
        const Vec3 richtung = weg * (1.0f / strecke);
        float naechste = strecke;
        const StrahlTreffer wand = physik_.strahl(g.ort, richtung, strecke + 0.06f);
        if (wand.getroffen) {
            naechste = std::max(wand.entfernung - 0.05f, 0.0f);
            los = true;
        }
        for (const SoldatZustand& soldat : z_.soldaten) {
            if (!soldat.lebt || g.vomGegner) continue;
            const bool istVex = soldat.typ == GegnerTyp::KommandantVex;
            if (istVex) {
                const float vexSkala = std::max(1.0f, soldat.figur.fuelle);
                const Vec3 sMitte = soldat.figur.pos + Vec3{0.0f, 1.05f * vexSkala, 0.0f};
                if (laenge(sMitte - g.ort) > strecke + 2.2f * vexSkala) continue;
                const Vec3 dFlach{richtung.x, 0.0f, richtung.z};
                const float d2 = dFlach.x * dFlach.x + dFlach.z * dFlach.z;
                float entlang = 0.0f;
                if (d2 > 1.0e-5f) {
                    entlang = std::clamp(((soldat.figur.pos.x - g.ort.x) * dFlach.x +
                                          (soldat.figur.pos.z - g.ort.z) * dFlach.z) / d2,
                                         0.0f, naechste);
                }
                const Vec3 treffer = g.ort + richtung * entlang;
                const Vec3 achse{soldat.figur.pos.x,
                                 std::clamp(treffer.y, soldat.figur.pos.y + 0.4f,
                                            soldat.figur.pos.y + 2.0f * vexSkala),
                                 soldat.figur.pos.z};
                if (laenge(achse - treffer) < 0.55f * vexSkala) {
                    naechste = entlang;
                    los = true;
                }
                continue;
            }
            const Vec3 mitte = soldat.figur.pos + Vec3{0.0f, 0.9f, 0.0f};
            if (laenge(mitte - g.ort) > strecke + 1.5f) continue;
            const float entlang = std::clamp(skalar(mitte - g.ort, richtung), 0.0f, naechste);
            if (laenge(mitte - (g.ort + richtung * entlang)) < 0.55f) {
                naechste = entlang;
                los = true;
            }
        }
        if (g.vomGegner || istFriendlyFireAktiv()) {
            auto pruefeSpieler = [&](const SpielerZustand& ps) {
                if (ps.tot || ps.amBodenLiegt || ps.ausgeblutet) return;
                const Vec3 mitte = ps.ort + Vec3{0.0f, 0.9f, 0.0f};
                const float entlang = std::clamp(skalar(mitte - g.ort, richtung), 0.0f, naechste);
                if (laenge(mitte - (g.ort + richtung * entlang)) < 0.6f) {
                    naechste = entlang;
                    los = true;
                }
            };
            if (!koopAktiv_) {
                if (g.vomGegner) pruefeSpieler(z_.spieler);
            } else {
                for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
                    if (!g.vomGegner && p == g.besitzer) continue;
                    if (istSpielerZielbar(p)) pruefeSpieler(slots_[static_cast<std::size_t>(p)].spieler);
                }
            }
        }
        if (los) ort = g.ort + richtung * naechste;
    }
    g.ort = ort;
    g.drehung += 8.0f * DT;
    if (g.alter > 8.0f) los = true;
}

// C4: ein Takt Flug; klebt an der ersten Fläche fest (entferntOhneZuendung).
void Spiel::bewegeC4(Granate& g, const HandgranatenWerte& h, bool& entferntOhneZuendung) {
    // C4-Sprengladung: fliegt kurz und klebt an der ersten getroffenen Fläche als WeltObjektArt::C4.
    g.tempo.y -= h.schwerkraft * DT;
    const Vec3 weg = g.tempo * DT;
    const float strecke = laenge(weg);
    if (strecke > 1.0e-5f) {
        const Vec3 richtung = weg * (1.0f / strecke);
        const StrahlTreffer wand = physik_.strahl(g.ort, richtung, strecke + 0.06f);
        if (wand.getroffen) {
            const Vec3 haftOrt = g.ort + richtung * std::max(wand.entfernung - 0.03f, 0.0f);
            const bool anWand = std::fabs(wand.normale.y) < 0.7f;
            const float haftGier = anWand ? std::atan2(wand.normale.x, wand.normale.z)
                                          : std::atan2(g.tempo.x, g.tempo.z);

            const int maxAktiv = std::max(werte_->c4.maxAktiv, 1);
            int eigene = 0;
            int aeltesteIdx = -1;
            for (std::size_t idx = 0; idx < z_.weltObjekte.size(); ++idx) {
                if (z_.weltObjekte[idx].art == WeltObjektArt::C4 && z_.weltObjekte[idx].besitzer == g.besitzer) {
                    if (aeltesteIdx < 0) aeltesteIdx = static_cast<int>(idx);
                    ++eigene;
                }
            }
            if (eigene >= maxAktiv && aeltesteIdx >= 0) {
                z_.weltObjekte.erase(z_.weltObjekte.begin() + aeltesteIdx);
            }
            if (z_.weltObjekte.size() >= 16) {
                auto it = std::find_if(z_.weltObjekte.begin(), z_.weltObjekte.end(),
                                       [](const WeltObjekt& o) { return o.art != WeltObjektArt::NachschubKiste; });
                if (it != z_.weltObjekte.end()) z_.weltObjekte.erase(it);
                else z_.weltObjekte.erase(z_.weltObjekte.begin());
            }

            WeltObjekt c4;
            c4.art = WeltObjektArt::C4;
            c4.besitzer = g.besitzer;
            c4.ort = haftOrt;
            c4.gier = haftGier;
            c4.alter = 0.0f;
            c4.dauer = 180.0f;
            c4.ladungen = anWand ? 1 : 0; // 1 = an senkrechter Wand, 0 = flach auf Boden/Decke
            z_.weltObjekte.push_back(c4);

            if (!koopAktiv_) {
                z_.spieler.hatC4Aktiv = true;
            } else if (g.besitzer >= 0 && g.besitzer < MAX_KOOP_SPIELER &&
                       slots_[static_cast<std::size_t>(g.besitzer)].belegt) {
                slots_[static_cast<std::size_t>(g.besitzer)].spieler.hatC4Aktiv = true;
            }

            melde(EreignisArt::C4Klebt, haftOrt);
            ereignisse_.back().spieler = g.besitzer;
            entferntOhneZuendung = true;
        } else {
            g.ort = g.ort + weg;
            g.drehung += 5.0f * DT;
        }
    }
    if (!entferntOhneZuendung && g.alter > 8.0f) entferntOhneZuendung = true;
}

// Phantom-Shuriken: ein Takt Flug; trifft Spieler oder Wand (entferntOhneZuendung).
void Spiel::bewegeShuriken(Granate& g, bool& entferntOhneZuendung) {
    // Phantom-Shuriken: fliegt schnell mit leichtem Bogen, rotiert schnell und trifft Spieler-Kapsel oder Wand.
    g.tempo.y -= g.schwerkraft * DT;
    g.drehung += 28.0f * DT;
    const Vec3 weg = g.tempo * DT;
    const float strecke = laenge(weg);
    if (strecke > 1.0e-5f) {
        const Vec3 richtung = weg * (1.0f / strecke);
        const StrahlTreffer wand = physik_.strahl(g.ort, richtung, strecke);
        float naechste = wand.getroffen ? wand.entfernung : strecke;
        int trefferSpieler = -1;
        Vec3 trefferOrt = g.ort + richtung * naechste;

        auto pruefeSpielerKapsel = [&](const SpielerZustand& ps, int platz) {
            if (ps.tot || ps.amBodenLiegt || ps.ausgeblutet) return;
            const float y0 = ps.ort.y + 0.20f;
            const float y1 = ps.ort.y + ps.augenhoehe + 0.12f;
            const Vec3 pUnten{ps.ort.x, y0, ps.ort.z};
            const Vec3 pOben{ps.ort.x, y1, ps.ort.z};
            const float xz2 = richtung.x * richtung.x + richtung.z * richtung.z;
            float tKand[5] = {
                0.0f,
                naechste,
                std::clamp(skalar(pUnten - g.ort, richtung), 0.0f, naechste),
                std::clamp(skalar(pOben - g.ort, richtung), 0.0f, naechste),
                0.0f,
            };
            if (xz2 > 1.0e-6f) {
                const float tXz =
                    ((ps.ort.x - g.ort.x) * richtung.x + (ps.ort.z - g.ort.z) * richtung.z) / xz2;
                tKand[4] = std::clamp(tXz, 0.0f, naechste);
            }
            float bestT = naechste + 1.0f;
            for (float tk : tKand) {
                const Vec3 q = g.ort + richtung * tk;
                const float cy = std::clamp(q.y, y0, y1);
                const float d = laenge(q - Vec3{ps.ort.x, cy, ps.ort.z});
                if (d <= 0.40f && tk < bestT) {
                    bestT = tk;
                }
            }
            if (bestT <= naechste) {
                naechste = bestT;
                trefferSpieler = platz;
                trefferOrt = g.ort + richtung * bestT;
            }
        };

        if (!koopAktiv_) {
            pruefeSpielerKapsel(z_.spieler, 0);
        } else {
            for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
                if (istSpielerZielbar(p)) pruefeSpielerKapsel(slots_[static_cast<std::size_t>(p)].spieler, p);
            }
        }

        if (trefferSpieler >= 0) {
            float sf = (z_.wellen.phase == WellenPhase::Kampf && z_.wellen.risikoAktiv == WellenRisiko::OhneRegeneration)
                           ? werte_->wellenRisiko.ohneRegenSchadenFaktor
                           : 1.0f;
            if (z_.wellen.hardcore) sf *= werte_->hardcore.gegnerSchadenFaktor;
            const Vec3 vonOrt = g.ort - richtung * 1.5f;
            if (koopAktiv_) {
                const SpielerKontextWechsel kontext(*this, trefferSpieler);
                schadeSpieler(g.schaden * sf, vonOrt);
            } else {
                schadeSpieler(g.schaden * sf, vonOrt);
            }
            melde(EreignisArt::MesserTreffer, trefferOrt);
            ereignisse_.back().spieler = -1;
            entferntOhneZuendung = true;
        } else if (wand.getroffen) {
            meldeEinschlag(EreignisArt::Einschlag, wand.ort, wand.normale, richtung, 0.55f, 0.0f);
            entferntOhneZuendung = true;
        } else {
            g.ort = g.ort + weg;
        }
    }
    if (!entferntOhneZuendung && g.alter > 3.5f) entferntOhneZuendung = true;
}

// Armbrust-Bolzen: ein Takt Flug/Kleben inkl. Trefferwirkung; los = Bolzen zündet.
void Spiel::bewegeBolzen(Granate& g, bool& los) {
    // Taktische Armbrust: schneller, flacher Bolzen. Trifft direkt (mit Trefferzonen),
    // Sprengbolzen kleben kurz bis zum Zünder und explodieren; Blend-/Rauchbolzen lösen beim Aufprall aus.
    const ProjektilWirkung wirkung = static_cast<ProjektilWirkung>(g.bolzenWirkung);
    if (g.liegt) {
        if (g.klebtAnSoldat >= 0 && g.klebtAnSoldat < static_cast<int>(z_.soldaten.size()) &&
            z_.soldaten[static_cast<std::size_t>(g.klebtAnSoldat)].lebt) {
            g.ort = z_.soldaten[static_cast<std::size_t>(g.klebtAnSoldat)].figur.pos + g.klebtVersatz;
        }
        g.zuender -= DT;
        if (g.zuender <= 0.0f || g.alter > 8.0f) los = true;
    } else {
        g.tempo.y -= g.schwerkraft * DT;
        const Vec3 weg = g.tempo * DT;
        const float strecke = laenge(weg);
        Vec3 ort = g.ort + weg;
        bool getroffen = false;
        int besterSoldat = -1, bestesTeil = -1;
        int besterMitspieler = -1, bestesMitspielerTeil = -1;
        int fassGetroffen = -1;
        int sentryGetroffen = -1;
        Vec3 wandNormale{};
        if (strecke > 1.0e-5f) {
            const Vec3 richtung = weg * (1.0f / strecke);
            float naechste = strecke;
            const StrahlTreffer wand = physik_.strahl(g.ort, richtung, strecke);
            if (wand.getroffen) {
                naechste = wand.entfernung;
                wandNormale = wand.normale;
                getroffen = true;
            }
            for (std::size_t si = 0; si < z_.soldaten.size(); ++si) {
                const SoldatZustand& soldat = z_.soldaten[si];
                if (!soldat.lebt || g.vomGegner) continue;
                const bool istVex = soldat.typ == GegnerTyp::KommandantVex;
                const float vexSkala = istVex ? std::max(1.0f, soldat.figur.fuelle) : 1.0f;
                const Vec3 sMitte = soldat.figur.pos + Vec3{0.0f, istVex ? (1.05f * vexSkala) : 0.9f, 0.0f};
                if (laenge(sMitte - g.ort) > strecke + (istVex ? (2.2f * vexSkala) : 2.0f)) continue;
                const FigurPose pose = berechnePose(soldat.figur);
                const bool helmWeg = soldat.typ == GegnerTyp::Juggernaut && !soldat.helm;
                for (int t = 0; t < TEILE_PRO_FIGUR; ++t) {
                    if (pose[static_cast<std::size_t>(t)].art == TeilArt::Waffe) continue;
                    if (helmWeg && pose[static_cast<std::size_t>(t)].art == TeilArt::Helm) continue;
                    const float d = strahlTrifftQuader(g.ort, richtung, pose[static_cast<std::size_t>(t)].welt);
                    if (d >= 0.0f && d < naechste) {
                        naechste = d;
                        getroffen = true;
                        besterSoldat = static_cast<int>(si);
                        bestesTeil = t;
                        fassGetroffen = -1;
                    }
                }
                // Schildträger (Breacher): Stahlplatte + zerstörbares Glas-Sichtfenster fangen Bolzen ab.
                if (soldat.typ == GegnerTyp::Schildtraeger) {
                    const SchildGeometrie sg = berechneSchild(soldat.figur, soldat.schildOffen);
                    const Mat4 platten[4] = {sg.platteUnten, sg.platteOben, sg.platteLinks, sg.platteRechts};
                    for (const Mat4& p : platten) {
                        const float d = strahlTrifftQuader(g.ort, richtung, p);
                        if (d >= 0.0f && d < naechste) {
                            naechste = d;
                            getroffen = true;
                            besterSoldat = static_cast<int>(si);
                            bestesTeil = TEIL_SCHILD_PLATTE;
                            fassGetroffen = -1;
                        }
                    }
                    if (soldat.schildFenster) {
                        const float d = strahlTrifftQuader(g.ort, richtung, sg.fenster);
                        if (d >= 0.0f && d < naechste) {
                            naechste = d;
                            getroffen = true;
                            besterSoldat = static_cast<int>(si);
                            bestesTeil = TEIL_SCHILD_FENSTER;
                            fassGetroffen = -1;
                        }
                    }
                }
                if (soldat.typ == GegnerTyp::Pyromane && soldat.tankIntakt) {
                    const float d = strahlTrifftQuader(g.ort, richtung, berechnePyroTank(soldat.figur).quader);
                    if (d >= 0.0f && d < naechste) {
                        naechste = d;
                        getroffen = true;
                        besterSoldat = static_cast<int>(si);
                        bestesTeil = TEIL_PYRO_TANK;
                        fassGetroffen = -1;
                    }
                }
                if (soldat.typ == GegnerTyp::Techniker && soldat.drohneAktiv) {
                    const float d = strahlTrifftQuader(g.ort, richtung, berechneTechnikerDrohne(soldat.figur).quader);
                    if (d >= 0.0f && d < naechste) {
                        naechste = d;
                        getroffen = true;
                        besterSoldat = static_cast<int>(si);
                        bestesTeil = TEIL_TECHNIKER_DROHNE;
                        fassGetroffen = -1;
                    }
                }
                if (istVex) {
                    const std::uint8_t maske = vexModulMaskeFuer(si);
                    auto pruefeVex = [&](std::uint8_t bit, int teilId, const VexModulGeometrie& geom) {
                        if ((maske & bit) == 0) return;
                        const float d = strahlTrifftQuader(g.ort, richtung, geom.quader);
                        if (d >= 0.0f && d < naechste) {
                            naechste = d;
                            getroffen = true;
                            besterSoldat = static_cast<int>(si);
                            bestesTeil = teilId;
                            fassGetroffen = -1;
                        }
                    };
                    pruefeVex(0x01u, TEIL_VEX_RAKETENWERFER, berechneVexRaketenwerfer(soldat.figur));
                    pruefeVex(0x02u, TEIL_VEX_MODUL_LINKS, berechneVexEnergieModul(soldat.figur, true));
                    pruefeVex(0x04u, TEIL_VEX_MODUL_RECHTS, berechneVexEnergieModul(soldat.figur, false));
                    pruefeVex(0x08u, TEIL_VEX_PANZERUNG, berechneVexPanzerung(soldat.figur));
                }
            }
            if (!z_.faesser.empty()) {
                int fass = -1;
                const float d = strahlTrifftFass(g.ort, richtung, strecke, &fass);
                if (fass >= 0 && d < naechste) {
                    naechste = d;
                    getroffen = true;
                    fassGetroffen = fass;
                    sentryGetroffen = -1;
                    besterSoldat = -1;
                }
            }
            if (!z_.sentries.empty() && !g.vomGegner) {
                int sentry = -1;
                const float d = strahlTrifftSentry(g.ort, richtung, strecke, &sentry);
                if (sentry >= 0 && d < naechste) {
                    naechste = d;
                    getroffen = true;
                    sentryGetroffen = sentry;
                    fassGetroffen = -1;
                    besterSoldat = -1;
                }
            }
            if (!g.vomGegner && istFriendlyFireAktiv()) {
                int ffPlatz = -1, ffTeil = -1;
                const float d = strahlTrifftMitspieler(g.ort, richtung, naechste, g.besitzer, &ffPlatz, &ffTeil);
                if (ffPlatz >= 0 && d >= 0.0f && d < naechste) {
                    naechste = d;
                    getroffen = true;
                    besterMitspieler = ffPlatz;
                    bestesMitspielerTeil = ffTeil;
                    besterSoldat = -1;
                    fassGetroffen = -1;
                    sentryGetroffen = -1;
                }
            }
            if (getroffen) {
                const Vec3 trefferOrt = g.ort + richtung * naechste;
                ort = trefferOrt - richtung * 0.04f;
                {
                    const SpielerKontextWechsel kontext(*this, g.vomGegner ? -1 : g.besitzer);
                    const QuellenWahl quelle(quelle_, {KillQuelle::Waffe, g.waffe});

                if (besterSoldat >= 0) {
                    bolzenTrifftSoldat(g, besterSoldat, bestesTeil, trefferOrt, richtung);
                } else if (besterMitspieler >= 0) {
                    const TeilArt art = static_cast<TeilArt>(bestesMitspielerTeil);
                    const bool kopf = art == TeilArt::Kopf || art == TeilArt::Helm;
                    const bool koerper = art == TeilArt::Brust || art == TeilArt::Huefte;
                    const float zone = kopf ? g.kopfFaktor : (koerper ? g.koerperFaktor : g.gliederFaktor);
                    schadeMitspielerFriendlyFire(besterMitspieler, g.schaden * zone, g.ort, trefferOrt, kopf);
                } else if (sentryGetroffen >= 0) {
                    schadeSentry(static_cast<std::size_t>(sentryGetroffen), g.schaden * g.schadenGepanzertFaktor,
                                 trefferOrt, richtung);
                } else if (fassGetroffen >= 0) {
                    meldeEinschlag(EreignisArt::Einschlag, trefferOrt, {}, richtung, 0.7f, 0.0f);
                    schadeFass(static_cast<std::size_t>(fassGetroffen), g.schaden);
                } else {
                    meldeEinschlag(EreignisArt::Einschlag, trefferOrt, wandNormale, richtung, 0.5f, 0.0f);
                    float ein = 0.0f, aus = 0.0f;
                    const int block = findeBlock(g.ort, richtung, naechste, &ein, &aus);
                    if (block >= 0) {
                        const BlockArt art = karte_.bloecke[static_cast<std::size_t>(block)].art;
                        if (art == BlockArt::Zielscheibe || art == BlockArt::Zielwand) {
                            z_.marken.push_back({trefferOrt, wandNormale});
                            if (z_.marken.size() > MAX_EINSCHUSSMARKEN) z_.marken.erase(z_.marken.begin());
                        }
                    }
                }

                }

                if (wirkung == ProjektilWirkung::Sprengbolzen && g.zuender > 0.0f) {
                    g.liegt = true;
                    g.tempo = {};
                    if (besterSoldat >= 0 && z_.soldaten[static_cast<std::size_t>(besterSoldat)].lebt) {
                        g.klebtAnSoldat = besterSoldat;
                        g.klebtVersatz = ort - z_.soldaten[static_cast<std::size_t>(besterSoldat)].figur.pos;
                    }
                } else {
                    los = true;
                }
            }
        }
        g.ort = ort;
        if (g.alter > 8.0f) los = true;
    }
}

// Armbrust-Bolzen trifft einen Gegner (Schild, Helm, Panzer, Trefferzonen, Brand).
void Spiel::bolzenTrifftSoldat(Granate& g, int besterSoldat, int bestesTeil, Vec3 trefferOrt, Vec3 richtung) {
    g.direktTreffer = true;
    const std::size_t nr = static_cast<std::size_t>(besterSoldat);
    const SoldatZustand& soldat = z_.soldaten[nr];
    ++z_.wellen.treffer;
    if (g.waffe >= 0 && g.waffe < WAFFEN_ZAEHLER) {
        ++z_.anzeige.waffen[static_cast<std::size_t>(g.waffe)].treffer;
    }
    if (!soldat.puppe) {
        z_.anzeige.laengsterTreffer =
            std::max(z_.anzeige.laengsterTreffer, laenge(trefferOrt - auge()));
    }
    if (bestesTeil == TEIL_SCHILD_PLATTE) {
        SoldatIntern& intern = soldaten_[nr];
        intern.alarm = 3.0f;
        z_.soldaten[nr].trefferBlitz = 0.4f;
        z_.anzeige.trefferMarke = 1.0f;
        z_.anzeige.trefferMarkeKopf = false;
        z_.anzeige.trefferMarkeKill = false;
        z_.anzeige.trefferMarkePanzer = true;
        melde(EreignisArt::SchildTreffer, trefferOrt);
        if (karte_.wellen) beginneKampf(nr, false);
        const bool starkAp = g.helmDurchschlag || g.schadenGepanzertFaktor > 1.05f;
        if (starkAp && werte_->schildtraeger.schildApFaktor > 0.0f) {
            const float apSchaden = g.schaden * g.koerperFaktor *
                                    werte_->schildtraeger.schildApFaktor *
                                    g.schadenGepanzertFaktor;
            schadeSoldat(nr, apSchaden, static_cast<int>(TeilArt::Brust), trefferOrt,
                         richtung * (KUGEL_STOSS * 0.45f), TrefferArt::Kugel, true);
        } else {
            zeigeTreffer(nr, static_cast<int>(TeilArt::Brust), trefferOrt,
                         richtung * (KUGEL_STOSS * 0.35f), true, false);
            if (!ereignisse_.empty() && ereignisse_.back().art == EreignisArt::GegnerTreffer) {
                ereignisse_.back().wert |= 16; // geblockt: Metallfunken, kein Schmerzlaut
            }
        }
    } else if (bestesTeil == TEIL_SCHILD_FENSTER) {
        SoldatIntern& intern = soldaten_[nr];
        intern.alarm = 3.0f;
        if (karte_.wellen) beginneKampf(nr, false);
        if (g.helmDurchschlag) {
            intern.fensterRest = 0.0f;
            z_.soldaten[nr].schildFenster = false;
            melde(EreignisArt::SchildFensterTreffer, trefferOrt);
            ereignisse_.back().wert = 1;
            schadeSoldat(nr, g.schaden * g.kopfFaktor * g.schadenUngepanzertFaktor,
                         static_cast<int>(TeilArt::Kopf), trefferOrt, richtung * KUGEL_STOSS,
                         TrefferArt::Kugel, false);
        } else {
            intern.fensterRest -= g.schaden * g.schadenGepanzertFaktor;
            const bool zerbrochen = intern.fensterRest <= 0.0f;
            if (zerbrochen) {
                intern.fensterRest = 0.0f;
                z_.soldaten[nr].schildFenster = false;
            }
            z_.soldaten[nr].trefferBlitz = 1.0f;
            z_.anzeige.trefferMarke = 1.0f;
            z_.anzeige.trefferMarkeKopf = false;
            z_.anzeige.trefferMarkeKill = false;
            z_.anzeige.trefferMarkePanzer = true;
            melde(EreignisArt::SchildFensterTreffer, trefferOrt);
            ereignisse_.back().wert = zerbrochen ? 1 : 0;
            zeigeTreffer(nr, static_cast<int>(TeilArt::Kopf), trefferOrt,
                         richtung * (KUGEL_STOSS * 0.45f), true, true);
            if (!zerbrochen && !ereignisse_.empty() &&
                ereignisse_.back().art == EreignisArt::GegnerTreffer) {
                ereignisse_.back().wert |= 16;
            }
        }
    } else if (bestesTeil == TEIL_PYRO_TANK) {
        treffePyroTank(nr, g.schaden * g.schadenGepanzertFaktor, trefferOrt, richtung);
    } else if (bestesTeil == TEIL_TECHNIKER_DROHNE) {
        treffeTechnikerDrohne(nr, g.schaden * g.schadenGepanzertFaktor, trefferOrt, richtung);
    } else if (bestesTeil >= TEIL_VEX_RAKETENWERFER && bestesTeil <= TEIL_VEX_PANZERUNG) {
        treffeVexModul(nr, bestesTeil, g.schaden * g.schadenGepanzertFaktor, trefferOrt, richtung);
    } else {
        const TeilArt art = static_cast<TeilArt>(bestesTeil);
        const bool kopf = art == TeilArt::Kopf || art == TeilArt::Helm;
        const bool koerper = art == TeilArt::Brust || art == TeilArt::Huefte;
        const float zone = kopf ? g.kopfFaktor : (koerper ? g.koerperFaktor : g.gliederFaktor);
        float schutz = 1.0f;
        bool panzer = false;
        bool helmBlockiert = false;
        if (istSchwerGepanzert(soldat.typ)) {
            const bool jug = soldat.typ == GegnerTyp::Juggernaut;
            const float pFak = jug ? werte_->juggernaut.panzerFaktor : werte_->gepanzerter.panzerFaktor;
            if (kopf && soldat.helm && g.helmDurchschlag) {
                melde(EreignisArt::HelmTreffer, trefferOrt);
                helmFliegtWeg(nr, trefferOrt, richtung);
            } else if (kopf && soldat.helm) {
                SoldatIntern& intern = soldaten_[nr];
                intern.helmRest -= g.schaden * zone * pFak * g.schadenGepanzertFaktor;
                intern.alarm = 3.0f;
                z_.soldaten[nr].trefferBlitz = 1.0f;
                z_.anzeige.trefferMarke = 1.0f;
                z_.anzeige.trefferMarkeKopf = false;
                z_.anzeige.trefferMarkeKill = false;
                z_.anzeige.trefferMarkePanzer = true;
                melde(EreignisArt::HelmTreffer, trefferOrt);
                zeigeTreffer(nr, bestesTeil, trefferOrt, richtung * KUGEL_STOSS, true, true);
                if (karte_.wellen) beginneKampf(nr, false);
                if (intern.helmRest <= 0.0f) helmFliegtWeg(nr, trefferOrt, richtung);
                helmBlockiert = true;
            }
            if (!helmBlockiert) {
                const bool glieder = jug && !kopf && !koerper;
                if (koerper) schutz = pFak * g.schadenGepanzertFaktor;
                else if (glieder) schutz = std::min(werte_->juggernaut.gliederFaktor * g.schadenGepanzertFaktor, 1.0f);
                else schutz = g.schadenUngepanzertFaktor;
                panzer = koerper || glieder;
            }
        } else if (soldat.typ == GegnerTyp::KommandantVex) {
            const KommandantVexWerte& kv = werte_->kommandantVex;
            if (koerper) {
                schutz = kv.panzerFaktor * g.schadenGepanzertFaktor;
                panzer = true;
            } else if (!kopf) {
                schutz = std::min(kv.gliederFaktor * g.schadenGepanzertFaktor, 1.0f);
                panzer = true;
            } else {
                schutz = kv.kopfFaktor * g.schadenUngepanzertFaktor;
            }
        } else {
            const bool gepStelle = soldat.gepanzert && (kopf || koerper);
            if (gepStelle) schutz = werte_->puppe.panzerFaktor;
            schutz *= gepStelle ? g.schadenGepanzertFaktor : g.schadenUngepanzertFaktor;
            panzer = gepStelle;
        }
        if (!helmBlockiert) {
            schadeSoldat(nr, g.schaden * zone * schutz, bestesTeil, trefferOrt, richtung * KUGEL_STOSS,
                         TrefferArt::Kugel, panzer);
            if (g.brandDauer > 0.0f && g.brandSchaden > 0.0f && z_.soldaten[nr].lebt) {
                soldaten_[nr].brandRest = g.brandDauer;
                soldaten_[nr].brandSchaden = g.brandSchaden;
                soldaten_[nr].brandQuelle = quelle_;
                soldaten_[nr].brandSpieler = aktiverSpieler_;
                z_.soldaten[nr].brennt = g.brandDauer;
            }
        }
    }
}

// Granatwerfer-/Grenadier-Granate: ein Takt Flug; los = erster Aufprall.
void Spiel::bewegeWerferGranate(Granate& g, const GranatwerferWerte& gw, bool& los) {
    const float grav = g.schwerkraft > 0.0f ? g.schwerkraft : gw.schwerkraft;
    g.tempo.y -= grav * DT;
    const Vec3 weg = g.tempo * DT;
    const float strecke = laenge(weg);
    Vec3 ort = g.ort + weg;
    if (strecke > 1.0e-5f) {
        const Vec3 richtung = weg * (1.0f / strecke);
        float naechste = strecke;
        const StrahlTreffer wand = physik_.strahl(g.ort, richtung, strecke);
        if (wand.getroffen) {
            naechste = wand.entfernung;
            los = true;
        }
        // Die Granate eines Grenadiers (24.11.2026) fliegt an Gegnern vorbei und geht hoch, wenn sie einen
        // Spieler direkt trifft.
        if (g.vomGegner || istFriendlyFireAktiv()) {
            auto pruefeSpieler = [&](const SpielerZustand& ps) {
                if (ps.tot || ps.amBodenLiegt || ps.ausgeblutet) return;
                const Vec3 mitte = ps.ort + Vec3{0.0f, 0.9f, 0.0f};
                const float entlang = std::clamp(skalar(mitte - g.ort, richtung), 0.0f, naechste);
                if (laenge(mitte - (g.ort + richtung * entlang)) > 0.6f) return;
                naechste = entlang;
                los = true;
            };
            if (!koopAktiv_) {
                if (g.vomGegner) pruefeSpieler(z_.spieler);
            } else {
                for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
                    if (!g.vomGegner && p == g.besitzer) continue;
                    if (istSpielerZielbar(p)) pruefeSpieler(slots_[static_cast<std::size_t>(p)].spieler);
                }
            }
        }
        for (std::size_t si = 0; si < z_.soldaten.size(); ++si) {
            const SoldatZustand& soldat = z_.soldaten[si];
            if (!soldat.lebt || g.vomGegner) continue;
            const bool istVex = soldat.typ == GegnerTyp::KommandantVex;
            const float vexSkala = istVex ? std::max(1.0f, soldat.figur.fuelle) : 1.0f;
            const Vec3 sMitte = soldat.figur.pos + Vec3{0.0f, istVex ? (1.05f * vexSkala) : 0.9f, 0.0f};
            if (laenge(sMitte - g.ort) > strecke + (istVex ? (2.2f * vexSkala) : 2.0f)) continue;
            for (const FigurTeil& teil : berechnePose(soldat.figur)) {
                if (teil.art == TeilArt::Waffe) continue;
                const float d = strahlTrifftQuader(g.ort, richtung, teil.welt);
                if (d >= 0.0f && d < naechste) {
                    naechste = d;
                    los = true;
                    g.direktTreffer = true;
                }
            }
            if (soldat.typ == GegnerTyp::Schildtraeger) {
                const SchildGeometrie sg = berechneSchild(soldat.figur, soldat.schildOffen);
                const Mat4 teile[5] = {sg.platteUnten, sg.platteOben, sg.platteLinks, sg.platteRechts, sg.fenster};
                for (int sIdx = 0; sIdx < (soldat.schildFenster ? 5 : 4); ++sIdx) {
                    const float d = strahlTrifftQuader(g.ort, richtung, teile[sIdx]);
                    if (d >= 0.0f && d < naechste) {
                        naechste = d;
                        los = true;
                        g.direktTreffer = true;
                    }
                }
            }
            if (istVex) {
                const std::uint8_t maske = vexModulMaskeFuer(si);
                const Mat4 module[4] = {
                    berechneVexRaketenwerfer(soldat.figur).quader,
                    berechneVexEnergieModul(soldat.figur, true).quader,
                    berechneVexEnergieModul(soldat.figur, false).quader,
                    berechneVexPanzerung(soldat.figur).quader,
                };
                for (int m = 0; m < 4; ++m) {
                    if ((maske & static_cast<std::uint8_t>(1u << m)) == 0) continue;
                    const float d = strahlTrifftQuader(g.ort, richtung, module[m]);
                    if (d >= 0.0f && d < naechste) {
                        naechste = d;
                        los = true;
                        g.direktTreffer = true;
                    }
                }
            }
        }
        if (!z_.faesser.empty()) {
            int fass = -1;
            const float d = strahlTrifftFass(g.ort, richtung, strecke, &fass);
            if (fass >= 0 && d < naechste) {
                naechste = d;
                los = true;
            }
        }
        if (!z_.sentries.empty() && !g.vomGegner) {
            int sentry = -1;
            const float d = strahlTrifftSentry(g.ort, richtung, strecke, &sentry);
            if (sentry >= 0 && d < naechste) {
                naechste = d;
                los = true;
            }
        }
        if (los) ort = g.ort + richtung * std::max(naechste - 0.05f, 0.0f);
    }
    g.ort = ort;
    if (g.alter > 8.0f) los = true;
}

// Handgranaten (Splitter, Blend, Rauch, EMP ...): Flug, Abprallen, Ausrollen, Zünder.
void Spiel::bewegeHandgranate(Granate& g, const HandgranatenWerte& h, bool& los) {
    // Handgranate: fliegt, prallt ab, rollt aus.
    if (!g.liegt) {
        g.tempo.y -= h.schwerkraft * DT;
        Vec3 weg = g.tempo * DT;
        // Höchstens zwei Aufpraller pro Takt.
        for (int stoss = 0; stoss < 2; ++stoss) {
            const float strecke = laenge(weg);
            if (strecke < 1.0e-5f) break;
            const Vec3 richtung = weg * (1.0f / strecke);
            const StrahlTreffer wand = physik_.strahl(g.ort, richtung, strecke + 0.06f);
            if (!wand.getroffen) {
                g.ort = g.ort + weg;
                break;
            }
            const float bis = std::max(wand.entfernung - 0.06f, 0.0f);
            g.ort = g.ort + richtung * bis;
            const Vec3 n = wand.normale;
            const float senkrecht = skalar(g.tempo, n);
            if (senkrecht < 0.0f) {
                const Vec3 quer = g.tempo - n * senkrecht;
                if (-senkrecht > 2.0f) melde(EreignisArt::GranateAbprall, g.ort, std::min(-senkrecht / 10.0f, 1.0f));
                g.tempo = quer * (1.0f - h.reibung) - n * (senkrecht * h.abprall);
            }
            weg = richtung * (strecke - bis);
            weg = weg - n * skalar(weg, n);
            // Liegt sie fast still auf einer ebenen Fläche, bleibt sie liegen.
            if (n.y > 0.7f && laenge(g.tempo) < 0.8f) {
                g.liegt = true;
                g.tempo = {};
                break;
            }
        }
        g.drehung += laenge(g.tempo) * DT * 4.0f;
    }
    g.zuender -= DT;
    if (g.zuender <= 0.0f || g.alter > 30.0f) los = true;
}

void Spiel::zuendeGranate(const Granate& g) {
    // Koop: Besitzer-Kontext sicher wechseln (und vorher aktiven Spieler vollständig wiederherstellen).
    const SpielerKontextWechsel kontext(*this, g.vomGegner ? -1 : g.besitzer);

    // Wofür zählen Kills dieser Explosion? (M4b)
    SchadenQuelle q{KillQuelle::Granate, -1};
    if (g.art == GRANATE_WERFER || g.art == GRANATE_BOLZEN || g.art == GRANATE_RAKETE) q = {KillQuelle::Waffe, g.waffe};
    if (g.vomGegner) q = {KillQuelle::Sonstiges, -1};
    const QuellenWahl quelle(quelle_, q);
    switch (g.art) {
    case GRANATE_RAKETE: {
        const WaffenWerte& rw = werte_->rpg;
        const float rad = g.radius > 0.0f ? g.radius : rw.explosionsRadius;
        const float sch = g.schaden > 0.0f ? g.schaden : rw.schaden;
        const float eigen = g.schaden > 0.0f ? g.eigenschadenFaktor : rw.eigenschadenFaktor;
        const float gepFaktor = g.schaden > 0.0f ? g.schadenGepanzertFaktor : rw.schadenGepanzertFaktor;
        const float ungepFaktor = g.schaden > 0.0f ? g.schadenUngepanzertFaktor : rw.schadenUngepanzertFaktor;
        const std::size_t evStart = ereignisse_.size();
        explodiere(g.ort, rad, sch, g.vomGegner ? 1.0f : eigen, g.vomGegner, g.brandSchaden, g.brandDauer,
                   gepFaktor, ungepFaktor, g.direktTreffer && !g.vomGegner);
        for (std::size_t k = evStart; k < ereignisse_.size(); ++k) {
            if (ereignisse_[k].art == EreignisArt::Explosion) {
                ereignisse_[k].wert = EXPLOSION_RAKETE;
                break;
            }
        }
        break;
    }
    case GRANATE_MOLOTOV: {
        const MolotovWerte& mw = werte_->molotov;
        // Direkt-Aufprallschaden im engen Zerschell-Umkreis (bei Spieler-Molotov auf Gegner).
        if (!g.vomGegner && mw.aufprallSchaden > 0.0f) {
            for (std::size_t si = 0; si < z_.soldaten.size(); ++si) {
                if (!z_.soldaten[si].lebt) continue;
                const bool istVex = z_.soldaten[si].typ == GegnerTyp::KommandantVex;
                const float vexSkala = istVex ? std::max(1.0f, z_.soldaten[si].figur.fuelle) : 1.0f;
                const Vec3 mitte = istVex
                                       ? Vec3{z_.soldaten[si].figur.pos.x,
                                              std::clamp(g.ort.y, z_.soldaten[si].figur.pos.y + 0.4f,
                                                         z_.soldaten[si].figur.pos.y + 2.0f * vexSkala),
                                              z_.soldaten[si].figur.pos.z}
                                       : (z_.soldaten[si].figur.pos + Vec3{0.0f, 0.9f, 0.0f});
                const float maxD = istVex ? (1.4f * vexSkala) : 2.0f;
                const float d = laenge(mitte - g.ort);
                if (d > maxD) continue;
                const float anteil = 1.0f - d / maxD;
                z_.soldaten[si].brennt = std::max(z_.soldaten[si].brennt, 0.8f);
                schadeSoldat(si, mw.aufprallSchaden * anteil, static_cast<int>(TeilArt::Brust), mitte, {},
                             TrefferArt::Brand, false);
            }
            if (istFriendlyFireAktiv()) {
                for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
                    if (p == aktiverSpieler_ || !istSpielerZielbar(p)) continue;
                    const Vec3 mitte = slots_[static_cast<std::size_t>(p)].spieler.ort + Vec3{0.0f, 0.9f, 0.0f};
                    const float d = laenge(mitte - g.ort);
                    if (d > 2.0f) continue;
                    const float anteil = 1.0f - d / 2.0f;
                    schadeMitspielerFriendlyFire(p, mw.aufprallSchaden * anteil, g.ort, mitte, false);
                }
            }
        }
        Vec3 bodenOrt = g.ort;
        const StrahlTreffer boden = physik_.strahl(g.ort + Vec3{0.0f, 0.45f, 0.0f}, {0.0f, -1.0f, 0.0f}, 4.5f);
        if (boden.getroffen) bodenOrt = boden.ort;
        if (g.vomGegner) {
            erzeugeFeuerfeldMitWerten(bodenOrt, -1, g.radius > 0.0f ? g.radius : mw.radius,
                                      g.brandDauer > 0.0f ? g.brandDauer : mw.dauer,
                                      g.brandSchaden > 0.0f ? g.brandSchaden : mw.schadenProSek);
        } else {
            erzeugeFeuerfeld(bodenOrt, g.besitzer);
        }
        melde(EreignisArt::MolotovBruch, g.ort);
        geraeusch(g.ort, werte_->wahrnehmung.hoerweiteExplosion * 0.45f, false);
        break;
    }
    case GRANATE_EMP:
        zuendeEmpGranate(g.ort + Vec3{0.0f, 0.15f, 0.0f});
        break;
    case GRANATE_SHURIKEN:
        break;
    case GRANATE_BOLZEN: {
        const ProjektilWirkung wirkung = static_cast<ProjektilWirkung>(g.bolzenWirkung);
        if (wirkung == ProjektilWirkung::Sprengbolzen && g.radius > 0.0f) {
            explodiere(g.ort, g.radius, g.schaden, g.eigenschadenFaktor, false, g.brandSchaden, g.brandDauer,
                       g.schadenGepanzertFaktor, g.schadenUngepanzertFaktor, g.direktTreffer);
        } else if (wirkung == ProjektilWirkung::Blendbolzen) {
            blende(g.ort + Vec3{0.0f, 0.15f, 0.0f});
        } else if (wirkung == ProjektilWirkung::Rauchbolzen) {
            Rauchwolke wolke;
            wolke.ort = g.ort;
            wolke.dauer = werte_->rauch.dauer;
            wolke.radius = werte_->rauch.radius;
            z_.rauch.push_back(wolke);
            melde(EreignisArt::RauchStart, g.ort);
        }
        break;
    }
    case GRANATE_WERFER: {
        const GranatwerferWerte& gw = werte_->granatwerfer;
        const float rad = g.radius > 0.0f ? g.radius : gw.radius;
        const float sch = g.schaden > 0.0f ? g.schaden : gw.schaden;
        const float eigen = g.schaden > 0.0f ? g.eigenschadenFaktor : gw.eigenschadenFaktor;
        // Die Granate eines Grenadiers verletzt keine Gegner (wie Gegner-Handgranaten; Ammar, 24.11.2026)
        // und trifft Spieler mit vollem Schaden.
        schussUnterlauf_ = g.unterlauf;
        explodiere(g.ort, rad, sch, g.vomGegner ? 1.0f : eigen, g.vomGegner, g.brandSchaden, g.brandDauer,
                   g.schadenGepanzertFaktor, g.schadenUngepanzertFaktor, g.direktTreffer && !g.vomGegner);
        schussUnterlauf_ = false;
        break;
    }
    case GRANATE_SPLITTER:
        if (g.vomGegner) {
            const GegnerGranatenWerte& gg = werte_->gegnerGranate;
            // Gegner töten sich mit ihren Granaten nicht gegenseitig (Ammar, 24.11.2026).
            explodiere(g.ort + Vec3{0.0f, 0.15f, 0.0f}, gg.radius, gg.schaden, 1.0f, true);
        } else {
            const SplitterWerte& sp = werte_->splitter;
            explodiere(g.ort + Vec3{0.0f, 0.15f, 0.0f}, sp.radius, sp.schaden, sp.eigenschadenFaktor);
        }
        break;
    case GRANATE_BLEND:
        blende(g.ort + Vec3{0.0f, 0.15f, 0.0f});
        break;
    case GRANATE_RAUCH: {
        Rauchwolke wolke;
        wolke.ort = g.ort;
        wolke.dauer = werte_->rauch.dauer;
        wolke.radius = werte_->rauch.radius;
        z_.rauch.push_back(wolke);
        melde(EreignisArt::RauchStart, g.ort);
        break;
    }
    default:
        break;
    }
}

// Flächenschaden: voll am Einschlag, fällt bis zum Rand des Radius auf 0.
// Wände schützen. Der Spieler bekommt seinen Anteil auch ab.
void Spiel::explodiere(Vec3 ort, float radius, float schaden, float eigenschadenFaktor, bool schontGegner,
                       float brandSchaden, float brandDauer, float schadenGepanzert, float schadenUngepanzert,
                       bool direktTreffer) {
    z_.explosionen.push_back({ort, radius, 0.0f});
    // M5a, Schritt 5: Radius und Quelle für die Darstellung (Feuerball, Stichflamme des Fasses).
    melde(EreignisArt::Explosion, ort, radius);
    ereignisse_.back().wert =
        quelle_.art == KillQuelle::Fass
            ? EXPLOSION_FASS
            : (quelle_.art == KillQuelle::Waffe
                   ? (quelle_.waffe == static_cast<int>(WaffenKlasse::Rpg) ? EXPLOSION_RAKETE : EXPLOSION_GRANATWERFER)
                   : EXPLOSION_GRANATE);
    geraeusch(ort, werte_->wahrnehmung.hoerweiteExplosion, false);

    auto trifft = [&](Vec3 mitte, float* anteil) {
        const float d = laenge(mitte - ort);
        if (d >= radius) return false;
        if (d > 0.3f) {
            const StrahlTreffer sicht = physik_.strahl(ort, normiert(mitte - ort), d);
            if (sicht.getroffen && sicht.entfernung < d - 0.3f) return false;
        }
        *anteil = 1.0f - d / radius;
        return true;
    };

    const int killsVorher = z_.anzeige.kills;
    bool gegnerGetroffen = false;
    explosionDirekt_ = direktTreffer && quelle_.art == KillQuelle::Waffe;
    for (std::size_t i = 0; i < z_.soldaten.size() && !schontGegner; ++i) {
        if (!z_.soldaten[i].lebt) continue;
        const bool istVex = z_.soldaten[i].typ == GegnerTyp::KommandantVex;
        const Vec3 mitte =
            istVex ? Vec3{z_.soldaten[i].figur.pos.x,
                          std::clamp(ort.y, z_.soldaten[i].figur.pos.y + 0.6f,
                                     z_.soldaten[i].figur.pos.y + 1.85f * std::max(1.0f, z_.soldaten[i].figur.fuelle)),
                          z_.soldaten[i].figur.pos.z}
                   : (z_.soldaten[i].figur.pos + Vec3{0.0f, 0.9f, 0.0f});
        float anteil = 0.0f;
        if (!trifft(mitte, &anteil)) continue;
        gegnerGetroffen = true;
        const bool istGepanzert = istSchwerGepanzert(z_.soldaten[i].typ) || istVex || z_.soldaten[i].gepanzert ||
                                  (schadenGepanzert > 1.05f && z_.soldaten[i].typ == GegnerTyp::Schildtraeger);
        // Die Rüstung des Juggernauts schluckt einen Teil jeder Explosion; der Schildträger dämpft Explosionen von vorn,
        // taumelt aber durch die Druckwelle und öffnet kurz seine Deckung.
        float typFaktor = z_.soldaten[i].typ == GegnerTyp::Juggernaut
                              ? werte_->juggernaut.explosionFaktor
                              : (z_.soldaten[i].typ == GegnerTyp::Pyromane
                                     ? werte_->pyromane.explosionFaktor
                                     : (istVex ? werte_->kommandantVex.explosionFaktor : 1.0f));
        if (z_.soldaten[i].typ == GegnerTyp::Schildtraeger) {
            const float winkel = std::fabs(winkelUnterschied(z_.soldaten[i].figur.richtung, gierZu(z_.soldaten[i].figur.pos, ort)));
            if (winkel < gradZuBogen(90.0f) && z_.soldaten[i].schildOffen < 0.5f) {
                typFaktor = werte_->schildtraeger.explosionFaktor;
            }
            if (karte_.wellen) {
                soldaten_[i].taumelUhr = std::max(soldaten_[i].taumelUhr, werte_->schildtraeger.taumelExplosion);
                navFuerSoldat(i).halteAn(soldaten_[i].laeufer);
            }
            z_.soldaten[i].schildOffen = std::max(z_.soldaten[i].schildOffen, 0.85f);
        }
        const float mult = (istGepanzert ? schadenGepanzert : schadenUngepanzert) * typFaktor;
        schadeSoldat(i, schaden * anteil * mult, static_cast<int>(TeilArt::Brust), mitte,
                     normiert(mitte - ort) * (1.5f * KUGEL_STOSS), TrefferArt::Explosion,
                     (istGepanzert && mult > 1.05f) || (z_.soldaten[i].typ == GegnerTyp::Schildtraeger && typFaktor < 0.99f));
        if (brandDauer > 0.0f && brandSchaden > 0.0f && z_.soldaten[i].lebt) {
            soldaten_[i].brandRest = std::max(soldaten_[i].brandRest, brandDauer);
            soldaten_[i].brandSchaden = std::max(soldaten_[i].brandSchaden, brandSchaden);
            soldaten_[i].brandQuelle = quelle_;
            soldaten_[i].brandSpieler = aktiverSpieler_;
            z_.soldaten[i].brennt = soldaten_[i].brandRest;
        }
    }
    if (!schontGegner) {
        for (std::size_t si = 0; si < z_.sentries.size();) {
            const Vec3 mitte = z_.sentries[si].ort + Vec3{0.0f, 0.5f * SENTRY_HOEHE, 0.0f};
            float a = 0.0f;
            if (trifft(mitte, &a)) {
                const std::size_t vorher = z_.sentries.size();
                schadeSentry(si, schaden * a * schadenGepanzert, mitte, normiert(mitte - ort));
                if (z_.sentries.size() < vorher) continue;
            }
            ++si;
        }
    }
    explosionDirekt_ = false;
    if (gegnerGetroffen && quelle_.art == KillQuelle::Waffe && quelle_.waffe >= 0 && quelle_.waffe < WAFFEN_ZAEHLER) {
        ++z_.wellen.treffer;
        ++z_.anzeige.waffen[static_cast<std::size_t>(quelle_.waffe)].treffer;
    }
    // Medaillen (M5a): zwei oder mehr Kills mit einem Fass oder mit einer eigenen Granate.
    if (z_.anzeige.kills - killsVorher >= 2) {
        if (quelle_.art == KillQuelle::Fass) vergibMedaille(Medaille::Feuerwerk);
        else if (quelle_.art == KillQuelle::Granate || quelle_.art == KillQuelle::Waffe) vergibMedaille(Medaille::Volltreffer);
    }
    float anteil = 0.0f;
    if (!koopAktiv_) {
        if (!z_.spieler.tot && trifft(z_.spieler.ort + Vec3{0.0f, 0.9f, 0.0f}, &anteil)) {
            schadeSpieler(schaden * anteil * eigenschadenFaktor, ort);
        }
    } else {
        // Koop: Gegnergranaten und Fässer (quelle_.art == Sonstiges oder Fass) verletzen alle Spieler.
        // Eigene Granaten/C4/RPG/Granatwerfer/Mörser verletzen im normalen Koop nur den Werfer selbst,
        // im Hardcore-Modus (Friendly Fire) zusätzlich auch getroffene Mitspieler.
        const bool trifftAlle = quelle_.art == KillQuelle::Sonstiges || quelle_.art == KillQuelle::Fass;
        if (trifftAlle) {
            const int gemerkt = aktiverSpieler_;
            if (gemerkt >= 0 && gemerkt < MAX_KOOP_SPIELER && slots_[static_cast<std::size_t>(gemerkt)].belegt) {
                speichereSpielerKontext(gemerkt);
            }
            for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
                if (!istSpielerZielbar(p)) continue;
                ladeSpielerKontext(p);
                float a = 0.0f;
                if (trifft(z_.spieler.ort + Vec3{0.0f, 0.9f, 0.0f}, &a)) {
                    schadeSpieler(schaden * a * eigenschadenFaktor, ort);
                }
                speichereSpielerKontext(p);
            }
            if (gemerkt >= 0 && gemerkt < MAX_KOOP_SPIELER && slots_[static_cast<std::size_t>(gemerkt)].belegt) {
                ladeSpielerKontext(gemerkt);
            } else {
                aktiverSpieler_ = gemerkt;
            }
        } else {
            if (istFriendlyFireAktiv()) {
                for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
                    if (p == aktiverSpieler_ || !istSpielerZielbar(p)) continue;
                    const Vec3 mitte = slots_[static_cast<std::size_t>(p)].spieler.ort + Vec3{0.0f, 0.9f, 0.0f};
                    float a = 0.0f;
                    if (trifft(mitte, &a)) {
                        schadeMitspielerFriendlyFire(p, schaden * a, ort, mitte, false);
                    }
                }
            }
            if (aktiverSpieler_ >= 0 && !z_.spieler.tot && !z_.spieler.amBodenLiegt &&
                trifft(z_.spieler.ort + Vec3{0.0f, 0.9f, 0.0f}, &anteil)) {
                schadeSpieler(schaden * anteil * eigenschadenFaktor, ort);
            }
        }
    }
    // Fässer in der Nähe gehen kurz darauf auch hoch (Kettenreaktion).
    for (std::size_t i = 0; i < z_.faesser.size(); ++i) {
        Fass& fass = z_.faesser[i];
        if (!fass.steht || fass.zuendung >= 0.0f) continue;
        float a = 0.0f;
        if (trifft(fass.ort + Vec3{0.0f, 0.5f * FASS_HOEHE, 0.0f}, &a)) {
            fass.zuendung = werte_->fass.kettenVerzoegerung;
            fass.kettenGezuendet = true;
            if (aktiverSpieler_ >= 0 && aktiverSpieler_ < MAX_KOOP_SPIELER) {
                fass.besitzer = static_cast<std::int8_t>(aktiverSpieler_);
            }
        }
    }
}

// Blendgranate: Wer hinsieht, ist ein paar Sekunden blind.
void Spiel::blende(Vec3 ort) {
    const BlendWerte& b = werte_->blend;
    melde(EreignisArt::BlendKnall, ort);
    geraeusch(ort, werte_->wahrnehmung.hoerweiteExplosion * 0.6f, false);
    for (std::size_t i = 0; i < z_.soldaten.size(); ++i) {
        SoldatZustand& g = z_.soldaten[i];
        if (!g.lebt || g.puppe) continue;
        const Vec3 kopf = g.figur.pos + Vec3{0.0f, 1.6f, 0.0f};
        const float d = laenge(kopf - ort);
        if (d > b.radius || !sichtFrei(ort, kopf)) continue;
        // Wer weggeschaut hat, ist weniger lange blind; ganz nah hilft auch das nicht.
        const float winkel = std::fabs(winkelUnterschied(g.figur.richtung, gierZu(g.figur.pos, ort)));
        const float faktor = d < 3.0f ? 1.0f : (winkel < gradZuBogen(100.0f) ? 1.0f : 0.4f);
        g.geblendet = std::max(g.geblendet, b.blindDauer * faktor);
        if (g.typ == GegnerTyp::Schildtraeger) {
            if (karte_.wellen) {
                soldaten_[i].taumelUhr = std::max(soldaten_[i].taumelUhr, werte_->schildtraeger.taumelBlend * faktor);
            }
            g.schildOffen = std::max(g.schildOffen, 0.85f);
        }
        if (karte_.wellen) {
            SoldatIntern& intern = soldaten_[i];
            intern.entdeckung = 0.0f;
            navFuerSoldat(i).halteAn(intern.laeufer);
        }
    }
    // Der Spieler selbst (und im Hardcore-Koop mit Friendly Fire auch Mitspieler): geblendet, wenn sie hinsehen.
    auto blendeAktivenSpieler = [&]() {
        const SpielerZustand& s = z_.spieler;
        if (s.tot || (koopAktiv_ && (aktiverSpieler_ < 0 || s.amBodenLiegt || s.ausgeblutet))) return;
        const float d = laenge(auge() - ort);
        if (d > 1.3f * b.radius || !sichtFrei(ort, auge())) return;
        const Vec3 blick = blickrichtung(s.gier, s.neigung);
        const float hin = d < 0.5f ? 1.0f : skalar(blick, (ort - auge()) * (1.0f / d));
        const float staerke = std::clamp((hin + 0.2f) / 1.2f, 0.0f, 1.0f) * std::clamp(1.3f - d / b.radius, 0.3f, 1.0f);
        z_.anzeige.blendung = std::max(z_.anzeige.blendung, b.spielerDauer * staerke);
        z_.anzeige.pfeifen = std::max(z_.anzeige.pfeifen, b.spielerDauer * std::clamp(1.4f - d / b.radius, 0.2f, 1.0f));
        melde(EreignisArt::SpielerGeblendet, auge(), std::clamp(1.4f - d / b.radius, 0.2f, 1.0f));
    };
    blendeAktivenSpieler();
    if (istFriendlyFireAktiv()) {
        const int werfer = aktiverSpieler_;
        for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
            if (p == werfer || !istSpielerZielbar(p)) continue;
            const SpielerKontextWechsel kontext(*this, p);
            blendeAktivenSpieler();
        }
    }
}

// Der Messerstich trifft (Zeitpunkt treffer_nach). Von hinten tötet er sofort.
void Spiel::stichPruefen() {
    const MesserWerte& m = werte_->messer;
    const SpielerZustand& s = z_.spieler;
    const MesserAngriff angriff = messerAngriff(m, s.messerStichArt);
    const Vec3 vorn{std::sin(s.gier), 0.0f, std::cos(s.gier)};
    int ziel = -1;
    float beste = angriff.reichweite + 0.45f;
    const float cosKegel = std::cos(gradZuBogen(angriff.kegelGrad));
    for (std::size_t i = 0; i < z_.soldaten.size(); ++i) {
        const SoldatZustand& g = z_.soldaten[i];
        if (!g.lebt) continue;
        const Vec3 d = waagerecht(g.figur.pos - s.ort);
        const float entfernung = laenge(d);
        const float vexReichweiteBonus = g.typ == GegnerTyp::KommandantVex ? 1.15f : 0.0f;
        if (entfernung > beste + vexReichweiteBonus || std::fabs(g.figur.pos.y - s.ort.y) > 1.2f) continue;
        if (entfernung > 0.3f && skalar(d * (1.0f / entfernung), vorn) < cosKegel) continue;
        beste = std::min(beste, entfernung);
        ziel = static_cast<int>(i);
    }
    if (ziel < 0) {
        // Falls kein Gegner getroffen: prüfen, ob eine Sentry Gun direkt vor dem Spieler steht.
        int sentryZiel = -1;
        float besteS = angriff.reichweite + 0.45f;
        for (std::size_t si = 0; si < z_.sentries.size(); ++si) {
            const Vec3 d = waagerecht(z_.sentries[si].ort - s.ort);
            const float entf = laenge(d);
            if (entf > besteS || std::fabs(z_.sentries[si].ort.y - s.ort.y) > 1.2f) continue;
            if (entf > 0.3f && skalar(d * (1.0f / entf), vorn) < cosKegel) continue;
            besteS = entf;
            sentryZiel = static_cast<int>(si);
        }
        if (sentryZiel >= 0) {
            const Vec3 sOrt = z_.sentries[static_cast<std::size_t>(sentryZiel)].ort + Vec3{0.0f, 0.6f, 0.0f};
            melde(EreignisArt::MesserTreffer, sOrt);
            schadeSentry(static_cast<std::size_t>(sentryZiel), angriff.schaden, sOrt, vorn);
            return;
        }
        if (istFriendlyFireAktiv()) {
            int ffZiel = -1;
            float besteP = angriff.reichweite + 0.45f;
            for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
                if (p == aktiverSpieler_ || !istSpielerZielbar(p)) continue;
                const Vec3 pOrt = slots_[static_cast<std::size_t>(p)].spieler.ort;
                const Vec3 d = waagerecht(pOrt - s.ort);
                const float entf = laenge(d);
                if (entf > besteP || std::fabs(pOrt.y - s.ort.y) > 1.2f) continue;
                if (entf > 0.3f && skalar(d * (1.0f / entf), vorn) < cosKegel) continue;
                besteP = entf;
                ffZiel = p;
            }
            if (ffZiel >= 0) {
                const Vec3 zOrt = slots_[static_cast<std::size_t>(ffZiel)].spieler.ort + Vec3{0.0f, 1.15f, 0.0f};
                melde(EreignisArt::MesserTreffer, zOrt);
                schadeMitspielerFriendlyFire(ffZiel, angriff.schaden, s.ort, zOrt, false);
            }
        }
        return;
    }
    SoldatZustand& g = z_.soldaten[static_cast<std::size_t>(ziel)];
    // Von hinten: Der Spieler steht hinter dem Gegner (gemessen an seiner Blickrichtung).
    const float winkel = std::fabs(winkelUnterschied(g.figur.richtung, gierZu(g.figur.pos, s.ort)));
    const bool vonHinten = winkel > gradZuBogen(m.rueckseiteWinkel) && !g.puppe;
    float schaden = vonHinten ? g.gesundheit + 1.0f
                              : angriff.schaden * (g.typ == GegnerTyp::Gepanzerter ? werte_->gepanzerter.panzerFaktor : 1.0f);
    // Bosse tötet kein einzelner Stich: Juggernaut gedämpft, Phase-1-Bosse erhalten starken aber nicht sofort tödlichen Stich.
    if (g.typ == GegnerTyp::Juggernaut) schaden = angriff.schaden * (vonHinten ? 1.0f : werte_->juggernaut.panzerFaktor);
    else if (g.typ == GegnerTyp::KommandantVex) schaden = angriff.schaden * (vonHinten ? 1.0f : werte_->kommandantVex.panzerFaktor);
    else if (istBossGegner(g.typ)) schaden = angriff.schaden * (vonHinten ? 1.5f : 1.0f);
    // Schildträger: von hinten/flankiert sofort tödlich; frontal fängt der geschlossene Schild den Stich großteils ab,
    // bringt ihn aber kurz aus dem Gleichgewicht (schwerer Stich öffnet den Schild spürbar länger).
    if (g.typ == GegnerTyp::Schildtraeger && !vonHinten && winkel < gradZuBogen(85.0f) && g.schildOffen < 0.5f) {
        schaden = angriff.schaden * 0.25f;
        soldaten_[static_cast<std::size_t>(ziel)].taumelUhr =
            std::max(soldaten_[static_cast<std::size_t>(ziel)].taumelUhr, angriff.schildTaumel);
        if (s.messerStichArt == 3) {
            g.schildOffen = std::max(g.schildOffen, 0.70f);
        }
        melde(EreignisArt::SchildTreffer, g.figur.pos + Vec3{0.0f, 1.15f, 0.0f});
    }
    const Vec3 ort = g.figur.pos + Vec3{0.0f, 1.2f, 0.0f};
    // Medaille „Lautlos“ (M5a): von hinten, und der Gegner hat den Spieler noch nicht entdeckt.
    const SoldatIntern& intern = soldaten_[static_cast<std::size_t>(ziel)];
    stichLautlos_ = vonHinten && !intern.kampf && intern.ki != Ki::Kampf;
    schadeSoldat(static_cast<std::size_t>(ziel), schaden, static_cast<int>(TeilArt::Brust), ort, vorn * KUGEL_STOSS,
                 TrefferArt::Messer);
    stichLautlos_ = false;
}

// ---------------------------------------------------------------------------
// Fässer
// ---------------------------------------------------------------------------

void Spiel::stelleFaesserAuf() {
    const SpielerZustand& s = z_.spieler;
    z_.faesser.resize(karte_.faesser.size());
    fassKoerper_.resize(karte_.faesser.size(), 0);
    for (std::size_t i = 0; i < karte_.faesser.size(); ++i) {
        Fass& fass = z_.faesser[i];
        if (fass.steht && fassKoerper_[i] != 0) continue;
        // Nicht dort aufstellen, wo gerade ein Spieler steht.
        bool blockiert = false;
        if (!koopAktiv_) {
            blockiert = abstandWaagerecht(karte_.faesser[i], s.ort) < 1.0f && std::fabs(karte_.faesser[i].y - s.ort.y) < 2.0f;
        } else {
            for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
                if (!slots_[static_cast<std::size_t>(p)].belegt) continue;
                const Vec3 pOrt = slots_[static_cast<std::size_t>(p)].spieler.ort;
                if (abstandWaagerecht(karte_.faesser[i], pOrt) < 1.0f && std::fabs(karte_.faesser[i].y - pOrt.y) < 2.0f) {
                    blockiert = true;
                    break;
                }
            }
        }
        if (blockiert) continue;
        fass.ort = karte_.faesser[i];
        fass.gesundheit = werte_->fass.gesundheit;
        fass.steht = true;
        fass.zuendung = -1.0f;
        fass.besitzer = -1;
        Block block;
        block.mitte = fass.ort + Vec3{0.0f, 0.5f * FASS_HOEHE, 0.0f};
        block.groesse = {2.0f * FASS_RADIUS, FASS_HOEHE, 2.0f * FASS_RADIUS};
        fassKoerper_[i] = physik_.neuerQuader(block);
    }
}

void Spiel::schadeFass(std::size_t nummer, float schaden) {
    Fass& fass = z_.faesser[nummer];
    if (!fass.steht) return;
    if (aktiverSpieler_ >= 0 && aktiverSpieler_ < MAX_KOOP_SPIELER) {
        fass.besitzer = static_cast<std::int8_t>(aktiverSpieler_);
    }
    fass.gesundheit -= schaden;
    if (fass.gesundheit <= 0.0f && fass.zuendung < 0.0f) fass.zuendung = 0.0f;
}

void Spiel::bewegeFaesser() {
    const FassWerte& f = werte_->fass;
    const std::size_t fortschrittVorher = fortschritt_.size();
    for (std::size_t i = 0; i < z_.faesser.size(); ++i) {
        Fass& fass = z_.faesser[i];
        if (!fass.steht || fass.zuendung < 0.0f) continue;
        fass.zuendung -= DT;
        if (fass.zuendung > 0.0f) continue;
        const std::int8_t fassBesitzer = fass.besitzer;
        const bool warKette = fass.kettenGezuendet;
        fass.steht = false;
        fass.zuendung = -1.0f;
        fass.besitzer = -1;
        fass.kettenGezuendet = false;
        if (fassKoerper_[i] != 0) physik_.entferneQuader(fassKoerper_[i]);
        fassKoerper_[i] = 0;
        {
            const SpielerKontextWechsel kontext(*this, fassBesitzer);
            const QuellenWahl quelle(quelle_, {KillQuelle::Fass, -1});
            const int killsVorher = z_.anzeige.kills;
            explodiere(fass.ort + Vec3{0.0f, 0.5f * FASS_HOEHE, 0.0f}, f.radius, f.schaden, 1.0f);
            if (warKette && z_.anzeige.kills - killsVorher >= 2) vergibMedaille(Medaille::Kettenreaktion);
        }
    }
    // Auch Fass-Kills verkürzen den Feld-Ausrüstungs-Cooldown.
    for (std::size_t k = fortschrittVorher; k < fortschritt_.size(); ++k) {
        if (fortschritt_[k].art != FortschrittsEreignis::Art::Kill) continue;
        if (!koopAktiv_) {
            ladeFeldUmSekunden(werte_->feld.killBonus);
        } else if (fortschritt_[k].spieler >= 0 && fortschritt_[k].spieler < MAX_KOOP_SPIELER &&
                   slots_[static_cast<std::size_t>(fortschritt_[k].spieler)].belegt) {
            const SpielerKontextWechsel kontext(*this, fortschritt_[k].spieler);
            ladeFeldUmSekunden(werte_->feld.killBonus);
        }
    }
}

float Spiel::strahlTrifftFass(Vec3 start, Vec3 richtung, float maxEntfernung, int* nummer) const {
    float beste = -1.0f;
    *nummer = -1;
    for (std::size_t i = 0; i < z_.faesser.size(); ++i) {
        const Fass& fass = z_.faesser[i];
        if (!fass.steht) continue;
        // Grobe Vorauswahl: Der Strahl muss nah am Fass vorbeiführen.
        const Vec3 mitte = fass.ort + Vec3{0.0f, 0.5f * FASS_HOEHE, 0.0f};
        const float entlang = skalar(mitte - start, richtung);
        if (entlang < -1.0f || entlang > maxEntfernung + 1.0f || laenge(mitte - (start + richtung * entlang)) > 1.0f) continue;
        const float d = strahlTrifftQuader(start, richtung, fassLage(fass));
        if (d >= 0.0f && d <= maxEntfernung && (beste < 0.0f || d < beste)) {
            beste = d;
            *nummer = static_cast<int>(i);
        }
    }
    return beste;
}

// ---------------------------------------------------------------------------
// Beute, Helme, Rauch
// ---------------------------------------------------------------------------

void Spiel::lasseBeuteFallen(std::size_t nummer) {
    const SoldatZustand& g = z_.soldaten[nummer];
    const BeuteWerte& b = werte_->beute;
    const Vec3 ort = g.figur.pos;
    const Vec3 quer{std::cos(g.figur.richtung), 0.0f, -std::sin(g.figur.richtung)};
    // Perk „Plünderer“ (M4b): öfter Beute. Gezogen wird gleich oft wie ohne Perk.
    // Gepanzerter und Juggernaut lassen immer eine Platte fallen; beim Wellenrisiko „Aggressiv“
    // lässt jeder Spezialist garantiert eine Panzerplatte fallen.
    const bool garantiertBeide = soldaten_[nummer].garantierteBeute || g.typ == GegnerTyp::KommandantVex;
    const bool garantiertesRisikoDrop =
        z_.wellen.phase == WellenPhase::Kampf && z_.wellen.risikoAktiv == WellenRisiko::Aggressiv && istSpezialistGegner(g.typ);
    if (garantiertBeide || istSchwerGepanzert(g.typ) || garantiertesRisikoDrop ||
        zufall_.einheit() < b.platteChance * perk_.beuteFaktor) {
        z_.beute.push_back({BEUTE_PLATTE, ort + quer * 0.4f, 0.0f});
    }
    if (garantiertBeide || zufall_.einheit() < b.magazinChance * perk_.beuteFaktor) {
        z_.beute.push_back({BEUTE_MAGAZIN, ort - quer * 0.4f, 0.0f});
    }
}

void Spiel::bewegeBeute() {
    const float liegt = werte_->beute.liegt;
    // Ein Magazin füllt alle ausgerüsteten Waffen (2 oder 3 mit Perk „Waffenmeister“) um ein Magazin auf.
    // Für Spezialwaffen (Granatwerfer) gibt jedes Beute-Magazin 2 Granaten nach, damit sie nicht sofort überlaufen.
    auto brauchtMunition = [](const WaffenZustand& wz) { return wz.reserve >= 0 && wz.reserve < wz.reserveMax; };
    auto fuelleAuf = [this](WaffenZustand& wz) {
        if (wz.reserve < 0) return;
        const int kl = std::clamp(wz.klasse, 0, WAFFEN_ANZAHL - 1);
        const WaffenWerte& gw = werte_->grundwaffe(static_cast<WaffenKlasse>(kl));
        const int menge = gw.projektil
                              ? (gw.projektilWirkung == ProjektilWirkung::Rakete
                                     ? 1
                                     : (gw.projektilWirkung == ProjektilWirkung::Explosion ? 2 : 4))
                              : wz.magazin;
        wz.reserve = std::min(wz.reserve + menge, wz.reserveMax);
    };
    auto versucheAufheben = [&](Beute& b, SpielerZustand& s, WaffenZustand& aktivW,
                                std::array<WaffenZustand, ZUSTAND_WAFFEN_PLAETZE>& plaetze, WaffenZustand& ruhend,
                                int aktivIdx, int waffenAnz, int spielerPlatz) -> bool {
        if (s.tot || s.amBodenLiegt || s.ausgeblutet) return false;
        if (abstandWaagerecht(b.ort, s.ort) >= 1.3f || std::fabs(b.ort.y - s.ort.y) >= 1.5f) return false;
        bool genommen = false;
        const int n = std::clamp(waffenAnz, 2, ZUSTAND_WAFFEN_PLAETZE);
        const int akt = std::clamp(aktivIdx, 0, n - 1);
        plaetze[static_cast<std::size_t>(akt)] = aktivW;
        if (b.art == BEUTE_PLATTE && s.ersatzPlatten < werte_->panzer.ersatzMax) {
            ++s.ersatzPlatten;
            genommen = true;
        } else if (b.art == BEUTE_MAGAZIN) {
            bool braucht = false;
            for (int k = 0; k < n; ++k) braucht = braucht || brauchtMunition(plaetze[static_cast<std::size_t>(k)]);
            if (braucht) {
                for (int k = 0; k < n; ++k) fuelleAuf(plaetze[static_cast<std::size_t>(k)]);
                aktivW = plaetze[static_cast<std::size_t>(akt)];
                ruhend = plaetze[static_cast<std::size_t>((akt + 1) % n)];
                genommen = true;
            }
        }
        if (genommen) {
            const int alt = aktiverSpieler_;
            aktiverSpieler_ = spielerPlatz;
            melde(EreignisArt::Aufheben, b.ort);
            aktiverSpieler_ = alt;
        }
        return genommen;
    };
    for (std::size_t i = 0; i < z_.beute.size();) {
        Beute& b = z_.beute[i];
        b.alter += DT;
        bool weg = b.alter > liegt;
        if (!weg) {
            if (!koopAktiv_) {
                weg = versucheAufheben(b, z_.spieler, z_.waffe, z_.waffenPlaetze, z_.ruhendeWaffe, z_.aktiveWaffe,
                                       z_.waffenAnzahl, aktiverSpieler_);
            } else {
                for (int p = 0; p < MAX_KOOP_SPIELER && !weg; ++p) {
                    SpielerSlot& sl = slots_[static_cast<std::size_t>(p)];
                    if (!sl.belegt) continue;
                    weg = versucheAufheben(b, sl.spieler, sl.waffeZustand, sl.waffenPlaetze, sl.ruhendeWaffe,
                                           sl.aktiveWaffe, sl.waffenAnzahl, p);
                }
            }
        }
        if (weg) z_.beute.erase(z_.beute.begin() + static_cast<std::ptrdiff_t>(i));
        else ++i;
    }
}

void Spiel::bewegeHelme() {
    for (std::size_t i = 0; i < z_.helme.size();) {
        FliegenderHelm& h = z_.helme[i];
        h.alter += DT;
        h.tempo.y -= 15.0f * DT;
        const Vec3 weg = h.tempo * DT;
        const float strecke = laenge(weg);
        if (strecke > 1.0e-5f) {
            const Vec3 richtung = weg * (1.0f / strecke);
            const StrahlTreffer wand = physik_.strahl(h.ort, richtung, strecke + 0.08f);
            if (wand.getroffen) {
                h.ort = h.ort + richtung * std::max(wand.entfernung - 0.08f, 0.0f);
                const float senkrecht = skalar(h.tempo, wand.normale);
                if (senkrecht < -2.0f) melde(EreignisArt::GranateAbprall, h.ort, 0.5f);
                h.tempo = (h.tempo - wand.normale * senkrecht) * 0.6f - wand.normale * (senkrecht * 0.3f);
                h.drehTempo *= 0.6f;
            } else {
                h.ort = h.ort + weg;
            }
        }
        h.drehung += h.drehTempo * DT;
        if (h.alter > 8.0f) z_.helme.erase(z_.helme.begin() + static_cast<std::ptrdiff_t>(i));
        else ++i;
    }
}

void Spiel::bewegeRauch() {
    for (Rauchwolke& r : z_.rauch) r.alter += DT;
    std::erase_if(z_.rauch, [](const Rauchwolke& r) { return r.alter > r.dauer; });
}

// Liegt eine Rauchwolke zwischen zwei Punkten (oder steckt einer darin)?
bool Spiel::rauchDazwischen(Vec3 a, Vec3 b) const {
    const float aufbau = werte_->rauch.aufbau;
    for (const Rauchwolke& r : z_.rauch) {
        const float radius = r.sichtRadius(aufbau);
        if (radius < 0.3f) continue;
        const Vec3 mitte = r.sichtMitte(aufbau);
        const Vec3 ab = b - a;
        const float l2 = skalar(ab, ab);
        const float t = l2 > 1.0e-6f ? std::clamp(skalar(mitte - a, ab) / l2, 0.0f, 1.0f) : 0.0f;
        if (laenge(a + ab * t - mitte) < radius) return true;
    }
    return false;
}

} // namespace milly
