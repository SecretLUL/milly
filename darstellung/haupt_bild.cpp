// Hauptprogramm der Darstellung: das Bild eines Durchlaufs vorbereiten (Refactoring Phase 6d, aus spiele()
// verschoben) – Szene bauen (Spiel, Werkbank, Prüfbank, Menü-Szene), Effekte und Testformen einfügen und
// die Schrift-Anzeige über dem 3D-Bild (Debug-Zeilen, Meldungen, Einblendungen, Notizen).
#include "darstellung/haupt_intern.h"

#include "darstellung/anzeige.h"
#include "darstellung/effekte.h"
#include "darstellung/einstellungen.h"
#include "darstellung/koop_client.h"
#include "darstellung/optionen.h"
#include "darstellung/rohmaus.h"
#include "darstellung/stil.h"
#include "darstellung/szene_extras.h"
#include "darstellung/text.h"
#include "darstellung/zeichner.h"
#include "kern/bau.h"
#include "kern/spiel.h"
#include "kern/takt.h"
#include "kern/werte.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>

namespace milly::haupt_intern {

// Szenenbild dieses Durchlaufs bauen: Waffen-Prüfbank, Waffenform, Werkbank, Menü-Szene oder das Spiel.
void BildSzene::baue() {
    if (werkbankOffen && o.testWaffePruefbank) {
        // Waffen-Prüfbank (Baustein 2): 7 kalibrierte Ansichten mit neutralem Studio-Licht.
        const WaffenPruefMeta m = baueWaffenPruefBild(*werte, werkbankLoadout.bauVon(werkbankWaffe), werkbankWaffe,
                                                      pruefbankSchritt, seitenverhaeltnis, bild, &werkbankLicht);
        hatWerkbankLicht = true;
        if (pruefbankSchritt == 0) pruefbankMetaLinks = m;
    } else if (werkbankOffen && o.testWaffenform != 0) {
        // Vorlage für die Waffen-Symbole: nur die nackte Waffe von der Seite (werkzeuge\symbole_aus_modell.py).
        baueWaffenformBild(*werte, werkbankWaffe, bild, o.testWaffenform == 1);
    } else if (werkbankOffen) {
        // M5d, Schritt 16.3 & Werkbank-Redesign: Bühnen-Modus synchronisieren und Vorschau-Waffe/-Teil live zeigen.
        const bool sofortBuehne = (menueTest && o.testBild != "fahrt") || ablaufTest || o.testWerkbank;
        synchronisiereWerkbankBuehne(werkbankAnsicht, menue.werkbankSeite(), sofortBuehne, uiDt);
        if (menue.werkbankSeite() != werkbankSeiteVorher) {
            werkbankSeiteVorher = menue.werkbankSeite();
            if (!sofortBuehne) werkbankUiAlpha = 0.0f;
        }
        if (sofortBuehne) werkbankUiAlpha = 1.0f;
        else if (werkbankUiAlpha < 1.0f) werkbankUiAlpha = std::min(1.0f, werkbankUiAlpha + uiDt / UI_BLEND_DAUER);
        const WaffenKlasse zeigeKlasse = werkbankVorschauWaffeAktiv ? werkbankVorschauWaffe : werkbankWaffe;
        werkbankRueckWaffe = zeigeKlasse;
        Bau zeigeBau = werkbankLoadout.bauVon(zeigeKlasse);
        if (!werkbankVorschauWaffeAktiv && werkbankVorschauAktiv && werkbankVorschauSlot >= 0 && werkbankVorschauSlot < SLOT_ANZAHL) {
            zeigeBau.in(static_cast<Slot>(werkbankVorschauSlot)) = werkbankVorschauTeil;
            bereinige(zeigeBau, *werte, zeigeKlasse);
        }
        baueWerkbankSzene(*werte, zeigeBau, werkbankAnsicht, bild, zeigeKlasse, werkbankNurBild ? nullptr : &werkbankLoadout);
    } else if (menueSzene) {
        MenueAnsicht ansicht = MenueAnsicht::Tisch;
        if (lobbyPhase) ansicht = MenueAnsicht::Lobby;
        else if (werkbankNachFahrt >= 0) ansicht = MenueAnsicht::Werkbank;
        else if (profilOffen) ansicht = MenueAnsicht::Profil;
        else if (menue.hauptmenueSeite() == 1 || koopOverlay) ansicht = MenueAnsicht::Tor;
        // Taktik-Tisch (Hauptmenü <-> Loadout): knackige ~0,35 s; Direktausstieg aus Umbau/Skins/Wechsler: ~0,42 s.
        const bool werkbankFahrt = (ansicht == MenueAnsicht::Werkbank) ||
                                   (menueKamera.ziel() == MenueAnsicht::Werkbank && ansicht != MenueAnsicht::Werkbank);
        const float fahrtDauer = werkbankFahrt ? (werkbankTischAnteil(werkbankAnsicht) > 0.5f ? 0.35f : 0.42f) : 0.75f;
        menueKamera.fahreZu(ansicht, fahrtDauer);
        // Höchstens 50 ms pro Bild: Nach einem Hänger (oder dem Speichern eines Testbilds) springt die Fahrt nicht.
        menueKamera.schritt(uiDt);
        MenueSzeneDaten md;
        md.welt = welt.get();
        md.zustand = &zustand;
        md.einstellungen = &einstellungen;
        md.werte = werte.get();
        md.loadout = werkbankNachFahrt >= 0 ? &werkbankLoadout : &spielerLoadout;
        md.seitenverhaeltnis = seitenverhaeltnis;
        md.zeit = laufzeit;
        md.werkbankAnsicht = werkbankAnsicht;
        md.werkbankWaffe = werkbankNachFahrt >= 0 ? werkbankWaffe : werkbankRueckWaffe;
        // Spieler-Profil: die eigene Figur vor dem Tor, mit dem gewählten (oder nur angesehenen) Aussehen.
        md.profilFigur = profilOffen;
        md.profilAussehen = menue.profilAnsicht(profilAuswahl);
        md.profilDrehung = profilDrehung;
        md.profilNah = profilOffen && menue.profilReiter() >= 2; // Skin und Accessoires: näher an die Figur
        if (lobbyPhase) {
            for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
                const std::size_t i = static_cast<std::size_t>(p);
                const LobbySpielerInfo& info = koop.lobby().spieler[i];
                md.lobby[i].belegt = info.belegt;
                if (!info.belegt) continue;
                if (lobbyLoadoutText[i] != info.loadoutText || info.loadoutText.empty()) {
                    lobbyLoadoutText[i] = info.loadoutText;
                    lobbyLoadout[i] = loadoutAusText(info.loadoutText);
                    bereinige(lobbyLoadout[i], *werte);
                }
                md.lobby[i].loadout = lobbyLoadout[i];
                md.lobby[i].aussehen = aussehenAusNetz(*werte, info.aussehen); // Spieler-Profil: Skin und Accessoires
            }
        }
        baueMenueBild(md, menueKamera, bild, &menueLicht);
        // Weiches 0,15-s-Ausblenden von Hauptmenü (Hinweg) bzw. Werkbank (Rückweg).
        if (hauptmenueBlendetAus) {
            hauptmenueUiAlpha = std::max(0.0f, hauptmenueUiAlpha - uiDt / UI_BLEND_DAUER);
            if (hauptmenueUiAlpha <= 0.001f) {
                hauptmenueUiAlpha = 0.0f;
                hauptmenueBlendetAus = false;
            }
        }
        if (werkbankBlendetAus) {
            werkbankUiAlpha = std::max(0.0f, werkbankUiAlpha - uiDt / UI_BLEND_DAUER);
            if (werkbankUiAlpha <= 0.001f) {
                werkbankUiAlpha = 0.0f;
                werkbankBlendetAus = false;
            }
        }
        // Die Kamera ist an der Werkbank angekommen: Jetzt öffnet sie (immer auf der Loadout-Startseite).
        if (werkbankNachFahrt >= 0 && menueKamera.angekommen()) {
            werkbankOffen = true;
            menue.oeffneWerkbankFrisch();
            werkbankSeiteVorher = WerkbankSeite::Loadout;
            werkbankNachFahrt = -1;
            hauptmenueBlendetAus = false;
            hauptmenueUiAlpha = 0.0f;
            werkbankBlendetAus = false;
            werkbankUiAlpha = (menueTest && o.testBild != "fahrt") ? 1.0f : 0.0f;
            protokoll.zeile("Werkbank geöffnet (aus dem Hauptmenü)");
        }
    }
    else baueSzenenbild(*welt, zustand, einstellungen, seitenverhaeltnis, blick, bild);
}

// Effekte (Einschüsse, Teilchen, Wackeln, Ruck) und die Testformen ins Szenenbild einfügen.
void BildZusaetze::fuegeEin() {
    if (istSpiel && !werkbankOffen && !menueSzene && !o.testOhneEffekte) {
        const std::size_t vorEffekten = bild.welt.size();
        const float zuschauerZielAnteil =
            (zuschauerFirstPerson && zuschauerZielPtr)
                ? ((zustand.spiel.zuschauer.aktiv && zustand.spiel.zuschauer.platz == zuschauerZielPtr->platz)
                       ? zustand.spiel.zuschauer.spieler.zielAnteil
                       : zuschauerZielPtr->zielAnteil)
                : 0.0f;
        // Durch ein Zielfernrohr (auch als 1.-Person-Zuschauer) keine fliegenden Hülsen.
        const bool durchOptik =
            (welt->waffe() && optikBildAnteil(*welt->waffe(), zustand.spiel.spieler.zielAnteil) >= 0.6f) ||
            (zuschauerFirstPerson && anzeigeZusatz.hatZuschauerWaffe &&
             optikBildAnteil(anzeigeZusatz.zuschauerWaffe, zuschauerZielAnteil) >= 0.6f);
        effekte.zeichne(zeitBild, bild.welt, !durchOptik);
        effektQuaderImBild = static_cast<int>(bild.welt.size() - vorEffekten);
        bild.effekte.ohneSchatten += effektQuaderImBild;
        // M5a, Schritt 5: Feuer, Rauch, Staub und Brandflecken als weiche Teilchen.
        // Laufrauch auch beim normalen Zielen ausblenden, damit er nie vor dem Visier schwebt.
        const std::size_t vorWeich = bild.weich.size();
        effekte.zeichneWeich(zeitBild, bild.weich,
                             durchOptik || zustand.spiel.spieler.zielAnteil > 0.35f || zuschauerZielAnteil > 0.35f,
                             bild.effekte.waermebild);
        effektWeicheImBild = static_cast<int>(bild.weich.size() - vorWeich);
        // M5b, Schritt 7: kurze Lichtblitze von Mündungsfeuer und Explosionen.
        effekte.lichter(zeitBild, bild.effekte, bild.kamera.auge);
        // Kamera-Wackeln nach Explosionen: nur das Bild, nicht wohin du zielst. Durchs Zielfernrohr kleiner
        // (im Verhältnis zum Sichtfeld), damit das Bild dort nicht springt. Nicht bei der freien Testkamera.
        if (!o.testKamera) {
            float wg = 0.0f, wn = 0.0f, wr = 0.0f;
            effekte.wackeln(zeitBild, &wg, &wn, &wr);
            const float normal = senkrechtesSichtfeld(einstellungen.sichtfeld, seitenverhaeltnis);
            const float faktor = einstellungen.kameraWackeln * std::min(bild.kamera.sichtfeldGrad / std::max(normal, 1.0f), 1.0f);
            bild.kamera.gier += wg * faktor;
            bild.kamera.neigung += wn * faktor;
            bild.kamera.rolle += wr * faktor;
            letztesWackeln[0] = wg * faktor;
            letztesWackeln[1] = wn * faktor;
            letztesWackeln[2] = wr * faktor;
            // M5a, Schritt 6: Rucke (Kopfschuss-Kill, eigener Schaden): nur Kippen und Sichtfeld-Stoß, die
            // Bildmitte bleibt auf dem Ziel. Derselbe Regler wie beim Wackeln.
            float rr = 0.0f, sf = 1.0f;
            effekte.ruck(zeitBild, &rr, &sf);
            bild.kamera.rolle += rr * faktor;
            bild.kamera.sichtfeldGrad *= 1.0f + (sf - 1.0f) * einstellungen.kameraWackeln;
            letztesWackeln[3] = rr * faktor;
            letztesWackeln[4] = (sf - 1.0f) * einstellungen.kameraWackeln;
        }
    }
    if (o.testFormen && !werkbankOffen) {
        // M5b, Schritt 7 (+ Kegel/Kegelstumpf): stellt alle sechs Grundformen
        // (Quader, Zylinder, Keil, abgefaster Quader, Kegel, Kegelstumpf) 5,5 m vor der Kamera auf.
        const Vec3 vorn = blickrichtung(bild.kamera.gier, 0.0f);
        const Vec3 rechts{-std::cos(bild.kamera.gier), 0.0f, std::sin(bild.kamera.gier)};
        const Vec3 mitte = {bild.kamera.auge.x + vorn.x * 5.8f, 0.0f, bild.kamera.auge.z + vorn.z * 5.8f};
        const Form formenListe[6] = {Form::Quader, Form::Zylinder, Form::Keil, Form::Fase, Form::Kegel, Form::Kegelstumpf};
        const unsigned int farbenListe[6] = {0x9C9FA3, 0xC43B2E, 0x3E6A8C, 0xD2A03B, 0x4E9A5A, 0x9C55A8};
        const float xVersatz[6] = {-3.0f, -1.8f, -0.6f, 0.6f, 1.8f, 3.0f};
        const std::size_t einfuegeOrt = bild.welt.size() - static_cast<std::size_t>(std::clamp(bild.effekte.ohneSchatten, 0, static_cast<int>(bild.welt.size())));
        std::vector<Instanz> demo;
        for (int k = 0; k < 6; ++k) {
            const Vec3 p = mitte + rechts * xVersatz[k] + Vec3{0.0f, 0.65f, 0.0f};
            const Mat4 lage = verschiebung(p) * drehungY(bild.kamera.gier + 0.45f) * skalierung({0.95f, 1.3f, 0.95f});
            demo.push_back(macheInstanz(lage, farbenListe[k], InstanzArt::Normal, formenListe[k]));
        }
        // Kleiner leuchtender Zylinder (Fackel/Lampe) zwischen Keil und Fase für Bloom-Nachweis.
        const Vec3 lichtOrt = mitte + rechts * 1.5f + Vec3{0.0f, 1.55f, 0.0f};
        demo.push_back(macheInstanz(verschiebung(lichtOrt) * skalierung({0.22f, 0.22f, 0.22f}), 0xFFE6A0,
                                    InstanzArt::Leuchtend, Form::Zylinder));
        bild.welt.insert(bild.welt.begin() + static_cast<std::ptrdiff_t>(einfuegeOrt), demo.begin(), demo.end());
        if (bild.effekte.lichterAnzahl < MAX_LICHTER) {
            PunktLicht l;
            l.ort = lichtOrt;
            l.farbe[0] = 3.2f;
            l.farbe[1] = 2.0f;
            l.farbe[2] = 0.75f;
            l.radius = 7.0f;
            bild.effekte.lichter[bild.effekte.lichterAnzahl++] = l;
        }
    }
}

// Schrift über dem 3D-Bild: Debug-Zeilen, Meldung oben, Einblendungen und die Notiz unten rechts.
void SchriftAnzeige::zeichne() {
    const float klein = anzeige.zeilenhoehe();
    const float rand = 1.6f * klein;
    float y = rand;
    float meldungOben = 2.5f * klein; // wo Meldungen oben in der Mitte beginnen
    auto zeile = [&](const std::string& inhalt, Color farbe) {
        anzeige.text(inhalt, rand, y, klein, farbe);
        y += klein * 1.3f;
    };

    if (werkbankOffen || o.testOhneAnzeige || koopOverlay || imHauptmenue) {
        // In der Werkbank und Koop-Lobby liegen die Anzeigen im Menü (über dem Bild).
    } else if (istSpiel && !o.testKamera) {
        const double spielzeit = static_cast<double>(welt->zustand().takt) * TAKT_DAUER;
        const int waffenAnzahl = std::max(zustand.spiel.waffenAnzahl, 1);
        const std::string andere = Tw(welt->spiel()->waffeImPlatz((zustand.spiel.aktiveWaffe + 1) % waffenAnzahl).name);
        if (auswertungOffen) {
            // M5d, Schritt 16.5: Solange die Auswertung offen ist, sind die Spiel-Anzeigen dahinter ausgeblendet;
            // das Bild der Runde wird nur abgedunkelt.
            DrawRectangle(0, 0, zeichner.breite(), zeichner.hoehe(), Color{8, 10, 14, 165});
        } else {
            anzeige.zeichneSpiel(zustand.spiel, *welt->waffe(), bild.kamera, zeichner.breite(), zeichner.hoehe(),
                                 spielzeit, *szene == Szene::Schiessstand, andere, anzeigeZusatz);
            // Unter der Wellen-Anzeige weiter, damit sich die Texte nicht überlagern.
            if (anzeige.obenBelegtBis() > 0.0f) meldungOben = std::max(meldungOben, anzeige.obenBelegtBis() + 0.7f * klein);
        }
    } else {
        zeile(TextFormat("Milly  |  Szene: %s  |  Takt %llu", szenenName.c_str(),
                         static_cast<unsigned long long>(welt->zustand().takt)),
              RAYWHITE);
    }
    if (!nurFestes) {
        // Testbilder der Menüs (--test-bild) sollen aussehen wie beim Spieler: dort steht die Bildrate nicht.
        if ((!istSpiel || !live) && !menueTest) zeile(TextFormat("Bildrate: %.0f FPS", fpsAnzeige), RAYWHITE);
        if (belastung) {
            zeile(TextFormat("%d Figuren mit je %d Teilen, %d Quader pro Bild",
                             static_cast<int>(zustand.figuren.size()), TEILE_PRO_FIGUR,
                             zeichner.letzteInstanzen()),
                  RAYWHITE);
            if (o.dauer > 0.0) {
                zeile(TextFormat("Belastungstest: noch %.0f s  (Esc bricht ab)",
                                 std::max(0.0, o.dauer - laufzeit)),
                      Color{255, 230, 120, 255});
            }
        }
        if (live && !istSpiel) {
            zeile(rohMaus.aktiv() ? "Rohe Mausdaten: aktiv" : "Rohe Mausdaten: NICHT aktiv",
                  rohMaus.aktiv() ? Color{140, 255, 140, 255} : Color{255, 120, 120, 255});
            zeile("Maus: umsehen | WASD: laufen | Umschalt: sprinten | T: Testton | F12: Screenshot | Esc: Ende",
                  RAYWHITE);
        }
        if (abspiel) {
            zeile(TextFormat("Abspielen einer Aufnahme: Takt %llu von %zu",
                             static_cast<unsigned long long>(welt->zustand().takt), abspiel->takte.size()),
                  Color{255, 230, 120, 255});
        }
        // M4b: Levelaufstieg, Aufgabe erledigt, Tarnmuster frei (je 4,5 s, höchstens vier zugleich).
        std::erase_if(einblendungen, [&](const Einblendung& e) { return laufzeit - e.start > 4.5; });
        {
            const float groesse = 1.25f * klein;
            float ey = std::max(meldungOben + 2.6f * klein, 0.20f * static_cast<float>(zeichner.hoehe()));
            int gezeigt = 0;
            for (const Einblendung& e : einblendungen) {
                if (gezeigt++ >= 4) break;
                const float alter = static_cast<float>(laufzeit - e.start);
                const float deckkraft = std::clamp(std::min(alter / 0.15f, (4.5f - alter) / 0.6f), 0.0f, 1.0f);
                Color farbe = e.farbe;
                farbe.a = static_cast<unsigned char>(255.0f * deckkraft);
                anzeige.text(e.text, 0.5f * (static_cast<float>(zeichner.breite()) - anzeige.textBreite(e.text, groesse)), ey,
                             groesse, farbe);
                ey += groesse * 1.35f;
            }
        }
        if (!meldung.empty() && meldungBis <= 0.0) meldungBis = laufzeit + 8.0;
        if (!werkbankOffen && !meldung.empty() && laufzeit < meldungBis) {
            // Mehrzeilige Meldung oben in der Mitte.
            float my = meldungOben;
            std::size_t anfang = 0;
            while (anfang <= meldung.size()) {
                std::size_t endeZeile = meldung.find('\n', anfang);
                if (endeZeile == std::string::npos) endeZeile = meldung.size();
                const std::string teil = meldung.substr(anfang, endeZeile - anfang);
                anzeige.text(teil,
                             0.5f * (static_cast<float>(zeichner.breite()) - anzeige.textBreite(teil, klein)),
                             my, klein, meldungFarbe);
                my += klein * 1.3f;
                anfang = endeZeile + 1;
            }
        }
    }
    // M5d, Schritt 16.2: kurze Meldung unten rechts (Screenshot gespeichert).
    if (!notizText.empty()) {
        anzeige.zeichneNotiz(notizText, "kamera", static_cast<float>(laufzeit - notizStart), zeichner.breite(), zeichner.hoehe(),
                             akzentRgb(einstellungen.akzent));
        if (laufzeit - notizStart > 3.0) notizText.clear();
    }
}

} // namespace milly::haupt_intern
