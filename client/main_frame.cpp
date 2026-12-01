// Hauptprogramm der Darstellung: das Bild eines Durchlaufs vorbereiten –
// Szene bauen (Spiel, Werkbank, Prüfbank, Menü-Szene), Effekte und Testformen einfügen und
// die Schrift-Anzeige über dem 3D-Bild (Debug-Zeilen, Meldungen, Einblendungen, Notizen).
#include "client/main_internal.h"

#include "client/coop_client.h"
#include "client/effects.h"
#include "client/hud.h"
#include "client/options.h"
#include "client/raw_mouse.h"
#include "client/renderer.h"
#include "client/scene_extras.h"
#include "client/settings.h"
#include "client/style.h"
#include "client/text.h"
#include "core/build.h"
#include "core/game.h"
#include "core/tick.h"
#include "core/values.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>

namespace milly::haupt_intern {

namespace {

void synchronisiereWerkbankBuehne(WerkbankAnsicht& ansicht, WerkbankSeite seite, bool sofort, float dt) {
    WerkbankBuehnenModus ziel = WerkbankBuehnenModus::Loadout;
    switch (seite) {
    case WerkbankSeite::Loadout: ziel = WerkbankBuehnenModus::Loadout; break;
    case WerkbankSeite::WaffenWechsler: ziel = WerkbankBuehnenModus::Wechsler; break;
    case WerkbankSeite::Umbau: ziel = WerkbankBuehnenModus::Umbau; break;
    case WerkbankSeite::Skins: ziel = WerkbankBuehnenModus::Skins; break;
    }
    if (ansicht.buehnenModus != ziel) setzeWerkbankBuehnenModus(ansicht, ziel, sofort);
    aktualisiereWerkbankBuehne(ansicht, dt, sofort);
}

} // namespace

// Szenenbild dieses Durchlaufs bauen: Waffen-Prüfbank, Waffenform, Werkbank, Menü-Szene oder das Spiel.
void baueBildSzene(AppZustand& a, FrameKontext& f) {
    if (a.wb.offen && a.o.testWaffePruefbank) {
        // Waffen-Prüfbank (Baustein 2): 7 kalibrierte Ansichten mit neutralem Studio-Licht.
        const WaffenPruefMeta m = baueWaffenPruefBild(*a.werte, a.wb.loadout.bauVon(a.wb.waffe), a.wb.waffe,
                                                      a.test.pruefbankSchritt, a.seitenverhaeltnis, a.bild, &f.werkbankLicht);
        f.hatWerkbankLicht = true;
        if (a.test.pruefbankSchritt == 0) a.test.pruefbankMetaLinks = m;
    } else if (a.wb.offen && a.o.testWaffenform != 0) {
        // Vorlage für die Waffen-Symbole: nur die nackte Waffe von der Seite (tools\icons_from_model.py).
        baueWaffenformBild(*a.werte, a.wb.waffe, a.bild, a.o.testWaffenform == 1);
    } else if (a.wb.offen) {
        // M5d, Schritt 16.3 & Werkbank-Redesign: Bühnen-Modus synchronisieren und Vorschau-Waffe/-Teil live zeigen.
        const bool sofortBuehne = (a.test.menueTest && a.o.testBild != "flyby") || a.test.ablaufTest || a.o.testWerkbank;
        synchronisiereWerkbankBuehne(a.wb.ansicht, a.menue->werkbankSeite(), sofortBuehne, f.uiDt);
        if (a.menue->werkbankSeite() != a.wb.seiteVorher) {
            a.wb.seiteVorher = a.menue->werkbankSeite();
            if (!sofortBuehne) a.wb.uiAlpha = 0.0f;
        }
        if (sofortBuehne) a.wb.uiAlpha = 1.0f;
        else if (a.wb.uiAlpha < 1.0f) a.wb.uiAlpha = std::min(1.0f, a.wb.uiAlpha + f.uiDt / UI_BLEND_DAUER);
        const WaffenKlasse zeigeKlasse = a.wb.vorschauWaffeAktiv ? a.wb.vorschauWaffe : a.wb.waffe;
        a.wb.rueckWaffe = zeigeKlasse;
        Bau zeigeBau = a.wb.loadout.bauVon(zeigeKlasse);
        if (!a.wb.vorschauWaffeAktiv && a.wb.vorschauAktiv && a.wb.vorschauSlot >= 0 && a.wb.vorschauSlot < SLOT_ANZAHL) {
            zeigeBau.in(static_cast<Slot>(a.wb.vorschauSlot)) = a.wb.vorschauTeil;
            bereinige(zeigeBau, *a.werte, zeigeKlasse);
        }
        baueWerkbankBild(*a.werte, zeigeBau, a.wb.ansicht, a.bild, zeigeKlasse, &f.werkbankLicht,
                         a.wb.nurBild ? nullptr : &a.wb.loadout);
        f.hatWerkbankLicht = true;
    } else if (f.menueSzene) {
        MenueAnsicht ansicht = MenueAnsicht::Tisch;
        if (f.lobbyPhase) ansicht = MenueAnsicht::Lobby;
        else if (a.ui.werkbankNachFahrt >= 0) ansicht = MenueAnsicht::Werkbank;
        else if (a.ui.profilOffen) ansicht = MenueAnsicht::Profil;
        else if (a.menue->hauptmenueSeite() == 1 || f.koopOverlay) ansicht = MenueAnsicht::Tor;
        // Taktik-Tisch (Hauptmenü <-> Loadout): knackige ~0,35 s; Direktausstieg aus Umbau/Skins/Wechsler: ~0,42 s.
        const bool werkbankFahrt = (ansicht == MenueAnsicht::Werkbank) ||
                                   (a.ui.menueKamera.ziel() == MenueAnsicht::Werkbank && ansicht != MenueAnsicht::Werkbank);
        const float fahrtDauer = werkbankFahrt ? (werkbankTischAnteil(a.wb.ansicht) > 0.5f ? 0.35f : 0.42f) : 0.75f;
        a.ui.menueKamera.fahreZu(ansicht, fahrtDauer);
        // Höchstens 50 ms pro Bild: Nach einem Hänger (oder dem Speichern eines Testbilds) springt die Fahrt nicht.
        a.ui.menueKamera.schritt(f.uiDt);
        MenueSzeneDaten md;
        md.welt = a.welt.get();
        md.zustand = &a.bildZustand;
        md.einstellungen = &a.einstellungen;
        md.werte = a.werte.get();
        md.loadout = a.ui.werkbankNachFahrt >= 0 ? &a.wb.loadout : &a.spielerLoadout;
        md.seitenverhaeltnis = a.seitenverhaeltnis;
        md.zeit = f.laufzeit;
        md.werkbankAnsicht = a.wb.ansicht;
        md.werkbankWaffe = a.ui.werkbankNachFahrt >= 0 ? a.wb.waffe : a.wb.rueckWaffe;
        // Spieler-Profil: die eigene Figur vor dem Tor, mit dem gewählten (oder nur angesehenen) Aussehen.
        md.profilFigur = a.ui.profilOffen;
        md.profilAussehen = a.menue->profilAnsicht(a.bauSpeicher.aussehen);
        md.profilDrehung = a.ui.profilDrehung;
        md.profilNah = a.ui.profilOffen && a.menue->profilReiter() >= 2; // Skin und Accessoires: näher an die Figur
        if (f.lobbyPhase) {
            for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
                const std::size_t i = static_cast<std::size_t>(p);
                const LobbySpielerInfo& info = a.koop->lobby().spieler[i];
                md.lobby[i].belegt = info.belegt;
                if (!info.belegt) continue;
                if (a.ui.lobbyLoadoutText[i] != info.loadoutText || info.loadoutText.empty()) {
                    a.ui.lobbyLoadoutText[i] = info.loadoutText;
                    a.ui.lobbyLoadout[i] = loadoutAusText(info.loadoutText);
                    bereinige(a.ui.lobbyLoadout[i], *a.werte);
                }
                md.lobby[i].loadout = a.ui.lobbyLoadout[i];
                md.lobby[i].aussehen = aussehenAusNetz(*a.werte, info.aussehen); // Spieler-Profil: Skin und Accessoires
            }
        }
        baueMenueBild(md, a.ui.menueKamera, a.bild, &a.ui.menueLicht);
        // Weiches 0,15-s-Ausblenden von Hauptmenü (Hinweg) bzw. Werkbank (Rückweg).
        if (a.ui.hauptmenueBlendetAus) {
            a.ui.hauptmenueUiAlpha = std::max(0.0f, a.ui.hauptmenueUiAlpha - f.uiDt / UI_BLEND_DAUER);
            if (a.ui.hauptmenueUiAlpha <= 0.001f) {
                a.ui.hauptmenueUiAlpha = 0.0f;
                a.ui.hauptmenueBlendetAus = false;
            }
        }
        if (a.wb.blendetAus) {
            a.wb.uiAlpha = std::max(0.0f, a.wb.uiAlpha - f.uiDt / UI_BLEND_DAUER);
            if (a.wb.uiAlpha <= 0.001f) {
                a.wb.uiAlpha = 0.0f;
                a.wb.blendetAus = false;
            }
        }
        // Die Kamera ist an der Werkbank angekommen: Jetzt öffnet sie (immer auf der Loadout-Startseite).
        if (a.ui.werkbankNachFahrt >= 0 && a.ui.menueKamera.angekommen()) {
            a.wb.offen = true;
            a.menue->oeffneWerkbankFrisch();
            a.wb.seiteVorher = WerkbankSeite::Loadout;
            a.ui.werkbankNachFahrt = -1;
            a.ui.hauptmenueBlendetAus = false;
            a.ui.hauptmenueUiAlpha = 0.0f;
            a.wb.blendetAus = false;
            a.wb.uiAlpha = (a.test.menueTest && a.o.testBild != "flyby") ? 1.0f : 0.0f;
            a.protokoll.zeile("Werkbank geöffnet (aus dem Hauptmenü)");
        }
    } else {
        baueSzenenbild(*a.welt, a.bildZustand, a.einstellungen, a.seitenverhaeltnis, f.blick, a.bild);
    }
}

// Effekte (Einschüsse, Teilchen, Wackeln, Ruck) und die Testformen ins Szenenbild einfügen.
void fuegeBildZusaetzeEin(AppZustand& a, const FrameKontext& f, const AnzeigeZusatz& anzeigeZusatz) {
    const WeltZustand& zustand = a.bildZustand;
    if (a.istSpiel && !a.wb.offen && !f.menueSzene && !a.o.testOhneEffekte) {
        const std::size_t vorEffekten = a.bild.welt.size();
        const float zuschauerZielAnteil =
            (a.online.zuschauerFirstPerson && f.zuschauerZielPtr)
                ? ((zustand.spiel.zuschauer.aktiv && zustand.spiel.zuschauer.platz == f.zuschauerZielPtr->platz)
                       ? zustand.spiel.zuschauer.spieler.zielAnteil
                       : f.zuschauerZielPtr->zielAnteil)
                : 0.0f;
        // Durch ein Zielfernrohr (auch als 1.-Person-Zuschauer) keine fliegenden Hülsen.
        const bool durchOptik =
            (a.welt->waffe() && optikBildAnteil(*a.welt->waffe(), zustand.spiel.spieler.zielAnteil) >= 0.6f) ||
            (a.online.zuschauerFirstPerson && anzeigeZusatz.hatZuschauerWaffe &&
             optikBildAnteil(anzeigeZusatz.zuschauerWaffe, zuschauerZielAnteil) >= 0.6f);
        a.effekte->zeichne(f.zeitBild, a.bild.welt, !durchOptik);
        a.stats.effektQuaderImBild = static_cast<int>(a.bild.welt.size() - vorEffekten);
        a.bild.effekte.ohneSchatten += a.stats.effektQuaderImBild;
        // M5a, Schritt 5: Feuer, Rauch, Staub und Brandflecken als weiche Teilchen.
        // Laufrauch auch beim normalen Zielen ausblenden, damit er nie vor dem Visier schwebt.
        const std::size_t vorWeich = a.bild.weich.size();
        a.effekte->zeichneWeich(f.zeitBild, a.bild.weich,
                                durchOptik || zustand.spiel.spieler.zielAnteil > 0.35f || zuschauerZielAnteil > 0.35f,
                                a.bild.effekte.waermebild);
        a.stats.effektWeicheImBild = static_cast<int>(a.bild.weich.size() - vorWeich);
        // M5b, Schritt 7: kurze Lichtblitze von Mündungsfeuer und Explosionen.
        a.effekte->lichter(f.zeitBild, a.bild.effekte, a.bild.kamera.auge);
        // Kamera-Wackeln nach Explosionen: nur das Bild, nicht wohin du zielst. Durchs Zielfernrohr kleiner
        // (im Verhältnis zum Sichtfeld), damit das Bild dort nicht springt. Nicht bei der freien Testkamera.
        if (!a.o.testKamera) {
            float wg = 0.0f, wn = 0.0f, wr = 0.0f;
            a.effekte->wackeln(f.zeitBild, &wg, &wn, &wr);
            const float normal = senkrechtesSichtfeld(a.einstellungen.sichtfeld, a.seitenverhaeltnis);
            const float faktor =
                a.einstellungen.kameraWackeln * std::min(a.bild.kamera.sichtfeldGrad / std::max(normal, 1.0f), 1.0f);
            a.bild.kamera.gier += wg * faktor;
            a.bild.kamera.neigung += wn * faktor;
            a.bild.kamera.rolle += wr * faktor;
            a.stats.letztesWackeln[0] = wg * faktor;
            a.stats.letztesWackeln[1] = wn * faktor;
            a.stats.letztesWackeln[2] = wr * faktor;
            // M5a, Schritt 6: Rucke (Kopfschuss-Kill, eigener Schaden): nur Kippen und Sichtfeld-Stoß, die
            // Bildmitte bleibt auf dem Ziel. Derselbe Regler wie beim Wackeln.
            float rr = 0.0f, sf = 1.0f;
            a.effekte->ruck(f.zeitBild, &rr, &sf);
            a.bild.kamera.rolle += rr * faktor;
            a.bild.kamera.sichtfeldGrad *= 1.0f + (sf - 1.0f) * a.einstellungen.kameraWackeln;
            a.stats.letztesWackeln[3] = rr * faktor;
            a.stats.letztesWackeln[4] = (sf - 1.0f) * a.einstellungen.kameraWackeln;
        }
    }
    if (a.o.testFormen && !a.wb.offen) {
        // M5b, Schritt 7 (+ Kegel/Kegelstumpf): stellt alle sechs Grundformen
        // (Quader, Zylinder, Keil, abgefaster Quader, Kegel, Kegelstumpf) 5,5 m vor der Kamera auf.
        const Vec3 vorn = blickrichtung(a.bild.kamera.gier, 0.0f);
        const Vec3 rechts{-std::cos(a.bild.kamera.gier), 0.0f, std::sin(a.bild.kamera.gier)};
        const Vec3 mitte = {a.bild.kamera.auge.x + vorn.x * 5.8f, 0.0f, a.bild.kamera.auge.z + vorn.z * 5.8f};
        const Form formenListe[6] = {Form::Quader, Form::Zylinder, Form::Keil, Form::Fase, Form::Kegel, Form::Kegelstumpf};
        const unsigned int farbenListe[6] = {0x9C9FA3, 0xC43B2E, 0x3E6A8C, 0xD2A03B, 0x4E9A5A, 0x9C55A8};
        const float xVersatz[6] = {-3.0f, -1.8f, -0.6f, 0.6f, 1.8f, 3.0f};
        const std::size_t einfuegeOrt =
            a.bild.welt.size() - static_cast<std::size_t>(std::clamp(a.bild.effekte.ohneSchatten, 0, static_cast<int>(a.bild.welt.size())));
        std::vector<Instanz> demo;
        for (int k = 0; k < 6; ++k) {
            const Vec3 p = mitte + rechts * xVersatz[k] + Vec3{0.0f, 0.65f, 0.0f};
            const Mat4 lage = verschiebung(p) * drehungY(a.bild.kamera.gier + 0.45f) * skalierung({0.95f, 1.3f, 0.95f});
            demo.push_back(macheInstanz(lage, farbenListe[k], InstanzArt::Normal, formenListe[k]));
        }
        // Kleiner leuchtender Zylinder (Fackel/Lampe) zwischen Keil und Fase für Bloom-Nachweis.
        const Vec3 lichtOrt = mitte + rechts * 1.5f + Vec3{0.0f, 1.55f, 0.0f};
        demo.push_back(macheInstanz(verschiebung(lichtOrt) * skalierung({0.22f, 0.22f, 0.22f}), 0xFFE6A0,
                                    InstanzArt::Leuchtend, Form::Zylinder));
        a.bild.welt.insert(a.bild.welt.begin() + static_cast<std::ptrdiff_t>(einfuegeOrt), demo.begin(), demo.end());
        if (a.bild.effekte.lichterAnzahl < MAX_LICHTER) {
            PunktLicht l;
            l.ort = lichtOrt;
            l.farbe[0] = 3.2f;
            l.farbe[1] = 2.0f;
            l.farbe[2] = 0.75f;
            l.radius = 7.0f;
            a.bild.effekte.lichter[a.bild.effekte.lichterAnzahl++] = l;
        }
    }
}

// Schrift über dem 3D-Bild: Debug-Zeilen, Meldung oben, Einblendungen und die Notiz unten rechts.
void zeichneSchriftAnzeige(AppZustand& a, const FrameKontext& f, const AnzeigeZusatz& anzeigeZusatz) {
    Anzeige& anzeige = *a.anzeige;
    const Zeichner& zeichner = *a.zeichner;
    const WeltZustand& zustand = a.bildZustand;
    const float klein = anzeige.zeilenhoehe();
    const float rand = 1.6f * klein;
    float y = rand;
    float meldungOben = 2.5f * klein; // wo Meldungen oben in der Mitte beginnen
    auto zeile = [&](const std::string& inhalt, Color farbe) {
        anzeige.text(inhalt, rand, y, klein, farbe);
        y += klein * 1.3f;
    };

    if (a.wb.offen || a.o.testOhneAnzeige || f.koopOverlay || a.ui.imHauptmenue) {
        // In der Werkbank und Koop-Lobby liegen die Anzeigen im Menü (über dem Bild).
    } else if (a.istSpiel && !a.o.testKamera) {
        const double spielzeit = static_cast<double>(a.welt->zustand().takt) * TAKT_DAUER;
        const int waffenAnzahl = std::max(zustand.spiel.waffenAnzahl, 1);
        const std::string andere = Tw(a.welt->spiel()->waffeImPlatz((zustand.spiel.aktiveWaffe + 1) % waffenAnzahl).name);
        if (a.ui.auswertungOffen) {
            // M5d, Schritt 16.5: Solange die Auswertung offen ist, sind die Spiel-Anzeigen dahinter ausgeblendet;
            // das Bild der Runde wird nur abgedunkelt.
            DrawRectangle(0, 0, zeichner.breite(), zeichner.hoehe(), Color{8, 10, 14, 165});
        } else {
            anzeige.zeichneSpiel(zustand.spiel, *a.welt->waffe(), a.bild.kamera, zeichner.breite(), zeichner.hoehe(),
                                 spielzeit, *a.szene == Szene::Schiessstand, andere, anzeigeZusatz);
            // Unter der Wellen-Anzeige weiter, damit sich die Texte nicht überlagern.
            if (anzeige.obenBelegtBis() > 0.0f) meldungOben = std::max(meldungOben, anzeige.obenBelegtBis() + 0.7f * klein);
        }
    } else {
        zeile(TextFormat("Milly  |  Szene: %s  |  Takt %llu", a.szenenName.c_str(),
                         static_cast<unsigned long long>(a.welt->zustand().takt)),
              RAYWHITE);
    }
    if (!f.nurFestes) {
        // Testbilder der Menüs (--test-bild) sollen aussehen wie beim Spieler: dort steht die Bildrate nicht.
        if ((!a.istSpiel || !a.live) && !a.test.menueTest) zeile(TextFormat("Bildrate: %.0f FPS", a.stats.fpsAnzeige), RAYWHITE);
        if (a.belastung) {
            zeile(TextFormat("%d Figuren mit je %d Teilen, %d Quader pro Bild",
                             static_cast<int>(zustand.figuren.size()), TEILE_PRO_FIGUR,
                             zeichner.letzteInstanzen()),
                  RAYWHITE);
            if (a.o.dauer > 0.0) {
                zeile(TextFormat("Belastungstest: noch %.0f s  (Esc bricht ab)",
                                 std::max(0.0, a.o.dauer - f.laufzeit)),
                      Color{255, 230, 120, 255});
            }
        }
        if (a.live && !a.istSpiel) {
            zeile(a.rohMaus.aktiv() ? "Rohe Mausdaten: aktiv" : "Rohe Mausdaten: NICHT aktiv",
                  a.rohMaus.aktiv() ? Color{140, 255, 140, 255} : Color{255, 120, 120, 255});
            zeile("Maus: umsehen | WASD: laufen | Umschalt: sprinten | T: Testton | F12: Screenshot | Esc: Ende",
                  RAYWHITE);
        }
        if (a.abspiel) {
            zeile(TextFormat("Abspielen einer Aufnahme: Takt %llu von %zu",
                             static_cast<unsigned long long>(a.welt->zustand().takt), a.abspiel->takte.size()),
                  Color{255, 230, 120, 255});
        }
        // M4b: Levelaufstieg, Aufgabe erledigt, Tarnmuster frei (je 4,5 s, höchstens vier zugleich).
        std::erase_if(a.ui.einblendungen, [&](const Einblendung& e) { return f.laufzeit - e.start > 4.5; });
        {
            const float groesse = 1.25f * klein;
            float ey = std::max(meldungOben + 2.6f * klein, 0.20f * static_cast<float>(zeichner.hoehe()));
            int gezeigt = 0;
            for (const Einblendung& e : a.ui.einblendungen) {
                if (gezeigt++ >= 4) break;
                const float alter = static_cast<float>(f.laufzeit - e.start);
                const float deckkraft = std::clamp(std::min(alter / 0.15f, (4.5f - alter) / 0.6f), 0.0f, 1.0f);
                Color farbe = e.farbe;
                farbe.a = static_cast<unsigned char>(255.0f * deckkraft);
                anzeige.text(e.text, 0.5f * (static_cast<float>(zeichner.breite()) - anzeige.textBreite(e.text, groesse)), ey,
                             groesse, farbe);
                ey += groesse * 1.35f;
            }
        }
        if (!a.ui.meldung.empty() && a.ui.meldungBis <= 0.0) a.ui.meldungBis = f.laufzeit + 8.0;
        if (!a.wb.offen && !a.ui.meldung.empty() && f.laufzeit < a.ui.meldungBis) {
            // Mehrzeilige Meldung oben in der Mitte.
            float my = meldungOben;
            std::size_t anfang = 0;
            while (anfang <= a.ui.meldung.size()) {
                std::size_t endeZeile = a.ui.meldung.find('\n', anfang);
                if (endeZeile == std::string::npos) endeZeile = a.ui.meldung.size();
                const std::string teil = a.ui.meldung.substr(anfang, endeZeile - anfang);
                anzeige.text(teil,
                             0.5f * (static_cast<float>(zeichner.breite()) - anzeige.textBreite(teil, klein)),
                             my, klein, a.ui.meldungFarbe);
                my += klein * 1.3f;
                anfang = endeZeile + 1;
            }
        }
    }
    // M5d, Schritt 16.2: kurze Meldung unten rechts (Screenshot gespeichert).
    if (!a.ui.notizText.empty()) {
        anzeige.zeichneNotiz(a.ui.notizText, "kamera", static_cast<float>(f.laufzeit - a.ui.notizStart), zeichner.breite(),
                             zeichner.hoehe(), akzentRgb(a.einstellungen.akzent));
        if (f.laufzeit - a.ui.notizStart > 3.0) a.ui.notizText.clear();
    }
}

} // namespace milly::haupt_intern
