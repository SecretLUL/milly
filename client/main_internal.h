// Hauptprogramm der Darstellung, interne Teile: gemeinsamer Anwendungszustand (AppZustand),
// pro-Bild-Kontext (FrameKontext) und Deklarationen der main_*.cpp-Module.
// Eigener Namensraum milly::haupt_intern, damit keine Namen mit milly kollidieren.
#pragma once

#include "client/audio.h"
#include "client/audio_extras.h"
#include "client/menu.h"
#include "client/menu_scene.h"
#include "client/profile_graphics.h"
#include "client/raw_mouse.h"
#include "client/scene_frame.h"
#include "client/settings.h"
#include "client/weapons_checker.h"
#include "core/build.h"
#include "core/game_state.h"
#include "core/input.h"
#include "core/math.h"
#include "core/progress.h"
#include "core/tick.h"
#include "core/values_types.h"
#include "core/world.h"

#include <raylib.h>

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace milly {

class Anzeige;
class Effekte;
class KontoClient;
class KoopClient;
class Zeichner;
struct AnzeigeZusatz;
struct Optionen;
struct Werte;
struct ZeichnerEinstellung;

} // namespace milly

namespace milly::haupt_intern {

// --- Startwerte ---------------------------------------------------------------
constexpr float MAUS_GRUNDWERT = 0.0009f; // Drehung in Bogenmaß pro Maus-Schritt bei Empfindlichkeit 1.0
constexpr float MAX_NEIGUNG = 1.5f;
constexpr float UI_BLEND_DAUER = 0.15f;   // Weiches UI-Ein-/Ausblenden zwischen Hauptmenü und Werkbank

// Sammelt Meldungen: zeigt sie in der Konsole und schreibt sie am Ende in eine Datei.
class Protokoll {
public:
    void zeile(const char* format, ...);
    void speichere(const std::string& datei) const;

private:
    std::string inhalt_;
};

// --- main_tools.cpp: Uhrzeit, Einblendungen, Bilder, Werkzeuge, verständliche Meldungen -------------
std::string jetztAlsText();
// Heutiges Datum (Uhr des PCs) als Tag-Nummer, für die täglichen Aufgaben (M4b).
int heuteVonUhr();

// Einblendung zum Fortschritt (Levelaufstieg, Aufgabe erledigt, Tarnmuster frei).
struct Einblendung {
    std::string text;
    Color farbe = RAYWHITE;
    double start = 0.0;
};
Color farbeFuer(FortschrittsMeldung::Art art);

// Speichert das zuletzt gezeichnete Bild als Datei.
bool speichereBild(const Zeichner& zeichner, const std::string& datei);

// Werkzeuge ohne Spiel (Startoptionen): Screenshots vergleichen, Aufnahme erzeugen, Symbolbilder schreiben,
// Waffenmodelle prüfen.
int vergleicheBildDateien(const Optionen& o);
int erzeugeAufnahmeDatei(const Optionen& o);
int schreibeSymbolBilder(const std::string& ordner);
int pruefeWaffenKommando(const Optionen& o);

// Verständliche Meldungen statt Absturz (M5d, Schritt 17.3).
std::string dateiHinweis();
std::string werteFehlerText(const std::string& ordner, const std::string& fehler);
std::string fehlendeSpieldateien();

// Fenster-Symbol (M5d, Schritt 17.4).
void setzeFensterSymbol();

// Testschalter --test-freeze: blockiert kurz (nie eingebettet, damit der Stacktrace eindeutig bleibt).
void simuliereTestFreeze();

// --- main_input.cpp: Tasten und Umschalt-Aktionen ------------------------------------------------

// Zustand für Aktionen im Modus „Umschalten“ (M5d, Schritt 15.2).
struct UmschaltZustand {
    bool zielen = false;
    bool ducken = false;
    bool sprinten = false;
    void leere() { zielen = ducken = sprinten = false; }
};

// Tasten, die gerade gehalten werden (frei belegbar laut einstellungen.tasten).
std::uint32_t gehalteneTasten(const Einstellungen& e, bool probe, const UmschaltZustand& um);
// Tasten, die seit dem letzten Bild neu gedrückt wurden; aktualisiert auch den Umschalt-Zustand.
std::uint32_t neuGedrueckteTasten(const Einstellungen& e, bool probe, UmschaltZustand& um);

// --- main_audio.cpp: Klänge der Ereignisse, Verdeckung, Raum-Hall, Umgebung, wenig Gesundheit ---------------

// Leichte, zufällige Abwechslung für Tonhöhen (muss nicht bei jedem Lauf gleich sein).
class Abwechslung {
public:
    float tonhoehe(float breite) {
        zustand_ = zustand_ * 1664525u + 1013904223u;
        const float einheit = static_cast<float>((zustand_ >> 8) & 0xFFFFu) / 65535.0f;
        return 1.0f + breite * (2.0f * einheit - 1.0f);
    }

private:
    unsigned int zustand_ = 2463534242u;
};

Klang schussKlang(std::uint8_t waffe, bool gedaempft);
bool schallVerdeckt(const std::vector<Block>& bloecke, Vec3 hoerer, Vec3 ort);
float raumHallAnteil(Szene szene, const std::vector<Block>& bloecke, Vec3 auge);
void umgebungsZonen(Szene szene, Vec3 auge, float* wind, float* industrie, float* halle);

struct BossStimmeMerker {
    GegnerTyp typ = GegnerTyp::Soldat;
    bool lebt = false;
    bool spawnGesagt = false;
    float letzterAnschlag = 0.0f;
    int letzterRufTakt = -600;
};

struct TonTaktZustand {
    int sprintSchrittZaehler = 0;
    int gegnerSchrittZaehler = 0;
    int takt = 0;
    int letzterKontaktTakt = -600;
    int letzterKampfFunkTakt = -600;
    int letzterSchmerzTakt = -600;
    int letzterCountdownSek = 0;    // zuletzt gespielte Countdown-Sekunde (5..1, 0 = keine)
    int letzterCountdownWelle = -1; // Welle, für die der Countdown läuft
    std::uint64_t letzterWeltTakt = 0;
    std::vector<BossStimmeMerker> bossMerker;
    int letzterBossRufTakt = -600;
    VexStimmeTaktSperre vexStimmeSperre;
    int vexUntertitelLinie = 0;              // 1..10 (0 = keiner aktiv)
    double vexUntertitelStart = -100.0;      // Spielzeitpunkt, ab dem die Stimme/Zeile beginnt
    float vexUntertitelDauer = 0.0f;         // Sichtbarkeitsdauer inkl. Ausblenden
    double vexUntertitelLetzterTakt = -1.0;  // erkennt Neustart/Rücksprung der Spielzeit
};

// Macht die Ereignisse eines Takts hörbar.
void spieleEreignisse(Ton& ton, const Welt& welt, Vec3 hoererOrt, Abwechslung& abwechslung, TonTaktZustand& tz,
                      int koopEigenerPlatz = -1, bool allePlattenGebrochen = false);

// --- Wenig Gesundheit (M5a, Schritt 6): Herzschlag und gedämpfter Ton -----------------
struct WenigGesundheit {
    float daempfung = 0.0f;         // 0 = klar, 1 = am dumpfsten
    float schlaegeProMinute = 0.0f; // 0 = kein Herzschlag
};
WenigGesundheit wenigGesundheit(const SpielerZustand& s);

// --- Gemeinsame Teilzustände von AppZustand -------------------------------------------------------

// Testschalter --test-vex: wo VEX und der Spieler für die Test-Bilder stehen.
struct TestVexLauf {
    bool aktiv = false;
    int vexIdx = -1;
    int phase = 1;
    Vec3 vexOrt{};
    Vec3 spielerOrt{};
    Vec3 vorn{0.0f, 0.0f, 1.0f};
    Vec3 rechts{-1.0f, 0.0f, 0.0f};
    std::string effekt;
};

// „Im Schießstand testen“ & Schießstand-ESC-Rückkehr: Merkt sich Herkunftsmenü bzw. Werkbank-Ansicht.
enum class SchiessstandHerkunft {
    Keine,
    Hauptmenue, // aus Hauptmenü (merkt sich hauptSeite: 0 = Hauptliste, 1 = Spielen)
    Werkbank,   // aus Werkbank (gleiche Waffe, gleicher Slot, gleiche Seite, gleiche Ansicht)
};

struct SchiessstandTest {
    SchiessstandHerkunft herkunft = SchiessstandHerkunft::Keine;
    bool aktiv = false;   // true bei herkunft == Werkbank
    bool beginnt = false; // zwischen dem Klick und dem Szenenwechsel
    bool zurueck = false; // Esc (oder B im Werkbank-Test) wurde gedrückt: zurück ins Herkunfts-Menü
    int hauptSeite = 0;
    WaffenKlasse waffe = WaffenKlasse::Sturmgewehr;
    int slot = 0, reiter = 0, wechslerPlatz = 0;
    bool anhaengerModus = false;
    WerkbankSeite seite = WerkbankSeite::Loadout;
    WerkbankAnsicht ansicht;
};

struct UiZustand {
    bool imHauptmenue = false;
    bool pauseOffen = false;
    bool ersterStartOffen = false;
    bool menueOffen = false;
    bool debugAn = false;
    bool klangprobeOffen = false;
    bool fortschrittOffen = false;
    bool profilOffen = false;
    float profilDrehung = 0.0f;
    bool sandkastenMenueOffen = false;
    bool auswertungOffen = false;
    bool koopVerbindenOffen = false;
    bool rundeVonHandBeendet = false;

    std::string meldung;
    double meldungBis = 0.0;
    Color meldungFarbe = RAYWHITE;
    std::string notizText;
    double notizStart = 0.0;
    std::vector<Einblendung> einblendungen;

    float klangprobeHall = -1.0f;
    int klangprobeUmgebung = 0; // 0 = Aus, 1 = Freifläche, 2 = Containerhof, 3 = Große Halle
    bool klangprobeMusik = false;

    MenueKamera menueKamera;
    Stimmung menueLicht = stimmungNachmittag();
    int werkbankNachFahrt = -1; // >= 0: Kamera fährt zur Werkbank; danach öffnet sie
    float hauptmenueUiAlpha = 1.0f;
    bool hauptmenueBlendetAus = false;
    bool hauptmenueEigeneBlende = false;
    std::array<std::string, MAX_KOOP_SPIELER> lobbyLoadoutText;
    std::array<Loadout, MAX_KOOP_SPIELER> lobbyLoadout;
};

struct WerkbankStatus {
    bool offen = false;
    bool nurBild = false;
    Loadout loadout;
    WaffenKlasse waffe = WaffenKlasse::Sturmgewehr;
    Sonderwaffe sonderwaffe = Sonderwaffe::Keine;
    WerkbankAnsicht ansicht;
    std::string orteText;
    bool vorschauAktiv = false;
    int vorschauSlot = -1;
    std::string vorschauTeil;
    bool vorschauWaffeAktiv = false;
    WaffenKlasse vorschauWaffe = WaffenKlasse::Sturmgewehr;
    bool neuGeaendert = false;
    float uiAlpha = 1.0f;
    bool blendetAus = false;
    WaffenKlasse rueckWaffe = WaffenKlasse::Sturmgewehr;
    WerkbankSeite seiteVorher = WerkbankSeite::Loadout;
    SchiessstandTest schiessstandTest;
};

struct OnlineStatus {
    bool aktiv = false; // Online-Konto aktiv (strikte Trennung vom lokalen Offline-Stand)
    bool kontoOffen = false;
    bool kontoBeimStart = false;
    bool autoLoginAktiv = false;
    bool soloStartet = false;
    bool soloPauseGesendet = false;
    bool bautenSchmutzig = false;
    double bautenSeit = 0.0;
    bool zuschauerFirstPerson = true;
    int zuschauerIndex = 0;
    Fortschritt offlineFortschritt;
    BauSpeicher offlineBauten;
    Loadout offlineLoadout;
    Fortschritt netzFortschritt;
    BauSpeicher netzBauten;
    std::vector<std::string> gesehenNeuListe;
};

struct EventBannerTimer {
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
};

struct RundenStatistik {
    long long bilder = 0;
    int manuelleScreenshots = 0;
    double pausenZeit = 0.0;
    int effektQuaderImBild = 0;
    int effektWeicheImBild = 0;
    float letztesWackeln[5] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    std::vector<double> bildzeiten;
    std::vector<std::uint64_t> killTakte;
    std::vector<std::uint64_t> explosionsTakte;
    std::vector<std::uint64_t> rauchTakte;
    std::vector<Vec3> killOrte;
    int tode = 0;
    int torAnsagen = 0;
    int torVorher = -1;
    double fpsFensterZeit = 0.0;
    int fpsFensterBilder = 0;
    double fpsAnzeige = 0.0;
    double bildMs = 0.0;
};

struct TestStatus {
    bool ablaufTest = false;
    bool testlauf = false;
    bool menueTest = false;
    bool testKoopRunde = false;
    bool testKoopGestartet = false;
    double testKoopImSpielSeit = -1.0;
    TestVexLauf vexLauf;
    int pruefbankSchritt = 0;
    WaffenPruefMeta pruefbankMetaLinks{};
    bool klangprobeBildGespeichert = false;
    bool menueBildGespeichert = false;
    bool werkbankBildGespeichert = false;
    bool auswertungBildGespeichert = false;
    bool testBildGespeichert = false;
    bool testSchiessstandKlick = false;
    std::string ablaufBild;
    int ablaufSchritt = 0;
    MenueAktion testHauptAktion = MenueAktion::Keine;
    MenueAktion testPauseAktion = MenueAktion::Keine;
    int fahrtBild = 0;
    long long fahrtOffenSeit = -1;
    int rueckkehrSchritt = 0;
    double rueckkehrStartZeit = -1.0;
    Fortschritt testAuswertungNachher;
    std::vector<std::string> testAuswertungMeldungen;
    bool testFreezeAusgefuehrt = false;
};

// Zentraler Zustand eines spiele()-Laufs (auf dem Heap gehalten). Ersetzt alle früheren Kontext-Hüllen.
struct AppZustand {
    explicit AppZustand(const Optionen& opt);
    ~AppZustand();

    const Optionen& o;
    Protokoll protokoll;
    std::optional<Aufnahme> abspiel;
    std::string szenenName;
    std::uint64_t saat = 0;
    std::optional<Szene> szene;
    bool istSpiel = false;
    bool belastung = false;
    std::string ausgabe;
    bool live = false;
    bool echtesSpielen = false;
    bool menueAn = false;
    bool netzAn = false;
    std::string paketVersion;

    // Fenster & Grafik-Info
    Einstellungen einstellungen;
    int monitorBreite = 0;
    int monitorHoehe = 0;
    int fensterBreite = 0;
    int fensterHoehe = 0;
    bool vollbildAktiv = false;
    float seitenverhaeltnis = 16.0f / 9.0f;
    std::string grafikkarte;
    std::string opengl;

    // Subsysteme (Deklarationsreihenfolge = umgekehrte Abbaureihenfolge)
    std::shared_ptr<const Werte> werte;
    std::unique_ptr<Zeichner> zeichner;
    std::unique_ptr<Anzeige> anzeige;
    std::unique_ptr<Menue> menue;
    std::unique_ptr<Ton> ton;
    std::unique_ptr<Welt> welt;
    std::unique_ptr<Effekte> effekte;
    std::unique_ptr<KontoClient> kontoClient;
    std::unique_ptr<KoopClient> koop;

    // Ton-Status
    bool tonAn = false;
    std::vector<std::string> tonGeraete;
    Abwechslung abwechslung;
    TonTaktZustand tonTakt;
    float hallJetzt = 0.05f;
    float herzRest = 0.0f;
    float empKnisternRest = 0.0f;
    int herzSchlaege = 0;
    float daempfungHoechstens = 0.0f;
    float daempfungJetzt = 0.0f;

    // Fortschritt, Sandkasten & Loadout
    bool sandkasten = false;
    bool sandkastenGemerkt = false;
    bool fortschrittGeladen = false;
    bool fortschrittAn = false;
    Fortschritt fortschritt;
    bool fortschrittKaputt = false;
    std::string fortschrittHinweis;
    std::string fortschrittGespeichert;
    const Fortschritt* sperre = nullptr;
    Fortschritt rundenStart;
    std::vector<std::string> rundenMeldungen;
    bool rundeGebucht = false;
    WellenPhase fortschrittPhase = WellenPhase::Aus;
    bool hardcoreModus = false;
    BauSpeicher bauSpeicher;
    Loadout spielerLoadout;
    BauSpeicher bauSpeicherEcht;
    Loadout loadoutEcht;

    // Welt-Schnappschüsse, Aufnahme, Takt & Eingabe
    WeltZustand vorher;
    WeltZustand bildZustand;
    Szenenbild bild;
    Aufnahme mitschnitt;
    bool werteWaehrendAufnahmeGeaendert = false;
    TaktGeber taktGeber;
    float liveGier = 0.0f;
    float liveNeigung = 0.0f;
    RohMausStatus rohMaus;
    bool rohMausGemeldet = false;
    bool rohMausWarAktiv = false;
    double naechsteRohMausAbfrage = 0.0;
    double naechsteWertePruefung = 0.5;
    int mausSperrBilder = 3;
    std::uint32_t tastenGemerkt = 0;
    bool clickWinkelGemerkt = false;
    float clickGier = 0.0f;
    float clickNeigung = 0.0f;
    UmschaltZustand umschalt;

    // Lebenszyklus & Fokus
    bool erstesBild = true;
    bool ende = false;
    bool abgebrochen = false;
    bool updateNeustartGewuenscht = false;
    int szenenWechsel = 0; // 1 = Schießstand, 2 = Testmap, 3 = Wellen, 4 = Hauptmenü
    bool altTabPause = false;
    bool hatteFokus = false;
    bool fokusVorher = true;
    bool zeigerFrei = false;

    // Geordnete Teilzustände
    UiZustand ui;
    WerkbankStatus wb;
    OnlineStatus online;
    EventBannerTimer banner;
    RundenStatistik stats;
    TestStatus test;

    // Zentrale Aktionen & Prädikate (implementiert in client/main.cpp)
    ZeichnerEinstellung baueZeichnerEinstellung(const Einstellungen& e) const;
    void sichereEinstellungen() const;
    void wendeFensterAn();
    int heute() const;
    void wechselZuOnline(Fortschritt&& onlineF, BauSpeicher&& onlineB, const std::string& kontoName);
    void wechselZuOffline();
    void speichereSpielstand(const char* anlass);
    void beendeRunde(const char* anlass);
    void setzeSandkasten(bool an);
    bool overlayOffen() const;
    bool pausiert() const;
};

// Kurzlebiger Zustand eines einzelnen Bilddurchlaufs in spiele().
struct FrameKontext {
    double bildzeit = 0.0;
    double laufzeit = 0.0;
    double zeitBild = 0.0;
    float uiDt = 0.0f;
    bool koopOverlay = false;
    bool lobbyPhase = false;
    bool koopImSpiel = false;
    bool echtesKoopImSpiel = false;
    bool menueSzene = false;
    bool nurFestes = false;
    const Fortschritt* aktiveSperre = nullptr;
    BlickLive blick;
    Stimmung werkbankLicht = stimmungStandard();
    bool hatWerkbankLicht = false;
    const MitspielerZustand* zuschauerZielPtr = nullptr;
    bool menueSchliessen = false;
    bool werkbankSchliessen = false;
    bool fortschrittSchliessen = false;
    bool profilSchliessen = false;
    bool beendenGewuenscht = false;
    bool screenshotJetzt = false;
};

// --- Modul-Funktionen der client/main_*.cpp ------------------------------------------------------

// main_test_images.cpp
void richteTestGegnerEin(AppZustand& a);
void richteMenueTestEin(AppZustand& a);
void fuehreTestAblaufSchrittAus(AppZustand& a, FrameKontext& f);
void sichereMenueTestBilder(AppZustand& a, const FrameKontext& f);
void schreibeScreenshotBericht(AppZustand& a);
void sichereWaffenPruefbankAnsicht(AppZustand& a);

// main_coop.cpp
void holeKontoAntworten(AppZustand& a, double laufzeit);
void aktualisiereKoopNetz(AppZustand& a, double laufzeit);

// main_input.cpp
void aktualisiereUmsehen(AppZustand& a, double laufzeit);

// main_tick.cpp
void rechneTaktSchleife(AppZustand& a, FrameKontext& f, int faellig);

// main_frame.cpp
void baueBildSzene(AppZustand& a, FrameKontext& f);
void fuegeBildZusaetzeEin(AppZustand& a, const FrameKontext& f, const AnzeigeZusatz& anzeigeZusatz);
void zeichneSchriftAnzeige(AppZustand& a, const FrameKontext& f, const AnzeigeZusatz& anzeigeZusatz);

// main_audio.cpp
void aktualisiereTonBild(AppZustand& a, double bildzeit);

// main_menus.cpp
void zeichneMenueSchicht(AppZustand& a, FrameKontext& f);

// main_switch.cpp
void schliesseWerkbank(AppZustand& a, const FrameKontext& f);
void wechsleSzene(AppZustand& a, double laufzeit);

// main_shutdown.cpp
void schreibeAbschlussBericht(AppZustand& a, double gesamtzeit);
void schreibeAbschlussAuswertung(AppZustand& a, int& rueckgabe);

} // namespace milly::haupt_intern
