// Hauptprogramm der Darstellung: Abschluss-Protokoll nach der Bildschleife (Refactoring Phase 6d, aus spiele()
// verschoben) – Rundenzahlen, Ton-Bericht, Aufnahme, Bildraten-Messung und fehlende Symbole/Texte.
#include "darstellung/haupt_intern.h"

#include "darstellung/einstellungen.h"
#include "darstellung/koop_client.h"
#include "darstellung/optionen.h"
#include "darstellung/symbole.h"
#include "darstellung/text.h"
#include "darstellung/zeichner.h"
#include "kern/bildraten.h"
#include "kern/spiel.h"
#include "kern/takt.h"
#include "kern/werte.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>

namespace milly::haupt_intern {

// Abschluss: Zahlen der Runde, rohe Maus, Ton-Bericht und Aufnahme ins Protokoll.
void AbschlussBericht::schreibe() {
    protokoll.zeile("Ende nach %.1f s, %lld Bildern und %llu Takten%s", gesamtzeit, bilder,
                    static_cast<unsigned long long>(welt->zustand().takt), abgebrochen ? " (abgebrochen)" : "");
    protokoll.zeile("Prüfsumme des Spielkerns: %016llx", static_cast<unsigned long long>(welt->pruefsumme()));
    if (istSpiel) {
        const SpielZustand& sz = welt->zustand().spiel;
        protokoll.zeile("Runde: %d XP, %d Kills, %d Kopfschüsse, %d Schüsse, %d-mal gefallen",
                        sz.anzeige.xpGesamt, sz.anzeige.kills, sz.anzeige.kopfschuesse, sz.waffe.schussNummer, tode);
        {
            // M5a: Medaillen und längste Serie der Runde.
            std::string liste;
            for (int m = 0; m < MEDAILLEN_ANZAHL; ++m) {
                const int anzahl = sz.anzeige.medaillen[static_cast<std::size_t>(m)];
                if (anzahl > 0) liste += TextFormat("%s%s %d", liste.empty() ? "" : ", ", medaillenName(static_cast<Medaille>(m)), anzahl);
            }
            protokoll.zeile("Medaillen: %s; längste Serie: %d Kills", liste.empty() ? "keine" : liste.c_str(), sz.anzeige.besteSerie);
        }
        protokoll.zeile("Ort am Ende: %.2f / %.2f / %.2f, Blick: Gier %.1f Grad, Neigung %.1f Grad", sz.spieler.ort.x,
                        sz.spieler.ort.y, sz.spieler.ort.z, sz.spieler.gier * 180.0f / PI, sz.spieler.neigung * 180.0f / PI);
        if (tonAn && istSpiel) {
            protokoll.zeile("Herzschlag: %d Schläge gespielt, Dämpfung höchstens %.2f", herzSchlaege, daempfungHoechstens);
        }
        if (!explosionsTakte.empty()) {
            std::string liste;
            for (std::uint64_t takt : explosionsTakte) liste += (liste.empty() ? "" : ", ") + std::to_string(takt);
            protokoll.zeile("Erste Explosionen bei Takt: %s", liste.c_str());
        }
        if (!rauchTakte.empty()) {
            std::string liste;
            for (std::uint64_t takt : rauchTakte) liste += (liste.empty() ? "" : ", ") + std::to_string(takt);
            protokoll.zeile("Rauchgranaten gehen auf bei Takt: %s", liste.c_str());
        }
        if (!killTakte.empty()) {
            std::string liste;
            for (std::uint64_t takt : killTakte) liste += (liste.empty() ? "" : ", ") + std::to_string(takt);
            protokoll.zeile("Erste Kills bei Takt: %s", liste.c_str());
            liste.clear();
            for (const Vec3& ort : killOrte) liste += TextFormat("%s(%.1f / %.1f / %.1f)", liste.empty() ? "" : ", ", ort.x, ort.y, ort.z);
            protokoll.zeile("Orte dieser Kills: %s", liste.c_str());
        }
    }
    if (live) {
        protokoll.zeile("Rohe Mausdaten: %s",
                        rohMausWarAktiv ? "aktiv" : "NICHT aktiv (hatte das Fenster den Fokus?)");
    }
    if (tonAn) {
        // Kurz warten, damit ein eben gestarteter Testton zu Ende läuft und mitgezählt wird.
        TonStatus t = ton.status();
        for (int i = 0; i < 60 && t.toeneZuEnde < t.toeneGestartet; ++i) {
            WaitTime(0.01);
            t = ton.status();
        }
        if (t.toeneGestartet > 0) {
            protokoll.zeile("Testton: %d gestartet, %d bis zum Ende abgespielt", t.toeneGestartet, t.toeneZuEnde);
        }
        protokoll.zeile("Klänge abgespielt: %d", t.klaengeGestartet);
        protokoll.zeile("M5c-Klangbericht: Spitze vor Begrenzer %.3f, nach Begrenzer %.3f (%d Eingriffe), Hall-Anteil %.2f (RMS %.1f dB), verdeckt %d, fern %d",
                        t.spitzeVorBegrenzer, t.spitzeNachBegrenzer, t.begrenzerEingriffe, t.hallAnteil, t.hallRmsDb,
                        t.klaengeVerdeckt, t.klaengeFern);
        protokoll.zeile("Gruppen-Lautheit (RMS dB): Effekte %.1f, Treffer %.1f, Musik %.1f, Menü %.1f",
                        t.gruppenRmsDb[0], t.gruppenRmsDb[1], t.gruppenRmsDb[2], t.gruppenRmsDb[3]);
        protokoll.zeile("M5c-Umgebung & Musik: Umgebung %s (Wind %.2f / Industrie %.2f / Halle %.2f), Musik %s (%s)",
                        t.umgebungBereit ? "bereit" : "aus", t.umgebungPegel[0], t.umgebungPegel[1], t.umgebungPegel[2],
                        t.musikBereit ? "bereit" : "aus", t.musikAktiv ? "aktiv" : "stumm");
    }

    if (o.aufnehmen) {
        const std::string datei = ausgabe + "/aufnahme.txt";
        if (speichere(mitschnitt, datei)) {
            protokoll.zeile("Aufnahme gespeichert: %s (%zu Takte)", datei.c_str(), mitschnitt.takte.size());
            if (werteWaehrendAufnahmeGeaendert) {
                protokoll.zeile("HINWEIS: Während der Aufnahme wurden Werte geändert. "
                                "Beim Abspielen läuft sie deshalb nicht exakt gleich ab.");
            }
        } else {
            protokoll.zeile("FEHLER: Aufnahme konnte nicht gespeichert werden: %s", datei.c_str());
        }
    }
}

// Abschluss: Bildraten-Messung, Tor-Ansagen, fehlende Symbole/Texte und Update-Neustart ins Protokoll.
void AbschlussAuswertung::schreibe() {
    if (o.messen) {
        const BildratenGrenze grenze;
        const BildratenAuswertung auswertung = werteBildratenAus(bildzeiten, o.aufwaermen);
        std::string bericht;
        bool ok = false;

        char umgebung[800];
        std::snprintf(umgebung, sizeof umgebung,
                      "  Bild: %d x %d (3D: %d x %d, %d %%), Fenster: %d x %d%s\n"
                      "  Grafikstufe: %s, Kantenglaettung: %dx, Schatten: %d x %d (Fern: %s)\n"
                      "  Bildeffekte: %s, Eckenschatten: %s\n"
                      "  Vsync: %s, FPS-Limit: %s\n"
                      "  Teile pro Bild: %d\n"
                      "  Grafikkarte: %s\n"
                      "  OpenGL: %s\n",
                      zeichner.breite(), zeichner.hoehe(), zeichner.breite3d(), zeichner.hoehe3d(),
                      zeichner.bildGroesseProzent(), fensterBreite, fensterHoehe,
                      vollbildAktiv ? " (Vollbild)" : " (kein Vollbild)", grafikStufenName(einstellungen.grafikStufe),
                      zeichner.kantenglaettung(), zeichner.schattenAufloesung(), zeichner.schattenAufloesung(),
                      zeichner.fernSchatten() ? "an" : "aus", zeichner.bildeffekte() ? "an" : "aus",
                      zeichner.eckenschatten() ? "an" : "aus", einstellungen.vsync ? "an" : "aus",
                      einstellungen.fpsLimit > 0 ? std::to_string(einstellungen.fpsLimit).c_str() : "aus",
                      zeichner.letzteInstanzen(), grafikkarte.c_str(), opengl.c_str());

        if (belastung) {
            // Entspricht die Testszene der Vorgabe aus PLAN.md, Abschnitt 11?
            const bool vorgabe = zeichner.breite() == 2560 && zeichner.hoehe() == 1440 && fensterBreite == 2560 &&
                                 fensterHoehe == 1440 && vollbildAktiv && zeichner.kantenglaettung() == 4 &&
                                 zeichner.schattenAufloesung() == 2048 && !einstellungen.vsync &&
                                 einstellungen.fpsLimit == 0 && welt->zustand().figuren.size() == 50 &&
                                 auswertung.messdauerSekunden >= 54.9 && !abgebrochen;
            ok = bestanden(auswertung, grenze) && vorgabe;
            bericht = "Milly Belastungstest - " + jetztAlsText() + "\n\n";
            bericht += alsBericht(auswertung, grenze);
            bericht += "\nTestszene entspricht der Vorgabe: ";
            bericht += vorgabe ? "JA\n" : "NEIN (Messung zählt nicht als Nachweis)\n";
            bericht += "  Figuren: " + std::to_string(welt->zustand().figuren.size()) + " mit je " +
                       std::to_string(TEILE_PRO_FIGUR) + " Teilen\n";
            bericht += umgebung;
            if (abgebrochen) bericht += "  Der Lauf wurde vorzeitig abgebrochen.\n";
            if (auswertung.durchschnittFps > 160.0 && auswertung.durchschnittFps < 170.0) {
                bericht += "  Hinweis: Der Durchschnitt liegt nahe an 165. Bremst Vsync oder ein FPS-Limit im Treiber?\n";
            }
            bericht += std::string("\nGesamt: ") + (ok ? "BESTANDEN" : "NICHT BESTANDEN") + "\n";
        } else {
            // Messung in einer anderen Szene: zeigt, wie flüssig das Spiel selbst läuft.
            ok = bestanden(auswertung, grenze);
            bericht = "Milly Bildraten-Messung (Szene " + szenenName + ") - " + jetztAlsText() + "\n\n";
            bericht += alsBericht(auswertung, grenze);
            bericht += "\n";
            bericht += umgebung;
        }

        std::ofstream(ausgabe + "/zusammenfassung.txt", std::ios::binary) << bericht;
        std::ofstream zeiten(ausgabe + "/bildzeiten.csv", std::ios::binary);
        zeiten << "bildzeit_ms\n";
        for (double zeit : bildzeiten) zeiten << zeit * 1000.0 << '\n';

        protokoll.zeile("");
        protokoll.zeile("%s", bericht.c_str());
        protokoll.zeile("Messwerte: %s/zusammenfassung.txt und %s/bildzeiten.csv", ausgabe.c_str(), ausgabe.c_str());
        rueckgabe = ok ? 0 : 1;
    }

    if (istSpiel && welt->zustand().spiel.wellen.phase != WellenPhase::Aus) {
        const WellenZustand& wz = welt->zustand().spiel.wellen;
        protokoll.zeile("Tor-Ansagen: %d bis Welle %d (zuletzt: %s)", torAnsagen, wz.welle, wz.tor >= 0 ? torName(wz.tor) : "keins");
    }
    // M5d, Schritt 16: Hat das Spiel ein Symbol verlangt, für das es keine Datei gibt, steht es im Protokoll.
    if (!symbole().fehlende().empty()) {
        std::string namen;
        for (const std::string& n : symbole().fehlende()) namen += (namen.empty() ? "" : ", ") + n;
        protokoll.zeile("FEHLENDE SYMBOLE (keine Datei in assets/symbole): %s", namen.c_str());
    } else {
        protokoll.zeile("Symbole: keins fehlt");
    }
    if (const std::vector<std::string> fehlend = fehlendeTexte(); !fehlend.empty()) {
        std::string namen;
        for (const std::string& n : fehlend) namen += (namen.empty() ? "" : ", ") + n;
        protokoll.zeile("FEHLENDE TEXTE (nicht in %s): %s", geladeneSprachDatei().c_str(), namen.c_str());
    } else {
        protokoll.zeile("Texte: keins fehlt");
    }
    if (const std::vector<std::string> fehlend = fehlendeBegriffe(); !fehlend.empty()) {
        std::string namen;
        for (const std::string& n : fehlend) namen += (namen.empty() ? "" : " | ") + n;
        protokoll.zeile("UNUEBERSETZTE BEGRIFFE (%d, nicht in der Begriffs-Datei zu %s): %s", static_cast<int>(fehlend.size()),
                        geladeneSprachDatei().c_str(), namen.c_str());
    }
    // Spieler-Profil: eigene Farb-Bilder aus assets/profil, die verlangt wurden, aber fehlen oder unlesbar sind.
    if (!profilGrafikFehlende().empty()) {
        std::string namen;
        for (const std::string& n : profilGrafikFehlende()) namen += (namen.empty() ? "" : ", ") + n;
        protokoll.zeile("FEHLENDE PROFIL-GRAFIK (keine lesbare Datei in assets/profil): %s", namen.c_str());
    } else {
        protokoll.zeile("Profil: keins fehlt");
    }
    if (updateNeustartGewuenscht) {
        sichereEinstellungen();
        if (koop.aktiv()) koop.trenne();
        protokoll.zeile("Update-Neustart angefordert: schließe Spiel und starte Milly.exe neu.");
    }
}

} // namespace milly::haupt_intern
