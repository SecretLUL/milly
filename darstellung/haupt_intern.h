// Hauptprogramm der Darstellung, interne Teile (Refactoring Phase 6d): Typen und Helfer, die sich
// darstellung/haupt.cpp und die haupt_*.cpp teilen. Eigener Namensraum milly::haupt_intern, damit keiner
// dieser Namen still mit einem gleichnamigen in milly zusammenstößt. Nur in den haupt*.cpp einbinden.
//
// Die Includes sind die des alten haupt.cpp: So sieht jede haupt_*.cpp dieselben Deklarationen wie vorher.
// Dazu kommt nur <functional> für die Kontext-Strukturen (std::function, std::ref).
#pragma once

#include "darstellung/menue.h"
#include "darstellung/profil_grafik.h"
#include "darstellung/menue_szene.h"
#include "darstellung/szenenbild.h"
#include "darstellung/ton.h"
#include "darstellung/ton_extras.h"
#include "darstellung/waffen_pruefer.h"
#include "kern/eingabe.h"
#include "kern/fortschritt.h"
#include "kern/mathe.h"
#include "kern/spielzustand.h"
#include "kern/welt.h"
#include "kern/werte_typen.h"

#include <raylib.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace milly {

class Anzeige;
class Effekte;
class KontoClient;
class KoopClient;
class TaktGeber;
class Zeichner;
struct AnzeigeZusatz;
struct BauSpeicher;
struct Einstellungen;
struct Loadout;
struct Optionen;
struct RohMausStatus;
struct Werte;
struct ZeichnerEinstellung;

} // namespace milly

namespace milly::haupt_intern {

// --- Startwerte ---------------------------------------------------------------
constexpr float MAUS_GRUNDWERT = 0.0009f; // Drehung in Bogenmaß pro Maus-Schritt bei Empfindlichkeit 1.0
constexpr float MAX_NEIGUNG = 1.5f;

// Sammelt Meldungen: zeigt sie in der Konsole und schreibt sie am Ende in eine Datei.
class Protokoll {
public:
    void zeile(const char* format, ...);
    void speichere(const std::string& datei) const;

private:
    std::string inhalt_;
};

// --- haupt_werkzeuge.cpp: Uhrzeit, Einblendungen, Bilder, Werkzeuge, verständliche Meldungen -------------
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

// --- haupt_eingabe.cpp: Tasten und Umschalt-Aktionen ------------------------------------------------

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

// --- haupt_ton.cpp: Klänge der Ereignisse, Verdeckung, Raum-Hall, Umgebung, wenig Gesundheit ---------------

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
// Wird pro Takt aus dem Zustand entschieden (und im Protokoll festgehalten); der Ton führt es nur aus.
struct WenigGesundheit {
    float daempfung = 0.0f;         // 0 = klar, 1 = am dumpfsten
    float schlaegeProMinute = 0.0f; // 0 = kein Herzschlag
};
WenigGesundheit wenigGesundheit(const SpielerZustand& s);

// --- Lokale Typen aus spiele(), die die Kontext-Strukturen brauchen ------------------------------------

// Testschalter --test-vex: wo VEX und der Spieler für die Test-Bilder stehen (aus spiele()).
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

// „Im Schießstand testen“ & Schießstand-ESC-Rückkehr: Merkt sich, aus welchem Menü man in den Schießstand
// gekommen ist (Hauptmenü-Seite oder exakte Stelle der Werkbank), damit Esc direkt dorthin zurückbringt.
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

// --- Kontext-Strukturen der ausgelagerten Abschnitte von spiele() ------------------------------------
// Jede Struktur hält nur Verweise auf lokale Variablen von spiele(); sie wird direkt vor dem Aufruf
// gebaut. Der Abschnitt selbst steht unverändert in der genannten haupt_*.cpp.

// Testschalter im Wellen-Modus (--test-gegner, --test-bosse, --test-vex, Rauch …): Gegner, Bosse und VEX
// fest hinstellen, bevor die erste Bildschleife läuft.
struct TestGegnerVorbereitung {
    const Optionen& o;
    Protokoll& protokoll;
    std::optional<Szene>& szene;
    std::unique_ptr<Welt>& welt;
    TestVexLauf& testVexLauf;
    void richteEin();
};

// Testbilder der übrigen Menüs (M5d): das Menü öffnen, das fotografiert werden soll (nur mit --test-bild).
struct MenueTestVorbereitung {
    const Optionen& o;
    std::shared_ptr<const Werte>& werte;
    Menue& menue;
    std::vector<std::string>& tonGeraete;
    const Fortschritt*& sperre;
    std::unique_ptr<Welt>& welt;
    WeltZustand& vorher;
    bool& menueOffen;
    bool& fortschrittOffen;
    bool& profilOffen;
    bool& sandkastenMenueOffen;
    bool& werkbankOffen;
    Loadout& werkbankLoadout;
    WaffenKlasse& werkbankWaffe;
    bool& koopVerbindenOffen;
    void richteEin();
};

// Online-Konto-Antworten aus dem Hintergrund-Thread abholen (M6): Anmeldung, Bauten, Name, Sitzung, Ticket.
struct KontoAntworten {
    Einstellungen& einstellungen;
    std::shared_ptr<const Werte>& werte;
    std::function<void()> sichereEinstellungen;
    Menue& menue;
    const Fortschritt*& sperre;
    BauSpeicher& bauSpeicher;
    Loadout& spielerLoadout;
    bool& werkbankOffen;
    std::string& meldung;
    double& meldungBis;
    Color& meldungFarbe;
    KontoClient& kontoClient;
    bool& onlineModus;
    bool& kontoOffen;
    bool& kontoBeimStart;
    bool& autoLoginAktiv;
    bool& onlineSoloStartet;
    bool& onlineBautenSchmutzig;
    double& onlineBautenSeit;
    std::function<void(Fortschritt&&, BauSpeicher&&, const std::string&)> wechselZuOnline;
    std::function<void()> wechselZuOffline;
    KoopClient& koop;
    std::unique_ptr<Fortschritt>& netzFortschrittPtr;
    std::unique_ptr<BauSpeicher>& netzBautenPtr;
    const double& laufzeit;
    void hole();
};

// Koop-Netzwerk eines Bildes (M6-Einschub): Fortschritt vom Server, Rundenstart, Mitspieler, Lobby, Trennung.
struct KoopNetzBild {
    const Optionen& o;
    Protokoll& protokoll;
    std::string& szenenName;
    std::optional<Szene>& szene;
    Einstellungen& einstellungen;
    std::shared_ptr<const Werte>& werte;
    Ton& ton;
    bool& tonAn;
    bool& fortschrittAn;
    Fortschritt& fortschritt;
    std::function<int()> heute;
    const Fortschritt*& sperre;
    Fortschritt& rundenStart;
    std::vector<std::string>& rundenMeldungen;
    bool& rundeGebucht;
    Loadout& spielerLoadout;
    std::unique_ptr<Welt>& welt;
    WeltZustand& vorher;
    Effekte& effekte;
    float& liveGier;
    float& liveNeigung;
    TaktGeber& taktGeber;
    bool& menueOffen;
    bool& klangprobeOffen;
    bool& fortschrittOffen;
    bool& sandkastenMenueOffen;
    TonTaktZustand& tonTakt;
    bool& werkbankOffen;
    Loadout& werkbankLoadout;
    int& szenenWechsel;
    bool& auswertungOffen;
    int& mausSperrBilder;
    std::uint32_t& tastenGemerkt;
    bool& clickWinkelGemerkt;
    UmschaltZustand& umschalt;
    std::string& meldung;
    double& meldungBis;
    Color& meldungFarbe;
    std::vector<Einblendung>& einblendungen;
    KontoClient& kontoClient;
    bool& onlineModus;
    bool& kontoOffen;
    bool& onlineSoloStartet;
    bool& soloPauseGesendet;
    std::function<void(const char*)> beendeRunde;
    WellenPhase& fortschrittPhase;
    bool& imHauptmenue;
    bool& pauseOffen;
    KoopClient& koop;
    std::unique_ptr<Fortschritt>& netzFortschrittPtr;
    bool& koopVerbindenOffen;
    const double& laufzeit;
    void aktualisiere();
};

// --test-ablauf: fester Ablauf durch die Menüs ohne Eingaben (werkbank_test mit Bildern; sandkasten,
// schiessstand, sandkasten_beenden über Hauptmenü, Werkbank und Pause).
struct TestAblauf {
    const Optionen& o;
    Protokoll& protokoll;
    std::string& szenenName;
    std::optional<Szene>& szene;
    const bool& ablaufTest;
    std::shared_ptr<const Werte>& werte;
    Menue& menue;
    const Fortschritt*& sperre;
    Loadout& spielerLoadout;
    bool& ende;
    bool& werkbankOffen;
    Loadout& werkbankLoadout;
    WaffenKlasse& werkbankWaffe;
    WerkbankAnsicht& werkbankAnsicht;
    int& szenenWechsel;
    SchiessstandTest& schiessstandTest;
    bool& testSchiessstandKlick;
    std::string& ablaufBild;
    bool& imHauptmenue;
    bool& pauseOffen;
    int& ablaufSchritt;
    MenueAktion& testHauptAktion;
    MenueAktion& testPauseAktion;
    MenueKamera& menueKamera;
    const double& laufzeit;
    bool& werkbankSchliessen;
    void schritt();
};

// Umsehen: Die Maus wirkt sofort in jedem Bild, nicht erst im nächsten Takt; neu gedrückte Tasten merken.
struct Umsehen {
    Protokoll& protokoll;
    std::optional<Szene>& szene;
    const bool& istSpiel;
    const bool& live;
    Einstellungen& einstellungen;
    float& seitenverhaeltnis;
    std::unique_ptr<Welt>& welt;
    float& liveGier;
    float& liveNeigung;
    RohMausStatus& rohMaus;
    bool& rohMausGemeldet;
    bool& rohMausWarAktiv;
    double& naechsteRohMausAbfrage;
    int& mausSperrBilder;
    std::uint32_t& tastenGemerkt;
    bool& clickWinkelGemerkt;
    float& clickGier;
    float& clickNeigung;
    UmschaltZustand& umschalt;
    const double& laufzeit;
    std::function<bool()> overlayOffen;
    void aktualisiere();
};

// Spielkern: die fälligen Takte dieses Bildes rechnen (bricht nach dem Screenshot-Takt ab).
struct TaktSchleife {
    const Optionen& o;
    Protokoll& protokoll;
    std::optional<Aufnahme>& abspiel;
    std::optional<Szene>& szene;
    const bool& istSpiel;
    const bool& live;
    Einstellungen& einstellungen;
    std::shared_ptr<const Werte>& werte;
    float& seitenverhaeltnis;
    const bool& testKoopRunde;
    Ton& ton;
    bool& tonAn;
    bool& fortschrittAn;
    Fortschritt& fortschritt;
    std::vector<std::string>& rundenMeldungen;
    std::unique_ptr<Welt>& welt;
    TestVexLauf& testVexLauf;
    WeltZustand& vorher;
    Effekte& effekte;
    float& liveGier;
    float& liveNeigung;
    Aufnahme& mitschnitt;
    Abwechslung& abwechslung;
    bool& ende;
    TonTaktZustand& tonTakt;
    bool& werkbankOffen;
    float& herzRest;
    float& empKnisternRest;
    int& herzSchlaege;
    std::uint32_t& tastenGemerkt;
    bool& clickWinkelGemerkt;
    float& clickGier;
    float& clickNeigung;
    UmschaltZustand& umschalt;
    std::vector<std::uint64_t>& killTakte;
    std::vector<std::uint64_t>& explosionsTakte;
    std::vector<std::uint64_t>& rauchTakte;
    std::vector<Vec3>& killOrte;
    int& tode;
    std::vector<Einblendung>& einblendungen;
    std::function<void(const char*)> speichereSpielstand;
    std::function<void(const char*)> beendeRunde;
    WellenPhase& fortschrittPhase;
    double& testKoopImSpielSeit;
    KoopClient& koop;
    bool& zuschauerFirstPerson;
    int& zuschauerIndex;
    double& letzteTankExplosionZeit;
    double& letzteDrohneExplosionZeit;
    bool& letzteDrohneSelbst;
    double& letzteVexAnkuendigungZeit;
    double& letzteVexPhaseWechselZeit;
    int& letzteVexPhaseWechselNr;
    double& letzteVexSchildBruchZeit;
    double& letzteVexModulZerstoertZeit;
    int& letzteVexModulZerstoertTeil;
    double& letzteVexLeibwaechterZeit;
    int& letzteVexLeibwaechterTyp;
    double& letzteVexBesiegtZeit;
    int& letzteVexBesiegtBuff;
    double& letzteTeamStreakZeit;
    int& letzteTeamStreakArt;
    std::string& letzteTeamStreakName;
    double& letzteFfZeit;
    bool& letzteFfOpfer;
    bool& letzteFfBoden;
    std::string& letzteFfName;
    const double& laufzeit;
    const bool& koopImSpiel;
    std::function<bool()> overlayOffen;
    const int& faellig;
    bool& screenshotJetzt;
    void rechne();
};

// Szenenbild dieses Durchlaufs bauen: Waffen-Prüfbank, Waffenform, Werkbank, Menü-Szene oder das Spiel.
struct BildSzene {
    const Optionen& o;
    Protokoll& protokoll;
    const bool& ablaufTest;
    Einstellungen& einstellungen;
    std::shared_ptr<const Werte>& werte;
    float& seitenverhaeltnis;
    Menue& menue;
    const bool& menueTest;
    Loadout& spielerLoadout;
    std::unique_ptr<Welt>& welt;
    Szenenbild& bild;
    bool& werkbankOffen;
    Loadout& werkbankLoadout;
    WaffenKlasse& werkbankWaffe;
    WerkbankAnsicht& werkbankAnsicht;
    const bool& werkbankNurBild;
    int& pruefbankSchritt;
    WaffenPruefMeta& pruefbankMetaLinks;
    bool& werkbankVorschauAktiv;
    int& werkbankVorschauSlot;
    std::string& werkbankVorschauTeil;
    bool& werkbankVorschauWaffeAktiv;
    WaffenKlasse& werkbankVorschauWaffe;
    MenueKamera& menueKamera;
    Stimmung& menueLicht;
    int& werkbankNachFahrt;
    const float& UI_BLEND_DAUER;
    float& hauptmenueUiAlpha;
    bool& hauptmenueBlendetAus;
    float& werkbankUiAlpha;
    bool& werkbankBlendetAus;
    WaffenKlasse& werkbankRueckWaffe;
    WerkbankSeite& werkbankSeiteVorher;
    std::array<std::string, MAX_KOOP_SPIELER>& lobbyLoadoutText;
    std::array<Loadout, MAX_KOOP_SPIELER>& lobbyLoadout;
    const bool& profilOffen;        // Spieler-Profil: Die Kamera zeigt die eigene Figur
    const float& profilDrehung;
    const Aussehen& profilAuswahl;  // das gewählte Aussehen (die Profil-Seite legt ggf. eine Vorschau darüber)
    KoopClient& koop;
    const double& laufzeit;
    const bool& koopOverlay;
    WeltZustand& zustand;
    BlickLive& blick;
    const bool& lobbyPhase;
    const bool& menueSzene;
    Stimmung& werkbankLicht;
    bool& hatWerkbankLicht;
    std::function<void(WerkbankAnsicht&, WerkbankSeite, bool, float)> synchronisiereWerkbankBuehne;
    std::function<void(const Werte&, const Bau&, const WerkbankAnsicht&, Szenenbild&, WaffenKlasse, const Loadout*)> baueWerkbankSzene;
    const float& uiDt;
    void baue();
};

// Effekte (Einschüsse, Teilchen, Wackeln, Ruck) und die Testformen ins Szenenbild einfügen.
struct BildZusaetze {
    const Optionen& o;
    const bool& istSpiel;
    Einstellungen& einstellungen;
    float& seitenverhaeltnis;
    std::unique_ptr<Welt>& welt;
    Effekte& effekte;
    int& effektQuaderImBild;
    int& effektWeicheImBild;
    Szenenbild& bild;
    bool& werkbankOffen;
    float (&letztesWackeln)[5];
    bool& zuschauerFirstPerson;
    const double& zeitBild;
    WeltZustand& zustand;
    const bool& menueSzene;
    AnzeigeZusatz& anzeigeZusatz;
    const MitspielerZustand*& zuschauerZielPtr;
    void fuegeEin();
};

// Ton pro Bild (M5a/M5c/M5d): stumm im Hintergrund, Dämpfung, Raum-Hall, Umgebung und Musik.
struct TonBild {
    const Optionen& o;
    std::optional<Szene>& szene;
    const bool& istSpiel;
    const bool& live;
    Einstellungen& einstellungen;
    Ton& ton;
    std::unique_ptr<Welt>& welt;
    Szenenbild& bild;
    bool& klangprobeOffen;
    bool& sandkastenMenueOffen;
    float& klangprobeHall;
    int& klangprobeUmgebung;
    bool& klangprobeMusik;
    float& hallJetzt;
    bool& werkbankOffen;
    float& daempfungHoechstens;
    float& daempfungJetzt;
    const double& bildzeit;
    std::function<bool()> overlayOffen;
    void aktualisiere();
};

// Schrift über dem 3D-Bild: Debug-Zeilen, Meldung oben, Einblendungen und die Notiz unten rechts.
struct SchriftAnzeige {
    const Optionen& o;
    std::optional<Aufnahme>& abspiel;
    std::string& szenenName;
    std::optional<Szene>& szene;
    const bool& istSpiel;
    const bool& belastung;
    const bool& live;
    Einstellungen& einstellungen;
    Zeichner& zeichner;
    Anzeige& anzeige;
    const bool& menueTest;
    std::unique_ptr<Welt>& welt;
    Szenenbild& bild;
    RohMausStatus& rohMaus;
    bool& werkbankOffen;
    bool& auswertungOffen;
    std::string& meldung;
    double& meldungBis;
    std::string& notizText;
    double& notizStart;
    Color& meldungFarbe;
    std::vector<Einblendung>& einblendungen;
    bool& imHauptmenue;
    double& fpsAnzeige;
    const double& laufzeit;
    const bool& koopOverlay;
    WeltZustand& zustand;
    AnzeigeZusatz& anzeigeZusatz;
    const bool& nurFestes;
    void zeichne();
};

// Menü und Debug-Anzeige über dem fertigen Bild (nicht auf Screenshots).
struct MenueSchicht {
    const Optionen& o;
    Protokoll& protokoll;
    std::optional<Szene>& szene;
    const bool& istSpiel;
    const std::string& ausgabe;
    const bool& live;
    const bool& testlauf;
    Einstellungen& einstellungen;
    const bool& echtesSpielen;
    const int& monitorBreite;
    const int& monitorHoehe;
    std::shared_ptr<const Werte>& werte;
    std::function<ZeichnerEinstellung(const Einstellungen&)> baueZeichnerEinstellung;
    Zeichner& zeichner;
    float& seitenverhaeltnis;
    std::function<void()> sichereEinstellungen;
    Menue& menue;
    const bool& menueTest;
    const bool& testKoopRunde;
    Ton& ton;
    bool& tonAn;
    std::vector<std::string>& tonGeraete;
    std::function<void()> wendeFensterAn;
    bool& sandkasten;
    bool& fortschrittAn;
    Fortschritt& fortschritt;
    std::function<int()> heute;
    const Fortschritt*& sperre;
    Fortschritt& rundenStart;
    std::vector<std::string>& rundenMeldungen;
    BauSpeicher& bauSpeicher;
    Loadout& spielerLoadout;
    std::unique_ptr<Welt>& welt;
    WeltZustand& vorher;
    Szenenbild& bild;
    TaktGeber& taktGeber;
    RohMausStatus& rohMaus;
    bool& erstesBild;
    bool& menueOffen;
    bool& debugAn;
    bool& klangprobeOffen;
    bool& fortschrittOffen;
    bool& profilOffen;      // Spieler-Profil: die Profil-Seite ist offen (nur aus dem Hauptmenü)
    bool& profilSchliessen; // ... und soll in diesem Bild geschlossen werden
    float& profilDrehung;   // Drehung der Figur in der 3D-Vorschau
    bool& sandkastenMenueOffen;
    float& klangprobeHall;
    int& klangprobeUmgebung;
    bool& klangprobeMusik;
    float& hallJetzt;
    bool& werkbankOffen;
    Loadout& werkbankLoadout;
    WaffenKlasse& werkbankWaffe;
    WerkbankAnsicht& werkbankAnsicht;
    std::string& werkbankOrteText;
    int& szenenWechsel;
    bool& auswertungOffen;
    int& mausSperrBilder;
    std::string& meldung;
    double& meldungBis;
    bool& werkbankVorschauAktiv;
    int& werkbankVorschauSlot;
    std::string& werkbankVorschauTeil;
    bool& werkbankVorschauWaffeAktiv;
    WaffenKlasse& werkbankVorschauWaffe;
    bool& neuGeaendert;
    SchiessstandTest& schiessstandTest;
    bool& testSchiessstandKlick;
    Color& meldungFarbe;
    KontoClient& kontoClient;
    bool& onlineModus;
    bool& kontoOffen;
    bool& kontoBeimStart;
    bool& onlineSoloStartet;
    bool& soloPauseGesendet;
    bool& onlineBautenSchmutzig;
    double& onlineBautenSeit;
    std::vector<std::string>& gesehenNeuListe;
    std::function<void()> wechselZuOffline;
    std::function<void(const char*)> beendeRunde;
    WellenPhase& fortschrittPhase;
    bool& imHauptmenue;
    bool& pauseOffen;
    bool& ersterStartOffen;
    const std::string& paketVersion;
    bool& testKoopGestartet;
    bool& rundeVonHandBeendet;
    MenueAktion& testHauptAktion;
    MenueAktion& testPauseAktion;
    MenueKamera& menueKamera;
    int& werkbankNachFahrt;
    const float& UI_BLEND_DAUER;
    float& hauptmenueUiAlpha;
    bool& hauptmenueBlendetAus;
    bool& hauptmenueEigeneBlende;
    float& werkbankUiAlpha;
    bool& werkbankBlendetAus;
    WaffenKlasse& werkbankRueckWaffe;
    WerkbankSeite& werkbankSeiteVorher;
    std::function<void(bool)> setzeSandkasten;
    Fortschritt& testAuswertungNachher;
    std::vector<std::string>& testAuswertungMeldungen;
    double& fpsAnzeige;
    double& bildMs;
    KoopClient& koop;
    bool& koopVerbindenOffen;
    bool& hardcoreModus;
    const double& bildzeit;
    const double& laufzeit;
    const bool& koopOverlay;
    const bool& koopImSpiel;
    const bool& echtesKoopImSpiel;
    const Fortschritt*& aktiveSperre;
    bool& menueSchliessen;
    bool& werkbankSchliessen;
    bool& fortschrittSchliessen;
    const bool& lobbyPhase;
    const bool& menueSzene;
    const float& uiDt;
    bool& beendenGewuenscht;
    void zeichne();
};

// Testschalter (M5d): Menü-Testbilder speichern (Hauptmenü, Pause, Kamerafahrt, Rückkehr, Werkbank …).
struct MenueTestBilder {
    const Optionen& o;
    Protokoll& protokoll;
    const std::string& ausgabe;
    Einstellungen& einstellungen;
    std::function<void()> sichereEinstellungen;
    Menue& menue;
    const bool& menueTest;
    const bool& testKoopRunde;
    int& fensterBreite;
    int& fensterHoehe;
    std::function<void()> wendeFensterAn;
    Loadout& spielerLoadout;
    std::unique_ptr<Welt>& welt;
    bool& ende;
    bool& klangprobeBildGespeichert;
    bool& menueBildGespeichert;
    bool& werkbankOffen;
    bool& werkbankBildGespeichert;
    bool& auswertungOffen;
    long long& bilder;
    bool& pauseOffen;
    bool& testBildGespeichert;
    MenueAktion& testHauptAktion;
    int& fahrtBild;
    long long& fahrtOffenSeit;
    int& rueckkehrSchritt;
    double& rueckkehrStartZeit;
    MenueKamera& menueKamera;
    int& werkbankNachFahrt;
    float& werkbankUiAlpha;
    bool& auswertungBildGespeichert;
    KoopClient& koop;
    const double& laufzeit;
    const bool& lobbyPhase;
    const bool& menueSzene;
    void sichereBilder();
};

// Werkbank schließen: Der neue Bau gilt ab jetzt; die Waffe ist voll geladen.
struct WerkbankSchliessen {
    const Optionen& o;
    Protokoll& protokoll;
    std::optional<Szene>& szene;
    const bool& live;
    const bool& ablaufTest;
    const bool& testlauf;
    std::shared_ptr<const Werte>& werte;
    Menue& menue;
    const bool& menueTest;
    Ton& ton;
    bool& tonAn;
    bool& sandkasten;
    BauSpeicher& bauSpeicher;
    Loadout& spielerLoadout;
    std::unique_ptr<Welt>& welt;
    WeltZustand& vorher;
    Aufnahme& mitschnitt;
    TaktGeber& taktGeber;
    bool& ende;
    bool& werkbankOffen;
    Loadout& werkbankLoadout;
    WaffenKlasse& werkbankWaffe;
    WerkbankAnsicht& werkbankAnsicht;
    int& szenenWechsel;
    std::uint32_t& tastenGemerkt;
    bool& clickWinkelGemerkt;
    bool& werkbankVorschauAktiv;
    bool& werkbankVorschauWaffeAktiv;
    WaffenKlasse& werkbankVorschauWaffe;
    bool& neuGeaendert;
    KontoClient& kontoClient;
    bool& onlineModus;
    bool& onlineBautenSchmutzig;
    std::vector<std::string>& gesehenNeuListe;
    std::function<void(const char*)> speichereSpielstand;
    bool& imHauptmenue;
    MenueKamera& menueKamera;
    float& hauptmenueUiAlpha;
    bool& hauptmenueBlendetAus;
    bool& hauptmenueEigeneBlende;
    float& werkbankUiAlpha;
    bool& werkbankBlendetAus;
    WaffenKlasse& werkbankRueckWaffe;
    KoopClient& koop;
    const bool& koopImSpiel;
    const Fortschritt*& aktiveSperre;
    bool& werkbankSchliessen;
    bool& beendenGewuenscht;
    void schliesse();
};

// Szene wechseln (Schießstand, Testmap, Wellen-Modus, zurück ins Hauptmenü): eine neue Welt mit demselben Bau.
struct SzenenWechsel {
    const Optionen& o;
    Protokoll& protokoll;
    std::string& szenenName;
    std::uint64_t& saat;
    std::optional<Szene>& szene;
    Einstellungen& einstellungen;
    const bool& echtesSpielen;
    std::shared_ptr<const Werte>& werte;
    Menue& menue;
    const bool& menueAn;
    bool& sandkasten;
    bool& fortschrittAn;
    Fortschritt& fortschritt;
    std::function<int()> heute;
    const Fortschritt*& sperre;
    Fortschritt& rundenStart;
    std::vector<std::string>& rundenMeldungen;
    bool& rundeGebucht;
    Loadout& spielerLoadout;
    std::unique_ptr<Welt>& welt;
    WeltZustand& vorher;
    Effekte& effekte;
    float& liveGier;
    float& liveNeigung;
    Aufnahme& mitschnitt;
    TaktGeber& taktGeber;
    bool& sandkastenMenueOffen;
    TonTaktZustand& tonTakt;
    bool& werkbankOffen;
    Loadout& werkbankLoadout;
    WaffenKlasse& werkbankWaffe;
    WerkbankAnsicht& werkbankAnsicht;
    int& szenenWechsel;
    bool& auswertungOffen;
    std::uint32_t& tastenGemerkt;
    bool& clickWinkelGemerkt;
    UmschaltZustand& umschalt;
    std::string& meldung;
    double& meldungBis;
    SchiessstandTest& schiessstandTest;
    Color& meldungFarbe;
    std::function<void(const char*)> beendeRunde;
    WellenPhase& fortschrittPhase;
    bool& imHauptmenue;
    bool& pauseOffen;
    const std::string& paketVersion;
    bool& rundeVonHandBeendet;
    MenueKamera& menueKamera;
    int& werkbankNachFahrt;
    float& hauptmenueUiAlpha;
    bool& hauptmenueBlendetAus;
    float& werkbankUiAlpha;
    bool& werkbankBlendetAus;
    WaffenKlasse& werkbankRueckWaffe;
    WerkbankSeite& werkbankSeiteVorher;
    std::function<void(bool)> setzeSandkasten;
    bool& hardcoreModus;
    const double& laufzeit;
    void wechsle();
};

// Screenshot bei --screenshot-takt: was im Bild ist (Effekte, Licht, Gegner, Ton) ins Protokoll.
struct ScreenshotBericht {
    Protokoll& protokoll;
    Zeichner& zeichner;
    std::unique_ptr<Welt>& welt;
    Effekte& effekte;
    int& effektQuaderImBild;
    int& effektWeicheImBild;
    float (&letztesWackeln)[5];
    void schreibe();
};

// Waffen-Prüfbank (--test-waffe-pruefbank): sieben Ansichten der Waffe nacheinander speichern.
struct WaffenPruefbank {
    Protokoll& protokoll;
    const std::string& ausgabe;
    std::shared_ptr<const Werte>& werte;
    Zeichner& zeichner;
    bool& ende;
    Loadout& werkbankLoadout;
    WaffenKlasse& werkbankWaffe;
    Sonderwaffe& werkbankSonderwaffe;
    int& pruefbankSchritt;
    WaffenPruefMeta& pruefbankMetaLinks;
    void sichereAnsicht();
};

// Abschluss: Zahlen der Runde, rohe Maus, Ton-Bericht und Aufnahme ins Protokoll.
struct AbschlussBericht {
    const Optionen& o;
    Protokoll& protokoll;
    const bool& istSpiel;
    const std::string& ausgabe;
    const bool& live;
    Ton& ton;
    bool& tonAn;
    std::unique_ptr<Welt>& welt;
    bool& werteWaehrendAufnahmeGeaendert;
    Aufnahme& mitschnitt;
    bool& rohMausWarAktiv;
    bool& abgebrochen;
    int& herzSchlaege;
    float& daempfungHoechstens;
    long long& bilder;
    std::vector<std::uint64_t>& killTakte;
    std::vector<std::uint64_t>& explosionsTakte;
    std::vector<std::uint64_t>& rauchTakte;
    std::vector<Vec3>& killOrte;
    int& tode;
    const double& gesamtzeit;
    void schreibe();
};

// Abschluss: Bildraten-Messung, Tor-Ansagen, fehlende Symbole/Texte und Update-Neustart ins Protokoll.
struct AbschlussAuswertung {
    const Optionen& o;
    Protokoll& protokoll;
    std::string& szenenName;
    const bool& istSpiel;
    const bool& belastung;
    const std::string& ausgabe;
    Einstellungen& einstellungen;
    Zeichner& zeichner;
    std::function<void()> sichereEinstellungen;
    const std::string& grafikkarte;
    const std::string& opengl;
    int& fensterBreite;
    int& fensterHoehe;
    const bool& vollbildAktiv;
    std::unique_ptr<Welt>& welt;
    std::vector<double>& bildzeiten;
    bool& abgebrochen;
    bool& updateNeustartGewuenscht;
    int& torAnsagen;
    KoopClient& koop;
    int& rueckgabe;
    void schreibe();
};

} // namespace milly::haupt_intern
