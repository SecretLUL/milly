// Milly - Hauptprogramm der Darstellung.
//
// Ablauf pro Bild:
//   1. Zeit messen, Maus und Tasten lesen.
//   2. Den Spielkern so viele Takte rechnen lassen, wie fällig sind (fester Takt).
//   3. Den Zustand zeichnen, weich zwischen zwei Takten aufgefüllt.
// Im Testmodus kommen die Eingaben aus einer Aufnahme statt von Maus und Tastatur.

#include "client/account_client.h"
#include "client/audio.h"
#include "client/audio_extras.h"
#include "client/console.h"
#include "client/coop_client.h"
#include "client/diagnostics.h"
#include "client/effects.h"
#include "client/font.h"
#include "client/hud.h"
#include "client/icons.h"
#include "client/keys.h"
#include "client/loading_screen.h"
#include "client/main_internal.h"
#include "client/menu.h"
#include "client/menu_scene.h"
#include "client/message.h"
#include "client/options.h"
#include "client/raw_mouse.h"
#include "client/renderer.h"
#include "client/scene_extras.h"
#include "client/scene_frame.h"
#include "client/settings.h"
#include "client/start.h"
#include "client/style.h"
#include "client/text.h"
#include "client/update_start.h"
#include "client/weapons_checker.h"
#include "core/bot.h"
#include "core/build.h"
#include "core/frame_rates.h"
#include "core/game.h"
#include "core/image_compare.h"
#include "core/input.h"
#include "core/progress.h"
#include "core/tick.h"
#include "core/values.h"
#include "core/world.h"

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

namespace milly::haupt_intern {

AppZustand::AppZustand(const Optionen& opt) : o(opt) {}
AppZustand::~AppZustand() = default;

ZeichnerEinstellung AppZustand::baueZeichnerEinstellung(const Einstellungen& e) const {
    ZeichnerEinstellung ze;
    if (o.bildBreite > 0 && o.bildHoehe > 0) {
        ze.breite = o.bildBreite;
        ze.hoehe = o.bildHoehe;
    } else if (!o.versteckt && !test.testlauf && e.aufloesungBreite > 0 && e.aufloesungHoehe > 0) {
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
}

void AppZustand::sichereEinstellungen() const {
    if (!test.testlauf || o.einstellungenGesetzt) speichereEinstellungen(einstellungen, o.einstellungsDatei);
}

void AppZustand::wendeFensterAn() {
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
    if (!zeichner->aktualisiere(baueZeichnerEinstellung(einstellungen), &grafikFehler)) {
        protokoll.zeile("FEHLER beim Ändern der Anzeige: %s", grafikFehler.c_str());
    }
    seitenverhaeltnis = static_cast<float>(zeichner->breite()) / static_cast<float>(std::max(zeichner->hoehe(), 1));
    anzeige->aktualisiereGroesse(zeichner->hoehe(), einstellungen.schrift);
    if (menueAn) menue->aktualisiereMass(fensterHoehe, einstellungen.akzent);
    protokoll.zeile("Anzeige umgestellt: %s, %d x %d (Bild %d x %d)", fensterModusName(einstellungen.fensterModus),
                    einstellungen.aufloesungBreite > 0 ? einstellungen.aufloesungBreite : monitorBreite,
                    einstellungen.aufloesungHoehe > 0 ? einstellungen.aufloesungHoehe : monitorHoehe,
                    zeichner->breite(), zeichner->hoehe());
}

int AppZustand::heute() const {
    return o.heuteTag >= 0 ? o.heuteTag : heuteVonUhr();
}

void AppZustand::wechselZuOnline(Fortschritt&& onlineF, BauSpeicher&& onlineB, const std::string& kontoName) {
    if (!online.aktiv) {
        online.offlineFortschritt = fortschritt;
        online.offlineBauten = bauSpeicher;
        online.offlineLoadout = spielerLoadout;
    }
    online.aktiv = true;
    online.bautenSchmutzig = false;
    fortschritt = std::move(onlineF);
    bauSpeicher = std::move(onlineB);
    spielerLoadout = wirksamesLoadout(bauSpeicher.aktuell, *werte, fortschrittAn ? &fortschritt : nullptr);
    if (!kontoName.empty()) einstellungen.spielerName = kontoName;
    if (welt && istSpiel) welt->setzeLoadout(spielerLoadout);
    online.kontoOffen = false;
    online.kontoBeimStart = false;
    online.autoLoginAktiv = false;
    protokoll.zeile("Online-Konto aktiv: %s (Spielerlevel %d, %d XP)", kontoName.c_str(),
                    spielerLevel(werte->fortschritt, fortschritt.spielerXp).level, fortschritt.spielerXp);
}

void AppZustand::wechselZuOffline() {
    if (!online.aktiv) return;
    fortschritt = online.offlineFortschritt;
    bauSpeicher = online.offlineBauten;
    spielerLoadout = online.offlineLoadout;
    einstellungen.spielerName = "Spieler";
    if (welt && istSpiel) welt->setzeLoadout(spielerLoadout);
    online.aktiv = false;
    online.bautenSchmutzig = false;
    protokoll.zeile("Auf lokalen Offline-Spielstand gewechselt");
}

void AppZustand::speichereSpielstand(const char* anlass) {
    if (!fortschrittAn || online.aktiv) return;
    const std::string text = alsText(fortschritt);
    if (text == fortschrittGespeichert) return; // nichts Neues
    std::string fehler;
    if (speichereFortschritt(fortschritt, o.fortschrittDatei, &fortschrittKaputt, &fehler)) {
        fortschrittGespeichert = text;
        protokoll.zeile("Spielstand gespeichert (%s): Spielerlevel %d, %d XP", anlass,
                        spielerLevel(werte->fortschritt, fortschritt.spielerXp).level, fortschritt.spielerXp);
    } else {
        protokoll.zeile("FEHLER: Spielstand nicht gespeichert (%s): %s", anlass, fehler.c_str());
        ui.meldung = Tw("Der Spielstand konnte nicht gespeichert werden:\n") + fehler;
        ui.meldungFarbe = Color{255, 140, 130, 255};
        ui.meldungBis = 0.0; // wird beim Zeichnen auf die Laufzeit gesetzt
    }
}

void AppZustand::beendeRunde(const char* anlass) {
    if (!fortschrittAn || online.aktiv || rundeGebucht || !welt->spiel() || welt->szene() != Szene::Wellen) return;
    const WellenZustand& wz = welt->zustand().spiel.wellen;
    if (wz.welle < 1) return; // vor Welle 1 gab es nichts zu verdienen
    bucheRundenEnde(fortschritt, *werte, wz.welle, wz.zeit, welt->zustand().spiel.anzeige); // M5d: mit den Zählern der Runde
    rundeGebucht = true;
    speichereSpielstand(anlass);
}

void AppZustand::setzeSandkasten(bool an) {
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
}

bool AppZustand::overlayOffen() const {
    return ui.menueOffen || ui.klangprobeOffen || ui.fortschrittOffen || wb.offen || ui.auswertungOffen ||
           ui.imHauptmenue || ui.pauseOffen || ui.sandkastenMenueOffen || ui.koopVerbindenOffen || online.kontoOffen ||
           online.soloStartet || koop->phase() == KoopClient::Phase::Verbinden ||
           koop->phase() == KoopClient::Phase::Lobby;
}

bool AppZustand::pausiert() const {
    const bool koopOverlay =
        ui.koopVerbindenOffen || koop->phase() == KoopClient::Phase::Verbinden || koop->phase() == KoopClient::Phase::Lobby;
    const bool koopImSpiel = koop->imSpiel();
    return koopOverlay || (koopImSpiel && koop->istSolo() && online.soloPauseGesendet) ||
           (!koopImSpiel && (ui.menueOffen || ui.klangprobeOffen || ui.fortschrittOffen || wb.offen ||
                             ui.imHauptmenue || ui.pauseOffen || ui.sandkastenMenueOffen || online.kontoOffen ||
                             (ui.auswertungOffen && ui.rundeVonHandBeendet)));
}

} // namespace milly::haupt_intern

using namespace milly;
using namespace milly::haupt_intern;

namespace {

using Uhr = std::chrono::steady_clock;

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
};

// Prüft Einzelinstanz, Aufnahme, Szene, Einstellungen und Diagnose-Setup. Rückgabe: -1 = weiter, sonst Exit-Code.
int ladeLaufKonfiguration(AppZustand& a, InstanzSperreGuard& instanzSperre, bool& ohneEinstellungsDatei, bool& testSchalter) {
    const Optionen& o = a.o;
    // Einzelinstanz-Sperre für denselben Programmordner (verhindert versehentlichen Doppelstart und
    // fehlgeschlagene Updates bei bereits offenem/minimiertem Spiel; automatische/versteckte Tests bleiben frei).
    const bool einzelInstanzPruefen =
        !o.versteckt && !o.schnell && o.abspielen.empty() && o.testBild.empty() && o.testAblauf.empty() &&
        !o.testMenue && !o.testWerkbank && !o.testWaffePruefbank && !o.testAuswertung && !o.testKlangprobe && !o.testGegner &&
        !o.testGegnerNeu && !o.testBosse && o.testBossEffekt.empty() && !o.testVex && o.testVexEffekt.empty() &&
        !o.testLetzteGegner && !o.testStromausfall && !o.testScoreboard && !o.testFormen && !o.testKamera &&
        !o.testAbsturz && !o.testFreeze && !o.messen && o.screenshotTakt < 0 && o.endeTakt < 0 && o.dauer <= 0.0 && !o.escBeendet;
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
    a.szenenName = o.szene;
    a.saat = o.saat;
    if (!o.abspielen.empty()) {
        std::string fehler;
        a.abspiel = lade(o.abspielen, &fehler);
        if (!a.abspiel) {
            meldeFehler(fehler);
            return 2;
        }
        a.szenenName = a.abspiel->szene;
        a.saat = a.abspiel->saat;
    }
    a.szene = szeneAusName(a.szenenName);
    if (!a.szene) {
        meldeFehlerF("Unbekannte Szene \"%s\". Es gibt: probe, belastung, spiel, schiessstand, wellen", a.szenenName.c_str());
        return 2;
    }
    // „istSpiel“: Szene mit Spielregeln, also Testmap, Schießstand oder Wellen-Modus.
    a.istSpiel = hatSpielregeln(*a.szene);
    a.belastung = *a.szene == Szene::Belastung;

    a.ausgabe = o.ausgabe.empty() ? "output/" + a.szenenName : o.ausgabe;
    std::filesystem::create_directories(a.ausgabe);
    // Der Probe-Absturz legt seinen Bericht in den Ausgabe-Ordner des Laufs (ein echter Absturz: output\).
    if (o.testAbsturz) richteAbsturzberichtEin(a.ausgabe);

    // Eigene Eingaben nur ohne Abspielen, mit sichtbarem Fenster und nicht im Belastungstest.
    a.live = !a.abspiel && !o.versteckt && !a.belastung;
    a.test.ablaufTest = !o.testAblauf.empty() && !a.abspiel && a.istSpiel;
    if (a.test.ablaufTest && !(o.fortschrittGesetzt && o.bautenGesetzt && o.einstellungenGesetzt)) {
        meldeFehler("--test-ablauf braucht --fortschritt, --bauten und --einstellungen (dort wird gespeichert).");
        return 2;
    }
    a.test.testlauf = (static_cast<bool>(a.abspiel) || o.versteckt || o.schnell || a.belastung) && !a.test.ablaufTest;
    if (a.live && !o.saatGesetzt) {
        a.saat = static_cast<std::uint64_t>(std::chrono::system_clock::now().time_since_epoch().count() % 1000000007LL) + 1;
    }

    // M5d, Schritt 17.5: Gibt es noch keine Einstellungs-Datei, ist das der erste Start.
    std::error_code einstellungenDa;
    ohneEinstellungsDatei = !std::filesystem::exists(o.einstellungsDatei, einstellungenDa);
    a.einstellungen = a.test.testlauf && !o.einstellungenGesetzt ? Einstellungen{} : ladeEinstellungen(o.einstellungsDatei);
    if (a.test.testlauf && !o.einstellungenGesetzt) a.einstellungen.koopFavoriten.clear();
    if (a.test.testlauf || o.fpsLimitGesetzt) a.einstellungen.fpsLimit = o.fpsLimit;
    if (a.test.testlauf || o.vsync) a.einstellungen.vsync = o.vsync;
    if (o.lautstaerke >= 0.0f) a.einstellungen.lautstaerke = std::min(o.lautstaerke, 1.0f);
    if (o.grafikStufe >= 0) wendeGrafikStufeAn(a.einstellungen, o.grafikStufe);
    if (o.kantenglaettungGesetzt) a.einstellungen.kantenglaettung = o.kantenglaettung;
    if (o.schattenGesetzt) a.einstellungen.schattenAufloesung = o.schattenAufloesung;
    if (o.testSchrift >= 0) a.einstellungen.schrift = o.testSchrift;
    if (o.testAkzent >= 0) a.einstellungen.akzent = o.testAkzent;
    a.einstellungen.begrenze();
    if (o.spracheDatei.empty() && geladeneSprachDatei() != sprachDateiFuer(a.einstellungen.sprache)) {
        ladeTexte(sprachDateiFuer(a.einstellungen.sprache));
    }

    testSchalter = o.testWerkbank || o.testWaffePruefbank || o.testMenue || o.testAuswertung || o.testAuswertungKoop ||
                   o.testWellenRisiko > 0 || o.testStromausfall || o.testWerkbankOrte || o.testKamera ||
                   o.testGegner || o.testGegnerNeu || o.testBosse || !o.testBossEffekt.empty() || o.testVex ||
                   !o.testVexEffekt.empty() || o.testLetzteGegner || o.testFormen || !o.testBild.empty() || o.testOrtGesetzt ||
                   o.testBlick || o.testTasten != 0 || o.testTastenDanach != 0 || o.testAbsturz || o.testFreeze ||
                   o.dauer > 0.0 || o.endeTakt >= 0 || o.screenshotTakt >= 0 || o.messen;
    a.echtesSpielen = a.live && !a.test.testlauf && !testSchalter && !o.escBeendet && o.testAblauf.empty();

    // Anonyme Absturz- & Freeze-Diagnose (Testläufe senden niemals ans Live-NAS, außer --diagnose-url ist explizit gesetzt).
    const bool diagnoseUploadAktiv = !o.keinDiagnoseUpload && (!o.diagnoseUrl.empty() || (a.echtesSpielen && a.einstellungen.diagnoseBerichte));
    const std::string diagnoseApiUrl = !o.diagnoseUrl.empty() ? o.diagnoseUrl : a.einstellungen.kontoApi;
    {
        DiagnoseKonfig dk;
        dk.berichtOrdner = (o.testAbsturz || o.testFreeze) ? a.ausgabe : "output";
        dk.ausgangOrdner = (o.testAbsturz || o.testFreeze) ? (a.ausgabe + "/diagnose_ausgang") : "output/diagnose_ausgang";
        dk.gesendetOrdner = (o.testAbsturz || o.testFreeze) ? (a.ausgabe + "/diagnose_gesendet") : "output/diagnose_gesendet";
        dk.apiUrl = diagnoseApiUrl;
        dk.uploadErlaubt = diagnoseUploadAktiv;
        dk.freezeSchwelleMs = o.testFreeze ? 600 : 8000;
        richteDiagnoseEin(dk);
        if (a.echtesSpielen) pruefeVorherigeSitzungUndMarkiereStart();
        if (diagnoseUploadAktiv && !o.testAbsturz && !o.testFreeze) sendeAusstehendeDiagnosenAsync();
    }
    return -1;
}

bool oeffneSpielfenster(AppZustand& a) {
    const Optionen& o = a.o;
    waechterPhase("fenster_init");
    SetTraceLogLevel(LOG_WARNING);
    const bool nutzeGespeichertesFenster = !a.test.testlauf && !o.versteckt && !o.fensterGesetzt && !o.vollbild;
    unsigned int flags = FLAG_WINDOW_ALWAYS_RUN;
    if (a.einstellungen.vsync) flags |= FLAG_VSYNC_HINT;
    if (o.versteckt) flags |= FLAG_WINDOW_HIDDEN;
    int initBreite = o.fensterBreite;
    int initHoehe = o.fensterHoehe;
    if (nutzeGespeichertesFenster) {
        if (a.einstellungen.fensterModus == FENSTER_VOLLBILD) {
            flags |= FLAG_FULLSCREEN_MODE;
            initBreite = 0;
            initHoehe = 0;
        } else if (a.einstellungen.fensterModus == FENSTER_RANDLOS) {
            // Normal rahmenlos starten und direkt danach auf Randlos umschalten (vermeidet exklusives Vollbild).
            flags |= FLAG_WINDOW_UNDECORATED;
            initBreite = 1280;
            initHoehe = 720;
        } else {
            initBreite = a.einstellungen.aufloesungBreite > 0 ? a.einstellungen.aufloesungBreite : 1600;
            initHoehe = a.einstellungen.aufloesungHoehe > 0 ? a.einstellungen.aufloesungHoehe : 900;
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
        return false;
    }
    setzeMeldungsFenster(GetWindowHandle());
    setzeFensterSymbol();
    if (nutzeGespeichertesFenster && a.einstellungen.fensterModus == FENSTER_RANDLOS) {
        ToggleBorderlessWindowed();
        entferneImmerImVordergrund(GetWindowHandle());
    }
    const int monitorIndex = GetCurrentMonitor();
    a.monitorBreite = GetMonitorWidth(monitorIndex) > 0 ? GetMonitorWidth(monitorIndex) : GetRenderWidth();
    a.monitorHoehe = GetMonitorHeight(monitorIndex) > 0 ? GetMonitorHeight(monitorIndex) : GetRenderHeight();
    if (nutzeGespeichertesFenster && a.einstellungen.fensterModus == FENSTER_FENSTER) {
        const Vector2 mp = GetMonitorPosition(monitorIndex);
        const int b = std::min(initBreite, a.monitorBreite);
        const int h = std::min(initHoehe, a.monitorHoehe);
        if (b != initBreite || h != initHoehe) SetWindowSize(b, h);
        SetWindowPosition(static_cast<int>(mp.x) + std::max(0, (a.monitorBreite - b) / 2),
                          static_cast<int>(mp.y) + std::max(0, (a.monitorHoehe - h) / 2));
    }
    SetExitKey(KEY_NULL); // Esc behandeln wir selbst
    return true;
}

// Selbst-Updater (M5d, Schritt 17) + Werte/Symbole/Sofort-Testbilder. Rückgabe: -1 = weiter, sonst Exit-Code.
int pruefeUpdateUndLadeAssets(AppZustand& a, InstanzSperreGuard& instanzSperre, int& symbolAnzahl) {
    const Optionen& o = a.o;
    const bool vonSelbst = istFensterProgramm() && a.live && !a.test.testlauf && o.testBild.empty() && o.testAblauf.empty() &&
                           o.abspielen.empty() && !o.escBeendet;
    if (o.nachUpdate) {
        raeumeNachUpdateAuf();
        a.protokoll.zeile("Update: gerade eingespielt und neu gestartet (%s)", paketVersionText().c_str());
    } else if (!o.keinUpdate && (vonSelbst || o.updatePruefen)) {
        const UpdateStartErgebnis update = pruefeUpdateBeimStart(a.einstellungen.schrift, a.einstellungen.akzent, !o.versteckt);
        for (const std::string& zeile : update.protokoll) a.protokoll.zeile("%s", zeile.c_str());
        if (update.neustart) {
            a.protokoll.speichere(a.ausgabe + "/protokoll_update.txt");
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
    // Werte-Dateien erst NACH dem Selbst-Updater laden (Bug 2b).
    if (a.istSpiel) {
        std::string werteFehler;
        const auto geladen = ladeWerte(o.werteOrdner, &werteFehler);
        if (!geladen) {
            setzeMeldungsFenster(nullptr);
            CloseWindow();
            meldeFehler(werteFehlerText(o.werteOrdner, werteFehler));
            return 2;
        }
        a.werte = std::make_shared<const Werte>(*geladen);
    }
    if (a.live && !a.test.testlauf) zeigeLadebild(a.einstellungen.schrift, a.einstellungen.akzent);
    if (o.testBild == "update") {
        std::error_code ordnerFehler;
        std::filesystem::create_directories(a.ausgabe, ordnerFehler);
        const std::string datei = a.ausgabe + "/update.png";
        Ladebild bild(a.einstellungen.schrift, a.einstellungen.akzent);
        bild.zeichne("Update wird geladen … 45 %", 0.45f, "3,1 von 6,8 MB  ·  Esc überspringt das Update");
        const bool gut = bild.zeichne("Update wird geladen … 45 %", 0.45f, "3,1 von 6,8 MB  ·  Esc überspringt das Update", datei.c_str());
        std::printf("Bild vom Update-Ladebild: %s%s\n", datei.c_str(), gut ? "" : "  (FEHLER)");
        CloseWindow();
        return gut ? 0 : 1;
    }
    if (o.testBild == "ladebild") {
        std::error_code ordnerFehler;
        std::filesystem::create_directories(a.ausgabe, ordnerFehler);
        const std::string datei = a.ausgabe + "/ladebild.png";
        const bool gut = zeigeLadebild(a.einstellungen.schrift, a.einstellungen.akzent, datei.c_str());
        std::printf("Bild vom Ladebild: %s%s\n", datei.c_str(), gut ? "" : "  (FEHLER)");
        CloseWindow();
        return gut ? 0 : 1;
    }
    symbolAnzahl = symbole().lade("assets/icons");
    if (o.testBild == "symbole") {
        std::error_code ordnerFehler;
        std::filesystem::create_directories(a.ausgabe, ordnerFehler);
        const std::string datei = a.ausgabe + "/symbole.png";
        const bool gut = symbolAnzahl > 0 && speichereSymbolUebersicht(a.einstellungen.schrift, a.einstellungen.akzent, datei.c_str());
        std::printf("Symbole: %d Dateien aus assets/icons gelesen\n", symbolAnzahl);
        std::printf("Bild der Symbole: %s%s\n", datei.c_str(), gut ? "" : "  (FEHLER)");
        symbole().beende();
        CloseWindow();
        return gut ? 0 : 1;
    }
    SetTargetFPS(a.einstellungen.fpsLimit);
    return -1;
}

bool starteGrafikUndTon(AppZustand& a, int symbolAnzahl) {
    const Optionen& o = a.o;
    a.zeichner = std::make_unique<Zeichner>();
    std::string fehler;
    if (!a.zeichner->starte(a.baueZeichnerEinstellung(a.einstellungen), &fehler)) {
        a.zeichner->beende();
        setzeMeldungsFenster(nullptr);
        CloseWindow();
        meldeFehler("Die Grafik konnte nicht starten:\n" + fehler + dateiHinweis());
        return false;
    }
    a.seitenverhaeltnis = static_cast<float>(a.zeichner->breite()) / static_cast<float>(a.zeichner->hoehe());

    a.anzeige = std::make_unique<Anzeige>();
    a.anzeige->starte(a.zeichner->hoehe(), a.einstellungen.schrift);
    a.menue = std::make_unique<Menue>();
    a.test.menueTest = !o.testBild.empty() && !a.abspiel && a.istSpiel;
    a.menueAn = a.live || a.test.menueTest || a.test.ablaufTest;
    a.test.testKoopRunde = a.test.menueTest && o.testBild == "koop_runde";
    a.netzAn = a.live || (a.test.menueTest && o.testBild == "lobby") || a.test.testKoopRunde;
    if (a.menueAn) a.menue->starte(GetRenderHeight(), a.einstellungen.schrift, a.einstellungen.akzent);

    a.ton = std::make_unique<Ton>();
    if (!o.stumm) {
        a.tonAn = a.ton->starte("assets/sounds", &fehler, a.einstellungen.tonGeraet);
        if (!a.tonAn) {
            a.protokoll.zeile("Ton: AUS (%s)", fehler.c_str());
        } else {
            a.ton->setzeLautstaerke(a.einstellungen.lautstaerke);
            a.ton->setzeGruppenLautstaerken(a.einstellungen.lautstaerkeEffekte, a.einstellungen.lautstaerkeTreffer,
                                            a.einstellungen.lautstaerkeMusik, a.einstellungen.lautstaerkeMenue);
            if (o.testHall >= 0.0f) a.ton->setzeHall(o.testHall);
            const TonStatus ts = a.ton->status();
            a.protokoll.zeile("Dämpfung: %s, %d Stimmen der Welt über den Verteiler, %d Stimmen direkt (Anzeige-Töne)",
                              ts.daempfungBereit ? "bereit" : "NICHT bereit", ts.stimmenAmVerteiler, ts.stimmenDirekt);
            a.protokoll.zeile("Raumklang (M5c): Hall %s, Begrenzer %s, %d Stimmen dumpf (hinter Wänden / fern)",
                              ts.hallBereit ? "bereit" : "aus", ts.begrenzerBereit ? "bereit" : "aus", ts.stimmenDumpf);
        }
    }

    a.grafikkarte = grafikkartenName();
    a.opengl = openglVersion();
    a.fensterBreite = GetRenderWidth();
    a.fensterHoehe = GetRenderHeight();
    a.vollbildAktiv = IsWindowFullscreen();
    aktualisiereDiagnoseSystem(
        a.grafikkarte, a.opengl,
        TextFormat("%s %dx%d | Stufe %s | MSAA %dx | Vsync %s | FPS %s",
                   fensterModusName(a.einstellungen.fensterModus), a.zeichner->breite(), a.zeichner->hoehe(),
                   grafikStufenName(a.einstellungen.grafikStufe), a.zeichner->kantenglaettung(),
                   a.einstellungen.vsync ? "an" : "aus",
                   a.einstellungen.fpsLimit > 0 ? std::to_string(a.einstellungen.fpsLimit).c_str() : "aus"));

    const Einstellungen& e = a.einstellungen;
    a.protokoll.zeile("Milly - %s", jetztAlsText().c_str());
    a.protokoll.zeile("Szene: %s, Saat: %llu", a.szenenName.c_str(), static_cast<unsigned long long>(a.saat));
    a.protokoll.zeile("Grafikkarte: %s", a.grafikkarte.c_str());
    a.protokoll.zeile("OpenGL: %s", a.opengl.c_str());
    a.protokoll.zeile("Fenster: %d x %d%s%s", a.fensterBreite, a.fensterHoehe, a.vollbildAktiv ? " (Vollbild)" : "",
                      o.versteckt ? " (versteckt)" : "");
    a.protokoll.zeile("Bild: %d x %d (3D: %d x %d, %d %%)", a.zeichner->breite(), a.zeichner->hoehe(), a.zeichner->breite3d(),
                      a.zeichner->hoehe3d(), a.zeichner->bildGroesseProzent());
    a.protokoll.zeile("Grafik: Stufe %s, Kantenglättung %dx, Schatten %d x %d (Fern: %s), Bildeffekte: %s, Eckenschatten: %s",
                      grafikStufenName(e.grafikStufe), a.zeichner->kantenglaettung(), a.zeichner->schattenAufloesung(),
                      a.zeichner->schattenAufloesung(), a.zeichner->fernSchatten() ? "an" : "aus",
                      a.zeichner->bildeffekte() ? "an" : "aus", a.zeichner->eckenschatten() ? "an" : "aus");
    a.protokoll.zeile("Vsync: %s, FPS-Limit: %s", e.vsync ? "an" : "aus",
                      e.fpsLimit > 0 ? std::to_string(e.fpsLimit).c_str() : "aus");
    a.protokoll.zeile("Einstellungen: Fenster=%s (%dx%d), Helligkeit=%.0f%%, MausUmk=%s, Umschalt=(%s/%s/%s), "
                      "Nachladen=%s, Fadenkreuz=%s/%s/%.0f%%/L%.0f%%/P%s/D%s/U%s(%.1f), Hit=%s, Schaden=%s, Feed=%s, Ring=%s, "
                      "Wackeln=%.0f%%, HUD=%.0f%%, Leistung=%s, StummHG=%s",
                      fensterModusName(e.fensterModus), e.aufloesungBreite, e.aufloesungHoehe,
                      e.helligkeit * 100.0f, e.mausUmkehren ? "an" : "aus",
                      e.zielenUmschalten ? "an" : "aus", e.duckenUmschalten ? "an" : "aus",
                      e.sprintenUmschalten ? "an" : "aus",
                      tasteCodeZuText(e.tasten[static_cast<std::size_t>(Aktion::Nachladen)]).c_str(),
                      fadenkreuzFormName(e.fadenkreuzForm), fadenkreuzFarbeName(e.fadenkreuzFarbe),
                      e.fadenkreuzGroesse * 100.0f, e.fadenkreuzLuecke * 100.0f,
                      e.fadenkreuzPunkt ? "1" : "0", e.fadenkreuzDynamisch ? "1" : "0",
                      e.fadenkreuzUmriss ? "1" : "0", e.fadenkreuzUmrissDicke,
                      e.hitmarkerAn ? "an" : "aus", e.schadenszahlen ? "an" : "aus",
                      e.killFeedAn ? "an" : "aus", e.fortschrittsring ? "an" : "aus",
                      e.kameraWackeln * 100.0f, e.anzeigeGroesse * 100.0f,
                      leistungsAnzeigeName(e.leistungsAnzeige), e.stummImHintergrund ? "an" : "aus");
    if (!e.zoomEmpfindlichkeit.empty()) {
        std::string zoomText;
        for (const auto& [schluessel, faktor] : e.zoomEmpfindlichkeit) {
            if (!zoomText.empty()) zoomText += ", ";
            zoomText += zoomSchluesselZuText(schluessel) + "=" + TextFormat("%.2f", faktor);
        }
        a.protokoll.zeile("Zoom-Empfindlichkeit: %s", zoomText.c_str());
    }
    if (a.tonAn) {
        const TonStatus t = a.ton->status();
        a.protokoll.zeile("Ton: an, Gerät \"%s\", %d Hz, Puffer %.1f ms, %d Sound-Dateien geladen", t.geraet.c_str(),
                          t.abtastrate, t.pufferMs, t.dateienGeladen);
        if (t.dateienFehlen > 0) {
            a.protokoll.zeile("WARNUNG: %d Sound-Dateien fehlen, z. B. %s", t.dateienFehlen, t.fehlendeDatei.c_str());
        }
    }
    if (a.werte) {
        a.protokoll.zeile("Werte: Ordner \"%s\", Waffen \"%s\", \"%s\", \"%s\", \"%s\", \"%s\", Prüfsumme %016llx",
                          o.werteOrdner.c_str(), a.werte->sturmgewehr.name.c_str(), a.werte->mp.name.c_str(),
                          a.werte->schrotflinte.name.c_str(), a.werte->pistole.name.c_str(), a.werte->scharfschuetze.name.c_str(),
                          static_cast<unsigned long long>(a.werte->pruefsumme));
    }
    if (a.abspiel) {
        a.protokoll.zeile("Abspielen: %s (%zu Takte)", o.abspielen.c_str(), a.abspiel->takte.size());
        if (a.werte && a.abspiel->wertePruefsumme != 0 && a.abspiel->wertePruefsumme != a.werte->pruefsumme) {
            a.protokoll.zeile("HINWEIS: Die Werte-Dateien wurden seit der Aufnahme geändert. "
                              "Die Aufnahme läuft deshalb anders ab als beim Aufnehmen.");
        }
    }
    a.protokoll.zeile("Schrift: %s (%s)", schriftFamilie(e.schrift).name,
                      schriftMitgeliefert(e.schrift, false) && schriftMitgeliefert(e.schrift, true)
                          ? "mitgeliefert aus assets/fonts"
                          : "ERSATZ: mitgelieferte Datei fehlt");
    a.protokoll.zeile("Symbole: %d Dateien aus assets/icons%s", symbolAnzahl, symbolAnzahl > 0 ? "" : "  (FEHLEN: Ordner nicht gefunden)");
    a.protokoll.zeile("Texte: %d Einträge aus %s", anzahlTexte(), geladeneSprachDatei().c_str());
    if (!a.anzeige->eigeneSchrift()) {
        a.protokoll.zeile("Hinweis: keine Schrift gefunden (assets\\fonts, Segoe UI), es wird die eingebaute benutzt.");
    }
    return true;
}

void ladeFortschrittUndLoadout(AppZustand& a, bool testSchalter) {
    const Optionen& o = a.o;
    a.sandkasten = o.sandkasten;
    a.fortschrittGeladen =
        a.istSpiel && !o.sandkasten && (o.fortschrittGesetzt || (!a.abspiel && !a.test.testlauf && !testSchalter));
    a.fortschrittAn = a.fortschrittGeladen;
    if (a.fortschrittAn) {
        const LadeErgebnis geladen = ladeFortschritt(o.fortschrittDatei);
        a.fortschritt = geladen.fortschritt;
        a.fortschrittKaputt = geladen.hauptKaputt;
        a.fortschrittHinweis = geladen.meldung;
        if (geladen.neu) {
            a.fortschritt.saat = static_cast<std::uint64_t>(std::chrono::system_clock::now().time_since_epoch().count()) | 1u;
        } else if (!geladen.ausSicherung) {
            a.fortschrittGespeichert = alsText(a.fortschritt);
        }
        aktualisiereAufgaben(a.fortschritt, *a.werte, a.heute());
        const LevelStand sl = spielerLevel(a.werte->fortschritt, a.fortschritt.spielerXp);
        a.protokoll.zeile("Spielstand: %s%s, Spielerlevel %d (%d XP)", o.fortschrittDatei.c_str(),
                          geladen.neu ? " (neu)" : (geladen.ausSicherung ? " (aus der Sicherung)" : ""), sl.level,
                          a.fortschritt.spielerXp);
        if (!geladen.meldung.empty()) a.protokoll.zeile("HINWEIS: %s", geladen.meldung.c_str());
    } else if (a.istSpiel) {
        a.protokoll.zeile("Spielstand: aus (%s)", a.sandkasten ? "Sandkasten: alles frei" : "Testlauf: alles frei, nichts wird gespeichert");
    }
    a.sperre = a.fortschrittAn ? &a.fortschritt : nullptr;
    a.rundenStart = a.fortschritt;

    Loadout startLoadout;
    if (a.istSpiel) {
        if (!a.test.testlauf || (o.bautenGesetzt && !o.testBild.empty())) a.bauSpeicher = ladeBauSpeicher(o.bautenDatei, *a.werte);
        else if (o.bautenGesetzt) a.bauSpeicher.aussehen = ladeBauSpeicher(o.bautenDatei, *a.werte).aussehen;
        if (a.abspiel) startLoadout = loadoutAusText(a.abspiel->bau);
        else if (o.bauGesetzt) startLoadout = loadoutAusText(o.bau);
        else startLoadout = a.bauSpeicher.aktuell;
        const int entfernt = bereinige(startLoadout, *a.werte);
        if (entfernt > 0) a.protokoll.zeile("HINWEIS: %d Teile des Baus gibt es nicht (mehr); sie wurden weggelassen.", entfernt);
        if (!a.abspiel && a.sperre) {
            const Loadout frei = wirksamesLoadout(startLoadout, *a.werte, a.sperre);
            if (!(frei == startLoadout)) a.protokoll.zeile("Gesperrtes weggelassen (vorher: %s)", alsText(startLoadout).c_str());
            startLoadout = frei;
            bool geaendert = false;
            auto saeubere = [&](Loadout& l) {
                const Loadout neu = wirksamesLoadout(l, *a.werte, a.sperre);
                geaendert = geaendert || !(neu == l);
                l = neu;
            };
            saeubere(a.bauSpeicher.aktuell);
            for (int i = 0; i < BAU_PLAETZE; ++i) {
                if (a.bauSpeicher.belegt[static_cast<std::size_t>(i)]) saeubere(a.bauSpeicher.platz[static_cast<std::size_t>(i)]);
            }
            if (geaendert && !a.test.testlauf && !a.sandkasten) {
                speichereBauSpeicher(a.bauSpeicher, o.bautenDatei);
                a.protokoll.zeile("Gespeicherte Loadouts: Gesperrtes entfernt");
            }
        }
        if (!a.abspiel) a.bauSpeicher.aussehen = wirksamesAussehen(a.bauSpeicher.aussehen, *a.werte, a.sperre);
        a.protokoll.zeile("Loadout: %s", alsText(startLoadout).c_str());
    }
    a.spielerLoadout = startLoadout;
}

bool starteSpielweltUndZustand(AppZustand& a, bool ohneEinstellungsDatei) {
    const Optionen& o = a.o;
    waechterPhase("welt_laden");
    setzeWaechterLadeModus(true);
    a.welt = std::make_unique<Welt>(*a.szene, a.saat, a.werte, a.spielerLoadout);
    setzeWaechterLadeModus(false);
    if (a.welt->spiel()) a.welt->spiel()->setzeSchadenszahlen(a.einstellungen.schadenszahlen);
    if (a.istSpiel && o.testOrtGesetzt) {
        a.welt->spiel()->versetzeSpieler({o.testOrt[0], o.testOrt[1], o.testOrt[2]},
                                         o.testBlick ? gradZuBogen(o.testBlickGier) : a.welt->zustand().spiel.spieler.gier);
    }
    if (a.welt->spiel() && *a.szene == Szene::Wellen && o.testPanzerung >= 0.0f) {
        a.welt->spiel()->setzePanzerung(o.testPanzerung); // nur für Testbilder (M5a)
        a.welt->aktualisiereZustand();
    }
    if (a.welt->spiel() && *a.szene == Szene::Wellen && o.testWellenRisiko > 0) {
        a.welt->spiel()->testSetzeWellenPauseMitRisiko(2, WellenRisiko::MehrSpezialisten, o.testWellenRisiko >= 2,
                                                       o.testWellenRisiko >= 2 ? 2.4f : 0.0f);
        a.welt->aktualisiereZustand();
    }
    richteTestGegnerEin(a);
    if (a.welt->spiel() && *a.szene == Szene::Wellen && o.testStromausfall) {
        a.welt->spiel()->testSetzeSpezialWelle(SpezialWelle::Keine, SpezialWelle::Stromausfall);
        a.welt->spiel()->zustandVeraenderbar().wellen.seitWellenStart = 10.0f;
        a.welt->aktualisiereZustand();
    }
    if (a.welt->spiel() && *a.szene == Szene::Wellen && o.testMoerserZiel) {
        a.welt->spiel()->testAktiviereMoerserZiel(0.42f);
        a.welt->aktualisiereZustand();
    }
    a.vorher = a.welt->zustand();
    a.effekte = std::make_unique<Effekte>();
    a.effekte->zuruecksetzen(a.saat);

    if (a.live) {
        DisableCursor(); // sperrt den Mauszeiger; schaltet rohe Mausdaten ein
    } else if (!o.versteckt) {
        HideCursor();
    }
    a.liveGier = a.istSpiel ? a.welt->zustand().spiel.spieler.gier : a.welt->zustand().spieler.gier;
    a.liveNeigung = a.istSpiel ? a.welt->zustand().spiel.spieler.neigung : a.welt->zustand().spieler.neigung;
    if (o.testBlick) {
        a.liveGier = gradZuBogen(o.testBlickGier);
        a.liveNeigung = gradZuBogen(o.testBlickNeigung);
    } else if (a.test.vexLauf.aktiv) {
        // Leicht nach oben blicken (+6°), damit der 5,5-m-Gigant inkl. 6,3-m-Schildkuppel voll im 16:9-Bild steht.
        a.liveNeigung = gradZuBogen(6.0f);
    }

    a.mitschnitt.szene = a.szenenName;
    a.mitschnitt.saat = a.saat;
    a.mitschnitt.takteProSekunde = TAKTE_PRO_SEKUNDE;
    a.mitschnitt.wertePruefsumme = a.werte ? a.werte->pruefsumme : 0;
    a.mitschnitt.bau = alsText(a.spielerLoadout);

    a.bild.welt.reserve(2048);
    a.bild.nah.reserve(64);
    if (o.messen) a.stats.bildzeiten.reserve(1 << 20);
    a.ui.profilDrehung = o.testProfilDrehung * (PI / 180.0f);
    a.hallJetzt = o.testHall >= 0.0f ? o.testHall : 0.05f;
    if (o.testMenue && a.live) {
        a.ui.menueOffen = a.ui.debugAn = true;
        EnableCursor();
    }
    if (o.testKlangprobe && a.live) {
        a.ui.klangprobeOffen = true;
        EnableCursor();
    }

    // Werkbank-Startzustand
    a.wb.loadout = a.spielerLoadout;
    a.wb.waffe = a.istSpiel && a.welt->waffe() ? a.welt->waffe()->klasse : WaffenKlasse::Sturmgewehr;
    if (!o.testWerkbankWaffe.empty()) {
        if (const std::optional<WaffenKlasse> k = waffeAusKennung(o.testWerkbankWaffe)) {
            a.wb.waffe = *k;
        } else if (const std::optional<Sonderwaffe> sw = sonderwaffeAusKennung(o.testWerkbankWaffe)) {
            a.wb.sonderwaffe = *sw;
            setzePruefbankSonderwaffe(*sw);
        } else if (o.testWaffePruefbank) {
            std::fprintf(stderr, "Unbekannte Waffe fuer --test-werkbank-waffe: '%s'\n", o.testWerkbankWaffe.c_str());
            return false;
        }
    }
    a.wb.rueckWaffe = a.wb.waffe;
    if (o.testWerkbank && a.live && a.istSpiel) {
        a.wb.offen = true;
        EnableCursor();
        a.menue->oeffneWerkbankFrisch();
        if (o.testWerkbankPlatz >= 0) a.menue->setzeWerkbankWechslerPlatz(o.testWerkbankPlatz);
        if (const std::optional<Slot> slot = slotAusKennung(o.testSlot)) {
            a.menue->setzeWerkbankSlot(static_cast<int>(*slot));
            if (*slot == Slot::Kosmetik || *slot == Slot::Anhaenger) {
                a.menue->setzeWerkbankSeite(WerkbankSeite::Skins);
                a.menue->setzeWerkbankAnhaenger(*slot == Slot::Anhaenger);
            } else {
                a.menue->setzeWerkbankSeite(WerkbankSeite::Umbau);
                a.menue->setzeWerkbankPopoverOffen(true);
            }
        } else if (o.testWerkbankLoadout) {
            a.menue->setzeWerkbankSeite(WerkbankSeite::Loadout);
        } else if (o.testWerkbankPraxis || !o.testWerkbankVorschau.empty() || o.testWerkbankUiAus) {
            a.menue->setzeWerkbankSeite(WerkbankSeite::Umbau);
        }
        if (o.testWerkbankPraxis) a.menue->setzeWerkbankAlleWerte(true);
        if (o.testWerkbankUiAus) a.menue->setzeWerkbankUiAusgeblendet(true);
        if (o.testKillserienAuswahl >= 0) a.menue->setzeWerkbankKillserienAuswahl(o.testKillserienAuswahl);
        if (o.testWerkbankZufall) {
            Zufall zufall(o.testWerkbankZufallSaat);
            a.wb.loadout.bauVon(a.wb.waffe) = erzeugeZufallsBau(*a.werte, a.wb.waffe, a.sperre, zufall, true, 0.22f);
        }
    }
    a.wb.nurBild = (o.testWerkbank || o.testWaffePruefbank) && !a.live && !a.test.menueTest && a.istSpiel;
    if (a.wb.nurBild) a.wb.offen = true;

    if (o.testEinblendung && a.werte) {
        const std::string w = a.werte->grundwaffe(a.spielerLoadout.primaer).name;
        a.ui.einblendungen.push_back({w + " Level 4 – neu: Holo-Visier und Leichter Schaft", farbeFuer(FortschrittsMeldung::Art::WaffenLevel), 0.0});
        a.ui.einblendungen.push_back({"Spielerlevel 4 – neu: " + a.werte->mp.name, farbeFuer(FortschrittsMeldung::Art::SpielerLevel), 0.0});
        a.ui.einblendungen.push_back({"Tägliche Aufgabe erledigt: 5 Kills mit dem Messer (+1500 XP)", farbeFuer(FortschrittsMeldung::Art::Aufgabe), 0.0});
        a.ui.einblendungen.push_back({w + ": Tarnmuster „Flecktarn“ freigeschaltet", farbeFuer(FortschrittsMeldung::Art::Tarnmuster), 0.0});
    }
    if (!a.fortschrittHinweis.empty()) {
        a.ui.meldung = Tw(a.fortschrittHinweis);
        a.ui.meldungFarbe = Color{255, 190, 110, 255};
        a.ui.meldungBis = 12.0;
    } else if (a.sandkasten && a.istSpiel) {
        a.ui.meldung = Tw("Sandkasten: alles frei, Werkbank (B) immer offen, Menü mit F4. Es wird nichts gespeichert.");
        a.ui.meldungFarbe = Color{255, 222, 110, 255};
        a.ui.meldungBis = 8.0;
    }

    // Online-Konto & Hauptmenü
    a.kontoClient = std::make_unique<KontoClient>(a.werte, "session.toml");
    a.online.offlineFortschritt = a.fortschritt;
    a.online.offlineBauten = a.bauSpeicher;
    a.online.offlineLoadout = a.spielerLoadout;
    a.fortschrittPhase = a.istSpiel ? a.welt->zustand().spiel.wellen.phase : WellenPhase::Aus;

    a.ui.imHauptmenue = o.hauptmenue && a.menueAn && a.istSpiel;
    a.ui.pauseOffen = a.menueAn && a.istSpiel && (o.testBild == "pause" || o.testBild == "pause_fortschritt");
    if (o.testBild == "frage" && a.ui.imHauptmenue) a.menue->oeffneBeendenFrage();
    a.ui.ersterStartOffen = a.ui.imHauptmenue && ((a.echtesSpielen && ohneEinstellungsDatei) || o.testBild == "erster_start");
    if (a.ui.ersterStartOffen) {
        a.protokoll.zeile("Erster Start: Es gibt noch keine %s; der Einstell-Schritt steht vor dem Hauptmenü", o.einstellungsDatei.c_str());
    }
    if ((o.testBild == "konto" || o.testBild == "konto_erstellen") && a.ui.imHauptmenue) {
        if (o.testBild == "konto_erstellen") a.menue->setzeKontoReiter(1);
        a.online.kontoOffen = true;
        a.online.kontoBeimStart = true;
    } else if (a.ui.imHauptmenue && a.echtesSpielen) {
        if (a.kontoClient->starteAutoLogin(a.einstellungen.kontoApi)) {
            a.online.autoLoginAktiv = true;
        } else {
            a.online.kontoOffen = true;
            a.online.kontoBeimStart = true;
        }
    }
    a.altTabPause = (a.echtesSpielen || o.testFokusWeg >= 0.0) && a.menueAn && a.istSpiel;
    a.paketVersion = paketVersionText();
    a.test.testPauseAktion = a.ui.pauseOffen && o.testBild == "pause_fortschritt" ? MenueAktion::Fortschritt : MenueAktion::Keine;

    // Testschalter: Auswertung sofort zeigen, mit ausgedachter Runde.
    a.test.testAuswertungNachher = a.fortschritt;
    if (o.testAuswertung && a.istSpiel) {
        const int primaer = static_cast<int>(a.spielerLoadout.primaer);
        auto buche = [&](const FortschrittsEreignis& e) {
            for (const FortschrittsMeldung& m : bucheEreignis(a.test.testAuswertungNachher, *a.werte, e)) {
                a.test.testAuswertungMeldungen.push_back(m.text);
            }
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
                k.xp = (k.gegner == GegnerTyp::Gepanzerter ? a.werte->gepanzerter.xpKill : a.werte->soldat.xpKill) +
                       (k.kopf ? a.werte->soldat.xpKopfschuss : 0);
                buche(k);
            }
        }
    }

    // Koop-Multiplayer
    a.koop = std::make_unique<KoopClient>();
    a.ui.koopVerbindenOffen = o.koop && a.live;
    if (!o.koopName.empty()) a.einstellungen.spielerName = o.koopName;
    if (!o.koopServer.empty()) a.einstellungen.koopServer = o.koopServer;
    if (o.koopPort > 0) a.einstellungen.koopPort = o.koopPort;
    a.einstellungen.begrenze();
    if (a.test.menueTest) richteMenueTestEin(a);
    if (a.ui.koopVerbindenOffen && a.netzAn) {
        if (a.live) EnableCursor();
        if (!o.koopServer.empty()) {
            const Loadout lo = wirksamesLoadout(a.spielerLoadout, *a.werte, a.sperre);
            a.koop->verbinde(a.einstellungen.koopServer, static_cast<std::uint16_t>(a.einstellungen.koopPort),
                             a.einstellungen.spielerName, lo);
        }
    }
    return true;
}

void verarbeiteFensterUndSondertasten(AppZustand& a, FrameKontext& f, bool lobbyJetzt) {
    const Optionen& o = a.o;
    if (WindowShouldClose()) {
        a.ende = true;
        a.abgebrochen = true;
    }
    fuehreTestAblaufSchrittAus(a, f);

    // Alt-Tab im echten Vollbild: beim Fokusverlust minimieren.
    if (a.live && !o.versteckt && o.testFokusWeg < 0.0) {
        static bool fensterHatteFokus = false;
        static bool fensterFokusVorher = true;
        const bool fokusJetzt = IsWindowFocused();
        if (fokusJetzt) fensterHatteFokus = true;
        if (fensterHatteFokus && fensterFokusVorher && !fokusJetzt && IsWindowFullscreen() && !IsWindowMinimized()) {
            MinimizeWindow();
        }
        fensterFokusVorher = fokusJetzt;
    }
    // M5d, Schritt 17.1: Alt-Tab öffnet allein die Pause (im Koop läuft die Runde weiter).
    if (a.altTabPause) {
        const bool fokus = o.testFokusWeg >= 0.0 ? f.laufzeit < o.testFokusWeg : IsWindowFocused();
        if (fokus) a.hatteFokus = true;
        if (a.hatteFokus && a.fokusVorher && !fokus) {
            const bool koopLaeuft = a.koop->phase() != KoopClient::Phase::Aus && !a.koop->istSolo();
            const bool anderesOffen = a.ui.menueOffen || a.ui.klangprobeOffen || a.ui.fortschrittOffen || a.wb.offen ||
                                      a.ui.auswertungOffen || a.ui.imHauptmenue || a.ui.pauseOffen || a.ui.sandkastenMenueOffen ||
                                      a.ui.koopVerbindenOffen || a.online.kontoOffen || koopLaeuft;
            if (!anderesOffen) {
                a.ui.pauseOffen = true;
                a.protokoll.zeile("Pause: Das Fenster ist nicht mehr im Vordergrund (Takt %llu)",
                                  static_cast<unsigned long long>(a.welt->zustand().takt));
            } else {
                a.protokoll.zeile("Fenster nicht mehr im Vordergrund: keine Pause (%s)",
                                  koopLaeuft ? "Koop läuft weiter" : "ein Menü ist offen");
            }
        }
        a.fokusVorher = fokus;
    }
    if (IsKeyPressed(KEY_ESCAPE)) {
        const bool escMenues = a.live && a.istSpiel && !o.escBeendet;
        if (a.ui.klangprobeOffen) {
            a.ui.klangprobeOffen = false;
            a.ui.menueOffen = true;
            if (a.tonAn) a.ton->spiele(Klang::MenueKlick);
        } else if (!escMenues) {
            a.ende = true;
            a.abgebrochen = !a.live;
        } else if (a.menue->frageOffen()) {
            // Die Rückfrage schließt sich selbst (Esc = Abbrechen).
        } else if (a.ui.menueOffen) {
            if (!a.menue->einstellungenFangenEsc()) f.menueSchliessen = true;
        } else if (a.ui.fortschrittOffen) {
            f.fortschrittSchliessen = true;
        } else if (a.wb.offen) {
            if (!a.menue->werkbankVerarbeiteEsc()) f.werkbankSchliessen = true;
        } else if (a.ui.sandkastenMenueOffen) {
            a.ui.sandkastenMenueOffen = false;
            if (a.tonAn) a.ton->spiele(Klang::MenueKlick);
        } else if (f.koopOverlay || a.ui.imHauptmenue || a.ui.auswertungOffen) {
            // Koop-Fenster und Auswertung haben eigene Knöpfe; das Hauptmenü fragt selbst nach.
        } else if (!a.ui.pauseOffen && *a.szene == Szene::Schiessstand &&
                   a.wb.schiessstandTest.herkunft != SchiessstandHerkunft::Keine) {
            a.wb.schiessstandTest.zurueck = true;
            a.szenenWechsel = 4;
            if (a.tonAn) a.ton->spiele(Klang::MenueKlick);
        } else {
            a.ui.pauseOffen = !a.ui.pauseOffen;
            if (a.tonAn) a.ton->spiele(Klang::MenueKlick);
            if (a.ui.pauseOffen) a.protokoll.zeile("Pause (Takt %llu)", static_cast<unsigned long long>(a.welt->zustand().takt));
        }
    }
    if (o.dauer > 0.0 && f.laufzeit >= o.dauer) a.ende = true;
    if (IsKeyPressed(KEY_F3)) a.ui.debugAn = !a.ui.debugAn;
    // Sandkasten-Experimentier-Menü (Taste F4)
    if (a.live && a.sandkasten && a.istSpiel && *a.szene == Szene::Wellen && !f.koopImSpiel &&
        !a.ui.imHauptmenue && !a.ui.menueOffen && !a.ui.klangprobeOffen && !a.ui.pauseOffen && !a.ui.fortschrittOffen &&
        !a.wb.offen && !a.ui.auswertungOffen && !f.koopOverlay && !a.online.kontoOffen &&
        IsKeyPressed(KEY_F4)) {
        a.ui.sandkastenMenueOffen = !a.ui.sandkastenMenueOffen;
        if (a.tonAn) a.ton->spiele(Klang::MenueKlick);
    }
    const WellenPhase phase = a.istSpiel ? a.welt->zustand().spiel.wellen.phase : WellenPhase::Aus;
    const bool werkbankErlaubt =
        a.sandkasten || a.koop->phase() == KoopClient::Phase::Lobby || phase == WellenPhase::Aus ||
        phase == WellenPhase::Vorbereitung || phase == WellenPhase::Ende;
    // Werkbank-Taste (Standard B)
    if (a.live && a.istSpiel && !a.ui.menueOffen && !a.ui.klangprobeOffen && !a.ui.pauseOffen && !a.ui.fortschrittOffen &&
        a.ui.werkbankNachFahrt < 0 &&
        (a.wb.offen || lobbyJetzt || (!a.ui.koopVerbindenOffen && !a.ui.imHauptmenue)) &&
        a.koop->phase() != KoopClient::Phase::Verbinden &&
        istTasteCodeNeuGedrueckt(a.einstellungen.tasten[static_cast<std::size_t>(Aktion::Werkbank)])) {
        if (!a.wb.offen && a.wb.schiessstandTest.aktiv && *a.szene == Szene::Schiessstand && !a.ui.imHauptmenue) {
            a.wb.schiessstandTest.zurueck = true;
            a.szenenWechsel = 4;
        } else if (a.wb.offen) {
            f.werkbankSchliessen = true;
        } else if (!werkbankErlaubt) {
            a.ui.meldung = Tw("Die Werkbank geht nur vor Welle 1 und nach der Runde.");
            a.ui.meldungFarbe = Color{255, 222, 110, 255};
            a.ui.meldungBis = f.laufzeit + 2.5;
        } else {
            a.ui.sandkastenMenueOffen = false;
            a.ui.auswertungOffen = false;
            a.wb.offen = true;
            a.menue->oeffneWerkbankFrisch();
            a.wb.seiteVorher = WerkbankSeite::Loadout;
            a.wb.ansicht = WerkbankAnsicht{};
            setzeWerkbankBuehnenModus(a.wb.ansicht, WerkbankBuehnenModus::Loadout, true);
            a.wb.blendetAus = false;
            a.wb.uiAlpha = (a.test.menueTest || a.test.ablaufTest || o.versteckt) ? 1.0f : 0.0f;
            if (a.tonAn && a.live) a.ton->spiele(Klang::WerkbankOeffnen);
            if (a.fortschrittAn) aktualisiereAufgaben(a.fortschritt, *a.werte, a.heute());
            a.wb.loadout = wirksamesLoadout(a.spielerLoadout, *a.werte, f.aktiveSperre);
            a.wb.waffe = a.welt->waffe()->klasse;
            a.wb.rueckWaffe = a.wb.waffe;
            a.protokoll.zeile("Werkbank geöffnet (Takt %llu)", static_cast<unsigned long long>(a.welt->zustand().takt));
        }
    }
    // Einstellungs-Taste (Standard F1)
    if (a.live && !a.wb.offen && a.ui.werkbankNachFahrt < 0 &&
        (!a.ui.imHauptmenue || lobbyJetzt || a.ui.menueOffen || a.ui.klangprobeOffen) &&
        !a.ui.pauseOffen && !a.ui.fortschrittOffen && !a.menue->einstellungenFangenEsc() &&
        istTasteCodeNeuGedrueckt(a.einstellungen.tasten[static_cast<std::size_t>(Aktion::Einstellungen)])) {
        if (a.ui.klangprobeOffen) {
            a.ui.klangprobeOffen = false;
            f.menueSchliessen = true;
            a.ui.menueOffen = true;
        } else if (a.ui.menueOffen) {
            f.menueSchliessen = true;
        } else {
            a.ui.menueOffen = true;
            if (a.tonGeraete.empty()) a.tonGeraete = Ton::ausgabeGeraete();
            if (a.tonAn) a.ton->spiele(Klang::MenueKlick);
            a.protokoll.zeile("Einstellungsmenü geöffnet (Takt %llu)", static_cast<unsigned long long>(a.welt->zustand().takt));
        }
    }

    // Auswertung nach dem Tod im Wellen-Modus
    if (o.testAuswertung && a.menueAn && a.istSpiel && !a.ui.auswertungOffen && !a.test.auswertungBildGespeichert &&
        !a.wb.offen && !a.ui.menueOffen) {
        a.ui.auswertungOffen = true;
    }
    if (a.live && a.istSpiel && !f.koopOverlay && !a.ui.imHauptmenue && !a.ui.pauseOffen && phase == WellenPhase::Ende &&
        !a.ui.auswertungOffen && !a.wb.offen && !a.ui.menueOffen &&
        (f.koopImSpiel || a.welt->zustand().spiel.spieler.neustartRest <= 0.0f)) {
        a.ui.auswertungOffen = true;
        a.protokoll.zeile("Runde vorbei: Welle %d, %d Kills (Takt %llu)", a.welt->zustand().spiel.wellen.welle,
                          a.welt->zustand().spiel.anzeige.kills, static_cast<unsigned long long>(a.welt->zustand().takt));
    }

    if (o.testAbsturz && f.laufzeit > 0.5) {
        a.protokoll.zeile("Test: absichtlicher Absturz (--test-absturz)");
        stuerzeAbsichtlichAb();
    }
    if (o.testFreeze && !a.test.testFreezeAusgefuehrt && f.laufzeit > 0.4) {
        a.test.testFreezeAusgefuehrt = true;
        a.protokoll.zeile("Test: absichtlicher Freeze (--test-freeze)");
        simuliereTestFreeze();
        a.ende = true;
    }
    // Online-Solo (M6): Echtes Pausieren auf dem Server, solange Pause/Einstellungen/Fortschritt offen sind.
    if (f.koopImSpiel && a.koop->istSolo()) {
        const bool sollPause = a.ui.pauseOffen || a.ui.menueOffen || a.ui.klangprobeOffen || a.ui.fortschrittOffen || a.wb.offen;
        if (sollPause != a.online.soloPauseGesendet) {
            a.online.soloPauseGesendet = sollPause;
            a.koop->setzeSoloPause(sollPause);
        }
    }
}

void pruefeWerteLiveReload(AppZustand& a, double laufzeit, WerteWaechter& waechter) {
    if (!a.live || !a.istSpiel || laufzeit < a.naechsteWertePruefung) return;
    a.naechsteWertePruefung = laufzeit + 0.5;
    if (!waechter.geaendert()) return;
    std::string werteFehler;
    if (const auto neu = ladeWerte(a.o.werteOrdner, &werteFehler)) {
        a.werte = std::make_shared<const Werte>(*neu);
        a.welt->setzeWerte(a.werte);
        bereinige(a.wb.loadout, *a.werte);
        bereinige(a.spielerLoadout, *a.werte);
        a.ui.meldung = Tw("Werte neu geladen");
        a.ui.meldungFarbe = Color{150, 255, 150, 255};
        a.ui.meldungBis = laufzeit + 2.5;
        a.werteWaehrendAufnahmeGeaendert = true;
        a.protokoll.zeile("Werte neu geladen (Prüfsumme %016llx)", static_cast<unsigned long long>(neu->pruefsumme));
    } else {
        a.ui.meldung = Tw("Fehler in den Werte-Dateien (die alten Werte bleiben):\n") + werteFehler;
        a.ui.meldungFarbe = Color{255, 140, 130, 255};
        a.ui.meldungBis = laufzeit + 12.0;
        a.protokoll.zeile("Fehler in den Werte-Dateien: %s", werteFehler.c_str());
    }
}

void baueAnzeigeZusatz(AppZustand& a, FrameKontext& f, bool steuerAktiv, AnzeigeZusatz& anzeigeZusatz) {
    const WeltZustand& zustand = a.bildZustand;
    anzeigeZusatz.welt = a.welt.get();
    anzeigeZusatz.werte = a.welt->werte();
    anzeigeZusatz.einstellungen = &a.einstellungen;
    anzeigeZusatz.xpSumme = a.effekte->xpKette();
    anzeigeZusatz.xpSeit = static_cast<float>(f.zeitBild - a.effekte->xpKetteZuletzt());
    anzeigeZusatz.plattenBruchSeit = static_cast<float>(f.zeitBild - a.effekte->plattenBruch());
    auto seitEvent = [&](double zeitpunkt) -> float {
        return (zeitpunkt >= 0.0 && f.zeitBild >= zeitpunkt) ? static_cast<float>(f.zeitBild - zeitpunkt) : 100.0f;
    };
    anzeigeZusatz.tankZerstoertSeit = seitEvent(a.banner.letzteTankExplosionZeit);
    anzeigeZusatz.drohneZerstoertSeit = seitEvent(a.banner.letzteDrohneExplosionZeit);
    anzeigeZusatz.drohneSelbstZerstoert = a.banner.letzteDrohneSelbst;
    anzeigeZusatz.vexAnkuendigungSeit = seitEvent(a.banner.letzteVexAnkuendigungZeit);
    anzeigeZusatz.vexPhaseWechselSeit = seitEvent(a.banner.letzteVexPhaseWechselZeit);
    anzeigeZusatz.vexPhaseWechselNr = a.banner.letzteVexPhaseWechselNr;
    anzeigeZusatz.vexSchildBruchSeit = seitEvent(a.banner.letzteVexSchildBruchZeit);
    anzeigeZusatz.vexModulZerstoertSeit = seitEvent(a.banner.letzteVexModulZerstoertZeit);
    anzeigeZusatz.vexModulZerstoertTeil = a.banner.letzteVexModulZerstoertTeil;
    anzeigeZusatz.vexLeibwaechterSeit = seitEvent(a.banner.letzteVexLeibwaechterZeit);
    anzeigeZusatz.vexLeibwaechterTyp = a.banner.letzteVexLeibwaechterTyp;
    anzeigeZusatz.vexBesiegtSeit = seitEvent(a.banner.letzteVexBesiegtZeit);
    anzeigeZusatz.vexBesiegtBuff = a.banner.letzteVexBesiegtBuff;
    anzeigeZusatz.vexUntertitelLinie = a.tonTakt.vexUntertitelLinie;
    anzeigeZusatz.vexUntertitelSeit =
        (a.tonTakt.vexUntertitelLinie > 0 && a.tonTakt.vexUntertitelStart >= 0.0)
            ? static_cast<float>(f.zeitBild - a.tonTakt.vexUntertitelStart)
            : -1.0f;
    anzeigeZusatz.vexUntertitelDauer = a.tonTakt.vexUntertitelDauer;
    anzeigeZusatz.teamStreakSeit = seitEvent(a.banner.letzteTeamStreakZeit);
    anzeigeZusatz.teamStreakArt = a.banner.letzteTeamStreakArt;
    anzeigeZusatz.teamStreakName = a.banner.letzteTeamStreakName;
    anzeigeZusatz.friendlyFireSeit = seitEvent(a.banner.letzteFfZeit);
    anzeigeZusatz.friendlyFireAlsOpfer = a.banner.letzteFfOpfer;
    anzeigeZusatz.friendlyFireAmBoden = a.banner.letzteFfBoden;
    anzeigeZusatz.friendlyFireName = a.banner.letzteFfName;
    anzeigeZusatz.koopAktiv = f.koopImSpiel;
    anzeigeZusatz.pingMs = a.koop->pingMs();
    anzeigeZusatz.allesFrei = a.koop->allesFrei();
    anzeigeZusatz.eigenerPlatz = f.koopImSpiel ? static_cast<std::int8_t>(a.koop->eigenerPlatz()) : 0;
    anzeigeZusatz.raumCode = f.echtesKoopImSpiel ? a.koop->raumCode() : std::string{};
    anzeigeZusatz.zuschauerFirstPerson = a.online.zuschauerFirstPerson;
    anzeigeZusatz.zuschauerIndex = a.online.zuschauerIndex;
    f.zuschauerZielPtr = nullptr;
    if (a.istSpiel && a.werte && zustand.spiel.spieler.ausgeblutet) {
        std::vector<const MitspielerZustand*> lebende;
        for (const MitspielerZustand& ms : zustand.spiel.mitspieler) {
            if (ms.aktiv && !ms.tot && !ms.ausgeblutet) lebende.push_back(&ms);
        }
        if (!lebende.empty()) {
            const int n = static_cast<int>(lebende.size());
            const int idx = ((a.online.zuschauerIndex % n) + n) % n;
            f.zuschauerZielPtr = lebende[static_cast<std::size_t>(idx)];
            if (zustand.spiel.zuschauer.aktiv && zustand.spiel.zuschauer.platz == f.zuschauerZielPtr->platz) {
                anzeigeZusatz.zuschauerWaffe =
                    berechneZuschauerWaffe(*a.werte, zustand.spiel.zuschauer, f.koopImSpiel ? &a.koop->lobby() : nullptr);
            } else {
                anzeigeZusatz.zuschauerWaffe =
                    berechneMitspielerWaffe(*a.werte, *f.zuschauerZielPtr, f.koopImSpiel ? &a.koop->lobby() : nullptr);
            }
            anzeigeZusatz.hatZuschauerWaffe = true;
            if (f.koopImSpiel && f.zuschauerZielPtr->platz >= 0 && f.zuschauerZielPtr->platz < MAX_KOOP_SPIELER) {
                const LobbySpielerInfo& zInfo = a.koop->lobby().spieler[static_cast<std::size_t>(f.zuschauerZielPtr->platz)];
                if (zInfo.belegt && !zInfo.loadoutText.empty()) {
                    Loadout zLo = loadoutAusText(zInfo.loadoutText);
                    bereinige(zLo, *a.werte);
                    anzeigeZusatz.zuschauerKillstreaks = zLo.killstreaks;
                }
            }
        }
    }
    anzeigeZusatz.scoreboardOffen =
        a.o.testScoreboard ||
        (steuerAktiv && istTasteCodeGedrueckt(a.einstellungen.tasten[static_cast<std::size_t>(Aktion::Scoreboard)]));
    anzeigeZusatz.eigenerName = a.einstellungen.spielerName;
    anzeigeZusatz.hinweise = !a.fortschrittAn || a.fortschritt.statistik.runden < 3;
    anzeigeZusatz.sandkasten = a.sandkasten && *a.szene == Szene::Wellen && !a.ui.sandkastenMenueOffen && !a.ui.pauseOffen;
    anzeigeZusatz.wellenPausiert = a.istSpiel && a.welt->spiel() && a.welt->spiel()->wellenPausiert();
    anzeigeZusatz.unverwundbar = a.istSpiel && a.welt->spiel() && a.welt->spiel()->istUnverwundbar();
    anzeigeZusatz.schiessstandZurueck =
        (*a.szene == Szene::Schiessstand) && (a.wb.schiessstandTest.herkunft != SchiessstandHerkunft::Keine);
    if (a.welt->spiel()) {
        anzeigeZusatz.perks = a.welt->spiel()->loadout().perks;
        anzeigeZusatz.killstreaks = a.welt->spiel()->loadout().killstreaks;
    }
    if (f.koopImSpiel && anzeigeZusatz.scoreboardOffen) {
        for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
            const LobbySpielerInfo& info = a.koop->lobby().spieler[static_cast<std::size_t>(p)];
            if (!info.belegt) continue;
            Loadout mitLoadout = loadoutAusText(info.loadoutText);
            bereinige(mitLoadout, *a.werte);
            anzeigeZusatz.mitspielerPerks[static_cast<std::size_t>(p)] = mitLoadout.perks;
        }
    }
    anzeigeZusatz.profilWerte = a.werte.get();
    anzeigeZusatz.profilTexturen = &a.zeichner->skinVorschauTexturen();
    anzeigeZusatz.eigenesProfil = a.bauSpeicher.aussehen;
    if (f.koopImSpiel) {
        for (int p = 0; p < MAX_KOOP_SPIELER; ++p) {
            const LobbySpielerInfo& info = a.koop->lobby().spieler[static_cast<std::size_t>(p)];
            anzeigeZusatz.mitspielerProfil[static_cast<std::size_t>(p)] =
                info.belegt ? aussehenAusNetz(*a.werte, info.aussehen) : Aussehen{};
            if (info.belegt && p == a.koop->eigenerPlatz()) {
                anzeigeZusatz.eigenesProfil = anzeigeZusatz.mitspielerProfil[static_cast<std::size_t>(p)];
            }
        }
    }
}

void aktualisiereStimmungUndSkinEffekte(AppZustand& a, const FrameKontext& f, Stimmung& aktiveStimmung) {
    const WeltZustand& zustand = a.bildZustand;
    aktiveStimmung = (*a.szene == Szene::Wellen && !a.wb.offen) ? stimmungNachmittag() : stimmungStandard();
    if (a.o.stimmung == "standard") aktiveStimmung = stimmungStandard();
    else if (a.o.stimmung == "nachmittag") aktiveStimmung = stimmungNachmittag();
    else if (a.o.stimmung == "bedeckt") aktiveStimmung = stimmungBedeckt();
    else if (a.o.stimmung == "daemmerung") aktiveStimmung = stimmungDaemmerung();
    if (a.o.stimmung == "daemmerung" && *a.szene == Szene::Wellen && !a.wb.offen) {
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
            a.bild.welt.size() - static_cast<std::size_t>(std::clamp(a.bild.effekte.ohneSchatten, 0, static_cast<int>(a.bild.welt.size())));
        std::vector<Instanz> lampenKoerper;
        for (const Vec3& p : lampenOrte) {
            lampenKoerper.push_back(macheInstanz(verschiebung(p) * skalierung({0.55f, 0.22f, 0.35f}), 0xFFDF9E,
                                                 InstanzArt::Leuchtend, Form::Quader));
        }
        a.bild.welt.insert(a.bild.welt.begin() + static_cast<std::ptrdiff_t>(einfuegeOrt), lampenKoerper.begin(), lampenKoerper.end());
        struct LampenDist {
            float d2;
            Vec3 ort;
        };
        std::vector<LampenDist> sortiert;
        for (const Vec3& p : lampenOrte) sortiert.push_back({skalar(p - a.bild.kamera.auge, p - a.bild.kamera.auge), p});
        std::sort(sortiert.begin(), sortiert.end(), [](const LampenDist& x, const LampenDist& y) { return x.d2 < y.d2; });
        for (const LampenDist& ld : sortiert) {
            if (a.bild.effekte.lichterAnzahl >= MAX_LICHTER) break;
            PunktLicht l;
            l.ort = ld.ort + Vec3{0.0f, -0.35f, 0.0f};
            l.farbe[0] = 4.2f;
            l.farbe[1] = 2.4f;
            l.farbe[2] = 0.85f;
            l.radius = 19.0f;
            a.bild.effekte.lichter[a.bild.effekte.lichterAnzahl++] = l;
        }
    }
    if (a.istSpiel && !a.wb.offen && !f.menueSzene) {
        if (!zustand.spiel.feuerfelder.empty()) a.bild.effekte.erzwingeLichter = true;
        if (*a.szene == Szene::Wellen && istStromausfallAktiv(zustand.spiel)) {
            const bool bossHack = zustand.spiel.wellen.bossStromausfallRest > 0.0f;
            const float u = bossHack ? 1.0f : std::clamp(zustand.spiel.wellen.seitWellenStart / 1.2f, 0.0f, 1.0f);
            const float stromT = u * u * (3.0f - 2.0f * u);
            aktiveStimmung = mischeStimmung(aktiveStimmung, stimmungStromausfall(), stromT);
            a.bild.effekte.erzwingeLichter = true;
            if (!zustand.spiel.spieler.tot && !zustand.spiel.spieler.ausgeblutet &&
                zustand.spiel.spieler.empRest <= 0.01f) {
                if (a.bild.effekte.lampe) {
                    a.bild.effekte.lampeStaerke = 4.2f;
                } else {
                    a.bild.effekte.lampe = true;
                    a.bild.effekte.lampeOrt = a.bild.kamera.auge;
                    a.bild.effekte.lampeRichtung = blickrichtung(a.bild.kamera.gier, a.bild.kamera.neigung);
                    a.bild.effekte.lampeStaerke = 1.55f;
                }
            }
        }
        ergaenzeAusruestungLichter(zustand.spiel, a.bild, f.zeitBild);
        ergaenzeEventLichter(zustand.spiel, a.bild, f.zeitBild);
        ergaenzeFeldKsLichter(zustand.spiel, a.bild, f.zeitBild);
    }

    // Animierte & reaktive Waffen-Skins: Zeit, Hitze, Kill-Stufe und Zielanteil setzen
    if (a.wb.offen || f.menueSzene) {
        const bool festesSkinBild = !a.o.testBild.empty() || a.o.testWerkbank || a.o.testWaffePruefbank || a.o.testMenue ||
                                    a.o.testAuswertung || !a.o.testAblauf.empty() || f.screenshotJetzt;
        if (festesSkinBild) {
            a.bild.effekte.skinZeit = 4.2f;
            a.bild.effekte.skinHitze = 0.72f;
            a.bild.effekte.skinStufe = 0.78f;
            a.bild.effekte.skinZielen = 0.0f;
        } else {
            const float t = static_cast<float>(GetTime());
            a.bild.effekte.skinZeit = t;
            a.bild.effekte.skinHitze = 0.15f + 0.85f * (0.5f - 0.5f * std::cos(t * 0.85f));
            a.bild.effekte.skinStufe = 0.5f - 0.5f * std::cos(t * 0.55f);
            a.bild.effekte.skinZielen = 0.0f;
        }
    } else if (a.istSpiel) {
        const bool zuschauerSkin =
            zustand.spiel.spieler.ausgeblutet && zustand.spiel.zuschauer.aktiv && a.online.zuschauerFirstPerson;
        a.bild.effekte.skinZeit = static_cast<float>(f.zeitBild);
        a.bild.effekte.skinZielen =
            std::clamp(zuschauerSkin ? zustand.spiel.zuschauer.spieler.zielAnteil : zustand.spiel.spieler.zielAnteil,
                       0.0f, 1.0f);
        const int schussNr = zuschauerSkin ? zustand.spiel.zuschauer.waffe.schussNummer : zustand.spiel.waffe.schussNummer;
        const int aktiveWaffe = zuschauerSkin ? zustand.spiel.zuschauer.aktiveWaffe : zustand.spiel.aktiveWaffe;
        if (a.banner.skinLetzteHitzeZeit < 0.0 || f.zeitBild < a.banner.skinLetzteHitzeZeit) {
            a.banner.skinAktuelleHitze = 0.0f;
            a.banner.skinLetzteSchussNr = schussNr;
            a.banner.skinLetzteWaffe = aktiveWaffe;
            a.banner.skinLetzteHitzeZeit = f.zeitBild;
        } else {
            const double dt = std::max(0.0, f.zeitBild - a.banner.skinLetzteHitzeZeit);
            if (dt > 0.0) a.banner.skinAktuelleHitze *= std::exp(static_cast<float>(-dt * 0.30));
            if (aktiveWaffe != a.banner.skinLetzteWaffe) {
                a.banner.skinLetzteWaffe = aktiveWaffe;
                a.banner.skinLetzteSchussNr = schussNr;
            } else if (schussNr < a.banner.skinLetzteSchussNr) {
                a.banner.skinAktuelleHitze = 0.0f;
                a.banner.skinLetzteSchussNr = schussNr;
            } else if (schussNr > a.banner.skinLetzteSchussNr) {
                a.banner.skinAktuelleHitze =
                    std::min(1.0f, a.banner.skinAktuelleHitze + 0.13f * static_cast<float>(schussNr - a.banner.skinLetzteSchussNr));
                a.banner.skinLetzteSchussNr = schussNr;
            }
            a.banner.skinLetzteHitzeZeit = f.zeitBild;
        }
        a.bild.effekte.skinHitze = std::clamp(a.banner.skinAktuelleHitze, 0.0f, 1.0f);
        const int skinKills = (zuschauerSkin && f.zuschauerZielPtr) ? f.zuschauerZielPtr->kills : zustand.spiel.anzeige.kills;
        a.bild.effekte.skinStufe = std::clamp(static_cast<float>(skinKills) / 35.0f, 0.0f, 1.0f);
    }
}

void zeichneBildUndMenues(AppZustand& a, FrameKontext& f, const AnzeigeZusatz& anzeigeZusatz, Stimmung aktiveStimmung,
                          GpuRahmenBremse& gpuBremse) {
    f.nurFestes = (f.screenshotJetzt && (a.abspiel || a.o.schnell)) || a.o.testWaffePruefbank;
    if (f.menueSzene) aktiveStimmung = a.ui.menueLicht;
    else if (f.hatWerkbankLicht) aktiveStimmung = f.werkbankLicht;

    waechterPhase("frame_zeichnen_3d");
    BeginDrawing();
    if (a.werte && a.menueAn && (a.ui.imHauptmenue || a.ui.profilOffen || a.koop->aktiv())) {
        std::vector<SkinVorschauWunsch> bannerWuensche;
        sammleBannerWunsch(*a.werte, a.bauSpeicher.aussehen.banner, bannerWuensche);
        if (a.ui.profilOffen) {
            for (const ProfilTeilWerte& p : a.werte->fortschritt.profilTeile) {
                if (p.art == ProfilArt::Banner) sammleBannerWunsch(*a.werte, p.id, bannerWuensche);
            }
        }
        if (a.koop->aktiv()) {
            for (const LobbySpielerInfo& info : a.koop->lobby().spieler) {
                if (info.belegt) sammleBannerWunsch(*a.werte, aussehenAusNetz(*a.werte, info.aussehen).banner, bannerWuensche);
            }
        }
        if (!bannerWuensche.empty()) {
            a.zeichner->aktualisiereSkinVorschauen(bannerWuensche, a.bild.effekte.skinZeit, 0.0f, 0.0f);
        }
    }
    if (a.wb.offen && a.werte) {
        const bool skinsAktiv = a.menue->werkbankSeite() == WerkbankSeite::Skins;
        std::vector<SkinVorschauWunsch> skinWuensche;
        skinWuensche.reserve(48);
        skinWuensche.push_back(SkinVorschauWunsch{"", 0x2B2F36u, InstanzArt::WaffenStahl, false});
        for (const AttachmentWerte* att : teileFuer(*a.werte, a.wb.waffe)) {
            if (!att || att->slot != Slot::Kosmetik) continue;
            const InstanzArt art = att->muster == TarnMuster::Keins ? InstanzArt::WaffenStahl
                                                                    : tarnMusterZuInstanzArt(att->muster);
            const unsigned int farbe = att->hatFarbe ? att->farbe : 0x5E6670u;
            const bool anim = skinsAktiv && (att->skinKategorie == SkinKategorie::Animiert ||
                                             att->skinKategorie == SkinKategorie::Reaktiv);
            skinWuensche.push_back(SkinVorschauWunsch{att->id, farbe, art, anim});
        }
        a.zeichner->aktualisiereSkinVorschauen(skinWuensche, a.bild.effekte.skinZeit, a.bild.effekte.skinHitze,
                                               a.bild.effekte.skinStufe);
    }
    a.zeichner->beginneBild(a.bild.kamera, a.bild.welt, a.bild.schattenMitte, a.bild.schattenRadius, &a.bild.nah,
                            WAFFEN_SICHTFELD, &a.bild.effekte, &a.bild.weich, &aktiveStimmung);
    waechterPhase("frame_zeichnen_ui");
    zeichneSchriftAnzeige(a, f, anzeigeZusatz);
    a.zeichner->beendeBild();
    a.zeichner->zeigeImFenster();

    // Menü und Debug-Anzeige liegen über dem fertigen Bild (nicht auf Screenshots).
    const bool menueGezeichnet = a.menueAn && (a.ui.debugAn || a.overlayOffen());
    if (menueGezeichnet) zeichneMenueSchicht(a, f);

    if (!f.nurFestes && !a.ui.debugAn && a.einstellungen.leistungsAnzeige > LEISTUNG_AUS &&
        (!a.test.menueTest || a.o.einstellungenGesetzt) &&
        !(a.wb.offen && !a.ui.menueOffen && !a.ui.fortschrittOffen && !a.ui.klangprobeOffen && a.menue->werkbankUiAusgeblendet())) {
        a.anzeige->zeichneLeistung(a.einstellungen.leistungsAnzeige, a.stats.fpsAnzeige, a.stats.bildMs, f.koopImSpiel,
                                   a.koop->pingMs(), akzentRgb(a.einstellungen.akzent), GetScreenHeight(), 0.0f);
    }
    if (menueGezeichnet) sichereMenueTestBilder(a, f);

    // Testbild „koop_runde“
    const double koopWartezeit = std::max(2.5, a.o.testBildNach);
    if (a.test.testKoopRunde && !a.test.testBildGespeichert &&
        ((a.test.testKoopImSpielSeit >= 0.0 && f.laufzeit > a.test.testKoopImSpielSeit + koopWartezeit) ||
         f.laufzeit > a.o.testBildNach + 25.0)) {
        a.test.testBildGespeichert = true;
        rlDrawRenderBatchActive();
        if (unsigned char* pixel = leseFenster(a.fensterBreite, a.fensterHoehe)) {
            Image fenster{pixel, a.fensterBreite, a.fensterHoehe, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
            const std::string datei = a.ausgabe + "/koop_runde.png";
            a.protokoll.zeile("Bild aus der Koop-Runde: %s%s", datei.c_str(), ExportImage(fenster, datei.c_str()) ? "" : "  (FEHLER)");
            std::free(pixel);
        }
        a.protokoll.zeile("Koop-Runde: %s, %d Mitspieler im Bild-Zustand", a.koop->imSpiel() ? "läuft" : "NICHT gestartet",
                          static_cast<int>(a.bildZustand.spiel.mitspieler.size()));
        for (const MitspielerZustand& m : a.bildZustand.spiel.mitspieler) {
            const LobbySpielerInfo* info = (m.platz >= 0 && m.platz < MAX_KOOP_SPIELER)
                                               ? &a.koop->lobby().spieler[static_cast<std::size_t>(m.platz)]
                                               : nullptr;
            a.protokoll.zeile("Koop-Mitspieler Platz %d (%s): Waffe in der Hand %s, Laser %s, Abstand %.1f m, Loadout aus der "
                              "Lobby: %s",
                              m.platz + 1, m.name.c_str(),
                              waffenKennung(static_cast<WaffenKlasse>(std::clamp(m.aktiveWaffeKlasse, 0, WAFFEN_ANZAHL - 1))),
                              m.laserAn ? "an" : "aus", laenge(m.ort - a.bildZustand.spiel.spieler.ort),
                              info && info->belegt ? info->loadoutText.c_str() : "(unbekannt)");
        }
        a.ende = true;
    }
    if (!a.test.ablaufBild.empty()) {
        rlDrawRenderBatchActive();
        if (unsigned char* pixel = leseFenster(a.fensterBreite, a.fensterHoehe)) {
            Image fenster{pixel, a.fensterBreite, a.fensterHoehe, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
            const std::string datei = a.ausgabe + "/" + a.test.ablaufBild + ".png";
            a.protokoll.zeile("Bild im Ablauf: %s%s", datei.c_str(), ExportImage(fenster, datei.c_str()) ? "" : "  (FEHLER)");
            std::free(pixel);
        }
        a.test.ablaufBild.clear();
    }
    rlDrawRenderBatchActive();
    waechterPhase("frame_gpu_sync");
    gpuRahmenMarkierenUndBegrenzen(gpuBremse);
    waechterPhase("frame_swap_ende");
    EndDrawing();
    ++a.stats.bilder;
}

void schliesseOverlaysUndWechsleSzene(AppZustand& a, const FrameKontext& f) {
    if (a.ui.menueOffen && (f.menueSchliessen || f.beendenGewuenscht || a.ende)) {
        a.ui.menueOffen = false;
        a.menue->loescheEinstellungenZustand();
        a.sichereEinstellungen();
        a.protokoll.zeile("Einstellungsmenü geschlossen, Einstellungen gespeichert: %s", a.o.einstellungsDatei.c_str());
        a.taktGeber.zuruecksetzen();
        a.tastenGemerkt = 0;
        a.clickWinkelGemerkt = false;
    }
    if (a.ui.fortschrittOffen && (f.fortschrittSchliessen || a.szenenWechsel != 0 || f.beendenGewuenscht || a.ende)) {
        a.ui.fortschrittOffen = false;
    }
    if (a.ui.profilOffen && (f.profilSchliessen || a.szenenWechsel != 0 || f.beendenGewuenscht || a.ende)) {
        a.ui.profilOffen = false;
        if (a.wb.neuGeaendert) {
            a.wb.neuGeaendert = false;
            if (a.online.aktiv) {
                a.kontoClient->markiereNeuGesehenAsync(a.online.gesehenNeuListe);
                a.online.gesehenNeuListe.clear();
            } else {
                a.speichereSpielstand("Profil: Neues angesehen");
            }
        }
    }
    if (a.wb.offen && (f.werkbankSchliessen || a.szenenWechsel != 0 || f.beendenGewuenscht || a.ende)) {
        schliesseWerkbank(a, f);
    }
    if (a.szenenWechsel != 0) wechsleSzene(a, f.laufzeit);
    if (f.beendenGewuenscht) a.ende = true;

    // Mauszeiger: frei, solange ein Menü offen oder das Fenster im Hintergrund ist.
    if (a.live) {
        const bool fokusOk = a.o.testFokusWeg >= 0.0 || IsWindowFocused();
        const bool frei = a.overlayOffen() || !fokusOk;
        if (frei != a.zeigerFrei || a.stats.bilder == 0) {
            a.zeigerFrei = frei;
            if (frei) {
                EnableCursor();
            } else {
                DisableCursor();
                a.mausSperrBilder = 3;
                a.taktGeber.zuruecksetzen();
                a.tastenGemerkt = 0;
                a.clickWinkelGemerkt = false;
            }
        }
    }
}

// --- Das Spiel ---------------------------------------------------------------
int spiele(const Optionen& o) {
    auto appPtr = std::make_unique<AppZustand>(o);
    AppZustand& a = *appPtr;
    InstanzSperreGuard instanzSperre;

    bool ohneEinstellungsDatei = false;
    bool testSchalter = false;
    if (const int rc = ladeLaufKonfiguration(a, instanzSperre, ohneEinstellungsDatei, testSchalter); rc >= 0) return rc;
    if (!oeffneSpielfenster(a)) return 2;

    int symbolAnzahl = 0;
    if (const int rc = pruefeUpdateUndLadeAssets(a, instanzSperre, symbolAnzahl); rc >= 0) return rc;
    if (!starteGrafikUndTon(a, symbolAnzahl)) return 2;

    ladeFortschrittUndLoadout(a, testSchalter);
    if (!starteSpielweltUndZustand(a, ohneEinstellungsDatei)) return 2;

    WerteWaechter waechter(o.werteOrdner);
    const Uhr::time_point start = Uhr::now();
    Uhr::time_point letztesBild = start;

    waechterPhase("hauptschleife_start");
    if (a.echtesSpielen || o.testFreeze) starteFreezeWaechter();
    GpuRahmenBremse gpuBremse;

    while (!a.ende) {
        FrameKontext f;
        const Uhr::time_point jetzt = Uhr::now();
        f.bildzeit = std::chrono::duration<double>(jetzt - letztesBild).count();
        f.laufzeit = std::chrono::duration<double>(jetzt - start).count() - a.stats.pausenZeit;
        letztesBild = jetzt;

        {
            const char* modusName = a.koop->imSpiel() ? (a.koop->istSolo() ? "online_solo" : "koop")
                                                      : (a.sandkasten ? "sandkasten" : "offline");
            const int welleNr = (a.istSpiel && a.welt) ? a.welt->zustand().spiel.wellen.welle : 0;
            const std::uint64_t taktNr = a.welt ? a.welt->zustand().takt : 0;
            const int gegnerAnz = (a.istSpiel && a.welt && a.welt->spiel()) ? a.welt->spiel()->lebendeSoldaten() : 0;
            waechterHerzschlag("frame_beginn", a.szenenName.c_str(), modusName, welleNr, taktNr, gegnerAnz,
                               static_cast<float>(f.bildzeit * 1000.0), IsWindowFocused(), IsWindowMinimized());
        }
        if (!a.erstesBild) {
            if (o.messen) a.stats.bildzeiten.push_back(f.bildzeit);
            a.stats.fpsFensterZeit += f.bildzeit;
            ++a.stats.fpsFensterBilder;
            if (a.stats.fpsFensterZeit >= 0.5) {
                a.stats.fpsAnzeige = a.stats.fpsFensterBilder / a.stats.fpsFensterZeit;
                a.stats.bildMs = 1000.0 * a.stats.fpsFensterZeit / a.stats.fpsFensterBilder;
                a.stats.fpsFensterZeit = 0.0;
                a.stats.fpsFensterBilder = 0;
            }
        }

        // --- Online-Konto & Koop-Netzwerk ---
        waechterPhase("frame_netz");
        if (a.netzAn) holeKontoAntworten(a, f.laufzeit);
        if (a.netzAn && a.werte) {
            const int level = a.fortschrittAn ? spielerLevel(a.werte->fortschritt, a.fortschritt.spielerXp).level : 0;
            a.koop->setzeAussehen(aussehenZuNetz(*a.werte, a.bauSpeicher.aussehen, level));
        }
        if (a.netzAn && a.koop->aktiv()) aktualisiereKoopNetz(a, f.laufzeit);

        f.koopOverlay = a.ui.koopVerbindenOffen || a.koop->phase() == KoopClient::Phase::Verbinden ||
                        a.koop->phase() == KoopClient::Phase::Lobby;
        const bool lobbyJetzt = a.koop->phase() == KoopClient::Phase::Lobby && !a.koop->istSolo();
        f.koopImSpiel = a.koop->imSpiel();
        f.echtesKoopImSpiel = f.koopImSpiel && !a.koop->istSolo();
        if (a.test.testKoopRunde && f.koopImSpiel && a.test.testKoopImSpielSeit < 0.0) a.test.testKoopImSpielSeit = f.laufzeit;
        f.aktiveSperre = (a.koop->aktiv() && a.koop->allesFrei()) ? nullptr : a.sperre;

        // Nicht-blockierende Hintergrund-Update-Prüfung
        if (a.echtesSpielen && !o.keinUpdate && !a.paketVersion.empty()) {
            const bool imMenueOderNachRunde =
                a.ui.imHauptmenue || f.koopOverlay || a.ui.auswertungOffen ||
                (a.istSpiel && a.welt->zustand().spiel.wellen.phase == WellenPhase::Ende);
            static bool updateFokusVorher = true;
            const bool updateFokusJetzt = IsWindowFocused();
            if (imMenueOderNachRunde && !updateFokusVorher && updateFokusJetzt) fordereUpdatePruefungAn(false);
            updateFokusVorher = updateFokusJetzt;
            aktualisiereHintergrundUpdate(imMenueOderNachRunde);
        }
        if (nehmeUpdateNeustartWunsch()) {
            a.updateNeustartGewuenscht = true;
            a.ende = true;
        }

        // --- Fenster, Sondertasten, Umsehen, Live-Reload & Spielkern-Takte ---
        verarbeiteFensterUndSondertasten(a, f, lobbyJetzt);
        aktualisiereUmsehen(a, f.laufzeit);
        pruefeWerteLiveReload(a, f.laufzeit, waechter);

        waechterPhase("frame_kern_takt");
        const int faellig = (a.erstesBild || a.pausiert()) ? 0 : (o.schnell ? 1 : a.taktGeber.vergangen(f.bildzeit));
        if (f.koopImSpiel && faellig > 0) a.koop->aktualisiereRenderTakt(f.laufzeit);
        rechneTaktSchleife(a, f, faellig);

        const bool steuerAktiv = a.live && !a.overlayOffen();
        if (steuerAktiv && f.koopImSpiel && a.welt->zustand().spiel.spieler.ausgeblutet) {
            if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_V)) a.online.zuschauerFirstPerson = !a.online.zuschauerFirstPerson;
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) ++a.online.zuschauerIndex;
            if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) --a.online.zuschauerIndex;
        }
        if (a.istSpiel) {
            const int torJetzt = a.welt->zustand().spiel.wellen.tor;
            if (torJetzt != a.stats.torVorher && torJetzt >= 0) ++a.stats.torAnsagen;
            a.stats.torVorher = torJetzt;
        }

        // --- Bild zusammenstellen ---
        const bool exakt = o.schnell || f.screenshotJetzt;
        const float anteil = exakt ? 1.0f : static_cast<float>(a.taktGeber.anteil());
        f.zeitBild =
            (static_cast<double>(a.vorher.takt) +
             (static_cast<double>(a.welt->zustand().takt) - static_cast<double>(a.vorher.takt)) * static_cast<double>(anteil)) *
            TAKT_DAUER;
        a.bildZustand = mische(a.vorher, a.welt->zustand(), anteil);
        if (f.koopImSpiel) a.koop->interpoliereFuerBild(a.bildZustand, f.laufzeit);
        if (a.test.testKoopRunde && f.koopImSpiel && o.testBlick) {
            a.liveGier = gradZuBogen(o.testBlickGier);
            a.liveNeigung = gradZuBogen(o.testBlickNeigung);
        } else if (a.test.testKoopRunde && f.koopImSpiel) {
            for (const MitspielerZustand& m : a.bildZustand.spiel.mitspieler) {
                if (!m.aktiv) continue;
                const SpielerZustand& ich = a.bildZustand.spiel.spieler;
                const Vec3 auge = ich.ort + Vec3{0.0f, ich.augenhoehe, 0.0f};
                const Vec3 ziel = m.ort + Vec3{0.0f, 1.15f, 0.0f};
                a.liveGier = gierZu(auge, ziel);
                a.liveNeigung = std::atan2(ziel.y - auge.y, std::hypot(ziel.x - auge.x, ziel.z - auge.z));
                break;
            }
        }
        f.blick.aktiv = a.live;
        f.blick.gier = a.liveGier;
        f.blick.neigung = a.liveNeigung;
        f.blick.zuschauerFirstPerson = a.online.zuschauerFirstPerson;
        f.blick.zuschauerIndex = a.online.zuschauerIndex;
        f.blick.koopLobby = f.koopImSpiel ? &a.koop->lobby() : nullptr;
        f.blick.eigenesAussehen = &a.bauSpeicher.aussehen;
        const bool deterministischesBild =
            static_cast<bool>(a.abspiel) || o.versteckt || o.schnell || f.screenshotJetzt || a.test.menueTest || a.test.ablaufTest;
        f.blick.zeitBild = deterministischesBild ? -1.0 : f.zeitBild;
        f.lobbyPhase = a.koop->phase() == KoopClient::Phase::Lobby;
        f.menueSzene = a.menueAn && a.istSpiel && (a.ui.imHauptmenue || f.lobbyPhase) && !a.wb.offen;
        f.uiDt = a.erstesBild ? 0.0f : std::min(static_cast<float>(f.bildzeit), 0.05f);

        baueBildSzene(a, f);
        if (o.testKamera) {
            a.bild.kamera.auge = {o.testKameraOrt[0], o.testKameraOrt[1], o.testKameraOrt[2]};
            a.bild.kamera.gier = gradZuBogen(o.testKameraGier);
            a.bild.kamera.neigung = gradZuBogen(o.testKameraNeigung);
            a.bild.kamera.rolle = 0.0f;
            a.bild.kamera.sichtfeldGrad = 59.0f;
            a.bild.nah.clear();
            a.bild.effekte = BildEffekte{};
        }

        AnzeigeZusatz anzeigeZusatz;
        baueAnzeigeZusatz(a, f, steuerAktiv, anzeigeZusatz);
        fuegeBildZusaetzeEin(a, f, anzeigeZusatz);

        if (a.tonAn && !a.ui.klangprobeOffen) {
            a.ton->setzeHoerer(a.bild.kamera.auge, blickrichtung(a.bild.kamera.gier, a.bild.kamera.neigung));
        }
        waechterPhase("frame_ton");
        if (a.tonAn) aktualisiereTonBild(a, f.bildzeit);

        Stimmung aktiveStimmung = stimmungStandard();
        aktualisiereStimmungUndSkinEffekte(a, f, aktiveStimmung);

        // --- Zeichnen ---
        const bool fensterMinimiert =
            !o.versteckt && !a.test.testlauf && (IsWindowMinimized() || GetRenderWidth() <= 0 || GetRenderHeight() <= 0);
        if (fensterMinimiert) {
            waechterPhase("frame_minimiert");
            PollInputEvents();
            WaitTime(0.015);
        } else {
            zeichneBildUndMenues(a, f, anzeigeZusatz, aktiveStimmung, gpuBremse);
        }

        schliesseOverlaysUndWechsleSzene(a, f);

        const Uhr::time_point vorDemSpeichern = Uhr::now();
        if (f.screenshotJetzt) {
            const std::string datei = a.ausgabe + "/screenshot.png";
            const bool gespeichert = speichereBild(*a.zeichner, datei);
            a.protokoll.zeile("Screenshot bei Takt %lld: %s%s", o.screenshotTakt, datei.c_str(),
                              gespeichert ? "" : "  (FEHLER beim Speichern)");
            if (a.istSpiel) schreibeScreenshotBericht(a);
            if (o.endeTakt >= 0 && o.screenshotTakt >= o.endeTakt) a.ende = true;
            if (a.abspiel && o.endeTakt < 0 && a.welt->zustand().takt >= a.abspiel->takte.size()) a.ende = true;
            letztesBild = Uhr::now();
            a.stats.pausenZeit += std::chrono::duration<double>(letztesBild - vorDemSpeichern).count();
            a.erstesBild = true;
            continue;
        }
        if (!a.menue->einstellungenFangenEsc() &&
            istTasteCodeNeuGedrueckt(a.einstellungen.tasten[static_cast<std::size_t>(Aktion::Screenshot)])) {
            const std::string datei =
                a.ausgabe + "/screenshot_manuell_" + std::to_string(++a.stats.manuelleScreenshots) + ".png";
            if (speichereBild(*a.zeichner, datei)) {
                a.protokoll.zeile("Screenshot gespeichert: %s", datei.c_str());
                a.ui.notizText = Tw("Screenshot gespeichert");
                a.ui.notizStart = f.laufzeit;
            }
            letztesBild = Uhr::now();
            a.stats.pausenZeit += std::chrono::duration<double>(letztesBild - vorDemSpeichern).count();
            a.erstesBild = true;
            continue;
        }
        a.erstesBild = false;
        if (a.wb.nurBild && o.testWaffePruefbank && a.stats.bilder >= 3) {
            sichereWaffenPruefbankAnsicht(a);
        } else if (a.wb.nurBild && a.stats.bilder >= 3) {
            const std::string datei = a.ausgabe + "/werkbank_waffe.png";
            a.protokoll.zeile("Bild der Waffe in der Werkbank: %s%s", datei.c_str(),
                              speichereBild(*a.zeichner, datei) ? "" : "  (FEHLER)");
            a.ende = true;
        }
    }

    const double gesamtzeit = std::chrono::duration<double>(Uhr::now() - start).count();

    // M4b: Auch eine abgebrochene Runde zählt; beim Beenden wird gespeichert.
    a.beendeRunde("beim Beenden");
    a.setzeSandkasten(false);
    a.speichereSpielstand("beim Beenden");

    // --- Abschluss ---
    schreibeAbschlussBericht(a, gesamtzeit);
    int rueckgabe = 0;
    schreibeAbschlussAuswertung(a, rueckgabe);
    a.protokoll.speichere(a.ausgabe + "/protokoll.txt");

    waechterPhase("beenden");
    stoppeFreezeWaechter();
    beendeDiagnoseSitzungSauber();

    beendeHintergrundUpdate();
    if (a.tonAn) a.ton->beende();
    if (a.menueAn) a.menue->beende();
    a.anzeige->beende();
    beendeProfilGrafik();
    symbole().beende();
    loescheGpuRahmenBremse(gpuBremse);
    a.zeichner->beende();
    setzeMeldungsFenster(nullptr);
    CloseWindow();
    instanzSperre.gibFrei();
    if (a.updateNeustartGewuenscht) {
        if (!starteProgrammNeu("")) {
            meldeHinweisFenster(
                T("start.update_neustart_knopf", "JETZT NEU STARTEN & UPDATEN"),
                "Milly konnte sich nicht automatisch neu starten.\n\nBitte starte Milly.exe einfach erneut, um das Update zu laden.");
        }
        return 0;
    }
    return rueckgabe;
}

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
    // Absturzbericht (M5d, Schritt 17.3): landet in output\.
    richteAbsturzberichtEin("output");
    absturzKopfzeile(TextFormat("Program: %s, Network v%u", istFensterProgramm() ? "Milly.exe" : "milly.exe",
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
