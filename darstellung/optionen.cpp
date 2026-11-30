#include "darstellung/optionen.h"

#include "kern/fortschritt.h"

#include <cstdio>
#include <cstdlib>

namespace milly {

namespace {

bool leseGroesse(const std::string& text, int* breite, int* hoehe) {
    int b = 0, h = 0;
    if (std::sscanf(text.c_str(), "%dx%d", &b, &h) != 2 || b <= 0 || h <= 0) return false;
    *breite = b;
    *hoehe = h;
    return true;
}

} // namespace

const char* hilfeText() {
    return "Milly - Startoptionen\n"
           "  --szene probe|belastung|spiel|schiessstand|wellen   welche Szene (Standard: probe)\n"
           "  --bau TEXT                  Loadout fuer diesen Lauf (M4), z. B.\n"
           "                              primaer=mp;taktisch=rauch;mp:optik=holo;pistole:muendung=schalldaempfer\n"
           "                              Ein alter Bau-Text wie optik=rotpunkt,muendung=schalldaempfer gilt fuer das Sturmgewehr.\n"
           "                              (\"-\" = nackte Waffen; ohne --bau gilt das zuletzt benutzte Loadout)\n"
           "  --bauten DATEI              gespeicherte Loadouts (Standard: bauten.toml)\n"
           "  --fortschritt DATEI         Spielstand (Standard beim normalen Spielen: spielstand.toml;\n"
           "                              Testlaeufe lesen und schreiben ihn nur mit dieser Option)\n"
           "  --sandkasten                alle Waffen, Teile und Perks frei; nichts wird gespeichert\n"
           "  --heute JJJJ-MM-TT          dieses Datum fuer die taeglichen Aufgaben (fuer Tests)\n"
           "  --werte ORDNER              Ordner mit den Werte-Dateien (Standard: werte)\n"
           "  --einstellungen DATEI       Einstellungen des Spielers (Standard: einstellungen.toml;\n"
           "                              ausdruecklich angegeben gilt die Datei auch in Testlaeufen)\n"
           "  --saat N                    Zufalls-Saat (Standard: 1 in Testlaeufen, sonst aus der Uhrzeit)\n"
           "  --ausgabe ORDNER            wohin Screenshots, Messwerte und Protokoll kommen\n"
           "  --vollbild                  ganzer Bildschirm\n"
           "  --fenster BxH               Fenstergroesse (Standard: 1600x900)\n"
           "  --versteckt                 Fenster nicht anzeigen (fuer automatische Tests)\n"
           "  --aufloesung BxH            Bildgroesse (Standard: wie das Fenster)\n"
           "  --kantenglaettung N         MSAA-Stufe (1 = aus, 2, 4; Standard: 4)\n"
           "  --schatten N                Aufloesung der Schattenkarte (1024, 2048, 4096; Standard: 2048)\n"
           "  --grafik STUFE              Grafikstufe: niedrig, mittel, hoch, ultra (M5b)\n"
           "  --stimmung ART              Stimmung: standard, nachmittag, bedeckt, daemmerung (M5b)\n"
           "  --vsync                     Vsync einschalten\n"
           "  --fps-limit N               Bildrate begrenzen (0 = unbegrenzt)\n"
           "  --stumm                     kein Sound\n"
           "  --lautstaerke X             Lautstaerke 0 bis 1 (0 = alle Klaenge laufen, aber unhoerbar)\n"
           "  --schnell                   ein Takt pro Bild, ohne auf die Uhr zu warten\n"
           "  --aufnehmen                 Eingaben mitschreiben (aufnahme.txt im Ausgabe-Ordner)\n"
           "  --abspielen DATEI           aufgenommene Eingaben abspielen\n"
           "  --screenshot-takt N         bei Takt N einen Screenshot speichern\n"
           "  --ende-takt N               bei Takt N beenden\n"
           "  --dauer SEKUNDEN            nach dieser Zeit beenden\n"
           "  --messen                    Bildzeiten mitschreiben und auswerten\n"
           "  --test-menue                Einstellungsmenue und Debug-Anzeige oeffnen und als Bild speichern\n"
           "  --test-kamera x,y,z,g,n     freie Kamera fuer Screenshots (Ort in Metern, Gier und Neigung in Grad)\n"
           "  --test-werkbank [SLOT]      Werkbank oeffnen und als Bild speichern (z. B. --test-werkbank muendung);\n"
           "                              mit --versteckt nur die Waffe der Werkbank, ohne Menue\n"
           "  --test-werkbank-orte        schreibt die anklickbaren Stellen der Werkbank nach werkbank_orte.txt\n"
           "  --test-werkbank-waffe W     die Werkbank zeigt diese Waffe (sturmgewehr, mp, schrotflinte, pistole,\n"
           "                              scharfschuetze)\n"
           "  --test-werkbank-slot SLOT   waehlt einen Slot in der Werkbank (z. B. optik, muendung, kosmetik, anhaenger)\n"
           "  --test-werkbank-platz P     Waffen-Wechsler-Platz (primaer, sekundaer, spezial)\n"
           "  --test-werkbank-loadout     die Werkbank oeffnet im Loadout-Hauptmenue\n"
           "  --test-werkbank-praxis      oeffnet in der Umbau-Ansicht die Details-Spalte (Taste 1)\n"
           "  --test-werkbank-ui-aus      startet die Werkbank mit ausgeblendetem UI (Taste H)\n"
           "  --test-killserien-auswahl P im Loadout-Hauptmenue die Kill-Serien-Auswahl fuer Platz P (1..3) aufklappen\n"
           "  --test-werkbank-vorschau T  simuliert Maus-Vorschau fuer Teil T im gewaehlten Slot\n"
           "  --test-werkbank-zufall [S]  wendet beim Oeffnen der Werkbank einen Zufalls-Bau (Saat S) an\n"
           "  --test-waffe-pruefbank      rendert 7 Pruefbank-Ansichten (Links, Leer, Rechts, Oben, Unten, Vorne, Schraeg)\n"
           "                              samt pruefbank_meta.json (fuer werkzeuge/waffe_pruefen.py)\n"
           "  --test-einblendung          Beispiel-Einblendungen (Levelaufstieg, Aufgabe ...) zu Beginn zeigen\n"
           "  --test-auswertung           die Auswertung am Rundenende sofort zeigen und als Bild speichern\n"
           "  --test-tasten ZAHL          diese Tasten gelten als gedrueckt (256 = zielen, 32 = ducken, 128 = feuern)\n"
           "  --test-tasten-danach ZAHL   bei --test-bild koop_runde zusaetzlich 0,8 s nach Rundenstart gedrueckt\n"
           "  --test-blick g,n            fester Blick in Grad (Gier, Neigung)\n"
           "  --test-ort x,y,z            stellt den Spieler an diesen Ort\n"
           "  --test-ohne-anzeige         keine Anzeigen ueber dem Bild (nur Welt und Waffe)\n"
           "  --test-ohne-effekte         Einschussloecher, Staub, Funken und Huelsen nicht zeichnen\n"
           "  --test-formen               zeigt alle sechs Grundformen (Quader, Zylinder, Keil, Fase, Kegel, Kegelstumpf)\n"
           "  --test-scoreboard           die Uebersicht (Tab) ist in jedem Bild offen (M5d, Schritt 16)\n"
           "  --test-klangprobe          oeffnet sofort die Klangprobe-Seite (Alt vs. Neu, M5c)\n"
           "  --test-hall X               fester Hall-Anteil 0 bis 1 fuer Messungen (M5c)\n"
           "  --test-gegner               Wellen-Modus ohne Wellen: Soldat, Stuermer und Gepanzerter stehen vor dem Spieler\n"
           "  --test-gegner-neu           wie --test-gegner, aber Juggernaut, Infiltrator, Grenadier und Sniper\n"
           "  --test-bosse                wie --test-gegner, aber Pyromane, Phantom, Techniker (+ Drohne) & 2 Sentry Guns\n"
           "  --test-boss-effekt ART      setzt Boss-HUD-Effekt fuer Pruefbilder: emp, betaebt, sentry oder alle\n"
           "  --test-vex                  Wellen-Modus mit Endboss Kommandant VEX direkt im Sichtfeld (Spieler unverwundbar)\n"
           "  --test-vex-phase N          Startphase fuer --test-vex: 1, 2 oder 3 (Standard: 1)\n"
           "  --test-vex-effekt NAME      VEX-Effekt fuer Pruefbilder: landung, laser, moerser, raketen, stromausfall,\n"
           "                              schild, napalm, sprung, leibwaechter, buff oder alle\n"
           "  --test-letzte-gegner        Wellen-Modus mit genau 3 Gegnern (1 im Bild, 2 ausserhalb) fuer Pfeil-Testbilder\n"
           "  --test-sniper-abstand X     dabei steht der Sniper X Meter vor dem Spieler (Standard: 7)\n"
           "  --test-gegner-mitte N       dabei steht Gegner N genau vor dem Fadenkreuz (0 = Juggernaut ... 3 = Sniper)\n"
           "  --test-rauch x,y,z          eine Rauchwolke an diesen Ort setzen (Wellen-Modus)\n"
           "  --test-panzerung X          Panzerung des Spielers zu Beginn (Wellen-Modus, fuer Testbilder)\n"
           "  --aufwaermen SEKUNDEN       Zeit, die bei der Messung nicht zaehlt (Standard: 5)\n"
           "Werkzeuge:\n"
           "  --erzeuge-aufnahme DATEI [--takte N]   kuenstliche Aufnahme (Bot) erzeugen\n"
           "  --vergleiche A.png B.png               zwei Screenshots vergleichen\n"
           "  --klaenge-schreiben ORDNER             die im Code erzeugten Anzeige-Toene als WAV-Dateien schreiben\n"
           "  --symbol-bilder ORDNER                 das Programm-Symbol (assets/milly.svg) in sieben Groessen als PNG schreiben\n"
           "  --pruefe-waffen [KENNUNG|alle]         prueft 3D-Waffenmodelle (Zusammenhang, Z-Fighting, Attachments, Haltungen, Skins)\n"
           "Rahmen (M5d, Schritt 17):\n"
           "  --test-bild erster_start               der Schritt beim ersten Start (Empfindlichkeit, Sichtfeld, Name)\n"
           "  --test-bild alt_tab                    mitten in der Runde verliert das Fenster den Vordergrund: Die Pause geht auf\n"
           "  --test-fokus-weg S                     ab S Sekunden gilt das Fenster als nicht mehr im Vordergrund (wie Alt-Tab)\n"
           "  --test-bild update                     das Ladebild, wie es beim Laden eines Updates aussieht\n"
           "Selbst-Updater (M5d, Schritt 17; laeuft von selbst nur in einem Paket fuer Freunde, mit Milly.exe):\n"
           "  --update-pruefen                       den Updater auch in einem Testlauf laufen lassen\n"
           "  --kein-update                          nie nach Updates fragen\n"
           "  --update-schluessel-erzeugen DATEI     Schluesselpaar erzeugen (geheim: DATEI; oeffentlich: --update-kopf DATEI)\n"
           "  --update-paket ORDNER --update-schluessel DATEI --update-stand N [--update-version TEXT]\n"
           "                                         Spielordner zum Paket machen: Liste schreiben und unterschreiben\n"
           "  --test-absturz                         kurz nach dem Start absichtlich abstuerzen (Probe fuer den Absturzbericht)\n"
           "  --test-freeze                          kurz nach dem Start absichtlich haengen (Probe fuer den Freeze-Waechter)\n"
           "  --diagnose-url URL                     API-Adresse fuer anonyme Diagnoseberichte (Standard: Konto-API)\n"
           "  --kein-diagnose-upload                 sendet keine Diagnoseberichte uebers Netz\n"
           "  --sende-diagnose ORDNER                sendet gespeicherte Berichte aus ORDNER und beendet sich\n"
           "Hauptmenue und Pause (M5d):\n"
           "  --hauptmenue                           im Hauptmenue starten (so startet \"Milly starten.bat\")\n"
           "  --esc-beendet                          Esc beendet das Spiel sofort (wie vor M5d; fuer alte Eingabe-Tests)\n"
           "  --test-bild NAME                       Menue oeffnen und das Fenster als Bild speichern:\n"
           "                                         hauptmenue, spielen, pause, frage, werkbank, loadout,\n"
           "                                         fortschritt, fortschritt_waffen, statistik (die drei Reiter des\n"
           "                                         Fortschritt-Menues; --test-werkbank-waffe waehlt dort die Waffe),\n"
           "                                         pause_fortschritt (das Fortschritt-Menue aus der Pause geoeffnet),\n"
           "                                         einstellungen, auswertung, koop, lobby (geht auch mit --versteckt;\n"
           "                                         lobby braucht --server ADRESSE, dort tritt das Spiel dann bei;\n"
           "                                         koop_runde: wie lobby, startet aber die Runde, sobald ein zweiter\n"
           "                                         Spieler da ist, und schaut ihn an (Bild fruehestens 2,5 s nach dem Start);\n"
           "                                         koop_online: der Koop-Reiter wie angemeldet, mit zwei ausgedachten\n"
           "                                         Online-Raeumen (ohne Konto und ohne Netz);\n"
           "                                         fahrt = acht Bilder der Kamerafahrt vom Hauptmenue zur Werkbank;\n"
           "                                         ladebild = das Bild, das beim Start im Fenster steht)\n"
           "  --test-ablauf NAME                     fester Ablauf durch die Menues ohne Eingaben: sandkasten, schiessstand,\n"
           "                                         sandkasten_beenden (das Spiel mitten im Sandkasten beenden)\n"
           "                                         (braucht --fortschritt, --bauten und --einstellungen: Dort wird gespeichert)\n"
           "  --test-bild-nach S                     so viele Sekunden nach dem Start wird das Testbild gespeichert (1.6)\n"
           "  --test-profil-drehung GRAD             dreht die Figur der Profil-Seite im Testbild (180 = von hinten)\n"
           "  --test-schrift N, --test-akzent N      Schrift-Kandidat bzw. Akzentfarbe (0 bis 2) fuer diesen Lauf\n"
           "Koop-Multiplayer:\n"
           "  --koop                                 Koop-Verbindungsmenue oeffnen\n"
           "  --server ADRESSE [--port N] [--name X] direkt mit diesem Koop-Server verbinden\n";
}

std::optional<Optionen> leseOptionen(int argc, char** argv, std::string* fehler) {
    Optionen o;
    auto scheitere = [&](const std::string& text) -> std::optional<Optionen> {
        if (fehler) *fehler = text;
        return std::nullopt;
    };

    for (int i = 1; i < argc; ++i) {
        const std::string name = argv[i];
        auto wert = [&]() -> const char* { return (i + 1 < argc) ? argv[++i] : nullptr; };
        auto brauchtWert = [&](const char*& ziel) {
            ziel = wert();
            return ziel != nullptr;
        };
        const char* w = nullptr;

        if (name == "--hilfe" || name == "--help" || name == "-h") {
            o.aufgabe = Optionen::Aufgabe::Hilfe;
        } else if (name == "--szene") {
            if (!brauchtWert(w)) return scheitere("--szene braucht einen Namen.");
            o.szene = w;
        } else if (name == "--saat") {
            if (!brauchtWert(w)) return scheitere("--saat braucht eine Zahl.");
            o.saat = std::strtoull(w, nullptr, 10);
            o.saatGesetzt = true;
        } else if (name == "--werte") {
            if (!brauchtWert(w)) return scheitere("--werte braucht einen Ordner.");
            o.werteOrdner = w;
        } else if (name == "--einstellungen") {
            if (!brauchtWert(w)) return scheitere("--einstellungen braucht eine Datei.");
            o.einstellungsDatei = w;
            o.einstellungenGesetzt = true;
        } else if (name == "--ausgabe") {
            if (!brauchtWert(w)) return scheitere("--ausgabe braucht einen Ordner.");
            o.ausgabe = w;
        } else if (name == "--vollbild") {
            o.vollbild = true;
        } else if (name == "--versteckt") {
            o.versteckt = true;
        } else if (name == "--fenster") {
            if (!brauchtWert(w) || !leseGroesse(w, &o.fensterBreite, &o.fensterHoehe))
                return scheitere("--fenster braucht eine Groesse wie 1600x900.");
            o.fensterGesetzt = true;
        } else if (name == "--aufloesung") {
            if (!brauchtWert(w) || !leseGroesse(w, &o.bildBreite, &o.bildHoehe))
                return scheitere("--aufloesung braucht eine Groesse wie 2560x1440.");
        } else if (name == "--kantenglaettung") {
            if (!brauchtWert(w)) return scheitere("--kantenglaettung braucht eine Zahl.");
            o.kantenglaettung = std::atoi(w);
            o.kantenglaettungGesetzt = true;
        } else if (name == "--schatten") {
            if (!brauchtWert(w)) return scheitere("--schatten braucht eine Zahl.");
            o.schattenAufloesung = std::atoi(w);
            o.schattenGesetzt = true;
        } else if (name == "--grafik") {
            if (!brauchtWert(w)) return scheitere("--grafik braucht eine Stufe (niedrig, mittel, hoch, ultra).");
            const std::string stufe = w;
            if (stufe == "niedrig") o.grafikStufe = 0;
            else if (stufe == "mittel") o.grafikStufe = 1;
            else if (stufe == "hoch") o.grafikStufe = 2;
            else if (stufe == "ultra") o.grafikStufe = 3;
            else return scheitere("Unbekannte Grafikstufe: " + stufe + " (erlaubt: niedrig, mittel, hoch, ultra).");
        } else if (name == "--stimmung") {
            if (!brauchtWert(w)) return scheitere("--stimmung braucht einen Namen (standard, nachmittag, bedeckt, daemmerung).");
            o.stimmung = w;
        } else if (name == "--vsync") {
            o.vsync = true;
        } else if (name == "--fps-limit") {
            if (!brauchtWert(w)) return scheitere("--fps-limit braucht eine Zahl.");
            o.fpsLimit = std::atoi(w);
            o.fpsLimitGesetzt = true;
        } else if (name == "--stumm") {
            o.stumm = true;
        } else if (name == "--lautstaerke") {
            if (!brauchtWert(w)) return scheitere("--lautstaerke braucht eine Zahl von 0 bis 1.");
            o.lautstaerke = static_cast<float>(std::atof(w));
        } else if (name == "--hauptmenue") {
            o.hauptmenue = true;
            o.szene = "wellen";
        } else if (name == "--esc-beendet") {
            o.escBeendet = true;
        } else if (name == "--test-bild") {
            if (!brauchtWert(w)) return scheitere("--test-bild braucht einen Namen (hauptmenue, pause, frage).");
            o.testBild = w;
            static const char* const ERLAUBT[] = {
                "hauptmenue", "spielen", "pause", "frage", "werkbank", "loadout",
                "werkbank_wechsler", "werkbank_umbau", "werkbank_skins", "fortschritt",
                "einstellungen", "einstellungen_steuerung", "einstellungen_bild", "einstellungen_ton",
                "einstellungen_anzeige", "einstellungen_konflikt", "einstellungen_standard", "rueckkehr",
                "auswertung", "auswertung_koop", "koop", "koop_online", "lobby", "koop_runde", "fahrt", "ladebild", "symbole", "statistik", "fortschritt_waffen",
                "pause_fortschritt", "erster_start", "alt_tab", "update", "konto", "sandkasten",
                "hauptmenue_online", "profil", "profil_banner", "profil_skin", "profil_accessoires"};
            bool bekannt = false;
            for (const char* e : ERLAUBT) bekannt = bekannt || o.testBild == e;
            if (!bekannt) {
                return scheitere("Unbekanntes Testbild: " + o.testBild +
                                 " (erlaubt: hauptmenue, spielen, pause, pause_fortschritt, frage, werkbank, loadout, "
                                 "werkbank_wechsler, werkbank_umbau, werkbank_skins, fortschritt, fortschritt_waffen, "
                                 "einstellungen[_steuerung|_bild|_ton|_anzeige|_konflikt|_standard], rueckkehr, "
                                 "auswertung, auswertung_koop, koop, koop_online, lobby, koop_runde, fahrt, ladebild, symbole, statistik, erster_start, alt_tab, "
                                 "update, sandkasten, hauptmenue_online, profil[_banner|_skin|_accessoires]).");
            }
            // Pause, Auswertung und Sandkasten-Menü liegen über einer Runde, alles andere über dem Hauptmenü.
            if (o.testBild == "auswertung") o.testAuswertung = true;
            else if (o.testBild == "auswertung_koop") {
                o.testAuswertung = true;
                o.testAuswertungKoop = true;
            }
            else if (o.testBild == "alt_tab") o.testFokusWeg = 0.8; // mitten in der Runde „Alt-Tab“: Die Pause muss aufgehen
            else if (o.testBild == "sandkasten") o.sandkasten = true;
            else if (o.testBild != "pause" && o.testBild != "pause_fortschritt") o.hauptmenue = true;
            o.szene = "wellen";
        } else if (name == "--test-ablauf") {
            if (!brauchtWert(w)) return scheitere("--test-ablauf braucht einen Namen (sandkasten, schiessstand).");
            o.testAblauf = w;
            if (o.testAblauf != "sandkasten" && o.testAblauf != "schiessstand" && o.testAblauf != "sandkasten_beenden" &&
                o.testAblauf != "werkbank_test") {
                return scheitere("Unbekannter Ablauf: " + o.testAblauf + " (erlaubt: sandkasten, schiessstand, sandkasten_beenden, werkbank_test).");
            }
            o.hauptmenue = true;
            o.szene = "wellen";
        } else if (name == "--test-bild-nach") {
            if (!brauchtWert(w)) return scheitere("--test-bild-nach braucht eine Zahl in Sekunden.");
            o.testBildNach = std::max(0.2, std::atof(w));
        } else if (name == "--test-profil-drehung") {
            if (!brauchtWert(w)) return scheitere("--test-profil-drehung braucht eine Zahl in Grad.");
            o.testProfilDrehung = static_cast<float>(std::atof(w));
        } else if (name == "--test-schrift") {
            if (!brauchtWert(w)) return scheitere("--test-schrift braucht eine Zahl von 0 bis 2.");
            o.testSchrift = std::atoi(w);
        } else if (name == "--test-akzent") {
            if (!brauchtWert(w)) return scheitere("--test-akzent braucht eine Zahl von 0 bis 2.");
            o.testAkzent = std::atoi(w);
        } else if (name == "--koop") {
            o.koop = true;
            o.szene = "wellen";
        } else if (name == "--server") {
            if (!brauchtWert(w)) return scheitere("--server braucht eine IP oder Adresse.");
            o.koop = true;
            o.szene = "wellen";
            o.koopServer = w;
        } else if (name == "--port") {
            if (!brauchtWert(w)) return scheitere("--port braucht eine Zahl.");
            o.koopPort = std::atoi(w);
        } else if (name == "--name") {
            if (!brauchtWert(w)) return scheitere("--name braucht einen Spielernamen.");
            o.koopName = w;
        } else if (name == "--schnell") {
            o.schnell = true;
        } else if (name == "--aufnehmen") {
            o.aufnehmen = true;
        } else if (name == "--abspielen") {
            if (!brauchtWert(w)) return scheitere("--abspielen braucht eine Datei.");
            o.abspielen = w;
        } else if (name == "--screenshot-takt") {
            if (!brauchtWert(w)) return scheitere("--screenshot-takt braucht eine Zahl.");
            o.screenshotTakt = std::atoll(w);
        } else if (name == "--ende-takt") {
            if (!brauchtWert(w)) return scheitere("--ende-takt braucht eine Zahl.");
            o.endeTakt = std::atoll(w);
        } else if (name == "--dauer") {
            if (!brauchtWert(w)) return scheitere("--dauer braucht eine Zahl.");
            o.dauer = std::atof(w);
        } else if (name == "--messen") {
            o.messen = true;
        } else if (name == "--test-menue") {
            o.testMenue = true;
        } else if (name == "--test-werkbank") {
            o.testWerkbank = true;
            if (i + 1 < argc && argv[i + 1][0] != '-') o.testSlot = argv[++i];
        } else if (name == "--test-werkbank-slot") {
            if (!brauchtWert(w)) return scheitere("--test-werkbank-slot braucht einen Slot-Namen (z. B. optik, muendung, kosmetik, anhaenger).");
            o.testSlot = w;
        } else if (name == "--test-werkbank-platz") {
            if (!brauchtWert(w)) return scheitere("--test-werkbank-platz braucht 0/primaer, 1/sekundaer oder 2/spezial.");
            const std::string p = w;
            if (p == "0" || p == "primaer") o.testWerkbankPlatz = 0;
            else if (p == "1" || p == "sekundaer" || p == "pistole") o.testWerkbankPlatz = 1;
            else if (p == "2" || p == "spezial") o.testWerkbankPlatz = 2;
            else return scheitere("Unbekannter Werkbank-Platz: " + p + " (erlaubt: primaer, sekundaer, spezial).");
        } else if (name == "--test-werkbank-orte") {
            o.testWerkbankOrte = true;
        } else if (name == "--test-werkbank-loadout") {
            o.testWerkbankLoadout = true;
        } else if (name == "--test-werkbank-praxis") {
            o.testWerkbankPraxis = true;
        } else if (name == "--test-werkbank-ui-aus") {
            o.testWerkbankUiAus = true;
        } else if (name == "--test-killserien-auswahl") {
            if (!brauchtWert(w)) return scheitere("--test-killserien-auswahl braucht den Platz 1, 2 oder 3.");
            const int p = std::atoi(w);
            if (p < 1 || p > 3) return scheitere("--test-killserien-auswahl: Platz 1, 2 oder 3.");
            o.testKillserienAuswahl = p - 1;
        } else if (name == "--test-werkbank-vorschau") {
            if (!brauchtWert(w)) return scheitere("--test-werkbank-vorschau braucht eine Teil-Kennung (oder - fuer leer).");
            o.testWerkbankVorschau = w;
        } else if (name == "--test-werkbank-zufall") {
            o.testWerkbankZufall = true;
            if (i + 1 < argc && argv[i + 1][0] != '-') o.testWerkbankZufallSaat = std::strtoull(argv[++i], nullptr, 10);
        } else if (name == "--test-auswertung") {
            o.testAuswertung = true;
        } else if (name == "--test-auswertung-koop") {
            o.testAuswertung = true;
            o.testAuswertungKoop = true;
        } else if (name == "--test-wellen-risiko") {
            o.testWellenRisiko = 1;
            if (i + 1 < argc && argv[i + 1][0] != '-') o.testWellenRisiko = std::max(1, std::atoi(argv[++i]));
        } else if (name == "--test-stromausfall") {
            o.testStromausfall = true;
        } else if (name == "--test-moerser-ziel") {
            o.testMoerserZiel = true;
        } else if (name == "--test-einblendung") {
            o.testEinblendung = true;
        } else if (name == "--fortschritt") {
            if (!brauchtWert(w)) return scheitere("--fortschritt braucht eine Datei.");
            o.fortschrittDatei = w;
            o.fortschrittGesetzt = true;
        } else if (name == "--sandkasten") {
            o.sandkasten = true;
        } else if (name == "--heute") {
            int jahr = 0, monat = 0, tag = 0;
            if (!brauchtWert(w) || std::sscanf(w, "%d-%d-%d", &jahr, &monat, &tag) != 3 || monat < 1 || monat > 12 ||
                tag < 1 || tag > 31) {
                return scheitere("--heute braucht ein Datum wie 2026-11-21.");
            }
            o.heuteTag = tagNummer(jahr, monat, tag);
        } else if (name == "--test-werkbank-waffe") {
            if (!brauchtWert(w)) return scheitere("--test-werkbank-waffe braucht eine Waffe (sturmgewehr, mp, schrotflinte, pistole, scharfschuetze).");
            o.testWerkbankWaffe = w;
        } else if (name == "--test-ohne-anzeige") {
            o.testOhneAnzeige = true;
        } else if (name == "--test-ohne-effekte") {
            o.testOhneEffekte = true;
        } else if (name == "--test-formen") {
            o.testFormen = true;
        } else if (name == "--test-waffenform") {
            if (!brauchtWert(w)) return scheitere("--test-waffenform braucht 1 (mit Waffe) oder 2 (ohne Waffe).");
            o.testWaffenform = std::atoi(w);
        } else if (name == "--test-waffe-pruefbank") {
            o.testWaffePruefbank = true;
        } else if (name == "--pruefe-waffen") {
            o.aufgabe = Optionen::Aufgabe::PruefeWaffen;
            if (i + 1 < argc && argv[i + 1][0] != '-') {
                o.pruefeWaffenFilter = argv[++i];
            }
        } else if (name == "--test-viele-waffen") {
            o.testVieleWaffen = true;
        } else if (name == "--test-scoreboard") {
            o.testScoreboard = true;
        } else if (name == "--test-klangprobe") {
            o.testKlangprobe = true;
        } else if (name == "--test-hall") {
            if (!brauchtWert(w)) return scheitere("--test-hall braucht eine Zahl von 0 bis 1.");
            o.testHall = static_cast<float>(std::atof(w));
        } else if (name == "--test-gegner") {
            o.testGegner = true;
        } else if (name == "--test-gegner-neu") {
            o.testGegnerNeu = true;
        } else if (name == "--test-bosse") {
            o.testBosse = true;
        } else if (name == "--test-boss-effekt") {
            if (!brauchtWert(w)) return scheitere("--test-boss-effekt braucht emp, betaebt, sentry oder alle.");
            o.testBossEffekt = w;
            if (o.testBossEffekt != "emp" && o.testBossEffekt != "betaebt" && o.testBossEffekt != "sentry" &&
                o.testBossEffekt != "alle") {
                return scheitere("Unbekannter Boss-Effekt: " + o.testBossEffekt + " (erlaubt: emp, betaebt, sentry, alle).");
            }
        } else if (name == "--test-vex") {
            o.testVex = true;
        } else if (name == "--test-vex-phase") {
            if (!brauchtWert(w)) return scheitere("--test-vex-phase braucht 1, 2 oder 3.");
            char* endePtr = nullptr;
            const long p = std::strtol(w, &endePtr, 10);
            if (!endePtr || *endePtr != '\0' || p < 1 || p > 3) {
                return scheitere("Ungueltige VEX-Phase: " + std::string(w) + " (erlaubt: 1, 2, 3).");
            }
            o.testVexPhase = static_cast<int>(p);
        } else if (name == "--test-vex-effekt") {
            if (!brauchtWert(w)) {
                return scheitere("--test-vex-effekt braucht landung, laser, moerser, raketen, stromausfall, schild, "
                                 "napalm, sprung, leibwaechter, buff oder alle.");
            }
            o.testVexEffekt = w;
            static const char* const ERLAUBT_VEX[] = {
                "landung", "laser", "moerser", "raketen", "stromausfall",
                "schild", "napalm", "sprung", "leibwaechter", "buff", "alle"};
            bool erlaubt = false;
            for (const char* e : ERLAUBT_VEX) erlaubt = erlaubt || o.testVexEffekt == e;
            if (!erlaubt) {
                return scheitere("Unbekannter VEX-Effekt: " + o.testVexEffekt +
                                 " (erlaubt: landung, laser, moerser, raketen, stromausfall, schild, napalm, sprung, "
                                 "leibwaechter, buff, alle).");
            }
        } else if (name == "--test-letzte-gegner") {
            o.testLetzteGegner = true;
        } else if (name == "--test-sniper-abstand") {
            if (!brauchtWert(w)) return scheitere("--test-sniper-abstand braucht eine Zahl (Meter).");
            o.testSniperAbstand = static_cast<float>(std::atof(w));
        } else if (name == "--test-gegner-mitte") {
            if (!brauchtWert(w)) return scheitere("--test-gegner-mitte braucht eine Zahl von 0 bis 3.");
            o.testGegnerMitte = std::atoi(w);
        } else if (name == "--test-panzerung") {
            if (!brauchtWert(w)) return scheitere("--test-panzerung braucht eine Zahl.");
            o.testPanzerung = static_cast<float>(std::atof(w));
        } else if (name == "--test-rauch") {
            if (!brauchtWert(w) || std::sscanf(w, "%f,%f,%f", &o.testRauch[0], &o.testRauch[1], &o.testRauch[2]) != 3) {
                return scheitere("--test-rauch braucht x,y,z.");
            }
            o.testRauchGesetzt = true;
        } else if (name == "--test-tasten") {
            if (!brauchtWert(w)) return scheitere("--test-tasten braucht eine Zahl.");
            o.testTasten = static_cast<std::uint32_t>(std::strtoul(w, nullptr, 10));
        } else if (name == "--test-tasten-danach") {
            if (!brauchtWert(w)) return scheitere("--test-tasten-danach braucht eine Zahl.");
            o.testTastenDanach = static_cast<std::uint32_t>(std::strtoul(w, nullptr, 10));
        } else if (name == "--test-taste-code") {
            if (!brauchtWert(w)) return scheitere("--test-taste-code braucht eine Zahl.");
            o.testGedruecktCode = std::atoi(w);
        } else if (name == "--test-blick") {
            if (!brauchtWert(w) || std::sscanf(w, "%f,%f", &o.testBlickGier, &o.testBlickNeigung) != 2)
                return scheitere("--test-blick braucht zwei Zahlen: gier,neigung (in Grad).");
            o.testBlick = true;
        } else if (name == "--test-ort") {
            if (!brauchtWert(w) || std::sscanf(w, "%f,%f,%f", &o.testOrt[0], &o.testOrt[1], &o.testOrt[2]) != 3)
                return scheitere("--test-ort braucht drei Zahlen: x,y,z.");
            o.testOrtGesetzt = true;
        } else if (name == "--bau") {
            if (!brauchtWert(w)) return scheitere("--bau braucht einen Text wie optik=rotpunkt oder - (nackte Waffe).");
            o.bau = w;
            o.bauGesetzt = true;
        } else if (name == "--bauten") {
            if (!brauchtWert(w)) return scheitere("--bauten braucht eine Datei.");
            o.bautenDatei = w;
            o.bautenGesetzt = true;
        } else if (name == "--test-kamera") {
            if (!brauchtWert(w) || std::sscanf(w, "%f,%f,%f,%f,%f", &o.testKameraOrt[0], &o.testKameraOrt[1],
                                               &o.testKameraOrt[2], &o.testKameraGier, &o.testKameraNeigung) != 5)
                return scheitere("--test-kamera braucht fuenf Zahlen: x,y,z,gier,neigung (Winkel in Grad).");
            o.testKamera = true;
        } else if (name == "--aufwaermen") {
            if (!brauchtWert(w)) return scheitere("--aufwaermen braucht eine Zahl.");
            o.aufwaermen = std::atof(w);
        } else if (name == "--erzeuge-aufnahme") {
            if (!brauchtWert(w)) return scheitere("--erzeuge-aufnahme braucht eine Datei.");
            o.aufgabe = Optionen::Aufgabe::ErzeugeAufnahme;
            o.aufnahmeDatei = w;
        } else if (name == "--takte") {
            if (!brauchtWert(w)) return scheitere("--takte braucht eine Zahl.");
            o.aufnahmeTakte = std::atoi(w);
        } else if (name == "--vergleiche") {
            const char* a = wert();
            const char* b = wert();
            if (!a || !b) return scheitere("--vergleiche braucht zwei Bilddateien.");
            o.aufgabe = Optionen::Aufgabe::VergleicheBilder;
            o.bildA = a;
            o.bildB = b;
        } else if (name == "--klaenge-schreiben") {
            if (!brauchtWert(w)) return scheitere("--klaenge-schreiben braucht einen Ordner.");
            o.aufgabe = Optionen::Aufgabe::KlaengeSchreiben;
            o.klangOrdner = w;
        } else if (name == "--symbol-bilder") {
            if (!brauchtWert(w)) return scheitere("--symbol-bilder braucht einen Ordner.");
            o.aufgabe = Optionen::Aufgabe::SymbolBilder;
            o.klangOrdner = w;
        } else if (name == "--test-fokus-weg") {
            if (!brauchtWert(w)) return scheitere("--test-fokus-weg braucht eine Zahl in Sekunden.");
            o.testFokusWeg = std::atof(w);
        } else if (name == "--update-pruefen") {
            o.updatePruefen = true;
        } else if (name == "--kein-update") {
            o.keinUpdate = true;
        } else if (name == "--nach-update") {
            o.nachUpdate = true;
        } else if (name == "--warte-pid") {
            if (!brauchtWert(w)) return scheitere("--warte-pid braucht eine Prozess-ID.");
            o.wartePid = static_cast<std::uint32_t>(std::strtoul(w, nullptr, 10));
        } else if (name == "--update-schluessel-erzeugen") {
            if (!brauchtWert(w)) return scheitere("--update-schluessel-erzeugen braucht eine Datei.");
            o.aufgabe = Optionen::Aufgabe::UpdateSchluessel;
            o.updateSchluessel = w;
        } else if (name == "--update-kopf") {
            if (!brauchtWert(w)) return scheitere("--update-kopf braucht eine Datei.");
            o.updateKopf = w;
        } else if (name == "--update-paket") {
            if (!brauchtWert(w)) return scheitere("--update-paket braucht einen Ordner.");
            o.aufgabe = Optionen::Aufgabe::UpdatePaket;
            o.updateOrdner = w;
        } else if (name == "--update-schluessel") {
            if (!brauchtWert(w)) return scheitere("--update-schluessel braucht eine Datei.");
            o.updateSchluessel = w;
        } else if (name == "--update-stand") {
            if (!brauchtWert(w)) return scheitere("--update-stand braucht eine Zahl.");
            o.updateStand = std::strtoull(w, nullptr, 10);
        } else if (name == "--update-version") {
            if (!brauchtWert(w)) return scheitere("--update-version braucht einen Text.");
            o.updateVersion = w;
        } else if (name == "--sprache") {
            if (!brauchtWert(w)) return scheitere("--sprache braucht eine Datei.");
            o.spracheDatei = (std::string(w) == "de" || std::string(w) == "en") ? "assets/sprachen/" + std::string(w) + ".toml" : std::string(w);
        } else if (name == "--test-absturz") {
            o.testAbsturz = true;
        } else if (name == "--test-freeze") {
            o.testFreeze = true;
        } else if (name == "--sende-diagnose") {
            if (!brauchtWert(w)) return scheitere("--sende-diagnose braucht einen Ordner.");
            o.aufgabe = Optionen::Aufgabe::SendeDiagnose;
            o.diagnoseOrdner = w;
        } else if (name == "--diagnose-url") {
            if (!brauchtWert(w)) return scheitere("--diagnose-url braucht eine URL.");
            o.diagnoseUrl = w;
        } else if (name == "--kein-diagnose-upload") {
            o.keinDiagnoseUpload = true;
        } else {
            return scheitere("Unbekannte Startoption: " + name);
        }
    }

    if (o.kantenglaettung < 1) o.kantenglaettung = 1;
    if (o.schattenAufloesung < 256) o.schattenAufloesung = 256;
    return o;
}

} // namespace milly
