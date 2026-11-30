// Startoptionen des Spiels (Testmodus, PLAN.md Abschnitt 9).
#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace milly {

struct Optionen {
    // Was soll das Programm tun?
    enum class Aufgabe {
        Spielen,
        ErzeugeAufnahme,
        VergleicheBilder,
        Hilfe,
        KlaengeSchreiben,
        SymbolBilder,
        UpdateSchluessel, // M5d, Schritt 17: Schlüsselpaar für den Selbst-Updater erzeugen
        UpdatePaket,      // einen Spielordner zum Paket machen (Liste schreiben und unterschreiben)
        PruefeWaffen,     // Waffen-Bau-Pipeline: 3D-Geometrie-Prüfer ohne Fenster ausführen
        SendeDiagnose,    // Anonyme Absturz-/Freeze-Berichte aus einem Ausgangsordner versenden
    };
    Aufgabe aufgabe = Aufgabe::Spielen;

    std::string szene = "probe";
    std::uint64_t saat = 1;
    bool saatGesetzt = false; // mit --saat angegeben (sonst beim normalen Spielen aus der Uhrzeit)
    std::string ausgabe; // Ordner für Screenshots, Messwerte, Protokoll (leer = ergebnisse/<szene>)
    std::string werteOrdner = "werte";                    // Ordner mit den Werte-Dateien
    std::string spracheDatei; // leer = Sprache aus den Einstellungen; sonst fest vorgegeben (--sprache de|en|Datei)
    std::string einstellungsDatei = "einstellungen.toml"; // Einstellungen des Spielers
    bool einstellungenGesetzt = false; // --einstellungen ausdrücklich angegeben: gilt auch in Testläufen (M5a, Schritt 5)
    std::string bautenDatei = "bauten.toml";              // gespeicherte Bauten der Waffe (Loadouts)
    bool bautenGesetzt = false;        // --bauten ausdrücklich angegeben
    std::string bau;                                      // Bau für diesen Lauf, z. B. "optik=rotpunkt" ("-" = nackte Waffe)
    bool bauGesetzt = false;
    // M4b: Spielstand (Level, Freischaltungen, Aufgaben). Beim normalen Spielen
    // "spielstand.toml"; Testläufe benutzen ihn nur, wenn --fortschritt angegeben ist.
    std::string fortschrittDatei = "spielstand.toml";
    bool fortschrittGesetzt = false;
    bool sandkasten = false;      // alles frei, nichts wird gespeichert (weder Fortschritt noch Bauten)
    int heuteTag = -1;            // für Tests: dieses Datum statt der Uhr des PCs (Tag-Nummer, -1 = Uhr)

    // Fenster und Bild
    bool vollbild = false;
    bool versteckt = false;       // Fenster nicht anzeigen (für automatische Tests)
    int fensterBreite = 1600;
    int fensterHoehe = 900;
    bool fensterGesetzt = false;  // --fenster wurde ausdrücklich angegeben
    int bildBreite = 0;           // 0 = so groß wie das Fenster
    int bildHoehe = 0;
    int kantenglaettung = 4;
    bool kantenglaettungGesetzt = false;
    int schattenAufloesung = 2048;
    bool schattenGesetzt = false;
    int grafikStufe = -1;         // -1 = aus Einstellungen, sonst 0..3 (Niedrig..Ultra, M5b)
    std::string stimmung;         // M5b, Schritt 8: leer = Standard, sonst nachmittag|bedeckt|daemmerung
    bool vsync = false;
    int fpsLimit = 0;             // 0 = unbegrenzt
    bool fpsLimitGesetzt = false; // --fps-limit wurde angegeben (hat Vorrang vor den Einstellungen)
    bool stumm = false;
    float lautstaerke = -1.0f;    // 0 bis 1; hat Vorrang vor den Einstellungen (-1 = nicht angegeben)

    // Testmodus
    bool schnell = false;         // ein Takt pro Bild, ohne auf die Uhr zu warten
    bool aufnehmen = false;       // Eingaben mitschreiben (ausgabe/aufnahme.txt)
    std::string abspielen;        // Aufnahme-Datei abspielen
    long long screenshotTakt = -1; // bei diesem Takt einen Screenshot speichern
    long long endeTakt = -1;       // bei diesem Takt beenden
    double dauer = 0.0;           // nach so vielen Sekunden beenden (0 = nie)
    bool messen = false;          // Bildzeiten mitschreiben und auswerten
    bool testMenue = false;       // Menü und Debug-Anzeige sofort öffnen und ein Bild davon speichern
    bool testWerkbank = false;    // Werkbank sofort öffnen und ein Bild davon speichern
    std::string testSlot;         // welcher Slot dabei gewählt ist (z. B. "muendung")
    bool testWerkbankOrte = false; // schreibt laufend auf, wo die anklickbaren Stellen der Werkbank liegen
    std::string testWerkbankWaffe; // welche Waffe die Werkbank zeigt (M4), z. B. "pistole"
    bool testWerkbankLoadout = false; // die Werkbank öffnet im Loadout-Hauptmenü
    bool testWerkbankPraxis = false;  // öffnet die Details-Spalte in der Umbau-Ansicht
    bool testWerkbankUiAus = false;   // startet die Werkbank mit ausgeblendetem UI (Taste H)
    int testKillserienAuswahl = -1;   // Grundgerüst 29.11.2026: Kill-Serien-Auswahl für Platz 0..2 aufklappen
    int testWerkbankPlatz = -1;       // Waffen-Wechsler-Platz (0 = Primär, 1 = Sekundär, 2 = Spezial)
    std::string testWerkbankVorschau; // simuliert Hovern über dieses Teil im offenen Slot
    bool testWerkbankZufall = false;  // wendet beim Öffnen der Werkbank einen Zufalls-Bau an
    std::uint64_t testWerkbankZufallSaat = 42;
    bool testAuswertung = false;  // M4b: die Auswertung sofort mit Beispiel-Daten zeigen und als Bild speichern
    bool testAuswertungKoop = false; // Beispiel-Auswertung mit Koop-Team & Auszeichnungen
    int testWellenRisiko = 0;     // 1 = Wellenpause mit Wellenrisiko-Banner, 2 = aktives Risiko + Aufheb-Schutz HUD
    bool testStromausfall = false; // Wellen-Modus: Stromausfall-Spezialwelle sofort aktiv (für Testbilder)
    bool testMoerserZiel = false;  // Wellen-Modus: Mörser-Zielgerät (grüner Ziellaser) sofort aktiv (für Testbilder)
    bool testEinblendung = false; // M4b: Beispiel-Einblendungen (Levelaufstieg usw.) gleich zu Beginn zeigen
    // Für Test-Bilder ohne Aufnahme: Diese Tasten gelten in jedem Takt als gedrückt (Zahl wie in kern/eingabe.h,
    // z. B. 256 = zielen), und der Blick steht fest (in Grad).
    std::uint32_t testTasten = 0;
    std::uint32_t testTastenDanach = 0; // Nur fuer koop_runde-Tests: wird 0,8 s nach Rundenstart zusaetzlich gedrueckt
    int testGedruecktCode = 0;    // M5d, Schritt 15: physischer Tasten-Code (wie in tasten.h), wird über die Belegung übersetzt
    bool testBlick = false;
    float testBlickGier = 0.0f, testBlickNeigung = 0.0f;
    float testOrt[3] = {0.0f, 0.0f, 0.0f}; // Spieler an diesen Ort stellen
    bool testOrtGesetzt = false;
    bool testOhneAnzeige = false; // keine Anzeigen über dem Bild (für Bildvergleiche der Waffe allein)
    bool testOhneEffekte = false; // Einschusslöcher, Teilchen und Hülsen nicht zeichnen (Gegenprobe, M5a)
    bool testFormen = false;      // M5b, Schritt 7: zeigt die vier Grundformen (Quader, Zylinder, Keil, Fase) nebeneinander
    int testWaffenform = 0;       // M5d: mit --test-werkbank nur die nackte Waffe von der Seite (1) bzw. dasselbe Bild ohne sie (2)
    bool testWaffePruefbank = false; // Waffen-Bau-Pipeline: rendert 6 Standard-Ansichten + leere Maske + pruefbank_meta.json
    std::string pruefeWaffenFilter;  // für --pruefe-waffen (leer/"alle" = alle 16 Waffen, sonst Kennung)
    bool testVieleWaffen = false; // M5d: Die Waffenwahl der Werkbank zeigt je Kategorie acht Platzhalter mehr (Probe für später)
    bool testScoreboard = false;  // M5d, Schritt 16.2: das Scoreboard (Tab) ist in jedem Bild offen (für Testbilder)
    bool testKlangprobe = false;  // M5c, Schritt 12: öffnet sofort die Klangprobe-Seite (für Screenshots/Tests)
    float testHall = -1.0f;       // M5c, Schritt 11: fester Hall-Anteil 0..1 für Messungen (-1 = automatisch nach Ort)
    // Wellen-Modus (M3): keine Wellen; stattdessen stehen ein Soldat, ein Stürmer und ein
    // Gepanzerter 7 m vor dem Spieler (zum Ansehen der Gegnertypen), dazu ein Fass.
    bool testGegner = false;
    // Wie testGegner, aber mit den vier neuen Gegnern (24.11.2026): Juggernaut, Infiltrator, Grenadier, Sniper.
    // Sie bleiben stehen, kämpfen aber; der Spieler ist dabei unverwundbar.
    bool testGegnerNeu = false;
    // Phase-1-Bosse (Pyromane, Phantom, Techniker inkl. Schutz-Drohne & 2 aktive Sentry Guns) vor dem Spieler.
    bool testBosse = false;
    // Optionaler Boss-HUD-Effekt für versteckte Testbilder: "emp", "betaebt", "sentry" oder "alle".
    std::string testBossEffekt;
    // Phase-2-BIG-BOSS Kommandant VEX: Testmodus, Startphase (1..3) und optionaler Effekt-Showcase.
    bool testVex = false;
    int testVexPhase = 1;
    std::string testVexEffekt;
    // Wellen-Modus mit genau 3 verbleibenden Gegnern (1 im Bild, 2 außerhalb) zum Prüfen der Pfeilindikation.
    bool testLetzteGegner = false;
    float testSniperAbstand = 7.0f; // so weit vor dem Spieler steht dabei der Sniper (für Bilder vom Blitzen aus der Ferne)
    int testGegnerMitte = -1;       // dieser der vier (0 = Juggernaut ... 3 = Sniper) steht genau vor dem Fadenkreuz
    float testRauch[3] = {0.0f, 0.0f, 0.0f}; // eine Rauchwolke an diesen Ort setzen
    bool testRauchGesetzt = false;
    float testPanzerung = -1.0f; // M5a: Panzerung des Spielers zu Beginn (Wellen-Modus), -1 = wie im Spiel
    // Freie Kamera für Test-Screenshots: zeigt die Szene von einem beliebigen Punkt aus.
    bool testKamera = false;
    float testKameraOrt[3] = {0.0f, 0.0f, 0.0f};
    float testKameraGier = 0.0f, testKameraNeigung = 0.0f; // in Grad
    double aufwaermen = 5.0;      // so viele Sekunden zählen bei der Messung nicht

    // Werkzeuge
    std::string aufnahmeDatei;    // für --erzeuge-aufnahme
    int aufnahmeTakte = 600;
    std::string bildA, bildB;     // für --vergleiche
    std::string klangOrdner;      // für --klaenge-schreiben (M5a, Schritt 6) und --symbol-bilder (M5d, Schritt 17)
    // M5d, Schritt 17.1: Ab so vielen Sekunden gilt das Fenster als „nicht mehr im Vordergrund“ (wie nach Alt-Tab),
    // damit sich die Pause auch mit verstecktem Fenster prüfen lässt (-1 = aus).
    double testFokusWeg = -1.0;
    bool testAbsturz = false;     // M5d, Schritt 17.3: stürzt kurz nach dem Start absichtlich ab (Probe für den Absturzbericht)
    bool testFreeze = false;      // Probe für den Freeze-Wächter (blockiert den Hauptthread kurz)
    std::string diagnoseOrdner;   // für --sende-diagnose
    std::string diagnoseUrl;      // optionales API-Ziel für Diagnose-Tests (z. B. http://127.0.0.1:18770)
    bool keinDiagnoseUpload = false; // deaktiviert den Diagnose-Upload für diesen Lauf

    // Hauptmenü und Pause (M5d, Schritt 14)
    bool hauptmenue = false;      // startet im Hauptmenü (Szene Wellen-Modus als Hintergrund)
    bool escBeendet = false;      // Esc beendet das Spiel sofort wie vor M5d (für alte Tests mit echten Eingaben)
    std::string testBild;         // öffnet ein Menü und speichert das Fenster als Bild (Namen: siehe --hilfe)
    // Spielt einen festen Ablauf durch die Menüs ohne Eingaben (verstecktes Fenster) und speichert dabei wie beim
    // echten Spielen, aber nur in ausdrücklich angegebene Dateien (--fortschritt, --bauten, --einstellungen sind Pflicht):
    // sandkasten = Hauptmenü, Sandkasten, Werkbank umbauen, zurück ins Hauptmenü (nichts darf sich ändern);
    // schiessstand = dasselbe über den Schießstand (Gegenprobe: Der Umbau muss in der Bauten-Datei stehen);
    // sandkasten_beenden = im Sandkasten umbauen und das Spiel dort beenden (auch dann darf sich nichts ändern).
    std::string testAblauf;
    double testBildNach = 1.6;    // so viele Sekunden nach dem Start wird das Testbild gespeichert
    float testProfilDrehung = 0.0f; // Grad: so weit ist die Figur der Profil-Seite im Testbild gedreht (180 = von hinten)
    int testSchrift = -1;         // Schrift-Kandidat 0..2 für diesen Lauf (-1 = aus den Einstellungen)
    int testAkzent = -1;          // Akzentfarbe 0..2 für diesen Lauf (-1 = aus den Einstellungen)

    // Selbst-Updater (M5d, Schritt 17)
    bool updatePruefen = false;   // den Updater auch in einem Testlauf laufen lassen (sonst nur beim echten Start von Milly.exe)
    bool keinUpdate = false;      // nie nach Updates fragen
    bool nachUpdate = false;      // vom Programm selbst angehängt: Es hat sich gerade aktualisiert und neu gestartet
    std::uint32_t wartePid = 0;   // intern: beim Selbst-Neustart warten, bis der Vorgänger-Prozess vollständig beendet ist
    std::string updateOrdner;     // für --update-paket: der Spielordner
    std::string updateSchluessel; // Datei mit dem geheimen Schlüssel (--update-schluessel bzw. --update-schluessel-erzeugen)
    std::string updateKopf = "darstellung/update_schluessel.h"; // dorthin kommt der öffentliche Schlüssel
    unsigned long long updateStand = 0;
    std::string updateVersion;

    // Koop-Multiplayer (M6-Einschub)
    bool koop = false;            // startet direkt im Koop-Verbindungsfenster
    std::string koopServer;       // --server IP: direkt verbinden
    int koopPort = 0;             // --port N (0 = aus Einstellungen / 27015)
    std::string koopName;         // --name TEXT
};

// Liest die Startoptionen. Bei einem Fehler: leeres Ergebnis und Text in *fehler.
std::optional<Optionen> leseOptionen(int argc, char** argv, std::string* fehler);

const char* hilfeText();

} // namespace milly
