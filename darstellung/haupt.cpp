// Milly - Hauptprogramm der Darstellung.
//
// Ablauf pro Bild:
//   1. Zeit messen, Maus und Tasten lesen.
//   2. Den Spielkern so viele Takte rechnen lassen, wie fällig sind (fester Takt).
//   3. Den Zustand zeichnen, weich zwischen zwei Takten aufgefüllt.
// Im Testmodus kommen die Eingaben aus einer Aufnahme statt von Maus und Tastatur.

#include "darstellung/anzeige.h"
#include "darstellung/diagnose.h"
#include "darstellung/effekte.h"
#include "darstellung/einstellungen.h"
#include "darstellung/haupt_intern.h"
#include "darstellung/konsole.h"
#include "darstellung/konto_client.h"
#include "darstellung/koop_client.h"
#include "darstellung/ladebild.h"
#include "darstellung/meldung.h"
#include "darstellung/symbole.h"
#include "darstellung/menue.h"
#include "darstellung/menue_szene.h"
#include "darstellung/optionen.h"
#include "darstellung/rohmaus.h"
#include "darstellung/schrift.h"
#include "darstellung/start.h"
#include "darstellung/stil.h"
#include "darstellung/szene_extras.h"
#include "darstellung/szenenbild.h"
#include "darstellung/tasten.h"
#include "darstellung/text.h"
#include "darstellung/update_start.h"
#include "darstellung/ton.h"
#include "darstellung/ton_extras.h"
#include "darstellung/waffen_pruefer.h"
#include "darstellung/zeichner.h"
#include "kern/bau.h"
#include "kern/bildraten.h"
#include "kern/bildvergleich.h"
#include "kern/bot.h"
#include "kern/eingabe.h"
#include "kern/fortschritt.h"
#include "kern/spiel.h"
#include "kern/takt.h"
#include "kern/welt.h"
#include "kern/werte.h"

#include <raylib.h>
#include <rlgl.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using namespace milly;
using namespace milly::haupt_intern;

namespace {

// --- Das Spiel ---------------------------------------------------------------
int spiele(const Optionen& o) {
    Protokoll protokoll;

    // Einzelinstanz-Sperre für denselben Programmordner (verhindert versehentlichen Doppelstart und
    // fehlgeschlagene Updates bei bereits offenem/minimiertem Spiel; automatische/versteckte Tests bleiben frei).
    const bool einzelInstanzPruefen =
        !o.versteckt && !o.schnell && o.abspielen.empty() && o.testBild.empty() && o.testAblauf.empty() &&
        !o.testMenue && !o.testWerkbank && !o.testWaffePruefbank && !o.testAuswertung && !o.testKlangprobe && !o.testGegner &&
        !o.testGegnerNeu && !o.testBosse && o.testBossEffekt.empty() && !o.testVex && o.testVexEffekt.empty() && !o.testLetzteGegner && !o.testStromausfall && !o.testScoreboard && !o.testFormen && !o.testKamera &&
        !o.testAbsturz && !o.testFreeze && !o.messen && o.screenshotTakt < 0 && o.endeTakt < 0 && o.dauer <= 0.0 && !o.escBeendet;
    struct InstanzSperreGuard {
        bool aktiv = false;
        ~InstanzSperreGuard() {
            if (aktiv) gibSpielInstanzFrei();
        }
        void gibFrei() {
            if (aktiv) {
                gibSpielInstanzFrei();
                aktiv = false;
            }
        }
    } instanzSperre;
    if (o.wartePid != 0) {
        // Selbst-Neustart für/nach Update: warten, bis der Vorgänger-Prozess alle Datei-Handles & Mutex freigegeben hat.
        warteAufElternProzess(o.wartePid, 10000);
    }
    if (einzelInstanzPruefen) {
        if (!sperreSpielInstanz(o.nachUpdate || o.wartePid != 0)) {
            meldeHinweisFenster(
                T("start.instanz_laeuft_titel", "Milly läuft bereits"),
                T("start.instanz_laeuft_text",
                  "Milly läuft bereits!\n\nBitte schließe das offene Spiel zuerst (auch minimiert/in der Taskleiste), bevor du Milly neu startest oder ein Update einspielst."));
            return 0;
        }
        instanzSperre.aktiv = true;
    }

    // Aufnahme zum Abspielen laden. Sie bestimmt dann Szene und Saat.
    std::optional<Aufnahme> abspiel;
    std::string szenenName = o.szene;
    std::uint64_t saat = o.saat;
    if (!o.abspielen.empty()) {
        std::string fehler;
        abspiel = lade(o.abspielen, &fehler);
        if (!abspiel) {
            meldeFehler(fehler);
            return 2;
        }
        szenenName = abspiel->szene;
        saat = abspiel->saat;
    }
    std::optional<Szene> szene = szeneAusName(szenenName);
    if (!szene) {
        meldeFehlerF("Unbekannte Szene \"%s\". Es gibt: probe, belastung, spiel, schiessstand, wellen", szenenName.c_str());
        return 2;
    }
    // „istSpiel“: Szene mit Spielregeln, also Testmap, Schießstand oder Wellen-Modus.
    // Zwischen ihnen kann man in der Werkbank wechseln.
    const bool istSpiel = hatSpielregeln(*szene);
    const bool belastung = *szene == Szene::Belastung;

    const std::string ausgabe = o.ausgabe.empty() ? "ergebnisse/" + szenenName : o.ausgabe;
    std::filesystem::create_directories(ausgabe);
    // Der Probe-Absturz legt seinen Bericht in den Ausgabe-Ordner des Laufs (ein echter Absturz: ergebnisse\).
    if (o.testAbsturz) richteAbsturzberichtEin(ausgabe);

    // Eigene Eingaben nur ohne Abspielen, mit sichtbarem Fenster und nicht im Belastungstest.
    const bool live = !abspiel && !o.versteckt && !belastung;
    // Testläufe benutzen feste Einstellungen, damit jeder Lauf gleich aussieht (deine einstellungen.toml gilt dort
    // nicht). Eine ausdrücklich angegebene Datei (--einstellungen) gilt auch dort (M5a, Schritt 5: Wackeln auf 0 %).
    // Ausnahme (M5d): Ein fester Ablauf durch die Menüs (--test-ablauf) speichert wie beim echten Spielen, damit sich
    // prüfen lässt, was dabei in den Dateien landet. Er läuft nur mit ausdrücklich angegebenen Dateien (siehe unten).
    const bool ablaufTest = !o.testAblauf.empty() && !abspiel && istSpiel;
    if (ablaufTest && !(o.fortschrittGesetzt && o.bautenGesetzt && o.einstellungenGesetzt)) {
        meldeFehler("--test-ablauf braucht --fortschritt, --bauten und --einstellungen (dort wird gespeichert).");
        return 2;
    }
    const bool testlauf = (static_cast<bool>(abspiel) || o.versteckt || o.schnell || belastung) && !ablaufTest;
    // Beim normalen Spielen läuft jede Runde anders ab: Saat aus der Uhrzeit (steht in der
    // Aufnahme, das Abspielen ist also trotzdem exakt gleich). Tests nehmen die feste Saat.
    if (live && !o.saatGesetzt) {
        saat = static_cast<std::uint64_t>(std::chrono::system_clock::now().time_since_epoch().count() % 1000000007LL) + 1;
    }
    // M5d, Schritt 17.5: Gibt es noch keine Einstellungs-Datei, ist das der erste Start.
    std::error_code einstellungenDa;
    const bool ohneEinstellungsDatei = !std::filesystem::exists(o.einstellungsDatei, einstellungenDa);
    Einstellungen einstellungen = testlauf && !o.einstellungenGesetzt ? Einstellungen{} : ladeEinstellungen(o.einstellungsDatei);
    // Testläufe ohne eigene Einstellungs-Datei haben keine Koop-Favoriten.
    if (testlauf && !o.einstellungenGesetzt) einstellungen.koopFavoriten.clear();
    if (testlauf || o.fpsLimitGesetzt) einstellungen.fpsLimit = o.fpsLimit;
    if (testlauf || o.vsync) einstellungen.vsync = o.vsync;
    if (o.lautstaerke >= 0.0f) einstellungen.lautstaerke = std::min(o.lautstaerke, 1.0f);
    if (o.grafikStufe >= 0) wendeGrafikStufeAn(einstellungen, o.grafikStufe);
    if (o.kantenglaettungGesetzt) einstellungen.kantenglaettung = o.kantenglaettung;
    if (o.schattenGesetzt) einstellungen.schattenAufloesung = o.schattenAufloesung;
    if (o.testSchrift >= 0) einstellungen.schrift = o.testSchrift;
    if (o.testAkzent >= 0) einstellungen.akzent = o.testAkzent;
    einstellungen.begrenze();
    if (o.spracheDatei.empty() && geladeneSprachDatei() != sprachDateiFuer(einstellungen.sprache)) {
        ladeTexte(sprachDateiFuer(einstellungen.sprache));
    }

    // Ein Lauf mit Testschaltern (Bilder, feste Dauer, feste Tasten ...) ist nie echtes Spielen.
    const bool testSchalter = o.testWerkbank || o.testWaffePruefbank || o.testMenue || o.testAuswertung || o.testAuswertungKoop || o.testWellenRisiko > 0 ||
                              o.testStromausfall || o.testWerkbankOrte || o.testKamera ||
                              o.testGegner || o.testGegnerNeu || o.testBosse || !o.testBossEffekt.empty() || o.testVex || !o.testVexEffekt.empty() || o.testLetzteGegner || o.testFormen || !o.testBild.empty() || o.testOrtGesetzt || o.testBlick || o.testTasten != 0 || o.testTastenDanach != 0 ||
                              o.testAbsturz || o.testFreeze || o.dauer > 0.0 || o.endeTakt >= 0 || o.screenshotTakt >= 0 || o.messen;
    const bool echtesSpielen = live && !testlauf && !testSchalter && !o.escBeendet && o.testAblauf.empty();

    // Anonyme Absturz- & Freeze-Diagnose (Testläufe senden niemals ans Live-NAS, außer --diagnose-url ist explizit gesetzt).
    const bool diagnoseUploadAktiv = !o.keinDiagnoseUpload && (!o.diagnoseUrl.empty() || (echtesSpielen && einstellungen.diagnoseBerichte));
    const std::string diagnoseApiUrl = !o.diagnoseUrl.empty() ? o.diagnoseUrl : einstellungen.kontoApi;
    {
        DiagnoseKonfig dk;
        dk.berichtOrdner = (o.testAbsturz || o.testFreeze) ? ausgabe : "ergebnisse";
        dk.ausgangOrdner = (o.testAbsturz || o.testFreeze) ? (ausgabe + "/diagnose_ausgang") : "ergebnisse/diagnose_ausgang";
        dk.gesendetOrdner = (o.testAbsturz || o.testFreeze) ? (ausgabe + "/diagnose_gesendet") : "ergebnisse/diagnose_gesendet";
        dk.apiUrl = diagnoseApiUrl;
        dk.uploadErlaubt = diagnoseUploadAktiv;
        dk.freezeSchwelleMs = o.testFreeze ? 600 : 8000;
        richteDiagnoseEin(dk);
        if (echtesSpielen) pruefeVorherigeSitzungUndMarkiereStart();
        if (diagnoseUploadAktiv && !o.testAbsturz && !o.testFreeze) sendeAusstehendeDiagnosenAsync();
    }
    waechterPhase("fenster_init");

    // Fenster öffnen (M5d, Schritt 15.3: Vollbild, Randloses Fenster oder Fenster aus einstellungen.toml,
    // solange weder Testlauf noch --vollbild/--fenster/--versteckt etwas anderes vorschreiben).
    SetTraceLogLevel(LOG_WARNING);
    const bool nutzeGespeichertesFenster = !testlauf && !o.versteckt && !o.fensterGesetzt && !o.vollbild;
    unsigned int flags = FLAG_WINDOW_ALWAYS_RUN;
    if (einstellungen.vsync) flags |= FLAG_VSYNC_HINT;
    if (o.versteckt) flags |= FLAG_WINDOW_HIDDEN;
    int initBreite = o.fensterBreite;
    int initHoehe = o.fensterHoehe;
    if (nutzeGespeichertesFenster) {
        if (einstellungen.fensterModus == FENSTER_VOLLBILD) {
            flags |= FLAG_FULLSCREEN_MODE;
            initBreite = 0;
            initHoehe = 0;
        } else if (einstellungen.fensterModus == FENSTER_RANDLOS) {
            // Nicht 0 x 0 und nicht FLAG_BORDERLESS_WINDOWED_MODE vor InitWindow übergeben:
            // raylib setzt bei 0 x 0 zwangsweise FLAG_FULLSCREEN_MODE (exklusives Vollbild mit WS_EX_TOPMOST
            // und GLFW_AUTO_ICONIFY = 0), sodass das Fenster beim Alt+Tab über allen anderen Fenstern kleben blieb.
            // Stattdessen normal rahmenlos starten und direkt danach auf Randlos umschalten.
            flags |= FLAG_WINDOW_UNDECORATED;
            initBreite = 1280;
            initHoehe = 720;
        } else {
            initBreite = einstellungen.aufloesungBreite > 0 ? einstellungen.aufloesungBreite : 1600;
            initHoehe = einstellungen.aufloesungHoehe > 0 ? einstellungen.aufloesungHoehe : 900;
        }
    } else if (o.vollbild) {
        flags |= FLAG_FULLSCREEN_MODE;
        initBreite = 0;
        initHoehe = 0;
    }
    SetConfigFlags(flags);
    InitWindow(initBreite, initHoehe, "Milly");
    if (!IsWindowReady()) {
        meldeFehler("Das Fenster konnte nicht geöffnet werden.\n\n"
                    "Milly braucht eine Grafikkarte mit OpenGL 4.3. Oft hilft es, den Grafiktreiber zu aktualisieren.");
        return 2;
    }
    setzeMeldungsFenster(GetWindowHandle());
    setzeFensterSymbol();
    if (nutzeGespeichertesFenster && einstellungen.fensterModus == FENSTER_RANDLOS) {
        ToggleBorderlessWindowed();
        entferneImmerImVordergrund(GetWindowHandle());
    }
    const int monitorIndex = GetCurrentMonitor();
    const int monitorBreite = GetMonitorWidth(monitorIndex) > 0 ? GetMonitorWidth(monitorIndex) : GetRenderWidth();
    const int monitorHoehe = GetMonitorHeight(monitorIndex) > 0 ? GetMonitorHeight(monitorIndex) : GetRenderHeight();
    if (nutzeGespeichertesFenster && einstellungen.fensterModus == FENSTER_FENSTER) {
        const Vector2 mp = GetMonitorPosition(monitorIndex);
        const int b = std::min(initBreite, monitorBreite);
        const int h = std::min(initHoehe, monitorHoehe);
        if (b != initBreite || h != initHoehe) SetWindowSize(b, h);
        SetWindowPosition(static_cast<int>(mp.x) + std::max(0, (monitorBreite - b) / 2),
                          static_cast<int>(mp.y) + std::max(0, (monitorHoehe - h) / 2));
    }
    SetExitKey(KEY_NULL); // Esc behandeln wir selbst
    // --- Selbst-Updater (M5d, Schritt 17) ---------------------------------------------------------
    // Läuft von selbst nur beim echten Start von Milly.exe und nur in einem Paket für Freunde (paket\manifest.txt);
    // im Projektordner und in Testläufen nie. --update-pruefen erzwingt ihn für die Prüfungen.
    {
        const bool vonSelbst = istFensterProgramm() && live && !testlauf && o.testBild.empty() && o.testAblauf.empty() &&
                               o.abspielen.empty() && !o.escBeendet;
        if (o.nachUpdate) {
            raeumeNachUpdateAuf();
            protokoll.zeile("Update: gerade eingespielt und neu gestartet (%s)", paketVersionText().c_str());
        } else if (!o.keinUpdate && (vonSelbst || o.updatePruefen)) {
            const UpdateStartErgebnis update = pruefeUpdateBeimStart(einstellungen.schrift, einstellungen.akzent, !o.versteckt);
            for (const std::string& zeile : update.protokoll) protokoll.zeile("%s", zeile.c_str());
            if (update.neustart) {
                // Das Programm selbst wurde ersetzt: Fenster zu, neu starten. Das neue räumt auf und fragt nicht noch einmal.
                protokoll.speichere(ausgabe + "/protokoll_update.txt");
                setzeMeldungsFenster(nullptr);
                CloseWindow();
                instanzSperre.gibFrei();
                if (!starteProgrammNeu("--nach-update")) {
                    meldeFehler("Das Update ist eingespielt, aber Milly konnte sich nicht selbst neu starten.\n\n"
                                "Bitte starte Milly.exe einfach noch einmal.");
                    return 2;
                }
                return 0;
            }
        }
    }
    // Werte-Dateien erst NACH dem Selbst-Updater laden (Bug 2b): Passen werte\*.toml und Programm nach einem
    // Versionssprung oder Teil-Update nicht zusammen, kann der Updater den Stand zuerst reparieren, statt dass
    // Milly vor dem Update-Check mit einer Fehlermeldung abbricht.
    std::shared_ptr<const Werte> werte;
    if (istSpiel) {
        std::string werteFehler;
        const auto geladen = ladeWerte(o.werteOrdner, &werteFehler);
        if (!geladen) {
            setzeMeldungsFenster(nullptr);
            CloseWindow();
            meldeFehler(werteFehlerText(o.werteOrdner, werteFehler));
            return 2;
        }
        werte = std::make_shared<const Werte>(*geladen);
    }
    // M5d: Ladebild, solange Grafik, Klänge und Map geladen werden (nur beim echten Spielen).
    if (live && !testlauf) zeigeLadebild(einstellungen.schrift, einstellungen.akzent);
    if (o.testBild == "update") {
        // Testbild: das Ladebild, wie es beim Laden eines Updates aussieht.
        std::error_code ordnerFehler;
        std::filesystem::create_directories(ausgabe, ordnerFehler);
        const std::string datei = ausgabe + "/update.png";
        Ladebild bild(einstellungen.schrift, einstellungen.akzent);
        bild.zeichne("Update wird geladen … 45 %", 0.45f, "3,1 von 6,8 MB  ·  Esc überspringt das Update");
        const bool gut = bild.zeichne("Update wird geladen … 45 %", 0.45f, "3,1 von 6,8 MB  ·  Esc überspringt das Update", datei.c_str());
        std::printf("Bild vom Update-Ladebild: %s%s\n", datei.c_str(), gut ? "" : "  (FEHLER)");
        CloseWindow();
        return gut ? 0 : 1;
    }
    if (o.testBild == "ladebild") {
        // Testbild: nur das Ladebild speichern, dann Ende (es steht sonst nur kurz im Fenster).
        std::error_code ordnerFehler;
        std::filesystem::create_directories(ausgabe, ordnerFehler);
        const std::string datei = ausgabe + "/ladebild.png";
        const bool gut = zeigeLadebild(einstellungen.schrift, einstellungen.akzent, datei.c_str());
        std::printf("Bild vom Ladebild: %s%s\n", datei.c_str(), gut ? "" : "  (FEHLER)");
        CloseWindow();
        return gut ? 0 : 1;
    }
    // M5d, Schritt 16: die eigenen Symbole (SVG-Dateien) lesen.
    const int symbolAnzahl = symbole().lade("assets/symbole");
    if (o.testBild == "symbole") {
        // Testbild: alle Symbole auf einem Blatt, dann Ende.
        std::error_code ordnerFehler;
        std::filesystem::create_directories(ausgabe, ordnerFehler);
        const std::string datei = ausgabe + "/symbole.png";
        const bool gut = symbolAnzahl > 0 && speichereSymbolUebersicht(einstellungen.schrift, einstellungen.akzent, datei.c_str());
        std::printf("Symbole: %d Dateien aus assets/symbole gelesen\n", symbolAnzahl);
        std::printf("Bild der Symbole: %s%s\n", datei.c_str(), gut ? "" : "  (FEHLER)");
        symbole().beende();
        CloseWindow();
        return gut ? 0 : 1;
    }
    SetTargetFPS(einstellungen.fpsLimit);

    auto baueZeichnerEinstellung = [&](const Einstellungen& e) {
        ZeichnerEinstellung ze;
        if (o.bildBreite > 0 && o.bildHoehe > 0) {
            ze.breite = o.bildBreite;
            ze.hoehe = o.bildHoehe;
        } else if (!o.versteckt && !testlauf && e.aufloesungBreite > 0 && e.aufloesungHoehe > 0) {
            ze.breite = e.aufloesungBreite;
            ze.hoehe = e.aufloesungHoehe;
        } else {
            ze.breite = GetRenderWidth();
            ze.hoehe = GetRenderHeight();
        }
        ze.kantenglaettung = e.kantenglaettung;
        ze.schattenAufloesung = e.schattenAufloesung;
        ze.fernSchatten = e.fernSchatten;
        ze.bildeffekte = e.bildeffekte;
        ze.eckenschatten = e.eckenschatten;
        ze.bildGroesseProzent = e.bildGroesseProzent;
        ze.helligkeit = e.helligkeit;
        return ze;
    };
    ZeichnerEinstellung zeichnerEinstellung = baueZeichnerEinstellung(einstellungen);

    auto zeichnerPtr = std::make_unique<Zeichner>();
    Zeichner& zeichner = *zeichnerPtr;
    std::string fehler;
    if (!zeichner.starte(zeichnerEinstellung, &fehler)) {
        zeichner.beende();
        setzeMeldungsFenster(nullptr);
        CloseWindow();
        meldeFehler("Die Grafik konnte nicht starten:\n" + fehler + dateiHinweis());
        return 2;
    }
    float seitenverhaeltnis = static_cast<float>(zeichner.breite()) / static_cast<float>(zeichner.hoehe());

    // Einstellungen speichern. Ein Testlauf (versteckt, schnell, Abspielen) schreibt nie in die echte Datei des
    // Spielers, nur in eine ausdrücklich angegebene (--einstellungen).
    auto sichereEinstellungen = [&]() {
        if (!testlauf || o.einstellungenGesetzt) speichereEinstellungen(einstellungen, o.einstellungsDatei);
    };

    auto anzeigePtr = std::make_unique<Anzeige>();
    Anzeige& anzeige = *anzeigePtr;
    anzeige.starte(zeichner.hoehe(), einstellungen.schrift);
    auto menuePtr = std::make_unique<Menue>();
    Menue& menue = *menuePtr;
    // Menüs gibt es beim Spielen und für Testbilder der Menüs (--test-bild), dann auch mit verstecktem Fenster.
    const bool menueTest = !o.testBild.empty() && !abspiel && istSpiel;
    const bool menueAn = live || menueTest || ablaufTest;
    // Das Netzwerk läuft beim Spielen und für das Testbild der Koop-Lobby (dort tritt das versteckte Spiel wirklich bei).
    // „koop_runde“: tritt bei, startet die Runde, sobald ein Mitspieler da ist, und schaut ihn an (Koop-Waffen-Test).
    const bool testKoopRunde = menueTest && o.testBild == "koop_runde";
    const bool netzAn = live || (menueTest && o.testBild == "lobby") || testKoopRunde;
    if (menueAn) menue.starte(GetRenderHeight(), einstellungen.schrift, einstellungen.akzent);

    auto tonPtr = std::make_unique<Ton>();
    Ton& ton = *tonPtr;
    bool tonAn = false;
    std::vector<std::string> tonGeraete;
    if (!o.stumm) {
        tonAn = ton.starte("assets/sounds", &fehler, einstellungen.tonGeraet);
        if (!tonAn) protokoll.zeile("Ton: AUS (%s)", fehler.c_str());
        else {
            ton.setzeLautstaerke(einstellungen.lautstaerke);
            ton.setzeGruppenLautstaerken(einstellungen.lautstaerkeEffekte, einstellungen.lautstaerkeTreffer,
                                         einstellungen.lautstaerkeMusik, einstellungen.lautstaerkeMenue);
            if (o.testHall >= 0.0f) ton.setzeHall(o.testHall);
        }
        if (tonAn) {
            // M5a, Schritt 6 & M5c, Schritt 11: Dämpfung, Hall und Master-Begrenzer protokolliert.
            const TonStatus ts = ton.status();
            protokoll.zeile("Dämpfung: %s, %d Stimmen der Welt über den Verteiler, %d Stimmen direkt (Anzeige-Töne)",
                            ts.daempfungBereit ? "bereit" : "NICHT bereit", ts.stimmenAmVerteiler, ts.stimmenDirekt);
            protokoll.zeile("Raumklang (M5c): Hall %s, Begrenzer %s, %d Stimmen dumpf (hinter Wänden / fern)",
                            ts.hallBereit ? "bereit" : "aus", ts.begrenzerBereit ? "bereit" : "aus", ts.stimmenDumpf);
        }
    }

    const std::string grafikkarte = grafikkartenName();
    const std::string opengl = openglVersion();
    int fensterBreite = GetRenderWidth();
    int fensterHoehe = GetRenderHeight();
    const bool vollbildAktiv = IsWindowFullscreen();
    aktualisiereDiagnoseSystem(
        grafikkarte, opengl,
        TextFormat("%s %dx%d | Stufe %s | MSAA %dx | Vsync %s | FPS %s",
                   fensterModusName(einstellungen.fensterModus), zeichner.breite(), zeichner.hoehe(),
                   grafikStufenName(einstellungen.grafikStufe), zeichner.kantenglaettung(),
                   einstellungen.vsync ? "an" : "aus",
                   einstellungen.fpsLimit > 0 ? std::to_string(einstellungen.fpsLimit).c_str() : "aus"));

    // Fenster-Art und Auflösung im laufenden Spiel umschalten (M5d, Schritt 15.3).
    auto wendeFensterAn = [&]() {
        if (!o.versteckt) {
            if (IsWindowState(FLAG_FULLSCREEN_MODE) && einstellungen.fensterModus != FENSTER_VOLLBILD) ToggleFullscreen();
            if (IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE) && einstellungen.fensterModus != FENSTER_RANDLOS) {
                ToggleBorderlessWindowed();
            }
            if (einstellungen.fensterModus == FENSTER_VOLLBILD) {
                if (!IsWindowState(FLAG_FULLSCREEN_MODE)) ToggleFullscreen();
            } else if (einstellungen.fensterModus == FENSTER_RANDLOS) {
                if (!IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE)) ToggleBorderlessWindowed();
                entferneImmerImVordergrund(GetWindowHandle());
            } else {
                if (IsWindowState(FLAG_WINDOW_UNDECORATED)) ClearWindowState(FLAG_WINDOW_UNDECORATED);
                entferneImmerImVordergrund(GetWindowHandle());
                const int b = std::min(einstellungen.aufloesungBreite > 0 ? einstellungen.aufloesungBreite : 1600, monitorBreite);
                const int h = std::min(einstellungen.aufloesungHoehe > 0 ? einstellungen.aufloesungHoehe : 900, monitorHoehe);
                SetWindowSize(b, h);
                const int mon = GetCurrentMonitor();
                const Vector2 mp = GetMonitorPosition(mon);
                const int mb = GetMonitorWidth(mon) > 0 ? GetMonitorWidth(mon) : monitorBreite;
                const int mh = GetMonitorHeight(mon) > 0 ? GetMonitorHeight(mon) : monitorHoehe;
                SetWindowPosition(static_cast<int>(mp.x) + std::max(0, (mb - b) / 2),
                                  static_cast<int>(mp.y) + std::max(0, (mh - h) / 2));
            }
            if (einstellungen.vsync) SetWindowState(FLAG_VSYNC_HINT);
            else ClearWindowState(FLAG_VSYNC_HINT);
            fensterBreite = GetRenderWidth();
            fensterHoehe = GetRenderHeight();
        }
        std::string grafikFehler;
        if (!zeichner.aktualisiere(baueZeichnerEinstellung(einstellungen), &grafikFehler)) {
            protokoll.zeile("FEHLER beim Ändern der Anzeige: %s", grafikFehler.c_str());
        }
        seitenverhaeltnis = static_cast<float>(zeichner.breite()) / static_cast<float>(std::max(zeichner.hoehe(), 1));
        anzeige.aktualisiereGroesse(zeichner.hoehe(), einstellungen.schrift);
        if (menueAn) menue.aktualisiereMass(fensterHoehe, einstellungen.akzent);
        protokoll.zeile("Anzeige umgestellt: %s, %d x %d (Bild %d x %d)", fensterModusName(einstellungen.fensterModus),
                        einstellungen.aufloesungBreite > 0 ? einstellungen.aufloesungBreite : monitorBreite,
                        einstellungen.aufloesungHoehe > 0 ? einstellungen.aufloesungHoehe : monitorHoehe,
                        zeichner.breite(), zeichner.hoehe());
    };

    protokoll.zeile("Milly - %s", jetztAlsText().c_str());
    protokoll.zeile("Szene: %s, Saat: %llu", szenenName.c_str(), static_cast<unsigned long long>(saat));
    protokoll.zeile("Grafikkarte: %s", grafikkarte.c_str());
    protokoll.zeile("OpenGL: %s", opengl.c_str());
    protokoll.zeile("Fenster: %d x %d%s%s", fensterBreite, fensterHoehe, vollbildAktiv ? " (Vollbild)" : "",
                    o.versteckt ? " (versteckt)" : "");
    protokoll.zeile("Bild: %d x %d (3D: %d x %d, %d %%)", zeichner.breite(), zeichner.hoehe(), zeichner.breite3d(),
                    zeichner.hoehe3d(), zeichner.bildGroesseProzent());
    protokoll.zeile("Grafik: Stufe %s, Kantenglättung %dx, Schatten %d x %d (Fern: %s), Bildeffekte: %s, Eckenschatten: %s",
                    grafikStufenName(einstellungen.grafikStufe), zeichner.kantenglaettung(), zeichner.schattenAufloesung(),
                    zeichner.schattenAufloesung(), zeichner.fernSchatten() ? "an" : "aus",
                    zeichner.bildeffekte() ? "an" : "aus", zeichner.eckenschatten() ? "an" : "aus");
    protokoll.zeile("Vsync: %s, FPS-Limit: %s", einstellungen.vsync ? "an" : "aus",
                    einstellungen.fpsLimit > 0 ? std::to_string(einstellungen.fpsLimit).c_str() : "aus");
    protokoll.zeile("Einstellungen: Fenster=%s (%dx%d), Helligkeit=%.0f%%, MausUmk=%s, Umschalt=(%s/%s/%s), "
                    "Nachladen=%s, Fadenkreuz=%s/%s/%.0f%%/L%.0f%%/P%s/D%s/U%s(%.1f), Hit=%s, Schaden=%s, Feed=%s, Ring=%s, "
                    "Wackeln=%.0f%%, HUD=%.0f%%, Leistung=%s, StummHG=%s",
                    fensterModusName(einstellungen.fensterModus), einstellungen.aufloesungBreite, einstellungen.aufloesungHoehe,
                    einstellungen.helligkeit * 100.0f, einstellungen.mausUmkehren ? "an" : "aus",
                    einstellungen.zielenUmschalten ? "an" : "aus", einstellungen.duckenUmschalten ? "an" : "aus",
                    einstellungen.sprintenUmschalten ? "an" : "aus",
                    tasteCodeZuText(einstellungen.tasten[static_cast<std::size_t>(Aktion::Nachladen)]).c_str(),
                    fadenkreuzFormName(einstellungen.fadenkreuzForm), fadenkreuzFarbeName(einstellungen.fadenkreuzFarbe),
                    einstellungen.fadenkreuzGroesse * 100.0f, einstellungen.fadenkreuzLuecke * 100.0f,
                    einstellungen.fadenkreuzPunkt ? "1" : "0", einstellungen.fadenkreuzDynamisch ? "1" : "0",
                    einstellungen.fadenkreuzUmriss ? "1" : "0", einstellungen.fadenkreuzUmrissDicke,
                    einstellungen.hitmarkerAn ? "an" : "aus", einstellungen.schadenszahlen ? "an" : "aus",
                    einstellungen.killFeedAn ? "an" : "aus", einstellungen.fortschrittsring ? "an" : "aus",
                    einstellungen.kameraWackeln * 100.0f, einstellungen.anzeigeGroesse * 100.0f,
                    leistungsAnzeigeName(einstellungen.leistungsAnzeige), einstellungen.stummImHintergrund ? "an" : "aus");
    if (!einstellungen.zoomEmpfindlichkeit.empty()) {
        std::string zoomText;
        for (const auto& [schluessel, faktor] : einstellungen.zoomEmpfindlichkeit) {
            if (!zoomText.empty()) zoomText += ", ";
            zoomText += zoomSchluesselZuText(schluessel) + "=" + TextFormat("%.2f", faktor);
        }
        protokoll.zeile("Zoom-Empfindlichkeit: %s", zoomText.c_str());
    }
    if (tonAn) {
        const TonStatus t = ton.status();
        protokoll.zeile("Ton: an, Gerät \"%s\", %d Hz, Puffer %.1f ms, %d Sound-Dateien geladen", t.geraet.c_str(),
                        t.abtastrate, t.pufferMs, t.dateienGeladen);
        if (t.dateienFehlen > 0) {
            protokoll.zeile("WARNUNG: %d Sound-Dateien fehlen, z. B. %s", t.dateienFehlen, t.fehlendeDatei.c_str());
        }
    }
    if (werte) {
        protokoll.zeile("Werte: Ordner \"%s\", Waffen \"%s\", \"%s\", \"%s\", \"%s\", \"%s\", Prüfsumme %016llx",
                        o.werteOrdner.c_str(), werte->sturmgewehr.name.c_str(), werte->mp.name.c_str(),
                        werte->schrotflinte.name.c_str(), werte->pistole.name.c_str(), werte->scharfschuetze.name.c_str(),
                        static_cast<unsigned long long>(werte->pruefsumme));
    }
    if (abspiel) {
        protokoll.zeile("Abspielen: %s (%zu Takte)", o.abspielen.c_str(), abspiel->takte.size());
        if (werte && abspiel->wertePruefsumme != 0 && abspiel->wertePruefsumme != werte->pruefsumme) {
            protokoll.zeile("HINWEIS: Die Werte-Dateien wurden seit der Aufnahme geändert. "
                            "Die Aufnahme läuft deshalb anders ab als beim Aufnehmen.");
        }
    }
    protokoll.zeile("Schrift: %s (%s)", schriftFamilie(einstellungen.schrift).name,
                    schriftMitgeliefert(einstellungen.schrift, false) && schriftMitgeliefert(einstellungen.schrift, true)
                        ? "mitgeliefert aus assets/schriften"
                        : "ERSATZ: mitgelieferte Datei fehlt");
    protokoll.zeile("Symbole: %d Dateien aus assets/symbole%s", symbolAnzahl, symbolAnzahl > 0 ? "" : "  (FEHLEN: Ordner nicht gefunden)");
    protokoll.zeile("Texte: %d Einträge aus %s", anzahlTexte(), geladeneSprachDatei().c_str());
    if (!anzeige.eigeneSchrift()) {
        protokoll.zeile("Hinweis: keine Schrift gefunden (assets\\schriften, Segoe UI), es wird die eingebaute benutzt.");
    }

    // --- Fortschritt (M4b): Level, Freischaltungen, Aufgaben ---------------------------
    // Nur beim echten Spielen (oder mit --fortschritt). Abspielen, Bots, automatische Tests
    // und der Sandkasten lesen und schreiben den Spielstand nie.
    // Mit ausdrücklich angegebener Datei (--fortschritt) zählt auch eine abgespielte Aufnahme:
    // So prüfen die automatischen Prüfungen das Speichern, ohne den echten Spielstand zu berühren.
    // M5d: Der Sandkasten lässt sich im Hauptmenü ein- und ausschalten. „Geladen“ heißt: Es gibt einen
    // Spielstand für diesen Lauf; „an“ heißt: Er gilt gerade (im Sandkasten nicht).
    bool sandkasten = o.sandkasten;
    const bool fortschrittGeladen =
        istSpiel && !o.sandkasten && (o.fortschrittGesetzt || (!abspiel && !testlauf && !testSchalter));
    bool fortschrittAn = fortschrittGeladen;
    auto fortschrittPtr = std::make_unique<Fortschritt>();
    Fortschritt& fortschritt = *fortschrittPtr;
    bool fortschrittKaputt = false;
    std::string fortschrittHinweis;
    std::string fortschrittGespeichert; // so steht er gerade in der Datei (doppeltes Speichern vermeiden)
    auto heute = [&]() { return o.heuteTag >= 0 ? o.heuteTag : heuteVonUhr(); };
    if (fortschrittAn) {
        const LadeErgebnis geladen = ladeFortschritt(o.fortschrittDatei);
        fortschritt = geladen.fortschritt;
        fortschrittKaputt = geladen.hauptKaputt;
        fortschrittHinweis = geladen.meldung;
        if (geladen.neu) {
            fortschritt.saat = static_cast<std::uint64_t>(std::chrono::system_clock::now().time_since_epoch().count()) | 1u;
        } else if (!geladen.ausSicherung) {
            fortschrittGespeichert = alsText(fortschritt);
        }
        aktualisiereAufgaben(fortschritt, *werte, heute());
        const LevelStand sl = spielerLevel(werte->fortschritt, fortschritt.spielerXp);
        protokoll.zeile("Spielstand: %s%s, Spielerlevel %d (%d XP)", o.fortschrittDatei.c_str(),
                        geladen.neu ? " (neu)" : (geladen.ausSicherung ? " (aus der Sicherung)" : ""), sl.level,
                        fortschritt.spielerXp);
        if (!geladen.meldung.empty()) protokoll.zeile("HINWEIS: %s", geladen.meldung.c_str());
    } else if (istSpiel) {
        protokoll.zeile("Spielstand: aus (%s)", sandkasten ? "Sandkasten: alles frei" : "Testlauf: alles frei, nichts wird gespeichert");
    }
    // Gesperrt wird nur mit Spielstand (sonst ist alles frei).
    const Fortschritt* sperre = fortschrittAn ? &fortschritt : nullptr;
    auto rundenStartPtr = std::make_unique<Fortschritt>(fortschritt);
    Fortschritt& rundenStart = *rundenStartPtr; // für die Auswertung: Stand zu Beginn der Runde
    std::vector<std::string> rundenMeldungen;   // was in der Runde neu dazukam
    bool rundeGebucht = false;

    // Loadout (M4: beide Waffen mit ihren Bauten): aus der Aufnahme, aus der Startoption
    // --bau oder das zuletzt benutzte. Alte Bau-Texte (nur Sturmgewehr) werden mitgelesen.
    // M4b: Gesperrtes (Teile, Waffe, Rauchgranate, Perks) wird weggelassen und nicht gemerkt
    // (Ammar, 21.11.2026): Auch die gespeicherten Loadouts enthalten danach nur, was frei ist.
    auto bauSpeicherPtr = std::make_unique<BauSpeicher>();
    BauSpeicher& bauSpeicher = *bauSpeicherPtr;
    auto startLoadoutPtr = std::make_unique<Loadout>();
    Loadout& startLoadout = *startLoadoutPtr;
    if (istSpiel) {
        // Testbilder der Menüs (--test-bild) mit ausdrücklich angegebener Bauten-Datei lesen sie auch (nur lesen:
        // Geschrieben wird in einem Testlauf weiterhin nichts), damit die gespeicherten Loadouts im Bild stehen.
        if (!testlauf || (o.bautenGesetzt && !o.testBild.empty())) bauSpeicher = ladeBauSpeicher(o.bautenDatei, *werte);
        // Testläufe im Spiel (versteckte Prüfbilder) mit ausdrücklich angegebener Bauten-Datei übernehmen daraus nur
        // das Aussehen (Skin der Ich-Arme); die Loadouts bleiben wie bisher unberührt, geschrieben wird nichts.
        else if (o.bautenGesetzt) bauSpeicher.aussehen = ladeBauSpeicher(o.bautenDatei, *werte).aussehen;
        if (abspiel) startLoadout = loadoutAusText(abspiel->bau);
        else if (o.bauGesetzt) startLoadout = loadoutAusText(o.bau);
        else startLoadout = bauSpeicher.aktuell;
        const int entfernt = bereinige(startLoadout, *werte);
        if (entfernt > 0) protokoll.zeile("HINWEIS: %d Teile des Baus gibt es nicht (mehr); sie wurden weggelassen.", entfernt);
        if (!abspiel && sperre) {
            const Loadout frei = wirksamesLoadout(startLoadout, *werte, sperre);
            if (!(frei == startLoadout)) protokoll.zeile("Gesperrtes weggelassen (vorher: %s)", alsText(startLoadout).c_str());
            startLoadout = frei;
            bool geaendert = false;
            auto saeubere = [&](Loadout& l) {
                const Loadout neu = wirksamesLoadout(l, *werte, sperre);
                geaendert = geaendert || !(neu == l);
                l = neu;
            };
            saeubere(bauSpeicher.aktuell);
            for (int i = 0; i < BAU_PLAETZE; ++i) {
                if (bauSpeicher.belegt[static_cast<std::size_t>(i)]) saeubere(bauSpeicher.platz[static_cast<std::size_t>(i)]);
            }
            if (geaendert && !testlauf && !sandkasten) {
                speichereBauSpeicher(bauSpeicher, o.bautenDatei);
                protokoll.zeile("Gespeicherte Loadouts: Gesperrtes entfernt");
            }
        }
        // Spieler-Profil: Unbekanntes fällt immer weg, Gesperrtes nur mit Spielstand (die Datei bleibt, wie sie ist).
        if (!abspiel) bauSpeicher.aussehen = wirksamesAussehen(bauSpeicher.aussehen, *werte, sperre);
        protokoll.zeile("Loadout: %s", alsText(startLoadout).c_str());
    }
    auto spielerLoadoutPtr = std::make_unique<Loadout>(startLoadout);
    Loadout& spielerLoadout = *spielerLoadoutPtr; // das Loadout des Spielers (M4b: nur, was frei ist)

    waechterPhase("welt_laden");
    setzeWaechterLadeModus(true);
    auto welt = std::make_unique<Welt>(*szene, saat, werte, startLoadout);
    setzeWaechterLadeModus(false);
    if (welt->spiel()) welt->spiel()->setzeSchadenszahlen(einstellungen.schadenszahlen);
    if (istSpiel && o.testOrtGesetzt) {
        welt->spiel()->versetzeSpieler({o.testOrt[0], o.testOrt[1], o.testOrt[2]},
                                       o.testBlick ? gradZuBogen(o.testBlickGier) : welt->zustand().spiel.spieler.gier);
    }
    if (welt->spiel() && *szene == Szene::Wellen && o.testPanzerung >= 0.0f) {
        welt->spiel()->setzePanzerung(o.testPanzerung); // nur für Testbilder (M5a)
        welt->aktualisiereZustand();
    }
    if (welt->spiel() && *szene == Szene::Wellen && o.testWellenRisiko > 0) {
        welt->spiel()->testSetzeWellenPauseMitRisiko(2, WellenRisiko::MehrSpezialisten, o.testWellenRisiko >= 2,
                                                     o.testWellenRisiko >= 2 ? 2.4f : 0.0f);
        welt->aktualisiereZustand();
    }
    TestVexLauf testVexLauf;
    TestGegnerVorbereitung{.o = o, .protokoll = protokoll, .szene = szene, .welt = welt, .testVexLauf = testVexLauf}.richteEin();
    if (welt->spiel() && *szene == Szene::Wellen && o.testStromausfall) {
        welt->spiel()->testSetzeSpezialWelle(SpezialWelle::Keine, SpezialWelle::Stromausfall);
        welt->spiel()->zustandVeraenderbar().wellen.seitWellenStart = 10.0f;
        welt->aktualisiereZustand();
    }
    if (welt->spiel() && *szene == Szene::Wellen && o.testMoerserZiel) {
        welt->spiel()->testAktiviereMoerserZiel(0.42f);
        welt->aktualisiereZustand();
    }
    auto vorherPtr = std::make_unique<WeltZustand>(welt->zustand());
    WeltZustand& vorher = *vorherPtr;
    // M5a: Einschusslöcher, Staub, Funken und Hülsen (nur Darstellung, eigene Zufallsfolge).
    auto effektePtr = std::make_unique<Effekte>();
    Effekte& effekte = *effektePtr;
    effekte.zuruecksetzen(saat);
    int effektQuaderImBild = 0; // so viele Quader der Effekte hatte das zuletzt gezeichnete Bild
    int effektWeicheImBild = 0; // so viele weiche Teilchen der Effekte (M5a, Schritt 5)
    WerteWaechter waechter(o.werteOrdner);
    bool werteWaehrendAufnahmeGeaendert = false;

    if (live) {
        DisableCursor(); // sperrt den Mauszeiger; schaltet rohe Mausdaten ein
    } else if (!o.versteckt) {
        HideCursor();
    }
    float liveGier = istSpiel ? welt->zustand().spiel.spieler.gier : welt->zustand().spieler.gier;
    float liveNeigung = istSpiel ? welt->zustand().spiel.spieler.neigung : welt->zustand().spieler.neigung;
    if (o.testBlick) {
        liveGier = gradZuBogen(o.testBlickGier);
        liveNeigung = gradZuBogen(o.testBlickNeigung);
    } else if (testVexLauf.aktiv) {
        // Leicht nach oben blicken (+6°), damit der 5,5-m-Gigant inkl. 6,3-m-Schildkuppel voll im 16:9-Bild steht.
        liveNeigung = gradZuBogen(6.0f);
    }

    Aufnahme mitschnitt;
    mitschnitt.szene = szenenName;
    mitschnitt.saat = saat;
    mitschnitt.takteProSekunde = TAKTE_PRO_SEKUNDE;
    mitschnitt.wertePruefsumme = werte ? werte->pruefsumme : 0;
    mitschnitt.bau = alsText(startLoadout);

    auto bildPtr = std::make_unique<Szenenbild>();
    Szenenbild& bild = *bildPtr;
    bild.welt.reserve(2048);
    bild.nah.reserve(64);
    std::vector<double> bildzeiten;
    if (o.messen) bildzeiten.reserve(1 << 20);
    Abwechslung abwechslung;

    TaktGeber taktGeber;
    RohMausStatus rohMaus;
    bool rohMausGemeldet = false;
    bool rohMausWarAktiv = false;
    double naechsteRohMausAbfrage = 0.0;
    double naechsteWertePruefung = 0.5;

    using Uhr = std::chrono::steady_clock;
    const Uhr::time_point start = Uhr::now();
    Uhr::time_point letztesBild = start;
    bool erstesBild = true;
    bool ende = false, abgebrochen = false;
    bool updateNeustartGewuenscht = false;
    bool menueOffen = false, debugAn = false;
    bool klangprobeOffen = false;
    bool fortschrittOffen = false; // das Fortschritt-Menü (aus Hauptmenü, Pause oder Koop-Lobby geöffnet)
    bool profilOffen = false;      // Spieler-Profil: die Profil-Seite (nur aus dem Hauptmenü)
    float profilDrehung = o.testProfilDrehung * (PI / 180.0f); // Drehung der Figur in der 3D-Vorschau der Profil-Seite
    bool sandkastenMenueOffen = false; // kompaktes Experimentier-Menü im Sandkasten (F4 oder Pause)
    float klangprobeHall = -1.0f;
    int klangprobeUmgebung = 0; // 0 = Aus, 1 = Freifläche, 2 = Containerhof, 3 = Große Halle
    bool klangprobeMusik = false;
    bool klangprobeBildGespeichert = false;
    float hallJetzt = o.testHall >= 0.0f ? o.testHall : 0.05f;
    TonTaktZustand tonTakt;
    if (o.testMenue && live) {
        menueOffen = debugAn = true;
        EnableCursor();
    }
    if (o.testKlangprobe && live) {
        klangprobeOffen = true;
        EnableCursor();
    }
    bool menueBildGespeichert = false;

    // Werkbank (Taste B): Das Spiel steht, die Waffe wird groß gezeigt.
    bool werkbankOffen = false;
    auto werkbankLoadoutPtr = std::make_unique<Loadout>(startLoadout);
    Loadout& werkbankLoadout = *werkbankLoadoutPtr;
    // Welche Waffe die Werkbank zeigt (beim Öffnen die Waffe in der Hand).
    WaffenKlasse werkbankWaffe = istSpiel && welt->waffe() ? welt->waffe()->klasse : WaffenKlasse::Sturmgewehr;
    // Grundgerüst 29.11.2026: Sonderwaffe (z. B. „minigun“) nur für Prüfbank & Waffenform-Bild (waffe_pruefen.py,
    // symbole_aus_modell.py); in der Werkbank selbst nicht wählbar.
    Sonderwaffe werkbankSonderwaffe = Sonderwaffe::Keine;
    if (!o.testWerkbankWaffe.empty()) {
        if (const std::optional<WaffenKlasse> k = waffeAusKennung(o.testWerkbankWaffe)) {
            werkbankWaffe = *k;
        } else if (const std::optional<Sonderwaffe> sw = sonderwaffeAusKennung(o.testWerkbankWaffe)) {
            werkbankSonderwaffe = *sw;
            setzePruefbankSonderwaffe(*sw);
        } else if (o.testWaffePruefbank) {
            std::fprintf(stderr, "Unbekannte Waffe fuer --test-werkbank-waffe: '%s'\n", o.testWerkbankWaffe.c_str());
            return 2;
        }
    }
    WerkbankAnsicht werkbankAnsicht;
    bool werkbankBildGespeichert = false;
    std::string werkbankOrteText;
    int szenenWechsel = 0; // 1 = zum Schießstand, 2 = zur Testmap, 3 = Wellen-Modus (am Ende des Bildes ausführen)
    bool auswertungOffen = false; // Auswertung nach dem Tod im Wellen-Modus (M3)
    float herzRest = 0.0f;        // M5a, Schritt 6: Sekunden bis zum nächsten Herzschlag
    float empKnisternRest = 0.0f; // Techniker-EMP: Intervall für elektrisches Störknistern
    int herzSchlaege = 0;         // M5a, Schritt 6: so viele Herzschläge wurden gespielt (fürs Protokoll)
    float daempfungHoechstens = 0.0f; // M5a, Schritt 6: stärkste Dämpfung, die an den Ton ging (fürs Protokoll)
    float daempfungJetzt = 0.0f;  // M5a, Schritt 6: gedämpfter Ton, weich nachgeführt
    if (o.testWerkbank && live && istSpiel) {
        werkbankOffen = true;
        EnableCursor();
        menue.oeffneWerkbankFrisch();
        if (o.testWerkbankPlatz >= 0) menue.setzeWerkbankWechslerPlatz(o.testWerkbankPlatz);
        if (const std::optional<Slot> slot = slotAusKennung(o.testSlot)) {
            menue.setzeWerkbankSlot(static_cast<int>(*slot));
            if (*slot == Slot::Kosmetik || *slot == Slot::Anhaenger) {
                menue.setzeWerkbankSeite(WerkbankSeite::Skins);
                menue.setzeWerkbankAnhaenger(*slot == Slot::Anhaenger);
            } else {
                menue.setzeWerkbankSeite(WerkbankSeite::Umbau);
                menue.setzeWerkbankPopoverOffen(true);
            }
        } else if (o.testWerkbankLoadout) {
            menue.setzeWerkbankSeite(WerkbankSeite::Loadout);
        } else if (o.testWerkbankPraxis || !o.testWerkbankVorschau.empty() || o.testWerkbankUiAus) {
            menue.setzeWerkbankSeite(WerkbankSeite::Umbau);
        }
        if (o.testWerkbankPraxis) {
            menue.setzeWerkbankPraxis(true);
            menue.setzeWerkbankAlleWerte(true);
        }
        if (o.testWerkbankUiAus) menue.setzeWerkbankUiAusgeblendet(true);
        if (o.testKillserienAuswahl >= 0) menue.setzeWerkbankKillserienAuswahl(o.testKillserienAuswahl);
        if (o.testWerkbankZufall) {
            Zufall zufall(o.testWerkbankZufallSaat);
            werkbankLoadout.bauVon(werkbankWaffe) = erzeugeZufallsBau(*werte, werkbankWaffe, sperre, zufall, true, 0.22f);
        }
    }
    // Mit verstecktem Fenster gibt es kein Menü. Dann wird nur die Waffe der Werkbank
    // gezeichnet und als Bild gespeichert (stört niemanden am Bildschirm).
    const bool werkbankNurBild = (o.testWerkbank || o.testWaffePruefbank) && !live && !menueTest && istSpiel;
    if (werkbankNurBild) werkbankOffen = true;
    int pruefbankSchritt = 0; // 0=links, 1=leer, 2=rechts, 3=oben, 4=unten, 5=vorne, 6=schraeg
    WaffenPruefMeta pruefbankMetaLinks{};
    int manuelleScreenshots = 0;
    long long bilder = 0;
    double pausenZeit = 0.0;
    int mausSperrBilder = 3;
    std::uint32_t tastenGemerkt = 0; // seit dem letzten Takt neu gedrückt
    bool clickWinkelGemerkt = false; // exakte Blickrichtung im Moment des Schuss-Klicks (Sub-Tick-Aim)
    float clickGier = 0.0f;
    float clickNeigung = 0.0f;
    UmschaltZustand umschalt;        // M5d, Schritt 15.2: Halten/Umschalten für Zielen, Ducken, Sprinten
    std::vector<std::uint64_t> killTakte; // Takte der ersten Kills (fürs Protokoll)
    std::vector<std::uint64_t> explosionsTakte; // Takte der ersten Explosionen (M5a, Schritt 5; fürs Protokoll)
    std::vector<std::uint64_t> rauchTakte;      // Takte, in denen Rauchgranaten aufgehen (M5a, Schritt 5)
    float letztesWackeln[5] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f}; // Wackeln und Ruck im zuletzt gebauten Bild (Bogenmaß; Sichtfeld-Anteil)
    std::vector<Vec3> killOrte;
    int tode = 0;
    std::string meldung;             // kurze Einblendung oben in der Mitte
    double meldungBis = 0.0;
    std::string notizText; // kurze Meldung unten rechts (M5d, Schritt 16.2), z. B. nach F12
    double notizStart = 0.0;
    // M5d, Schritt 16.3: Das Teil unter der Maus ist an der Waffe in der Werkbank zu sehen (Vorschau).
    bool werkbankVorschauAktiv = false;
    int werkbankVorschauSlot = -1;
    std::string werkbankVorschauTeil;
    bool werkbankVorschauWaffeAktiv = false;
    WaffenKlasse werkbankVorschauWaffe = WaffenKlasse::Sturmgewehr;
    bool neuGeaendert = false; // eine Marke „NEU“ wurde angesehen: beim Schließen der Werkbank speichern
    SchiessstandTest schiessstandTest;
    bool testSchiessstandKlick = false; // Testschalter: „klickt“ den Knopf „Im Schießstand testen“
    std::string ablaufBild;             // Testschalter: dieses Bild am Ende des Bildes speichern
    int torAnsagen = 0, torVorher = -1; // fürs Protokoll: wie oft die Anzeige ein Tor angesagt hat (M5d, Schritt 16.2)
    Color meldungFarbe = RAYWHITE;
    std::vector<Einblendung> einblendungen; // M4b: Levelaufstieg, Aufgaben, Tarnmuster
    if (o.testEinblendung && werte) {
        const std::string w = werte->grundwaffe(startLoadout.primaer).name;
        einblendungen.push_back({w + " Level 4 – neu: Holo-Visier und Leichter Schaft", farbeFuer(FortschrittsMeldung::Art::WaffenLevel), 0.0});
        einblendungen.push_back({"Spielerlevel 4 – neu: " + werte->mp.name, farbeFuer(FortschrittsMeldung::Art::SpielerLevel), 0.0});
        einblendungen.push_back({"Tägliche Aufgabe erledigt: 5 Kills mit dem Messer (+1500 XP)", farbeFuer(FortschrittsMeldung::Art::Aufgabe), 0.0});
        einblendungen.push_back({w + ": Tarnmuster „Flecktarn“ freigeschaltet", farbeFuer(FortschrittsMeldung::Art::Tarnmuster), 0.0});
    }
    if (!fortschrittHinweis.empty()) {
        meldung = Tw(fortschrittHinweis);
        meldungFarbe = Color{255, 190, 110, 255};
        meldungBis = 12.0;
    } else if (sandkasten && istSpiel) {
        meldung = Tw("Sandkasten: alles frei, Werkbank (B) immer offen, Menü mit F4. Es wird nichts gespeichert.");
        meldungFarbe = Color{255, 222, 110, 255};
        meldungBis = 8.0;
    }

    // --- Online-Konto (M6): strikt getrennt vom lokalen Offline-Stand ---------------------
    auto kontoClientPtr = std::make_unique<KontoClient>(werte, "sitzung.toml");
    KontoClient& kontoClient = *kontoClientPtr;
    bool onlineModus = false;
    bool kontoOffen = false;
    bool kontoBeimStart = false;
    bool autoLoginAktiv = false;
    bool onlineSoloStartet = false;
    bool soloPauseGesendet = false;
    bool onlineBautenSchmutzig = false;
    double onlineBautenSeit = 0.0;
    auto offlineFortschrittPtr = std::make_unique<Fortschritt>(fortschritt);
    Fortschritt& offlineFortschritt = *offlineFortschrittPtr;
    auto offlineBautenPtr = std::make_unique<BauSpeicher>(bauSpeicher);
    BauSpeicher& offlineBauten = *offlineBautenPtr;
    auto offlineLoadoutPtr = std::make_unique<Loadout>(spielerLoadout);
    Loadout& offlineLoadout = *offlineLoadoutPtr;
    std::vector<std::string> gesehenNeuListe;

    auto wechselZuOnline = [&](Fortschritt&& onlineF, BauSpeicher&& onlineB, const std::string& kontoName) {
        if (!onlineModus) {
            offlineFortschritt = fortschritt;
            offlineBauten = bauSpeicher;
            offlineLoadout = spielerLoadout;
        }
        onlineModus = true;
        onlineBautenSchmutzig = false;
        fortschritt = std::move(onlineF);
        bauSpeicher = std::move(onlineB);
        spielerLoadout = wirksamesLoadout(bauSpeicher.aktuell, *werte, fortschrittAn ? &fortschritt : nullptr);
        if (!kontoName.empty()) einstellungen.spielerName = kontoName;
        if (welt && istSpiel) welt->setzeLoadout(spielerLoadout);
        kontoOffen = false;
        kontoBeimStart = false;
        autoLoginAktiv = false;
        protokoll.zeile("Online-Konto aktiv: %s (Spielerlevel %d, %d XP)", kontoName.c_str(),
                        spielerLevel(werte->fortschritt, fortschritt.spielerXp).level, fortschritt.spielerXp);
    };
    auto wechselZuOffline = [&]() {
        if (!onlineModus) return;
        fortschritt = offlineFortschritt;
        bauSpeicher = offlineBauten;
        spielerLoadout = offlineLoadout;
        einstellungen.spielerName = "Spieler";
        if (welt && istSpiel) welt->setzeLoadout(spielerLoadout);
        onlineModus = false;
        onlineBautenSchmutzig = false;
        protokoll.zeile("Auf lokalen Offline-Spielstand gewechselt");
    };

    // Speichert den lokalen Spielstand (M4b): im Online-Modus nie lokal schreiben (dort bucht nur der Server).
    auto speichereSpielstand = [&](const char* anlass) {
        if (!fortschrittAn || onlineModus) return;
        const std::string text = alsText(fortschritt);
        if (text == fortschrittGespeichert) return; // nichts Neues
        std::string fehler;
        if (speichereFortschritt(fortschritt, o.fortschrittDatei, &fortschrittKaputt, &fehler)) {
            fortschrittGespeichert = text;
            protokoll.zeile("Spielstand gespeichert (%s): Spielerlevel %d, %d XP", anlass,
                            spielerLevel(werte->fortschritt, fortschritt.spielerXp).level, fortschritt.spielerXp);
        } else {
            protokoll.zeile("FEHLER: Spielstand nicht gespeichert (%s): %s", anlass, fehler.c_str());
            meldung = Tw("Der Spielstand konnte nicht gespeichert werden:\n") + fehler;
            meldungFarbe = Color{255, 140, 130, 255};
            meldungBis = 0.0; // wird unten auf die Laufzeit gesetzt
        }
    };
    // Bucht das Ende einer lokalen Runde (Tod oder Beenden mitten in der Runde) und speichert.
    auto beendeRunde = [&](const char* anlass) {
        if (!fortschrittAn || onlineModus || rundeGebucht || !welt->spiel() || welt->szene() != Szene::Wellen) return;
        const WellenZustand& wz = welt->zustand().spiel.wellen;
        if (wz.welle < 1) return; // vor Welle 1 gab es nichts zu verdienen
        bucheRundenEnde(fortschritt, *werte, wz.welle, wz.zeit, welt->zustand().spiel.anzeige); // M5d: mit den Zählern der Runde
        rundeGebucht = true;
        speichereSpielstand(anlass);
    };
    WellenPhase fortschrittPhase = istSpiel ? welt->zustand().spiel.wellen.phase : WellenPhase::Aus;

    // --- Hauptmenü und Pause (M5d, Schritt 14) -----------------------------------------
    // imHauptmenue: Das Hauptmenü ist der Ort, an dem man gerade ist (Werkbank, Einstellungen und das
    // Koop-Fenster können darüber offen sein). Die Welt dahinter ist der Wellen-Modus, sie steht.
    bool imHauptmenue = o.hauptmenue && menueAn && istSpiel;
    bool pauseOffen = menueAn && istSpiel && (o.testBild == "pause" || o.testBild == "pause_fortschritt");
    if (o.testBild == "frage" && imHauptmenue) menue.oeffneBeendenFrage();
    // Schritt beim ersten Start (17.5): liegt über dem Hauptmenü, bis „Los geht's“ gedrückt ist.
    bool ersterStartOffen = imHauptmenue && ((echtesSpielen && ohneEinstellungsDatei) || o.testBild == "erster_start");
    if (ersterStartOffen) protokoll.zeile("Erster Start: Es gibt noch keine %s; der Einstell-Schritt steht vor dem Hauptmenü", o.einstellungsDatei.c_str());
    // M6: Konto-Login beim echten Spielstart (oder Testbild "konto"). Wenn ein gespeichertes Token existiert,
    // läuft die Anmeldung automatisch im Hintergrund; sonst erscheint nach dem Erster-Start-Schritt das Login-Fenster.
    if (o.testBild == "konto" && imHauptmenue) {
        kontoOffen = true;
        kontoBeimStart = true;
    } else if (imHauptmenue && echtesSpielen && !einstellungen.kontoApi.empty()) {
        if (kontoClient.starteAutoLogin(einstellungen.kontoApi)) {
            autoLoginAktiv = true;
        } else {
            kontoOffen = true;
            kontoBeimStart = true;
        }
    }
    // Alt-Tab (17.1): Verliert das Fenster den Vordergrund, geht allein die Pause auf (im Koop läuft die Runde weiter).
    const bool altTabPause = (echtesSpielen || o.testFokusWeg >= 0.0) && menueAn && istSpiel;
    const std::string paketVersion = paketVersionText(); // leer außerhalb eines Pakets für Freunde
    bool hatteFokus = false;       // erst wenn das Fenster einmal vorn war, zählt ein Verlust (nicht schon beim Laden)
    bool fokusVorher = true;
    bool zeigerFrei = false; // der Mauszeiger ist gerade frei (für die Menüs)
    bool testBildGespeichert = false;
    bool testKoopGestartet = false;    // Testbild „koop_runde“: Start schon gesendet
    double testKoopImSpielSeit = -1.0; // Testbild „koop_runde“: seit wann die Runde läuft
    bool rundeVonHandBeendet = false; // „Runde beenden“ aus der Pause: Die Welt steht hinter der Auswertung still
    int ablaufSchritt = 0;            // --test-ablauf: nächster Schritt
    // Testschalter drücken Knöpfe, indem sie hier eine Wahl hinterlegen: Sie läuft dann durch dieselbe Stelle wie ein
    // echter Klick im Hauptmenü bzw. in der Pause (so prüfen die Tests die echten Wege, keine Kopie davon).
    MenueAktion testHauptAktion = MenueAktion::Keine;
    // Testbild „pause_fortschritt“: in der Pause wie ein Klick auf „Fortschritt“ (prüft den Weg aus der Runde).
    MenueAktion testPauseAktion = pauseOffen && o.testBild == "pause_fortschritt" ? MenueAktion::Fortschritt : MenueAktion::Keine;
    int fahrtBild = 0;                // --test-bild fahrt: nächstes Bild der Kamerafahrt
    long long fahrtOffenSeit = -1;    // --test-bild fahrt: seit diesem Bild ist die Werkbank offen
    int rueckkehrSchritt = 0;         // --test-bild rueckkehr: 15-Sekunden-Bildfolge (M5d, Schritt 15.3)
    double rueckkehrStartZeit = -1.0;
    // Die 3D-Szene hinter Hauptmenü und Koop-Lobby (Werkstatt mit Loadout-Tisch und Tor, M5d Schritt 14.4 und 14.6).
    MenueKamera menueKamera;
    Stimmung menueLicht = stimmungNachmittag();
    int werkbankNachFahrt = -1; // >= 0: Die Kamera fährt zur Werkbank; danach öffnet sie in diesem Reiter
    // Weiches UI-Ein-/Ausblenden (~0,15 s) und sauberer Direktausstieg per B zwischen Hauptmenü und Werkbank.
    constexpr float UI_BLEND_DAUER = 0.15f;
    float hauptmenueUiAlpha = 1.0f;
    bool hauptmenueBlendetAus = false;
    bool hauptmenueEigeneBlende = false;
    float werkbankUiAlpha = 1.0f;
    bool werkbankBlendetAus = false;
    WaffenKlasse werkbankRueckWaffe = werkbankWaffe;
    WerkbankSeite werkbankSeiteVorher = WerkbankSeite::Loadout;
    std::array<std::string, MAX_KOOP_SPIELER> lobbyLoadoutText;
    auto lobbyLoadoutPtr = std::make_unique<std::array<Loadout, MAX_KOOP_SPIELER>>();
    auto& lobbyLoadout = *lobbyLoadoutPtr;
    // Sandkasten ein- und ausschalten: Dort ist alles frei und nichts wird gespeichert. Die echten Bauten und
    // das echte Loadout werden beim Einschalten gemerkt und beim Ausschalten zurückgeholt.
    auto bauSpeicherEchtPtr = std::make_unique<BauSpeicher>();
    BauSpeicher& bauSpeicherEcht = *bauSpeicherEchtPtr;
    auto loadoutEchtPtr = std::make_unique<Loadout>();
    Loadout& loadoutEcht = *loadoutEchtPtr;
    bool sandkastenGemerkt = false;
    auto setzeSandkasten = [&](bool an) {
        if (an == sandkasten || o.sandkasten) return; // mit --sandkasten gestartet: bleibt Sandkasten
        if (an) {
            speichereSpielstand("vor dem Sandkasten");
            bauSpeicherEcht = bauSpeicher;
            loadoutEcht = spielerLoadout;
            sandkastenGemerkt = true;
            sandkasten = true;
            fortschrittAn = false;
            sperre = nullptr;
            protokoll.zeile("Sandkasten an: alles frei, nichts wird gespeichert");
        } else {
            sandkasten = false;
            fortschrittAn = fortschrittGeladen;
            sperre = fortschrittAn ? &fortschritt : nullptr;
            if (sandkastenGemerkt) {
                bauSpeicher = bauSpeicherEcht;
                spielerLoadout = loadoutEcht;
            }
            sandkastenGemerkt = false;
            protokoll.zeile("Sandkasten aus: Spielstand und Bauten gelten wieder");
        }
    };

    // Testschalter: die Auswertung sofort zeigen, mit einer ausgedachten Runde (ohne zu speichern).
    auto testAuswertungNachherPtr = std::make_unique<Fortschritt>(fortschritt);
    Fortschritt& testAuswertungNachher = *testAuswertungNachherPtr;
    std::vector<std::string> testAuswertungMeldungen;
    bool auswertungBildGespeichert = false;
    if (o.testAuswertung && istSpiel) {
        const int primaer = static_cast<int>(startLoadout.primaer);
        auto buche = [&](const FortschrittsEreignis& e) {
            for (const FortschrittsMeldung& m : bucheEreignis(testAuswertungNachher, *werte, e)) testAuswertungMeldungen.push_back(m.text);
        };
        for (int welle = 1; welle <= 7; ++welle) {
            FortschrittsEreignis w;
            w.art = FortschrittsEreignis::Art::Welle;
            w.welle = welle;
            buche(w);
            for (int i = 0; i < 8 + 3 * (welle - 1); ++i) {
                FortschrittsEreignis k;
                k.gegner = welle >= 4 && i == 0 ? GegnerTyp::Gepanzerter : GegnerTyp::Soldat;
                k.quelle = i % 9 == 8 ? KillQuelle::Messer : KillQuelle::Waffe;
                k.waffe = k.quelle == KillQuelle::Waffe ? (i % 6 == 5 ? static_cast<int>(WaffenKlasse::Pistole) : primaer) : -1;
                k.kopf = i % 4 == 0;
                k.xp = (k.gegner == GegnerTyp::Gepanzerter ? werte->gepanzerter.xpKill : werte->soldat.xpKill) +
                       (k.kopf ? werte->soldat.xpKopfschuss : 0);
                buche(k);
            }
        }
    }

    // Anzeige der Bildrate: Mittel über jeweils eine halbe Sekunde.
    double fpsFensterZeit = 0.0;
    int fpsFensterBilder = 0;
    double fpsAnzeige = 0.0;
    double bildMs = 0.0;

    // Koop-Multiplayer (M6-Einschub)
    auto koopPtr = std::make_unique<KoopClient>();
    KoopClient& koop = *koopPtr;
    auto netzFortschrittPtr = std::make_unique<Fortschritt>();
    auto netzBautenPtr = std::make_unique<BauSpeicher>();
    auto bildZustandPtr = std::make_unique<WeltZustand>();
    bool koopVerbindenOffen = o.koop && live;
    bool zuschauerFirstPerson = true;
    int zuschauerIndex = 0;
    if (!o.koopName.empty()) einstellungen.spielerName = o.koopName;
    if (!o.koopServer.empty()) einstellungen.koopServer = o.koopServer;
    if (o.koopPort > 0) einstellungen.koopPort = o.koopPort;
    einstellungen.begrenze();
    // Testbilder der übrigen Menüs (M5d): das Menü öffnen, das fotografiert werden soll.
    if (menueTest) {
        MenueTestVorbereitung{.o = o, .werte = werte, .menue = menue, .tonGeraete = tonGeraete, .sperre = sperre,
            .welt = welt, .vorher = vorher, .menueOffen = menueOffen, .fortschrittOffen = fortschrittOffen,
            .profilOffen = profilOffen, .sandkastenMenueOffen = sandkastenMenueOffen, .werkbankOffen = werkbankOffen,
            .werkbankLoadout = werkbankLoadout, .werkbankWaffe = werkbankWaffe, .koopVerbindenOffen = koopVerbindenOffen}.richteEin();
    }
    if (koopVerbindenOffen && netzAn) {
        if (live) EnableCursor();
        if (!o.koopServer.empty()) {
            const Loadout lo = wirksamesLoadout(spielerLoadout, *werte, sperre);
            koop.verbinde(einstellungen.koopServer, static_cast<std::uint16_t>(einstellungen.koopPort),
                          einstellungen.spielerName, lo);
        }
    }

    int skinLetzteSchussNr = 0;
    int skinLetzteWaffe = -1;
    double skinLetzteHitzeZeit = -1.0;
    float skinAktuelleHitze = 0.0f;
    double letzteTankExplosionZeit = -100.0;
    double letzteDrohneExplosionZeit = -100.0;
    bool letzteDrohneSelbst = false;
    double letzteVexAnkuendigungZeit = -100.0;
    double letzteVexPhaseWechselZeit = -100.0;
    int letzteVexPhaseWechselNr = 0;
    double letzteVexSchildBruchZeit = -100.0;
    double letzteVexModulZerstoertZeit = -100.0;
    int letzteVexModulZerstoertTeil = -1;
    double letzteVexLeibwaechterZeit = -100.0;
    int letzteVexLeibwaechterTyp = -1;
    double letzteVexBesiegtZeit = -100.0;
    int letzteVexBesiegtBuff = 0;
    double letzteTeamStreakZeit = -100.0;
    int letzteTeamStreakArt = -1;
    std::string letzteTeamStreakName;
    double letzteFfZeit = -100.0;
    bool letzteFfOpfer = false;
    bool letzteFfBoden = false;
    std::string letzteFfName;
    bool hardcoreModus = false;
    bool testFreezeAusgefuehrt = false;

    waechterPhase("hauptschleife_start");
    if (echtesSpielen || o.testFreeze) starteFreezeWaechter();
    GpuRahmenBremse gpuBremse;

    while (!ende) {
        const Uhr::time_point jetzt = Uhr::now();
        const double bildzeit = std::chrono::duration<double>(jetzt - letztesBild).count();
        // Laufzeit ohne die Pausen, in denen ein Screenshot gespeichert wurde.
        const double laufzeit = std::chrono::duration<double>(jetzt - start).count() - pausenZeit;
        letztesBild = jetzt;
        {
            const char* modusName = koop.imSpiel() ? (koop.istSolo() ? "online_solo" : "koop")
                                                   : (sandkasten ? "sandkasten" : "offline");
            const int welleNr = (istSpiel && welt) ? welt->zustand().spiel.wellen.welle : 0;
            const std::uint64_t taktNr = welt ? welt->zustand().takt : 0;
            const int gegnerAnz = (istSpiel && welt && welt->spiel()) ? welt->spiel()->lebendeSoldaten() : 0;
            waechterHerzschlag("frame_beginn", szenenName.c_str(), modusName, welleNr, taktNr, gegnerAnz,
                               static_cast<float>(bildzeit * 1000.0), IsWindowFocused(), IsWindowMinimized());
        }
        if (!erstesBild) {
            if (o.messen) bildzeiten.push_back(bildzeit);
            fpsFensterZeit += bildzeit;
            ++fpsFensterBilder;
            if (fpsFensterZeit >= 0.5) {
                fpsAnzeige = fpsFensterBilder / fpsFensterZeit;
                bildMs = 1000.0 * fpsFensterZeit / fpsFensterBilder;
                fpsFensterZeit = 0.0;
                fpsFensterBilder = 0;
            }
        }

        // --- Online-Konto-Antworten aus dem Hintergrund-Thread abholen (M6) ------
        waechterPhase("frame_netz");
        if (netzAn) {
            KontoAntworten{.einstellungen = einstellungen, .werte = werte,
                .sichereEinstellungen = std::ref(sichereEinstellungen), .menue = menue, .sperre = sperre,
                .bauSpeicher = bauSpeicher, .spielerLoadout = spielerLoadout, .werkbankOffen = werkbankOffen,
                .meldung = meldung, .meldungBis = meldungBis, .meldungFarbe = meldungFarbe, .kontoClient = kontoClient,
                .onlineModus = onlineModus, .kontoOffen = kontoOffen, .kontoBeimStart = kontoBeimStart,
                .autoLoginAktiv = autoLoginAktiv, .onlineSoloStartet = onlineSoloStartet,
                .onlineBautenSchmutzig = onlineBautenSchmutzig, .onlineBautenSeit = onlineBautenSeit,
                .wechselZuOnline = std::ref(wechselZuOnline), .wechselZuOffline = std::ref(wechselZuOffline),
                .koop = koop, .netzFortschrittPtr = netzFortschrittPtr, .netzBautenPtr = netzBautenPtr,
                .laufzeit = laufzeit}.hole();
        }

        // Spieler-Profil (v15): Der Koop-Client kennt immer das aktuelle Aussehen (reist beim Beitritt mit; eine
        // Änderung in Lobby oder Runde geht sofort an den Server).
        if (netzAn && werte) {
            const int level = fortschrittAn ? spielerLevel(werte->fortschritt, fortschritt.spielerXp).level : 0;
            koop.setzeAussehen(aussehenZuNetz(*werte, bauSpeicher.aussehen, level));
        }
        // --- Koop-Netzwerk aktualisieren (M6-Einschub) -------------------------
        if (netzAn && koop.aktiv()) {
            KoopNetzBild{.o = o, .protokoll = protokoll, .szenenName = szenenName, .szene = szene,
                .einstellungen = einstellungen, .werte = werte, .ton = ton, .tonAn = tonAn,
                .fortschrittAn = fortschrittAn, .fortschritt = fortschritt, .heute = std::ref(heute), .sperre = sperre,
                .rundenStart = rundenStart, .rundenMeldungen = rundenMeldungen, .rundeGebucht = rundeGebucht,
                .spielerLoadout = spielerLoadout, .welt = welt, .vorher = vorher, .effekte = effekte,
                .liveGier = liveGier, .liveNeigung = liveNeigung, .taktGeber = taktGeber, .menueOffen = menueOffen,
                .klangprobeOffen = klangprobeOffen, .fortschrittOffen = fortschrittOffen,
                .sandkastenMenueOffen = sandkastenMenueOffen, .tonTakt = tonTakt, .werkbankOffen = werkbankOffen,
                .werkbankLoadout = werkbankLoadout, .szenenWechsel = szenenWechsel, .auswertungOffen = auswertungOffen,
                .mausSperrBilder = mausSperrBilder, .tastenGemerkt = tastenGemerkt,
                .clickWinkelGemerkt = clickWinkelGemerkt, .umschalt = umschalt, .meldung = meldung,
                .meldungBis = meldungBis, .meldungFarbe = meldungFarbe, .einblendungen = einblendungen,
                .kontoClient = kontoClient, .onlineModus = onlineModus, .kontoOffen = kontoOffen,
                .onlineSoloStartet = onlineSoloStartet, .soloPauseGesendet = soloPauseGesendet,
                .beendeRunde = std::ref(beendeRunde), .fortschrittPhase = fortschrittPhase,
                .imHauptmenue = imHauptmenue, .pauseOffen = pauseOffen, .koop = koop,
                .netzFortschrittPtr = netzFortschrittPtr, .koopVerbindenOffen = koopVerbindenOffen, .laufzeit = laufzeit}.aktualisiere();
        }
        const bool koopOverlay =
            koopVerbindenOffen || koop.phase() == KoopClient::Phase::Verbinden || koop.phase() == KoopClient::Phase::Lobby;
        const bool lobbyJetzt = koop.phase() == KoopClient::Phase::Lobby && !koop.istSolo();
        const bool koopImSpiel = koop.imSpiel();
        const bool echtesKoopImSpiel = koopImSpiel && !koop.istSolo();
        if (testKoopRunde && koopImSpiel && testKoopImSpielSeit < 0.0) testKoopImSpielSeit = laufzeit;
        const Fortschritt* aktiveSperre = (koop.aktiv() && koop.allesFrei()) ? nullptr : sperre;

        // Nicht-blockierende Hintergrund-Update-Prüfung (alle 30 s, 10 s bei Fehler; nur in installiertem Paket & außerhalb aktiver Gefechte).
        if (echtesSpielen && !o.keinUpdate && !paketVersion.empty()) {
            const bool imMenueOderNachRunde =
                imHauptmenue || koopOverlay || auswertungOffen ||
                (istSpiel && welt->zustand().spiel.wellen.phase == WellenPhase::Ende);
            static bool updateFokusVorher = true;
            const bool updateFokusJetzt = IsWindowFocused();
            if (imMenueOderNachRunde && !updateFokusVorher && updateFokusJetzt) {
                fordereUpdatePruefungAn(false);
            }
            updateFokusVorher = updateFokusJetzt;
            aktualisiereHintergrundUpdate(imMenueOderNachRunde);
        }
        if (nehmeUpdateNeustartWunsch()) {
            updateNeustartGewuenscht = true;
            ende = true;
        }

        // --- Fenster, Menü und Sondertasten ------------------------------------
        if (WindowShouldClose()) {
            ende = true;
            abgebrochen = true;
        }
        bool menueSchliessen = false;
        bool werkbankSchliessen = false;
        bool fortschrittSchliessen = false;
        bool profilSchliessen = false;
        // --test-ablauf: fester Ablauf durch die Menüs ohne Eingaben (prüft, was dabei gespeichert wird).
        TestAblauf{.o = o, .protokoll = protokoll, .szenenName = szenenName, .szene = szene, .ablaufTest = ablaufTest,
            .werte = werte, .menue = menue, .sperre = sperre, .spielerLoadout = spielerLoadout, .ende = ende,
            .werkbankOffen = werkbankOffen, .werkbankLoadout = werkbankLoadout, .werkbankWaffe = werkbankWaffe,
            .werkbankAnsicht = werkbankAnsicht, .szenenWechsel = szenenWechsel, .schiessstandTest = schiessstandTest,
            .testSchiessstandKlick = testSchiessstandKlick, .ablaufBild = ablaufBild, .imHauptmenue = imHauptmenue,
            .pauseOffen = pauseOffen, .ablaufSchritt = ablaufSchritt, .testHauptAktion = testHauptAktion,
            .testPauseAktion = testPauseAktion, .menueKamera = menueKamera, .laufzeit = laufzeit,
            .werkbankSchliessen = werkbankSchliessen}.schritt();
        // Alt-Tab im echten Vollbild: raylib schaltet GLFW_AUTO_ICONIFY ab, sodass ein exklusives
        // Vollbildfenster beim Wegwechseln über anderen Fenstern kleben bleibt. Beim Fokusverlust
        // minimieren wir es wie unter Windows üblich (im Randlosen Fenster überdecken andere Fenster es direkt).
        if (live && !o.versteckt && o.testFokusWeg < 0.0) {
            static bool fensterHatteFokus = false;
            static bool fensterFokusVorher = true;
            const bool fokusJetzt = IsWindowFocused();
            if (fokusJetzt) fensterHatteFokus = true;
            if (fensterHatteFokus && fensterFokusVorher && !fokusJetzt && IsWindowFullscreen() && !IsWindowMinimized()) {
                MinimizeWindow();
            }
            fensterFokusVorher = fokusJetzt;
        }
        // M5d, Schritt 17.1: Alt-Tab. Das Fenster läuft im Hintergrund weiter (Koop!), aber allein geht die Pause auf:
        // Die Zeit steht, und beim Zurückkommen wartet das Pause-Menü, statt dass man mitten im Gefecht steht.
        if (altTabPause) {
            const bool fokus = o.testFokusWeg >= 0.0 ? laufzeit < o.testFokusWeg : IsWindowFocused();
            if (fokus) hatteFokus = true;
            if (hatteFokus && fokusVorher && !fokus) {
                const bool koopLaeuft = koop.phase() != KoopClient::Phase::Aus && !koop.istSolo();
                const bool anderesOffen = menueOffen || klangprobeOffen || fortschrittOffen || werkbankOffen || auswertungOffen ||
                                          imHauptmenue || pauseOffen || sandkastenMenueOffen || koopVerbindenOffen || kontoOffen || koopLaeuft;
                if (!anderesOffen) {
                    pauseOffen = true;
                    protokoll.zeile("Pause: Das Fenster ist nicht mehr im Vordergrund (Takt %llu)",
                                    static_cast<unsigned long long>(welt->zustand().takt));
                } else {
                    protokoll.zeile("Fenster nicht mehr im Vordergrund: keine Pause (%s)",
                                    koopLaeuft ? "Koop läuft weiter" : "ein Menü ist offen");
                }
            }
            fokusVorher = fokus;
        }
        if (IsKeyPressed(KEY_ESCAPE)) {
            // M5d, Entscheidung 14: Esc beendet das Spiel nicht mehr, sondern schließt das offene Menü bzw. öffnet
            // die Pause. Ohne Menüs (Probe, Belastungstest, Abspielen) und mit --esc-beendet bleibt Esc das Ende.
            const bool escMenues = live && istSpiel && !o.escBeendet;
            if (klangprobeOffen) {
                klangprobeOffen = false;
                menueOffen = true;
                if (tonAn) ton.spiele(Klang::MenueKlick);
            } else if (!escMenues) {
                ende = true;
                abgebrochen = !live; // im normalen Spiel ist Esc das reguläre Ende
            } else if (menue.frageOffen()) {
                // Die Rückfrage schließt sich selbst (Esc = Abbrechen).
            } else if (menueOffen) {
                if (!menue.einstellungenFangenEsc()) menueSchliessen = true;
            } else if (fortschrittOffen) {
                fortschrittSchliessen = true;
            } else if (werkbankOffen) {
                if (!menue.werkbankVerarbeiteEsc()) werkbankSchliessen = true;
            } else if (sandkastenMenueOffen) {
                sandkastenMenueOffen = false;
                if (tonAn) ton.spiele(Klang::MenueKlick);
            } else if (koopOverlay || imHauptmenue || auswertungOffen) {
                // Koop-Fenster und Auswertung haben eigene Knöpfe; das Hauptmenü fragt selbst nach.
            } else if (!pauseOffen && *szene == Szene::Schiessstand &&
                       schiessstandTest.herkunft != SchiessstandHerkunft::Keine) {
                // Im Schießstand bringt Esc direkt zurück in das Menü, aus dem man gekommen ist.
                schiessstandTest.zurueck = true;
                szenenWechsel = 4;
                if (tonAn) ton.spiele(Klang::MenueKlick);
            } else {
                pauseOffen = !pauseOffen;
                if (tonAn) ton.spiele(Klang::MenueKlick);
                if (pauseOffen) protokoll.zeile("Pause (Takt %llu)", static_cast<unsigned long long>(welt->zustand().takt));
            }
        }
        if (o.dauer > 0.0 && laufzeit >= o.dauer) ende = true;
        if (IsKeyPressed(KEY_F3)) debugAn = !debugAn;
        // Sandkasten-Experimentier-Menü (Taste F4): in einer Sandkasten-Wellenrunde jederzeit umschaltbar.
        if (live && sandkasten && istSpiel && *szene == Szene::Wellen && !koopImSpiel &&
            !imHauptmenue && !menueOffen && !klangprobeOffen && !pauseOffen && !fortschrittOffen &&
            !werkbankOffen && !auswertungOffen && !koopOverlay && !kontoOffen &&
            IsKeyPressed(KEY_F4)) {
            sandkastenMenueOffen = !sandkastenMenueOffen;
            if (tonAn) ton.spiele(Klang::MenueKlick);
        }
        // Im normalen Wellen-Modus geht die Werkbank nur in der Vorbereitung und nach der Runde; im Sandkasten immer.
        const WellenPhase phase = istSpiel ? welt->zustand().spiel.wellen.phase : WellenPhase::Aus;
        const bool werkbankErlaubt =
            sandkasten || koop.phase() == KoopClient::Phase::Lobby || phase == WellenPhase::Aus ||
            phase == WellenPhase::Vorbereitung || phase == WellenPhase::Ende;
        // Werkbank-Taste (Standard B) schließt die offene Werkbank immer. Öffnen geht im Spiel und in der Koop-Lobby,
        // nicht im Hauptmenü und nicht im Koop-Reiter (dort tippt man Buchstaben).
        if (live && istSpiel && !menueOffen && !klangprobeOffen && !pauseOffen && !fortschrittOffen && werkbankNachFahrt < 0 &&
            (werkbankOffen || lobbyJetzt || (!koopVerbindenOffen && !imHauptmenue)) &&
            koop.phase() != KoopClient::Phase::Verbinden &&
            istTasteCodeNeuGedrueckt(einstellungen.tasten[static_cast<std::size_t>(Aktion::Werkbank)])) {
            if (!werkbankOffen && schiessstandTest.aktiv && *szene == Szene::Schiessstand && !imHauptmenue) {
                // „Im Schießstand testen“: Die Werkbank-Taste bringt genau dorthin zurück, wo man war.
                schiessstandTest.zurueck = true;
                szenenWechsel = 4;
            } else if (werkbankOffen) {
                werkbankSchliessen = true;
            } else if (!werkbankErlaubt) {
                meldung = Tw("Die Werkbank geht nur vor Welle 1 und nach der Runde.");
                meldungFarbe = Color{255, 222, 110, 255};
                meldungBis = laufzeit + 2.5;
            } else {
                sandkastenMenueOffen = false;
                auswertungOffen = false;
                werkbankOffen = true;
                menue.oeffneWerkbankFrisch();
                werkbankSeiteVorher = WerkbankSeite::Loadout;
                werkbankAnsicht = WerkbankAnsicht{};
                setzeWerkbankBuehnenModus(werkbankAnsicht, WerkbankBuehnenModus::Loadout, true);
                werkbankBlendetAus = false;
                werkbankUiAlpha = (menueTest || ablaufTest || o.versteckt) ? 1.0f : 0.0f;
                if (tonAn && live) ton.spiele(Klang::WerkbankOeffnen);
                if (fortschrittAn) aktualisiereAufgaben(fortschritt, *werte, heute());
                werkbankLoadout = wirksamesLoadout(spielerLoadout, *werte, aktiveSperre);
                werkbankWaffe = welt->waffe()->klasse;
                werkbankRueckWaffe = werkbankWaffe;
                protokoll.zeile("Werkbank geöffnet (Takt %llu)", static_cast<unsigned long long>(welt->zustand().takt));
            }
        }
        // Einstellungs-Taste (Standard F1) im Spiel und in der Koop-Lobby; schließen geht immer (außer beim Tasten-Erfassen).
        if (live && !werkbankOffen && werkbankNachFahrt < 0 && (!imHauptmenue || lobbyJetzt || menueOffen || klangprobeOffen) &&
            !pauseOffen && !fortschrittOffen && !menue.einstellungenFangenEsc() &&
            istTasteCodeNeuGedrueckt(einstellungen.tasten[static_cast<std::size_t>(Aktion::Einstellungen)])) {
            if (klangprobeOffen) {
                klangprobeOffen = false;
                menueSchliessen = true;
                menueOffen = true;
            } else if (menueOffen) {
                menueSchliessen = true;
            } else {
                menueOffen = true;
                if (tonGeraete.empty()) tonGeraete = Ton::ausgabeGeraete();
                if (tonAn) ton.spiele(Klang::MenueKlick);
                protokoll.zeile("Einstellungsmenü geöffnet (Takt %llu)", static_cast<unsigned long long>(welt->zustand().takt));
            }
        }

        // --- Auswertung nach dem Tod im Wellen-Modus: Mauszeiger frei für die Knöpfe ---
        if (o.testAuswertung && menueAn && istSpiel && !auswertungOffen && !auswertungBildGespeichert && !werkbankOffen && !menueOffen) {
            auswertungOffen = true;
        }
        if (live && istSpiel && !koopOverlay && !imHauptmenue && !pauseOffen && phase == WellenPhase::Ende && !auswertungOffen &&
            !werkbankOffen && !menueOffen &&
            (koopImSpiel || welt->zustand().spiel.spieler.neustartRest <= 0.0f)) {
            auswertungOffen = true;
            protokoll.zeile("Runde vorbei: Welle %d, %d Kills (Takt %llu)", welt->zustand().spiel.wellen.welle,
                            welt->zustand().spiel.anzeige.kills, static_cast<unsigned long long>(welt->zustand().takt));
        }

        if (o.testAbsturz && laufzeit > 0.5) {
            protokoll.zeile("Test: absichtlicher Absturz (--test-absturz)");
            stuerzeAbsichtlichAb();
        }
        if (o.testFreeze && !testFreezeAusgefuehrt && laufzeit > 0.4) {
            testFreezeAusgefuehrt = true;
            protokoll.zeile("Test: absichtlicher Freeze (--test-freeze)");
            simuliereTestFreeze();
            ende = true;
        }
        // M5d: eine einzige Stelle, die sagt, ob gerade irgendein Menü offen ist. Danach richten sich Umsehen,
        // Steuerung, Mauszeiger, Musik und Dämpfung (vorher stand die Liste an acht Stellen).
        auto overlayOffen = [&]() {
            return menueOffen || klangprobeOffen || fortschrittOffen || werkbankOffen || auswertungOffen || imHauptmenue || pauseOffen ||
                   sandkastenMenueOffen || koopVerbindenOffen || kontoOffen || onlineSoloStartet ||
                   koop.phase() == KoopClient::Phase::Verbinden || koop.phase() == KoopClient::Phase::Lobby;
        };
        // Online-Solo (M6): Echtes Pausieren auf dem Server, solange Pause/Einstellungen/Fortschritt offen sind.
        if (koopImSpiel && koop.istSolo()) {
            const bool sollPause = pauseOffen || menueOffen || klangprobeOffen || fortschrittOffen || werkbankOffen;
            if (sollPause != soloPauseGesendet) {
                soloPauseGesendet = sollPause;
                koop.setzeSoloPause(sollPause);
            }
        }
        // --- Umsehen: Die Maus wirkt sofort in jedem Bild, nicht erst im nächsten Takt ---
        Umsehen{.protokoll = protokoll, .szene = szene, .istSpiel = istSpiel, .live = live,
            .einstellungen = einstellungen, .seitenverhaeltnis = seitenverhaeltnis, .welt = welt, .liveGier = liveGier,
            .liveNeigung = liveNeigung, .rohMaus = rohMaus, .rohMausGemeldet = rohMausGemeldet,
            .rohMausWarAktiv = rohMausWarAktiv, .naechsteRohMausAbfrage = naechsteRohMausAbfrage,
            .mausSperrBilder = mausSperrBilder, .tastenGemerkt = tastenGemerkt,
            .clickWinkelGemerkt = clickWinkelGemerkt, .clickGier = clickGier, .clickNeigung = clickNeigung,
            .umschalt = umschalt, .laufzeit = laufzeit, .overlayOffen = std::ref(overlayOffen)}.aktualisiere();

        // --- Werte-Dateien: im laufenden Spiel neu einlesen ---------------------
        if (live && istSpiel && laufzeit >= naechsteWertePruefung) {
            naechsteWertePruefung = laufzeit + 0.5;
            if (waechter.geaendert()) {
                std::string werteFehler;
                if (const auto neu = ladeWerte(o.werteOrdner, &werteFehler)) {
                    werte = std::make_shared<const Werte>(*neu);
                    welt->setzeWerte(werte);
                    bereinige(werkbankLoadout, *werte);
                    bereinige(spielerLoadout, *werte);
                    meldung = Tw("Werte neu geladen");
                    meldungFarbe = Color{150, 255, 150, 255};
                    meldungBis = laufzeit + 2.5;
                    werteWaehrendAufnahmeGeaendert = true;
                    protokoll.zeile("Werte neu geladen (Prüfsumme %016llx)",
                                    static_cast<unsigned long long>(neu->pruefsumme));
                } else {
                    meldung = Tw("Fehler in den Werte-Dateien (die alten Werte bleiben):\n") + werteFehler;
                    meldungFarbe = Color{255, 140, 130, 255};
                    meldungBis = laufzeit + 12.0;
                    protokoll.zeile("Fehler in den Werte-Dateien: %s", werteFehler.c_str());
                }
            }
        }

        // --- Spielkern: fällige Takte rechnen (im Solo-Menü steht das Spiel; im Online-Solo pausiert der Server; im Koop läuft es weiter) ---
        waechterPhase("frame_kern_takt");
        const bool pausiert =
            koopOverlay || (koopImSpiel && koop.istSolo() && soloPauseGesendet) ||
            (!koopImSpiel && (menueOffen || klangprobeOffen || fortschrittOffen || werkbankOffen || imHauptmenue || pauseOffen ||
                              sandkastenMenueOffen || kontoOffen || (auswertungOffen && rundeVonHandBeendet)));
        const int faellig = (erstesBild || pausiert) ? 0 : (o.schnell ? 1 : taktGeber.vergangen(bildzeit));
        // Vor der 60-Hz-Eingabeschleife den aktuell gerenderten Server-Takt (+ Sub-Tick) aktualisieren,
        // damit jeder Schuss exakt das gerenderte Interpolationsbild für Lag-Compensation meldet.
        if (koopImSpiel && faellig > 0) koop.aktualisiereRenderTakt(laufzeit);
        bool screenshotJetzt = false;
        TaktSchleife{.o = o, .protokoll = protokoll, .abspiel = abspiel, .szene = szene, .istSpiel = istSpiel,
            .live = live, .einstellungen = einstellungen, .werte = werte, .seitenverhaeltnis = seitenverhaeltnis,
            .testKoopRunde = testKoopRunde, .ton = ton, .tonAn = tonAn, .fortschrittAn = fortschrittAn,
            .fortschritt = fortschritt, .rundenMeldungen = rundenMeldungen, .welt = welt, .testVexLauf = testVexLauf,
            .vorher = vorher, .effekte = effekte, .liveGier = liveGier, .liveNeigung = liveNeigung,
            .mitschnitt = mitschnitt, .abwechslung = abwechslung, .ende = ende, .tonTakt = tonTakt,
            .werkbankOffen = werkbankOffen, .herzRest = herzRest, .empKnisternRest = empKnisternRest,
            .herzSchlaege = herzSchlaege, .tastenGemerkt = tastenGemerkt, .clickWinkelGemerkt = clickWinkelGemerkt,
            .clickGier = clickGier, .clickNeigung = clickNeigung, .umschalt = umschalt, .killTakte = killTakte,
            .explosionsTakte = explosionsTakte, .rauchTakte = rauchTakte, .killOrte = killOrte, .tode = tode,
            .einblendungen = einblendungen, .speichereSpielstand = std::ref(speichereSpielstand),
            .beendeRunde = std::ref(beendeRunde), .fortschrittPhase = fortschrittPhase,
            .testKoopImSpielSeit = testKoopImSpielSeit, .koop = koop, .zuschauerFirstPerson = zuschauerFirstPerson,
            .zuschauerIndex = zuschauerIndex, .letzteTankExplosionZeit = letzteTankExplosionZeit,
            .letzteDrohneExplosionZeit = letzteDrohneExplosionZeit, .letzteDrohneSelbst = letzteDrohneSelbst,
            .letzteVexAnkuendigungZeit = letzteVexAnkuendigungZeit,
            .letzteVexPhaseWechselZeit = letzteVexPhaseWechselZeit, .letzteVexPhaseWechselNr = letzteVexPhaseWechselNr,
            .letzteVexSchildBruchZeit = letzteVexSchildBruchZeit,
            .letzteVexModulZerstoertZeit = letzteVexModulZerstoertZeit,
            .letzteVexModulZerstoertTeil = letzteVexModulZerstoertTeil,
            .letzteVexLeibwaechterZeit = letzteVexLeibwaechterZeit,
            .letzteVexLeibwaechterTyp = letzteVexLeibwaechterTyp, .letzteVexBesiegtZeit = letzteVexBesiegtZeit,
            .letzteVexBesiegtBuff = letzteVexBesiegtBuff, .letzteTeamStreakZeit = letzteTeamStreakZeit,
            .letzteTeamStreakArt = letzteTeamStreakArt, .letzteTeamStreakName = letzteTeamStreakName,
            .letzteFfZeit = letzteFfZeit, .letzteFfOpfer = letzteFfOpfer, .letzteFfBoden = letzteFfBoden,
            .letzteFfName = letzteFfName, .laufzeit = laufzeit, .koopImSpiel = koopImSpiel,
            .overlayOffen = std::ref(overlayOffen), .faellig = faellig, .screenshotJetzt = screenshotJetzt}.rechne();

        // Koop-Zuschauer-Steuerung (ausgeblutet): Leertaste/V wechselt 1./3. Person, Klick wechselt Spieler.
        const bool steuerAktiv = live && !overlayOffen();
        if (steuerAktiv && koopImSpiel && welt->zustand().spiel.spieler.ausgeblutet) {
            if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_V)) zuschauerFirstPerson = !zuschauerFirstPerson;
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) ++zuschauerIndex;
            if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) --zuschauerIndex;
        }

        // Fürs Protokoll (M5d, Schritt 16.2): Jedes Tor wird pro Welle höchstens einmal angesagt.
        if (istSpiel) {
            const int torJetzt = welt->zustand().spiel.wellen.tor;
            if (torJetzt != torVorher && torJetzt >= 0) ++torAnsagen;
            torVorher = torJetzt;
        }

        // --- Bild zusammenstellen ----------------------------------------------
        const bool exakt = o.schnell || screenshotJetzt;
        const float anteil = exakt ? 1.0f : static_cast<float>(taktGeber.anteil());
        const double zeitBild =
            (static_cast<double>(vorher.takt) +
             (static_cast<double>(welt->zustand().takt) - static_cast<double>(vorher.takt)) * static_cast<double>(anteil)) *
            TAKT_DAUER;
        *bildZustandPtr = mische(vorher, welt->zustand(), anteil);
        WeltZustand& zustand = *bildZustandPtr;
        if (koopImSpiel) koop.interpoliereFuerBild(zustand, laufzeit);
        if (testKoopRunde && koopImSpiel && o.testBlick) {
            // Testbild „koop_runde“ mit --test-blick: fester Blick (z. B. zur Seite, damit der Mitspieler den Laser quer sieht).
            liveGier = gradZuBogen(o.testBlickGier);
            liveNeigung = gradZuBogen(o.testBlickNeigung);
        } else if (testKoopRunde && koopImSpiel) {
            // Testbild „koop_runde“: Der Blick folgt dem ersten Mitspieler (gilt ab dem nächsten Takt), damit seine
            // Waffe groß im Bild ist.
            for (const MitspielerZustand& m : zustand.spiel.mitspieler) {
                if (!m.aktiv) continue;
                const SpielerZustand& ich = zustand.spiel.spieler;
                const Vec3 auge = ich.ort + Vec3{0.0f, ich.augenhoehe, 0.0f};
                const Vec3 ziel = m.ort + Vec3{0.0f, 1.15f, 0.0f};
                liveGier = gierZu(auge, ziel);
                liveNeigung = std::atan2(ziel.y - auge.y, std::hypot(ziel.x - auge.x, ziel.z - auge.z));
                break;
            }
        }
        BlickLive blick;
        blick.aktiv = live;
        blick.gier = liveGier;
        blick.neigung = liveNeigung;
        blick.zuschauerFirstPerson = zuschauerFirstPerson;
        blick.zuschauerIndex = zuschauerIndex;
        blick.koopLobby = koopImSpiel ? &koop.lobby() : nullptr;
        blick.eigenesAussehen = &bauSpeicher.aussehen; // Arme der Ich-Ansicht im Charakter-Skin
        const bool deterministischesBild =
            static_cast<bool>(abspiel) || o.versteckt || o.schnell || screenshotJetzt || menueTest || ablaufTest;
        blick.zeitBild = deterministischesBild ? -1.0 : zeitBild;
        // Hinter Hauptmenü und Koop-Lobby steht die Werkstatt mit dem Loadout auf dem Tisch (M5d).
        const bool lobbyPhase = koop.phase() == KoopClient::Phase::Lobby;
        const bool menueSzene = menueAn && istSpiel && (imHauptmenue || lobbyPhase) && !werkbankOffen;
        // Werkbank-Bühnen-Modus, Stimmung & Slot-Projektion (M5d).
        Stimmung werkbankLicht = stimmungStandard();
        bool hatWerkbankLicht = false;
        auto synchronisiereWerkbankBuehne = [](WerkbankAnsicht& ansicht, WerkbankSeite seite, bool sofort, float dt) {
            WerkbankBuehnenModus ziel = WerkbankBuehnenModus::Loadout;
            switch (seite) {
            case WerkbankSeite::Loadout: ziel = WerkbankBuehnenModus::Loadout; break;
            case WerkbankSeite::WaffenWechsler: ziel = WerkbankBuehnenModus::Wechsler; break;
            case WerkbankSeite::Umbau: ziel = WerkbankBuehnenModus::Umbau; break;
            case WerkbankSeite::Skins: ziel = WerkbankBuehnenModus::Skins; break;
            }
            if (ansicht.buehnenModus != ziel) setzeWerkbankBuehnenModus(ansicht, ziel, sofort);
            aktualisiereWerkbankBuehne(ansicht, dt, sofort);
        };
        auto baueWerkbankSzene = [&](const Werte& w, const Bau& b, const WerkbankAnsicht& ansicht, Szenenbild& zielBild,
                                     WaffenKlasse klasse, const Loadout* lo) {
            baueWerkbankBild(w, b, ansicht, zielBild, klasse, &werkbankLicht, lo);
            hatWerkbankLicht = true;
        };
        const float uiDt = erstesBild ? 0.0f : std::min(static_cast<float>(bildzeit), 0.05f);
        BildSzene{.o = o, .protokoll = protokoll, .ablaufTest = ablaufTest, .einstellungen = einstellungen,
            .werte = werte, .seitenverhaeltnis = seitenverhaeltnis, .menue = menue, .menueTest = menueTest,
            .spielerLoadout = spielerLoadout, .welt = welt, .bild = bild, .werkbankOffen = werkbankOffen,
            .werkbankLoadout = werkbankLoadout, .werkbankWaffe = werkbankWaffe, .werkbankAnsicht = werkbankAnsicht,
            .werkbankNurBild = werkbankNurBild, .pruefbankSchritt = pruefbankSchritt,
            .pruefbankMetaLinks = pruefbankMetaLinks, .werkbankVorschauAktiv = werkbankVorschauAktiv,
            .werkbankVorschauSlot = werkbankVorschauSlot, .werkbankVorschauTeil = werkbankVorschauTeil,
            .werkbankVorschauWaffeAktiv = werkbankVorschauWaffeAktiv, .werkbankVorschauWaffe = werkbankVorschauWaffe,
            .menueKamera = menueKamera, .menueLicht = menueLicht, .werkbankNachFahrt = werkbankNachFahrt,
            .UI_BLEND_DAUER = UI_BLEND_DAUER, .hauptmenueUiAlpha = hauptmenueUiAlpha,
            .hauptmenueBlendetAus = hauptmenueBlendetAus, .werkbankUiAlpha = werkbankUiAlpha,
            .werkbankBlendetAus = werkbankBlendetAus, .werkbankRueckWaffe = werkbankRueckWaffe,
            .werkbankSeiteVorher = werkbankSeiteVorher, .lobbyLoadoutText = lobbyLoadoutText,
            .lobbyLoadout = lobbyLoadout, .profilOffen = profilOffen, .profilDrehung = profilDrehung,
            .profilAuswahl = bauSpeicher.aussehen, .koop = koop, .laufzeit = laufzeit, .koopOverlay = koopOverlay,
            .zustand = zustand, .blick = blick, .lobbyPhase = lobbyPhase, .menueSzene = menueSzene,
            .werkbankLicht = werkbankLicht, .hatWerkbankLicht = hatWerkbankLicht,
            .synchronisiereWerkbankBuehne = std::ref(synchronisiereWerkbankBuehne),
            .baueWerkbankSzene = std::ref(baueWerkbankSzene), .uiDt = uiDt}.baue();
        if (o.testKamera) {
            // Freie Kamera für Test-Screenshots: gleiche Szene, anderer Blickpunkt, ohne Waffe.
            bild.kamera.auge = {o.testKameraOrt[0], o.testKameraOrt[1], o.testKameraOrt[2]};
            bild.kamera.gier = gradZuBogen(o.testKameraGier);
            bild.kamera.neigung = gradZuBogen(o.testKameraNeigung);
            bild.kamera.rolle = 0.0f;
            bild.kamera.sichtfeldGrad = 59.0f;
            bild.nah.clear();
            bild.effekte = BildEffekte{};
        }
        // M5a, Schritt 6: was die Anzeige aus den Effekten braucht (XP-Kette, Plattenbruch, Waffennamen).
        AnzeigeZusatz anzeigeZusatz;
        anzeigeZusatz.welt = welt.get();
        anzeigeZusatz.werte = welt->werte();
        anzeigeZusatz.einstellungen = &einstellungen;
        anzeigeZusatz.xpSumme = effekte.xpKette();
        anzeigeZusatz.xpSeit = static_cast<float>(zeitBild - effekte.xpKetteZuletzt());
        anzeigeZusatz.plattenBruchSeit = static_cast<float>(zeitBild - effekte.plattenBruch());
        anzeigeZusatz.tankZerstoertSeit =
            (letzteTankExplosionZeit >= 0.0 && zeitBild >= letzteTankExplosionZeit)
                ? static_cast<float>(zeitBild - letzteTankExplosionZeit)
                : 100.0f;
        anzeigeZusatz.drohneZerstoertSeit =
            (letzteDrohneExplosionZeit >= 0.0 && zeitBild >= letzteDrohneExplosionZeit)
                ? static_cast<float>(zeitBild - letzteDrohneExplosionZeit)
                : 100.0f;
        anzeigeZusatz.drohneSelbstZerstoert = letzteDrohneSelbst;
        auto seitVex = [&](double zeitpunkt) -> float {
            return (zeitpunkt >= 0.0 && zeitBild >= zeitpunkt) ? static_cast<float>(zeitBild - zeitpunkt) : 100.0f;
        };
        anzeigeZusatz.vexAnkuendigungSeit = seitVex(letzteVexAnkuendigungZeit);
        anzeigeZusatz.vexPhaseWechselSeit = seitVex(letzteVexPhaseWechselZeit);
        anzeigeZusatz.vexPhaseWechselNr = letzteVexPhaseWechselNr;
        anzeigeZusatz.vexSchildBruchSeit = seitVex(letzteVexSchildBruchZeit);
        anzeigeZusatz.vexModulZerstoertSeit = seitVex(letzteVexModulZerstoertZeit);
        anzeigeZusatz.vexModulZerstoertTeil = letzteVexModulZerstoertTeil;
        anzeigeZusatz.vexLeibwaechterSeit = seitVex(letzteVexLeibwaechterZeit);
        anzeigeZusatz.vexLeibwaechterTyp = letzteVexLeibwaechterTyp;
        anzeigeZusatz.vexBesiegtSeit = seitVex(letzteVexBesiegtZeit);
        anzeigeZusatz.vexBesiegtBuff = letzteVexBesiegtBuff;
        anzeigeZusatz.vexUntertitelLinie = tonTakt.vexUntertitelLinie;
        anzeigeZusatz.vexUntertitelSeit =
            (tonTakt.vexUntertitelLinie > 0 && tonTakt.vexUntertitelStart >= 0.0)
                ? static_cast<float>(zeitBild - tonTakt.vexUntertitelStart)
                : -1.0f;
        anzeigeZusatz.vexUntertitelDauer = tonTakt.vexUntertitelDauer;
        anzeigeZusatz.teamStreakSeit = seitVex(letzteTeamStreakZeit);
        anzeigeZusatz.teamStreakArt = letzteTeamStreakArt;
        anzeigeZusatz.teamStreakName = letzteTeamStreakName;
        anzeigeZusatz.friendlyFireSeit = seitVex(letzteFfZeit);
        anzeigeZusatz.friendlyFireAlsOpfer = letzteFfOpfer;
        anzeigeZusatz.friendlyFireAmBoden = letzteFfBoden;
        anzeigeZusatz.friendlyFireName = letzteFfName;
        anzeigeZusatz.koopAktiv = koopImSpiel;
        anzeigeZusatz.pingMs = koop.pingMs();
        anzeigeZusatz.allesFrei = koop.allesFrei();
        anzeigeZusatz.eigenerPlatz = koopImSpiel ? static_cast<std::int8_t>(koop.eigenerPlatz()) : 0;
        anzeigeZusatz.raumCode = echtesKoopImSpiel ? koop.raumCode() : std::string{};
        anzeigeZusatz.zuschauerFirstPerson = zuschauerFirstPerson;
        anzeigeZusatz.zuschauerIndex = zuschauerIndex;
        const MitspielerZustand* zuschauerZielPtr = nullptr;
        if (istSpiel && werte && zustand.spiel.spieler.ausgeblutet) {
            std::vector<const MitspielerZustand*> lebende;
            for (const MitspielerZustand& ms : zustand.spiel.mitspieler) {
                if (ms.aktiv && !ms.tot && !ms.ausgeblutet) lebende.push_back(&ms);
            }
            if (!lebende.empty()) {
                const int idx = ((zuschauerIndex % static_cast<int>(lebende.size())) + static_cast<int>(lebende.size())) %
                                static_cast<int>(lebende.size());
                zuschauerZielPtr = lebende[static_cast<std::size_t>(idx)];
                if (zustand.spiel.zuschauer.aktiv && zustand.spiel.zuschauer.platz == zuschauerZielPtr->platz) {
                    anzeigeZusatz.zuschauerWaffe =
                        berechneZuschauerWaffe(*werte, zustand.spiel.zuschauer, koopImSpiel ? &koop.lobby() : nullptr);
                } else {
                    anzeigeZusatz.zuschauerWaffe =
                        berechneMitspielerWaffe(*werte, *zuschauerZielPtr, koopImSpiel ? &koop.lobby() : nullptr);
                }
                anzeigeZusatz.hatZuschauerWaffe = true;
                if (koopImSpiel && zuschauerZielPtr->platz >= 0 && zuschauerZielPtr->platz < MAX_KOOP_SPIELER) {
                    const LobbySpielerInfo& zInfo = koop.lobby().spieler[static_cast<std::size_t>(zuschauerZielPtr->platz)];
                    if (zInfo.belegt && !zInfo.loadoutText.empty()) {
                        Loadout zLo = loadoutAusText(zInfo.loadoutText);
                        bereinige(zLo, *werte);
                        anzeigeZusatz.zuschauerKillstreaks = zLo.killstreaks;
                    }
                }
            }
        }
        anzeigeZusatz.scoreboardOffen =
            o.testScoreboard ||
            (steuerAktiv && istTasteCodeGedrueckt(einstellungen.tasten[static_cast<std::size_t>(Aktion::Scoreboard)]));
        anzeigeZusatz.eigenerName = einstellungen.spielerName;
        // M5d, Schritt 16.2: Bedien-Hinweise nur in den ersten drei Runden (ohne Spielstand immer); Perks fürs Scoreboard.
        anzeigeZusatz.hinweise = !fortschrittAn || fortschritt.statistik.runden < 3;
        anzeigeZusatz.sandkasten = sandkasten && *szene == Szene::Wellen && !sandkastenMenueOffen && !pauseOffen;
        anzeigeZusatz.wellenPausiert = istSpiel && welt->spiel() && welt->spiel()->wellenPausiert();
        anzeigeZusatz.unverwundbar = istSpiel && welt->spiel() && welt->spiel()->istUnverwundbar();
        anzeigeZusatz.schiessstandZurueck =
            (*szene == Szene::Schiessstand) && (schiessstandTest.herkunft != SchiessstandHerkunft::Keine);
        if (welt->spiel()) {
            anzeigeZusatz.perks = welt->spiel()->loadout().perks;
            anzeigeZusatz.killstreaks = welt->spiel()->loadout().killstreaks;
        }
        if (koopImSpiel && anzeigeZusatz.scoreboardOffen) {
            for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
                const LobbySpielerInfo& info = koop.lobby().spieler[static_cast<std::size_t>(p)];
                if (!info.belegt) continue;
                Loadout mitLoadout = loadoutAusText(info.loadoutText);
                bereinige(mitLoadout, *werte);
                anzeigeZusatz.mitspielerPerks[static_cast<std::size_t>(p)] = mitLoadout.perks;
            }
        }
        // Spieler-Profil (v15): Profilbild und Banner fürs Scoreboard. Im Koop zählt, was der Server geprüft hat
        // (auch für den eigenen Platz); solo das lokal gewählte Aussehen.
        anzeigeZusatz.profilWerte = werte.get();
        anzeigeZusatz.profilTexturen = &zeichner.skinVorschauTexturen();
        anzeigeZusatz.eigenesProfil = bauSpeicher.aussehen;
        if (koopImSpiel) {
            for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
                const LobbySpielerInfo& info = koop.lobby().spieler[static_cast<std::size_t>(p)];
                anzeigeZusatz.mitspielerProfil[static_cast<std::size_t>(p)] =
                    info.belegt ? aussehenAusNetz(*werte, info.aussehen) : Aussehen{};
                if (info.belegt && p == koop.eigenerPlatz()) anzeigeZusatz.eigenesProfil = anzeigeZusatz.mitspielerProfil[static_cast<std::size_t>(p)];
            }
        }
        BildZusaetze{.o = o, .istSpiel = istSpiel, .einstellungen = einstellungen,
            .seitenverhaeltnis = seitenverhaeltnis, .welt = welt, .effekte = effekte,
            .effektQuaderImBild = effektQuaderImBild, .effektWeicheImBild = effektWeicheImBild, .bild = bild,
            .werkbankOffen = werkbankOffen, .letztesWackeln = letztesWackeln,
            .zuschauerFirstPerson = zuschauerFirstPerson, .zeitBild = zeitBild, .zustand = zustand,
            .menueSzene = menueSzene, .anzeigeZusatz = anzeigeZusatz, .zuschauerZielPtr = zuschauerZielPtr}.fuegeEin();
        if (tonAn && !klangprobeOffen) ton.setzeHoerer(bild.kamera.auge, blickrichtung(bild.kamera.gier, bild.kamera.neigung));
        // M5a, Schritt 6 & M5c, Schritt 11 & M5d, Schritt 15.4: Stumm im Hintergrund, Dämpfung, Raum-Hall und Ducking.
        waechterPhase("frame_ton");
        if (tonAn) {
            TonBild{.o = o, .szene = szene, .istSpiel = istSpiel, .live = live, .einstellungen = einstellungen,
                .ton = ton, .welt = welt, .bild = bild, .klangprobeOffen = klangprobeOffen,
                .sandkastenMenueOffen = sandkastenMenueOffen, .klangprobeHall = klangprobeHall,
                .klangprobeUmgebung = klangprobeUmgebung, .klangprobeMusik = klangprobeMusik, .hallJetzt = hallJetzt,
                .werkbankOffen = werkbankOffen, .daempfungHoechstens = daempfungHoechstens,
                .daempfungJetzt = daempfungJetzt, .bildzeit = bildzeit, .overlayOffen = std::ref(overlayOffen)}.aktualisiere();
        }

        // M5b, Schritt 8: Stimmung fuer das Industriegelaende (Standard: Variante A Spaeter Nachmittag, Ammar 23.11.2026).
        Stimmung aktiveStimmung = (*szene == Szene::Wellen && !werkbankOffen) ? stimmungNachmittag() : stimmungStandard();
        if (o.stimmung == "standard") aktiveStimmung = stimmungStandard();
        else if (o.stimmung == "nachmittag") aktiveStimmung = stimmungNachmittag();
        else if (o.stimmung == "bedeckt") aktiveStimmung = stimmungBedeckt();
        else if (o.stimmung == "daemmerung") aktiveStimmung = stimmungDaemmerung();
        if (o.stimmung == "daemmerung" && *szene == Szene::Wellen && !werkbankOffen) {
            // Brennende warme Lampen ueber dem Hof, am Hallentor, in der Halle und am Containerhof.
            const Vec3 lampenOrte[] = {
                {-6.0f, 5.6f, -14.2f},  // Hallentor aussen
                {8.7f, 3.0f, -14.2f},   // Seitentuer Halle
                {-8.0f, 7.8f, -27.0f},  // Halle innen West
                {6.0f, 7.8f, -27.0f},   // Halle innen Ost
                {22.0f, 5.6f, -25.0f},  // Rohrbruecke / Container
                {32.0f, 4.5f, -5.0f},   // Containerhof
                {-34.0f, 4.5f, -7.2f},  // Buero-Eingang
                {0.0f, 4.5f, 4.0f},     // Hof-Flutlicht
            };
            const std::size_t einfuegeOrt =
                bild.welt.size() - static_cast<std::size_t>(std::clamp(bild.effekte.ohneSchatten, 0, static_cast<int>(bild.welt.size())));
            std::vector<Instanz> lampenKoerper;
            for (const Vec3& p : lampenOrte) {
                lampenKoerper.push_back(macheInstanz(verschiebung(p) * skalierung({0.55f, 0.22f, 0.35f}), 0xFFDF9E,
                                                     InstanzArt::Leuchtend, Form::Quader));
            }
            bild.welt.insert(bild.welt.begin() + static_cast<std::ptrdiff_t>(einfuegeOrt), lampenKoerper.begin(), lampenKoerper.end());
            // Die naechsten Lampen zur Kamera als echte Punktlichter (bis MAX_LICHTER).
            struct LampenDist {
                float d2;
                Vec3 ort;
            };
            std::vector<LampenDist> sortiert;
            for (const Vec3& p : lampenOrte) sortiert.push_back({skalar(p - bild.kamera.auge, p - bild.kamera.auge), p});
            std::sort(sortiert.begin(), sortiert.end(), [](const LampenDist& a, const LampenDist& b) { return a.d2 < b.d2; });
            for (const LampenDist& ld : sortiert) {
                if (bild.effekte.lichterAnzahl >= MAX_LICHTER) break;
                PunktLicht l;
                l.ort = ld.ort + Vec3{0.0f, -0.35f, 0.0f};
                l.farbe[0] = 4.2f;
                l.farbe[1] = 2.4f;
                l.farbe[2] = 0.85f;
                l.radius = 19.0f;
                bild.effekte.lichter[bild.effekte.lichterAnzahl++] = l;
            }
        }
        // --- Mega-Update (v9): Stromausfall-Beleuchtung, Not-Helmlicht, Feuer- & Event-Punktlichter ---
        if (istSpiel && !werkbankOffen && !menueSzene) {
            if (!zustand.spiel.feuerfelder.empty()) {
                bild.effekte.erzwingeLichter = true;
            }
            if (*szene == Szene::Wellen && istStromausfallAktiv(zustand.spiel)) {
                const bool bossHack = zustand.spiel.wellen.bossStromausfallRest > 0.0f;
                const float u = bossHack ? 1.0f : std::clamp(zustand.spiel.wellen.seitWellenStart / 1.2f, 0.0f, 1.0f);
                const float stromT = u * u * (3.0f - 2.0f * u);
                aktiveStimmung = mischeStimmung(aktiveStimmung, stimmungStromausfall(), stromT);
                bild.effekte.erzwingeLichter = true;
                if (!zustand.spiel.spieler.tot && !zustand.spiel.spieler.ausgeblutet &&
                    zustand.spiel.spieler.empRest <= 0.01f) {
                    if (bild.effekte.lampe) {
                        bild.effekte.lampeStaerke = 4.2f;
                    } else {
                        bild.effekte.lampe = true;
                        bild.effekte.lampeOrt = bild.kamera.auge;
                        bild.effekte.lampeRichtung = blickrichtung(bild.kamera.gier, bild.kamera.neigung);
                        bild.effekte.lampeStaerke = 1.55f;
                    }
                }
            }
            ergaenzeAusruestungLichter(zustand.spiel, bild, zeitBild);
            ergaenzeEventLichter(zustand.spiel, bild, zeitBild);
            ergaenzeFeldKsLichter(zustand.spiel, bild, zeitBild); // Grundgerüst 29.11.2026
        }

        // --- Animierte & reaktive Waffen-Skins: Zeit, Hitze, Kill-Stufe und Zielanteil setzen ---
        if (werkbankOffen || menueSzene) {
            const bool festesSkinBild = !o.testBild.empty() || o.testWerkbank || o.testWaffePruefbank || o.testMenue || o.testAuswertung ||
                                        !o.testAblauf.empty() || screenshotJetzt;
            if (festesSkinBild) {
                bild.effekte.skinZeit = 4.2f;
                bild.effekte.skinHitze = 0.72f;
                bild.effekte.skinStufe = 0.78f;
                bild.effekte.skinZielen = 0.0f;
            } else {
                const float t = static_cast<float>(GetTime());
                bild.effekte.skinZeit = t;
                bild.effekte.skinHitze = 0.15f + 0.85f * (0.5f - 0.5f * std::cos(t * 0.85f));
                bild.effekte.skinStufe = 0.5f - 0.5f * std::cos(t * 0.55f);
                bild.effekte.skinZielen = 0.0f;
            }
        } else if (istSpiel) {
            const bool zuschauerSkin =
                zustand.spiel.spieler.ausgeblutet && zustand.spiel.zuschauer.aktiv && zuschauerFirstPerson;
            bild.effekte.skinZeit = static_cast<float>(zeitBild);
            bild.effekte.skinZielen =
                std::clamp(zuschauerSkin ? zustand.spiel.zuschauer.spieler.zielAnteil : zustand.spiel.spieler.zielAnteil,
                           0.0f, 1.0f);
            const int schussNr = zuschauerSkin ? zustand.spiel.zuschauer.waffe.schussNummer : zustand.spiel.waffe.schussNummer;
            const int aktiveWaffe = zuschauerSkin ? zustand.spiel.zuschauer.aktiveWaffe : zustand.spiel.aktiveWaffe;
            if (skinLetzteHitzeZeit < 0.0 || zeitBild < skinLetzteHitzeZeit) {
                skinAktuelleHitze = 0.0f;
                skinLetzteSchussNr = schussNr;
                skinLetzteWaffe = aktiveWaffe;
                skinLetzteHitzeZeit = zeitBild;
            } else {
                const double dt = std::max(0.0, zeitBild - skinLetzteHitzeZeit);
                if (dt > 0.0) skinAktuelleHitze *= std::exp(static_cast<float>(-dt * 0.30));
                if (aktiveWaffe != skinLetzteWaffe) {
                    skinLetzteWaffe = aktiveWaffe;
                    skinLetzteSchussNr = schussNr;
                } else if (schussNr < skinLetzteSchussNr) {
                    skinAktuelleHitze = 0.0f;
                    skinLetzteSchussNr = schussNr;
                } else if (schussNr > skinLetzteSchussNr) {
                    skinAktuelleHitze = std::min(1.0f, skinAktuelleHitze + 0.13f * static_cast<float>(schussNr - skinLetzteSchussNr));
                    skinLetzteSchussNr = schussNr;
                }
                skinLetzteHitzeZeit = zeitBild;
            }
            bild.effekte.skinHitze = std::clamp(skinAktuelleHitze, 0.0f, 1.0f);
            const int skinKills = (zuschauerSkin && zuschauerZielPtr) ? zuschauerZielPtr->kills : zustand.spiel.anzeige.kills;
            bild.effekte.skinStufe = std::clamp(static_cast<float>(skinKills) / 35.0f, 0.0f, 1.0f);
        }

        // --- Zeichnen ----------------------------------------------------------
        bool beendenGewuenscht = false;
        const bool fensterMinimiert =
            !o.versteckt && !testlauf && (IsWindowMinimized() || GetRenderWidth() <= 0 || GetRenderHeight() <= 0);
        if (fensterMinimiert) {
            waechterPhase("frame_minimiert");
            PollInputEvents();
            WaitTime(0.015);
        } else {
        // Auf Test-Screenshots steht nur, was bei jedem Lauf gleich ist
        // (sonst wären zwei Läufe nie pixelgleich).
        const bool nurFestes = (screenshotJetzt && (abspiel || o.schnell)) || o.testWaffePruefbank;
        if (menueSzene) aktiveStimmung = menueLicht; // Licht der Werkstatt (geht zur Werkbank hin in deren Licht über)
        else if (hatWerkbankLicht) aktiveStimmung = werkbankLicht;
        waechterPhase("frame_zeichnen_3d");
        BeginDrawing();
        // Spieler-Profil: Banner-Texturen für alles, was in diesem Bild ein Banner zeigt (Profilkarte im Hauptmenü,
        // alle Banner auf der Profil-Seite, die Mitspieler in Lobby und Runde). Feste Muster werden nur einmal gemalt.
        if (werte && menueAn && (imHauptmenue || profilOffen || koop.aktiv())) {
            std::vector<SkinVorschauWunsch> bannerWuensche;
            sammleBannerWunsch(*werte, bauSpeicher.aussehen.banner, bannerWuensche);
            if (profilOffen) {
                for (const ProfilTeilWerte& p : werte->fortschritt.profilTeile) {
                    if (p.art == ProfilArt::Banner) sammleBannerWunsch(*werte, p.id, bannerWuensche);
                }
            }
            if (koop.aktiv()) {
                for (const LobbySpielerInfo& info : koop.lobby().spieler) {
                    if (info.belegt) sammleBannerWunsch(*werte, aussehenAusNetz(*werte, info.aussehen).banner, bannerWuensche);
                }
            }
            if (!bannerWuensche.empty()) {
                zeichner.aktualisiereSkinVorschauen(bannerWuensche, bild.effekte.skinZeit, 0.0f, 0.0f);
            }
        }
        if (werkbankOffen && werte) {
            const bool skinsAktiv = menue.werkbankSeite() == WerkbankSeite::Skins;
            std::vector<SkinVorschauWunsch> skinWuensche;
            skinWuensche.reserve(48);
            skinWuensche.push_back(SkinVorschauWunsch{"", 0x2B2F36u, InstanzArt::WaffenStahl, false});
            for (const AttachmentWerte* a : teileFuer(*werte, werkbankWaffe)) {
                if (!a || a->slot != Slot::Kosmetik) continue;
                const InstanzArt art = a->muster == TarnMuster::Keins ? InstanzArt::WaffenStahl
                                                                      : tarnMusterZuInstanzArt(a->muster);
                const unsigned int farbe = a->hatFarbe ? a->farbe : 0x5E6670u;
                const bool anim = skinsAktiv && (a->skinKategorie == SkinKategorie::Animiert ||
                                                 a->skinKategorie == SkinKategorie::Reaktiv);
                skinWuensche.push_back(SkinVorschauWunsch{a->id, farbe, art, anim});
            }
            zeichner.aktualisiereSkinVorschauen(skinWuensche, bild.effekte.skinZeit, bild.effekte.skinHitze,
                                                bild.effekte.skinStufe);
        }
        zeichner.beginneBild(bild.kamera, bild.welt, bild.schattenMitte, bild.schattenRadius, &bild.nah,
                             WAFFEN_SICHTFELD, &bild.effekte, &bild.weich, &aktiveStimmung);
        waechterPhase("frame_zeichnen_ui");
        {
            SchriftAnzeige{.o = o, .abspiel = abspiel, .szenenName = szenenName, .szene = szene, .istSpiel = istSpiel,
                .belastung = belastung, .live = live, .einstellungen = einstellungen, .zeichner = zeichner,
                .anzeige = anzeige, .menueTest = menueTest, .welt = welt, .bild = bild, .rohMaus = rohMaus,
                .werkbankOffen = werkbankOffen, .auswertungOffen = auswertungOffen, .meldung = meldung,
                .meldungBis = meldungBis, .notizText = notizText, .notizStart = notizStart,
                .meldungFarbe = meldungFarbe, .einblendungen = einblendungen, .imHauptmenue = imHauptmenue,
                .fpsAnzeige = fpsAnzeige, .laufzeit = laufzeit, .koopOverlay = koopOverlay, .zustand = zustand,
                .anzeigeZusatz = anzeigeZusatz, .nurFestes = nurFestes}.zeichne();
        }
        zeichner.beendeBild();
        zeichner.zeigeImFenster();

        // Menü und Debug-Anzeige liegen über dem fertigen Bild (nicht auf Screenshots).
        const bool menueGezeichnet = menueAn && (debugAn || overlayOffen());
        if (menueGezeichnet) {
            MenueSchicht{.o = o, .protokoll = protokoll, .szene = szene, .istSpiel = istSpiel, .ausgabe = ausgabe,
                .live = live, .testlauf = testlauf, .einstellungen = einstellungen, .echtesSpielen = echtesSpielen,
                .monitorBreite = monitorBreite, .monitorHoehe = monitorHoehe, .werte = werte,
                .baueZeichnerEinstellung = std::ref(baueZeichnerEinstellung), .zeichner = zeichner,
                .seitenverhaeltnis = seitenverhaeltnis, .sichereEinstellungen = std::ref(sichereEinstellungen),
                .menue = menue, .menueTest = menueTest, .testKoopRunde = testKoopRunde, .ton = ton, .tonAn = tonAn,
                .tonGeraete = tonGeraete, .wendeFensterAn = std::ref(wendeFensterAn), .sandkasten = sandkasten,
                .fortschrittAn = fortschrittAn, .fortschritt = fortschritt, .heute = std::ref(heute), .sperre = sperre,
                .rundenStart = rundenStart, .rundenMeldungen = rundenMeldungen, .bauSpeicher = bauSpeicher,
                .spielerLoadout = spielerLoadout, .welt = welt, .vorher = vorher, .bild = bild, .taktGeber = taktGeber,
                .rohMaus = rohMaus, .erstesBild = erstesBild, .menueOffen = menueOffen, .debugAn = debugAn,
                .klangprobeOffen = klangprobeOffen, .fortschrittOffen = fortschrittOffen,
                .profilOffen = profilOffen, .profilSchliessen = profilSchliessen, .profilDrehung = profilDrehung,
                .sandkastenMenueOffen = sandkastenMenueOffen, .klangprobeHall = klangprobeHall,
                .klangprobeUmgebung = klangprobeUmgebung, .klangprobeMusik = klangprobeMusik, .hallJetzt = hallJetzt,
                .werkbankOffen = werkbankOffen, .werkbankLoadout = werkbankLoadout, .werkbankWaffe = werkbankWaffe,
                .werkbankAnsicht = werkbankAnsicht, .werkbankOrteText = werkbankOrteText,
                .szenenWechsel = szenenWechsel, .auswertungOffen = auswertungOffen, .mausSperrBilder = mausSperrBilder,
                .meldung = meldung, .meldungBis = meldungBis, .werkbankVorschauAktiv = werkbankVorschauAktiv,
                .werkbankVorschauSlot = werkbankVorschauSlot, .werkbankVorschauTeil = werkbankVorschauTeil,
                .werkbankVorschauWaffeAktiv = werkbankVorschauWaffeAktiv,
                .werkbankVorschauWaffe = werkbankVorschauWaffe, .neuGeaendert = neuGeaendert,
                .schiessstandTest = schiessstandTest, .testSchiessstandKlick = testSchiessstandKlick,
                .meldungFarbe = meldungFarbe, .kontoClient = kontoClient, .onlineModus = onlineModus,
                .kontoOffen = kontoOffen, .kontoBeimStart = kontoBeimStart, .onlineSoloStartet = onlineSoloStartet,
                .soloPauseGesendet = soloPauseGesendet, .onlineBautenSchmutzig = onlineBautenSchmutzig,
                .onlineBautenSeit = onlineBautenSeit, .gesehenNeuListe = gesehenNeuListe,
                .wechselZuOffline = std::ref(wechselZuOffline), .beendeRunde = std::ref(beendeRunde),
                .fortschrittPhase = fortschrittPhase, .imHauptmenue = imHauptmenue, .pauseOffen = pauseOffen,
                .ersterStartOffen = ersterStartOffen, .paketVersion = paketVersion,
                .testKoopGestartet = testKoopGestartet, .rundeVonHandBeendet = rundeVonHandBeendet,
                .testHauptAktion = testHauptAktion, .testPauseAktion = testPauseAktion, .menueKamera = menueKamera,
                .werkbankNachFahrt = werkbankNachFahrt, .UI_BLEND_DAUER = UI_BLEND_DAUER,
                .hauptmenueUiAlpha = hauptmenueUiAlpha, .hauptmenueBlendetAus = hauptmenueBlendetAus,
                .hauptmenueEigeneBlende = hauptmenueEigeneBlende, .werkbankUiAlpha = werkbankUiAlpha,
                .werkbankBlendetAus = werkbankBlendetAus, .werkbankRueckWaffe = werkbankRueckWaffe,
                .werkbankSeiteVorher = werkbankSeiteVorher, .setzeSandkasten = std::ref(setzeSandkasten),
                .testAuswertungNachher = testAuswertungNachher, .testAuswertungMeldungen = testAuswertungMeldungen,
                .fpsAnzeige = fpsAnzeige, .bildMs = bildMs, .koop = koop, .koopVerbindenOffen = koopVerbindenOffen,
                .hardcoreModus = hardcoreModus, .bildzeit = bildzeit, .laufzeit = laufzeit, .koopOverlay = koopOverlay,
                .koopImSpiel = koopImSpiel, .echtesKoopImSpiel = echtesKoopImSpiel, .aktiveSperre = aktiveSperre,
                .menueSchliessen = menueSchliessen, .werkbankSchliessen = werkbankSchliessen,
                .fortschrittSchliessen = fortschrittSchliessen, .lobbyPhase = lobbyPhase, .menueSzene = menueSzene,
                .uiDt = uiDt, .beendenGewuenscht = beendenGewuenscht}.zeichne();
        }
        // Leistungs-Anzeige über dem fertigen Bild UND über allen Menü-Abdunklungen zeichnen, damit sie im Hauptmenü,
        // Pause-Menü, Einstellungen usw. genauso hell und lesbar bleibt wie im Spiel. (In der Werkbank rechts neben
        // der linken Seitenleiste; bei offenem F3-Debug-Fenster nicht doppelt.)
        if (!nurFestes && !debugAn && einstellungen.leistungsAnzeige > LEISTUNG_AUS && (!menueTest || o.einstellungenGesetzt) &&
            !(werkbankOffen && !menueOffen && !fortschrittOffen && !klangprobeOffen && menue.werkbankUiAusgeblendet())) {
            anzeige.zeichneLeistung(einstellungen.leistungsAnzeige, fpsAnzeige, bildMs, koopImSpiel, koop.pingMs(),
                                    akzentRgb(einstellungen.akzent), GetScreenHeight(), 0.0f);
        }
        if (menueGezeichnet) {
            MenueTestBilder{.o = o, .protokoll = protokoll, .ausgabe = ausgabe, .einstellungen = einstellungen,
                .sichereEinstellungen = std::ref(sichereEinstellungen), .menue = menue, .menueTest = menueTest,
                .testKoopRunde = testKoopRunde, .fensterBreite = fensterBreite, .fensterHoehe = fensterHoehe,
                .wendeFensterAn = std::ref(wendeFensterAn), .spielerLoadout = spielerLoadout, .welt = welt,
                .ende = ende, .klangprobeBildGespeichert = klangprobeBildGespeichert,
                .menueBildGespeichert = menueBildGespeichert, .werkbankOffen = werkbankOffen,
                .werkbankBildGespeichert = werkbankBildGespeichert, .auswertungOffen = auswertungOffen,
                .bilder = bilder, .pauseOffen = pauseOffen, .testBildGespeichert = testBildGespeichert,
                .testHauptAktion = testHauptAktion, .fahrtBild = fahrtBild, .fahrtOffenSeit = fahrtOffenSeit,
                .rueckkehrSchritt = rueckkehrSchritt, .rueckkehrStartZeit = rueckkehrStartZeit,
                .menueKamera = menueKamera, .werkbankNachFahrt = werkbankNachFahrt, .werkbankUiAlpha = werkbankUiAlpha,
                .auswertungBildGespeichert = auswertungBildGespeichert, .koop = koop, .laufzeit = laufzeit,
                .lobbyPhase = lobbyPhase, .menueSzene = menueSzene}.sichereBilder();
        }
        // Testbild „koop_runde“: das Bild aus der laufenden Koop-Runde (frühestens 2,5 s oder --test-bild-nach S nach
        // dem Start; kommt die Runde nicht zustande, nach --test-bild-nach + 25 s trotzdem, damit der Test nicht hängt).
        const double koopWartezeit = std::max(2.5, o.testBildNach);
        if (testKoopRunde && !testBildGespeichert &&
            ((testKoopImSpielSeit >= 0.0 && laufzeit > testKoopImSpielSeit + koopWartezeit) ||
             laufzeit > o.testBildNach + 25.0)) {
            testBildGespeichert = true;
            rlDrawRenderBatchActive();
            if (unsigned char* pixel = leseFenster(fensterBreite, fensterHoehe)) {
                Image fenster{pixel, fensterBreite, fensterHoehe, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
                const std::string datei = ausgabe + "/koop_runde.png";
                protokoll.zeile("Bild aus der Koop-Runde: %s%s", datei.c_str(), ExportImage(fenster, datei.c_str()) ? "" : "  (FEHLER)");
                std::free(pixel);
            }
            protokoll.zeile("Koop-Runde: %s, %d Mitspieler im Bild-Zustand", koop.imSpiel() ? "läuft" : "NICHT gestartet",
                            static_cast<int>(zustand.spiel.mitspieler.size()));
            for (const MitspielerZustand& m : zustand.spiel.mitspieler) {
                const LobbySpielerInfo* info = (m.platz >= 0 && m.platz < MAX_KOOP_SPIELER)
                                                   ? &koop.lobby().spieler[static_cast<std::size_t>(m.platz)]
                                                   : nullptr;
                protokoll.zeile("Koop-Mitspieler Platz %d (%s): Waffe in der Hand %s, Laser %s, Abstand %.1f m, Loadout aus der "
                                "Lobby: %s",
                                m.platz + 1, m.name.c_str(),
                                waffenKennung(static_cast<WaffenKlasse>(std::clamp(m.aktiveWaffeKlasse, 0, WAFFEN_ANZAHL - 1))),
                                m.laserAn ? "an" : "aus",
                                laenge(m.ort - zustand.spiel.spieler.ort),
                                info && info->belegt ? info->loadoutText.c_str() : "(unbekannt)");
            }
            ende = true;
        }
        // Testschalter (--test-ablauf werkbank_test): das Fenster als Bild speichern (auch ohne offenes Menü,
        // z. B. im Schießstand).
        if (!ablaufBild.empty()) {
            rlDrawRenderBatchActive();
            if (unsigned char* pixel = leseFenster(fensterBreite, fensterHoehe)) {
                Image fenster{pixel, fensterBreite, fensterHoehe, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
                const std::string datei = ausgabe + "/" + ablaufBild + ".png";
                protokoll.zeile("Bild im Ablauf: %s%s", datei.c_str(), ExportImage(fenster, datei.c_str()) ? "" : "  (FEHLER)");
                std::free(pixel);
            }
            ablaufBild.clear();
        }
        rlDrawRenderBatchActive();
        waechterPhase("frame_gpu_sync");
        gpuRahmenMarkierenUndBegrenzen(gpuBremse);
        waechterPhase("frame_swap_ende");
        EndDrawing();
        ++bilder;
        }

        if (menueOffen && (menueSchliessen || beendenGewuenscht || ende)) {
            menueOffen = false;
            menue.loescheEinstellungenZustand();
            sichereEinstellungen();
            protokoll.zeile("Einstellungsmenü geschlossen, Einstellungen gespeichert: %s", o.einstellungsDatei.c_str());
            taktGeber.zuruecksetzen();
            tastenGemerkt = 0;
            clickWinkelGemerkt = false;
        }
        // Das Fortschritt-Menü zeigt nur an: Beim Schließen gibt es nichts zu speichern.
        if (fortschrittOffen && (fortschrittSchliessen || szenenWechsel != 0 || beendenGewuenscht || ende)) fortschrittOffen = false;
        // Die Profil-Seite speichert jede Auswahl sofort; beim Schließen bleiben nur die angesehenen „NEU“-Marken.
        if (profilOffen && (profilSchliessen || szenenWechsel != 0 || beendenGewuenscht || ende)) {
            profilOffen = false;
            if (neuGeaendert) {
                neuGeaendert = false;
                if (onlineModus) {
                    kontoClient.markiereNeuGesehenAsync(gesehenNeuListe);
                    gesehenNeuListe.clear();
                } else {
                    speichereSpielstand("Profil: Neues angesehen");
                }
            }
        }
        // --- Werkbank schließen: Der neue Bau gilt ab jetzt; die Waffe ist voll geladen. ---
        if (werkbankOffen && (werkbankSchliessen || szenenWechsel != 0 || beendenGewuenscht || ende)) {
            WerkbankSchliessen{.o = o, .protokoll = protokoll, .szene = szene, .live = live, .ablaufTest = ablaufTest,
                .testlauf = testlauf, .werte = werte, .menue = menue, .menueTest = menueTest, .ton = ton,
                .tonAn = tonAn, .sandkasten = sandkasten, .bauSpeicher = bauSpeicher, .spielerLoadout = spielerLoadout,
                .welt = welt, .vorher = vorher, .mitschnitt = mitschnitt, .taktGeber = taktGeber, .ende = ende,
                .werkbankOffen = werkbankOffen, .werkbankLoadout = werkbankLoadout, .werkbankWaffe = werkbankWaffe,
                .werkbankAnsicht = werkbankAnsicht, .szenenWechsel = szenenWechsel, .tastenGemerkt = tastenGemerkt,
                .clickWinkelGemerkt = clickWinkelGemerkt, .werkbankVorschauAktiv = werkbankVorschauAktiv,
                .werkbankVorschauWaffeAktiv = werkbankVorschauWaffeAktiv,
                .werkbankVorschauWaffe = werkbankVorschauWaffe, .neuGeaendert = neuGeaendert,
                .kontoClient = kontoClient, .onlineModus = onlineModus, .onlineBautenSchmutzig = onlineBautenSchmutzig,
                .gesehenNeuListe = gesehenNeuListe, .speichereSpielstand = std::ref(speichereSpielstand),
                .imHauptmenue = imHauptmenue, .menueKamera = menueKamera, .hauptmenueUiAlpha = hauptmenueUiAlpha,
                .hauptmenueBlendetAus = hauptmenueBlendetAus, .hauptmenueEigeneBlende = hauptmenueEigeneBlende,
                .werkbankUiAlpha = werkbankUiAlpha, .werkbankBlendetAus = werkbankBlendetAus,
                .werkbankRueckWaffe = werkbankRueckWaffe, .koop = koop, .koopImSpiel = koopImSpiel,
                .aktiveSperre = aktiveSperre, .werkbankSchliessen = werkbankSchliessen,
                .beendenGewuenscht = beendenGewuenscht}.schliesse();
        }

        // --- Szene wechseln (Schießstand <-> Testmap): eine neue Welt mit demselben Bau ---
        if (szenenWechsel != 0) {
            SzenenWechsel{.o = o, .protokoll = protokoll, .szenenName = szenenName, .saat = saat, .szene = szene,
                .einstellungen = einstellungen, .echtesSpielen = echtesSpielen, .werte = werte, .menue = menue,
                .menueAn = menueAn, .sandkasten = sandkasten, .fortschrittAn = fortschrittAn,
                .fortschritt = fortschritt, .heute = std::ref(heute), .sperre = sperre, .rundenStart = rundenStart,
                .rundenMeldungen = rundenMeldungen, .rundeGebucht = rundeGebucht, .spielerLoadout = spielerLoadout,
                .welt = welt, .vorher = vorher, .effekte = effekte, .liveGier = liveGier, .liveNeigung = liveNeigung,
                .mitschnitt = mitschnitt, .taktGeber = taktGeber, .sandkastenMenueOffen = sandkastenMenueOffen,
                .tonTakt = tonTakt, .werkbankOffen = werkbankOffen, .werkbankLoadout = werkbankLoadout,
                .werkbankWaffe = werkbankWaffe, .werkbankAnsicht = werkbankAnsicht, .szenenWechsel = szenenWechsel,
                .auswertungOffen = auswertungOffen, .tastenGemerkt = tastenGemerkt,
                .clickWinkelGemerkt = clickWinkelGemerkt, .umschalt = umschalt, .meldung = meldung,
                .meldungBis = meldungBis, .schiessstandTest = schiessstandTest, .meldungFarbe = meldungFarbe,
                .beendeRunde = std::ref(beendeRunde), .fortschrittPhase = fortschrittPhase,
                .imHauptmenue = imHauptmenue, .pauseOffen = pauseOffen, .paketVersion = paketVersion,
                .rundeVonHandBeendet = rundeVonHandBeendet, .menueKamera = menueKamera,
                .werkbankNachFahrt = werkbankNachFahrt, .hauptmenueUiAlpha = hauptmenueUiAlpha,
                .hauptmenueBlendetAus = hauptmenueBlendetAus, .werkbankUiAlpha = werkbankUiAlpha,
                .werkbankBlendetAus = werkbankBlendetAus, .werkbankRueckWaffe = werkbankRueckWaffe,
                .werkbankSeiteVorher = werkbankSeiteVorher, .setzeSandkasten = std::ref(setzeSandkasten),
                .hardcoreModus = hardcoreModus, .laufzeit = laufzeit}.wechsle();
        }
        if (beendenGewuenscht) ende = true;

        // --- Mauszeiger: frei, solange ein Menü offen oder das Fenster im Hintergrund ist (eine Stelle für alle Menüs, M5d) ---
        if (live) {
            const bool fokusOk = o.testFokusWeg >= 0.0 || IsWindowFocused();
            const bool frei = overlayOffen() || !fokusOk;
            if (frei != zeigerFrei || bilder == 0) {
                zeigerFrei = frei;
                if (frei) {
                    EnableCursor();
                } else {
                    DisableCursor();
                    mausSperrBilder = 3;
                    taktGeber.zuruecksetzen();
                    tastenGemerkt = 0;
                    clickWinkelGemerkt = false;
                }
            }
        }

        const Uhr::time_point vorDemSpeichern = Uhr::now();
        if (screenshotJetzt) {
            const std::string datei = ausgabe + "/screenshot.png";
            const bool gespeichert = speichereBild(zeichner, datei);
            protokoll.zeile("Screenshot bei Takt %lld: %s%s", o.screenshotTakt, datei.c_str(),
                            gespeichert ? "" : "  (FEHLER beim Speichern)");
            if (istSpiel) {
                ScreenshotBericht{.protokoll = protokoll, .zeichner = zeichner, .welt = welt, .effekte = effekte,
                    .effektQuaderImBild = effektQuaderImBild, .effektWeicheImBild = effektWeicheImBild,
                    .letztesWackeln = letztesWackeln}.schreibe();
            }
            if (o.endeTakt >= 0 && o.screenshotTakt >= o.endeTakt) ende = true;
            if (abspiel && o.endeTakt < 0 && welt->zustand().takt >= abspiel->takte.size()) ende = true;
            letztesBild = Uhr::now(); // das Speichern nicht als Bildzeit zählen
            pausenZeit += std::chrono::duration<double>(letztesBild - vorDemSpeichern).count();
            erstesBild = true;
            continue;
        }
        if (!menue.einstellungenFangenEsc() &&
            istTasteCodeNeuGedrueckt(einstellungen.tasten[static_cast<std::size_t>(Aktion::Screenshot)])) {
            const std::string datei =
                ausgabe + "/screenshot_manuell_" + std::to_string(++manuelleScreenshots) + ".png";
            if (speichereBild(zeichner, datei)) {
                protokoll.zeile("Screenshot gespeichert: %s", datei.c_str());
                // M5d, Schritt 16.2: statt der Zeile oben in der Mitte eine kurze Meldung unten rechts.
                notizText = Tw("Screenshot gespeichert");
                notizStart = laufzeit;
            }
            letztesBild = Uhr::now();
            pausenZeit += std::chrono::duration<double>(letztesBild - vorDemSpeichern).count();
            erstesBild = true;
            continue;
        }
        erstesBild = false;
        if (werkbankNurBild && o.testWaffePruefbank && bilder >= 3) {
            WaffenPruefbank{.protokoll = protokoll, .ausgabe = ausgabe, .werte = werte, .zeichner = zeichner,
                .ende = ende, .werkbankLoadout = werkbankLoadout, .werkbankWaffe = werkbankWaffe,
                .werkbankSonderwaffe = werkbankSonderwaffe, .pruefbankSchritt = pruefbankSchritt,
                .pruefbankMetaLinks = pruefbankMetaLinks}.sichereAnsicht();
        } else if (werkbankNurBild && bilder >= 3) {
            const std::string datei = ausgabe + "/werkbank_waffe.png";
            protokoll.zeile("Bild der Waffe in der Werkbank: %s%s", datei.c_str(), speichereBild(zeichner, datei) ? "" : "  (FEHLER)");
            ende = true;
        }
    }

    const double gesamtzeit = std::chrono::duration<double>(Uhr::now() - start).count();

    // M4b: Auch eine abgebrochene Runde zählt; beim Beenden wird gespeichert.
    beendeRunde("beim Beenden");
    setzeSandkasten(false); // M5d: im Sandkasten beendet: die echten Bauten und der Spielstand gelten wieder
    speichereSpielstand("beim Beenden");

    // --- Abschluss --------------------------------------------------------------
    AbschlussBericht{.o = o, .protokoll = protokoll, .istSpiel = istSpiel, .ausgabe = ausgabe, .live = live, .ton = ton,
        .tonAn = tonAn, .welt = welt, .werteWaehrendAufnahmeGeaendert = werteWaehrendAufnahmeGeaendert,
        .mitschnitt = mitschnitt, .rohMausWarAktiv = rohMausWarAktiv, .abgebrochen = abgebrochen,
        .herzSchlaege = herzSchlaege, .daempfungHoechstens = daempfungHoechstens, .bilder = bilder,
        .killTakte = killTakte, .explosionsTakte = explosionsTakte, .rauchTakte = rauchTakte, .killOrte = killOrte,
        .tode = tode, .gesamtzeit = gesamtzeit}.schreibe();

    int rueckgabe = 0;
    AbschlussAuswertung{.o = o, .protokoll = protokoll, .szenenName = szenenName, .istSpiel = istSpiel,
        .belastung = belastung, .ausgabe = ausgabe, .einstellungen = einstellungen, .zeichner = zeichner,
        .sichereEinstellungen = std::ref(sichereEinstellungen), .grafikkarte = grafikkarte, .opengl = opengl,
        .fensterBreite = fensterBreite, .fensterHoehe = fensterHoehe, .vollbildAktiv = vollbildAktiv, .welt = welt,
        .bildzeiten = bildzeiten, .abgebrochen = abgebrochen, .updateNeustartGewuenscht = updateNeustartGewuenscht,
        .torAnsagen = torAnsagen, .koop = koop, .rueckgabe = rueckgabe}.schreibe();
    protokoll.speichere(ausgabe + "/protokoll.txt");

    waechterPhase("beenden");
    stoppeFreezeWaechter();
    beendeDiagnoseSitzungSauber();

    beendeHintergrundUpdate();
    if (tonAn) ton.beende();
    if (menueAn) menue.beende();
    anzeige.beende();
    beendeProfilGrafik();
    symbole().beende();
    loescheGpuRahmenBremse(gpuBremse);
    zeichner.beende();
    setzeMeldungsFenster(nullptr);
    CloseWindow();
    instanzSperre.gibFrei();
    if (updateNeustartGewuenscht) {
        if (!starteProgrammNeu("")) {
            meldeHinweisFenster(
                T("start.update_neustart_knopf", "JETZT NEU STARTEN & UPDATEN"),
                "Milly konnte sich nicht automatisch neu starten.\n\nBitte starte Milly.exe einfach erneut, um das Update zu laden.");
        }
        return 0;
    }
    return rueckgabe;
}

} // namespace

namespace {

int fuehreAus(int argc, char** argv) {
    std::string fehler;
    const std::optional<Optionen> optionen = leseOptionen(argc, argv, &fehler);
    if (!optionen) {
        meldeFehler(fehler + "\n\nAlle Startoptionen zeigt: build\\release\\bin\\milly.exe --hilfe");
        if (!istFensterProgramm()) std::printf("\n%s", hilfeText());
        return 2;
    }
    if (optionen->aufgabe == Optionen::Aufgabe::SendeDiagnose) {
        const Einstellungen def;
        const std::string api = optionen->diagnoseUrl.empty() ? def.kontoApi : optionen->diagnoseUrl;
        return sendeAusstehendeDiagnosenSynchron(optionen->diagnoseOrdner, api) ? 0 : 1;
    }
    // Absturzbericht (M5d, Schritt 17.3): landet in ergebnisse\.
    richteAbsturzberichtEin("ergebnisse");
    absturzKopfzeile(TextFormat("Programm: %s, Netz v%u", istFensterProgramm() ? "Milly.exe" : "milly.exe",
                                static_cast<unsigned>(NETZ_PROTOKOLL_VERSION)));
    setzeDiagnoseVersion(paketVersionText(), istFensterProgramm() ? "Milly.exe" : "milly.exe",
                         static_cast<unsigned>(NETZ_PROTOKOLL_VERSION));
    waechterPhase("start");
    switch (optionen->aufgabe) {
    case Optionen::Aufgabe::Hilfe:
        std::printf("%s", hilfeText());
        return 0;
    case Optionen::Aufgabe::ErzeugeAufnahme:
        return erzeugeAufnahmeDatei(*optionen);
    case Optionen::Aufgabe::VergleicheBilder:
        SetTraceLogLevel(LOG_WARNING);
        return vergleicheBildDateien(*optionen);
    case Optionen::Aufgabe::KlaengeSchreiben: {
        std::filesystem::create_directories(optionen->klangOrdner);
        const int anzahl = Ton::schreibeErzeugteKlaenge(optionen->klangOrdner);
        std::printf("%d Klaenge geschrieben nach %s\n", anzahl, optionen->klangOrdner.c_str());
        return anzahl > 0 ? 0 : 1;
    }
    case Optionen::Aufgabe::UpdateSchluessel:
        return werkzeugSchluesselErzeugen(optionen->updateSchluessel, optionen->updateKopf);
    case Optionen::Aufgabe::UpdatePaket:
        return werkzeugPaketUnterschreiben(optionen->updateOrdner, optionen->updateSchluessel, optionen->updateStand,
                                           optionen->updateVersion);
    case Optionen::Aufgabe::SymbolBilder:
        SetTraceLogLevel(LOG_WARNING);
        return schreibeSymbolBilder(optionen->klangOrdner);
    case Optionen::Aufgabe::PruefeWaffen:
        return pruefeWaffenKommando(*optionen);
    case Optionen::Aufgabe::SendeDiagnose:
        return 0;
    case Optionen::Aufgabe::Spielen:
        break;
    }
    if (const std::string fehlt = fehlendeSpieldateien(); !fehlt.empty()) {
        meldeFehler(fehlt);
        return 2;
    }
    {
        std::string textFehler;
        // Ohne --sprache gilt zuerst Englisch; spiele() lädt danach die Sprache aus den Einstellungen.
        // Fehlt die englische Datei (unvollständiges Paket), startet das Spiel auf Deutsch statt gar nicht.
        if (!ladeTexte(optionen->spracheDatei.empty() ? sprachDateiFuer("en") : optionen->spracheDatei, &textFehler) &&
            !(optionen->spracheDatei.empty() && ladeTexte(sprachDateiFuer("de"), &textFehler))) {
            meldeFehler("Die Sprachdatei konnte nicht gelesen werden:\n\n" + textFehler + dateiHinweis());
            return 2;
        }
    }
    return spiele(*optionen);
}

} // namespace

int millyHaupt(int argc, char** argv) {
    stelleKonsoleAufUtf8();
    // Ein C++-Fehler, den niemand abfängt (z. B. kein Speicher mehr, Datei mitten im Lesen verschwunden), endet
    // mit einer Meldung statt mit einem stillen Abbruch.
    try {
        return fuehreAus(argc, argv);
    } catch (const std::exception& e) {
        stoppeFreezeWaechter();
        meldeAusnahmeBericht("std::exception", e.what());
        setzeMeldungsFenster(nullptr);
        meldeFehler(std::string("Milly musste wegen eines unerwarteten Fehlers beenden:\n\n") + e.what());
        return 2;
    } catch (...) {
        stoppeFreezeWaechter();
        meldeAusnahmeBericht("unbekannte_ausnahme", "Unbekannte C++-Ausnahme");
        setzeMeldungsFenster(nullptr);
        meldeFehler("Milly musste wegen eines unerwarteten Fehlers beenden.");
        return 2;
    }
}
