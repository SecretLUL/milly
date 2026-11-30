// Alle Menüs des Spiels, gebaut mit Dear ImGui: Hauptmenü und Pause (M5d), Einstellungen (F1),
// Debug-Anzeige (F3), Werkbank (B), Fortschritt, Auswertung, Klangprobe und die Koop-Fenster.
// Das gemeinsame Aussehen (Farben, Schrift, Bausteine) steht in client/style.h.
#pragma once

#include "client/settings.h"
#include "core/build.h"
#include "core/progress.h"
#include "core/net.h"
#include "core/game_state.h"
#include "core/values.h"

#include <array>
#include <string>
#include <unordered_map>
#include <vector>

namespace milly {

// Nur als Zeiger/Referenz gebraucht (client/scene_frame.h, client/audio.h): So ziehen die reinen
// Menü-Dateien weder den Szenen-Zeichner noch raylib oder den Koop-Server mit herein (Refactoring Phase 3).
struct WerkbankAnsicht;
class Ton;

// Daten, die das Einstellungsmenü (M5d, Schritt 15) neben den Einstellungen selbst braucht.
struct EinstellungenDaten {
    const Werte* werte = nullptr;
    bool imKoop = false;
    bool imLobbyOderSpiel = false; // in laufender Runde oder Lobby: Kontoname nicht umbenennbar
    int monitorBreite = 2560;
    int monitorHoehe = 1440;
    int bildBreite = 1600;
    int bildHoehe = 900;
    std::string aktivesTonGeraet;
    std::vector<std::string> tonGeraete;
    double deltaSek = 0.016; // echte Bildzeit für die 15-Sekunden-Bestätigung
    // M6: Konto-Reiter (Benutzername fürs gesamte Konto)
    bool online = false;
    std::string kontoName;
    bool nameAendert = false;
    std::string nameFehler;
    std::string nameErfolg;
};

struct MenueErgebnis {
    bool schliessen = false;        // „Zurück“ / Esc gedrückt
    bool geaendert = false;         // eine Einstellung wurde verändert
    bool anzeigeGeaendert = false;  // Fenster-Art oder Auflösung geändert (sofort anwenden + 15-s-Bestätigung)
    bool anzeigeZurueck = false;    // 15-s-Bestätigung abgelehnt oder abgelaufen (vorherige Anzeige wiederherstellen)
    bool tonGeraetGeaendert = false;// anderes Ausgabegerät gewählt
    bool tonGeraeteNeu = false;     // „Neu suchen“ bei den Ausgabegeräten geklickt
    bool klangprobe = false;        // M5c/M5d: „Klangprobe öffnen“ im Ton-Reiter gedrückt
    // M6: Konto-Aktionen im Reiter „Konto“
    bool nameAendern = false;
    std::string neuerName;
    bool abmelden = false;
};

struct KoopVerbindenErgebnis {
    bool verbinden = false;
    bool abbrechen = false;
    bool einzelspieler = false;
    bool beenden = false;
    bool geaendert = false;
    // M6: Online-Räume (wenn angemeldet)
    bool raumErstellen = false;
    bool raumPrivat = false;
    bool raumBeitreten = false;
    std::string raumCode;
    bool raeumeAktualisieren = false;
    // v9: Hardcore-Wunsch beim Erstellen eines Online-Koop-Raums
    bool hardcore = false;
};

struct KoopOnlineDaten {
    bool angemeldet = false;
    std::string benutzerName;
    bool raeumeLaden = false;
    std::vector<OffenerRaumInfo> raeume;
};

// Was die Koop-Lobby zum Zeichnen braucht (M5d: Namensschilder unter den 3D-Figuren).
struct KoopLobbyDaten {
    const PaketLobbyZustand* lobby = nullptr;
    int eigenerPlatz = -1;
    bool bereit = false;
    const Werte* werte = nullptr;
    // Wo die Figur jedes Platzes im Bild steht: Punkt unter den Füßen in Pixeln.
    float figurX[MAX_KOOP_SPIELER] = {}, figurY[MAX_KOOP_SPIELER] = {};
    bool figurImBild[MAX_KOOP_SPIELER] = {};
    float figurAbstand = 200.0f; // Abstand zweier Figuren im Bild in Pixeln
    // Spieler-Profil (v15): Banner-Texturen des Zeichners für Profilbild und Banner in der Trupp-Liste.
    const std::unordered_map<std::string, unsigned int>* profilTexturen = nullptr;
};

struct KoopLobbyErgebnis {
    bool bereitWechseln = false;
    bool starten = false;
    bool werkbank = false;
    bool fortschritt = false;
    bool einstellungen = false;
    bool trennen = false;
    bool beenden = false;
    // v9: Hardcore-Modus in der Lobby umschalten (Host / Platz 0)
    bool hardcoreWechseln = false;
};

struct KlangprobeErgebnis {
    bool schliessen = false;
    bool geaendert = false;
    float hallOverride = -1.0f; // >= 0: im Raum-Test gewählter Hall-Anteil
    int umgebungOverride = -1;  // >= 0: 0=Aus, 1=Freifläche, 2=Containerhof, 3=Große Halle
    int musikVorschau = -1;     // -1=unverändert, 0=Stopp, 1=Abspielen
};

// --- Hauptmenü und Pause (M5d, Schritt 14) -----------------------------------------
// Was der Spieler in Hauptmenü oder Pause gewählt hat.
enum class MenueAktion {
    Keine,
    Spielen,       // neue Runde im Wellen-Modus
    Koop,          // Koop-Verbindungsfenster
    Werkbank,
    Schiessstand,
    Sandkasten,    // Schießstand mit allem frei, nichts wird gespeichert
    Fortschritt,   // das Fortschritt-Menü (Hauptmenü, Pause)
    Einstellungen,
    Konto,         // M6: Anmelden / Konto verwalten / Offline wechseln
    Profil,        // Spieler-Profil: Profilbild, Banner, Skin und Accessoires wählen
    Beenden,       // Spiel beenden (die Rückfrage ist schon beantwortet)
    Weiter,         // Pause schließen
    SandkastenMenue,// Sandkasten-Experimentier-Menü öffnen (F4)
    RundeBeenden,   // die laufende Runde jetzt beenden (Wellen: Auswertung; sonst: Hauptmenü)
    Hauptmenue,     // intern / Test-Ablauf: direkt ins Hauptmenü
};

struct HauptmenueDaten {
    const Werte* werte = nullptr;
    const Fortschritt* fortschritt = nullptr; // nullptr = ohne Spielstand (dann fehlt die Tafel rechts oben)
    std::string waffe;   // Name der Primärwaffe, die sich im Bild dreht
    int waffenLevel = 0; // 0 = nicht zeigen
    std::string stand;   // kleine Zeile unten links
    // M6: Online-Konto-Status oben rechts
    bool online = false;
    std::string kontoName;
    // v9: Hardcore-Schalter auf der Seite „Spielen“ (direkt veränderbar)
    bool* hardcore = nullptr;
    // Weiches Aus-/Einblenden beim Übergang zur Werkbank (keine Klicks während des Ausblendens).
    bool gesperrt = false;
    bool ohneEigenesEinblenden = false;
    // Spieler-Profil (30.11.2026): die Profilkarte oben rechts (Bild + Banner). nullptr = Standard-Aussehen.
    const Aussehen* aussehen = nullptr;
    const std::unordered_map<std::string, unsigned int>* profilTexturen = nullptr; // Banner-Texturen des Zeichners
};

// Spieler-Profil (30.11.2026): Seite zum Wählen von Profilbild, Banner, Skin und Accessoires.
struct ProfilMenueDaten {
    const Werte* werte = nullptr;
    const Fortschritt* fortschritt = nullptr; // nullptr = alles frei (ohne Spielstand)
    Aussehen* aussehen = nullptr;             // die Auswahl; wird direkt geändert
    std::string name;                         // Name auf der Karte
    bool online = false;
    const std::unordered_map<std::string, unsigned int>* texturen = nullptr; // Banner-Texturen des Zeichners
    float* drehung = nullptr;                 // Drehung der Figur in der 3D-Vorschau (Maus ziehen)
};
struct ProfilMenueErgebnis {
    bool schliessen = false;          // „Zurück“ oder Esc
    bool geaendert = false;           // die Auswahl wurde geändert (speichern)
    bool konto = false;               // Knopf KONTO bzw. ANMELDEN
    std::vector<std::string> gesehen; // Marken „NEU“, die der Spieler jetzt angesehen hat
};

// M6: Anmelde- & Konto-Fenster (Login, Registrieren, Offline spielen, Abmelden).
struct KontoMenueDaten {
    bool angemeldet = false;
    bool arbeitet = false;
    bool beimStart = false; // true = direkt beim Spielstart (zeigt „Offline spielen“ statt „Zurück“)
    std::string kontoName;
    std::string statusText;
    std::string fehler;
    std::string apiUrl; // aktuell gespeicherte Server-Adresse (füllt das Eingabefeld beim Öffnen vor)
};

struct KontoMenueErgebnis {
    bool anmelden = false;
    bool registrieren = false;
    bool abmelden = false;
    bool offlineSpielen = false;
    bool schliessen = false;
    std::string name;
    std::string passwort;
    std::string apiUrl; // eingegebene Server-Adresse (bereinigt, mit "https://" falls ohne Schema)
};

struct PauseDaten {
    bool koop = false;        // im Koop läuft das Spiel weiter
    bool rundeLaeuft = false; // Wellen-Modus, die Runde ist noch nicht vorbei
    bool sandkasten = false;  // Sandkasten aktiv (bietet direkten Zugang zum Sandkasten-Menü)
    std::string ort;          // z. B. „Wellen-Modus · Welle 3“
};

struct SandkastenDaten {
    int aktuelleWelle = 0;
    WellenPhase phase = WellenPhase::Vorbereitung;
    int gegnerLebend = 0;
    int gegnerUebrig = 0;
    bool wellenPausiert = false;
    bool unverwundbar = false;
};

struct SandkastenErgebnis {
    bool schliessen = false;
    bool werkbankOeffnen = false;
    int welleStarten = 0;          // > 0: diese Welle sauber starten
    bool naechsteWelle = false;
    bool wellenPauseUmschalten = false;
    int gegnerSpawnen = -1;        // >= 0: GegnerTyp als Zahl
    bool alleGegnerEntfernen = false;
    bool unverwundbarUmschalten = false;
    bool heilenUndPlatten = false;
    bool munitionUndGranaten = false;
};

// Welche Töne das Menü in diesem Bild auslöst (das Hauptprogramm spielt sie ab).
struct MenueKlaenge {
    bool ueberfahren = false; // die Maus ist auf einen neuen Knopf oder Eintrag gekommen
    bool klick = false;       // etwas wurde angeklickt
};

// Die 4 Ansichten der überarbeiteten Werkbank (Loadout-Startseite -> Wechsler / Umbau / Skins).
enum class WerkbankSeite : int {
    Loadout = 0,        // Ansicht 1: Loadout-Hauptmenü (immer Startseite)
    WaffenWechsler = 1, // Ansicht 2: Waffen-Wechsler mit reinen Text-Kategorien
    Umbau = 2,          // Ansicht 3: Waffen-Umbau (Taktische Blaupause)
    Skins = 3,          // Ansicht 4: Skins & Anhänger (Visuelles Katalog-Dock)
};

// Was die Werkbank zum Zeichnen braucht. Loadout und Speicher werden direkt geändert.
struct WerkbankDaten {
    const Werte* werte = nullptr;
    Loadout* loadout = nullptr;     // M4: beide Waffen, alle Bauten, taktische Granate
    WaffenKlasse* waffe = nullptr;  // die Waffe, die gerade gezeigt und umgebaut wird
    BauSpeicher* speicher = nullptr;
    WerkbankAnsicht* ansicht = nullptr; // Drehung und Zoom der Waffe
    bool imSchiessstand = false;
    bool imWellenModus = false; // M3
    // M4b: Fortschritt. nullptr = alles frei (Sandkasten, Testläufe).
    const Fortschritt* fortschritt = nullptr;
    bool sandkasten = false;
    // Wo die Slots der Waffe gerade auf dem Bildschirm liegen (in Pixeln).
    float slotX[SLOT_ANZAHL] = {}, slotY[SLOT_ANZAHL] = {};
    bool slotSichtbar[SLOT_ANZAHL] = {};
    float waffeMitteY = 0.0f;

    // Nur für Tests mit echten Eingaben: Die Werkbank trägt hier ein, wo ihre
    // anklickbaren Stellen auf dem Bildschirm liegen (Name und Mitte in Pixeln).
    struct Ort {
        std::string name;
        float x = 0.0f, y = 0.0f;
    };
    bool merkeOrte = false;
    std::vector<Ort> orte;
    // M5d, Schritt 16.3:
    bool vomHauptmenue = false; // die Werkbank wurde aus dem Hauptmenü geöffnet (dann gibt es nur „Zurück“)
    bool testKnopf = false;     // den Knopf „Im Schießstand testen“ anbieten
    // Nur für Testbilder: so viele Platzhalter-Zeilen zusätzlich in jeder Waffen-Kategorie (zeigt, wie die
    // Waffenwahl mit vielen Waffen aussieht, solange es je Kategorie erst eine gibt).
    int platzhalterWaffen = 0;
    // Nur für Testbilder: simuliert ein Überfahren dieses Teils im aktiven Slot (leer = aus, "-" = leerer Slot).
    std::string testVorschauTeil;
    // Nur für Testbilder der neuen Werkbank-Ansichten (View 3 & View 4).
    bool testPopoverOffen = false;
    bool testAlleWerte = false;
    bool testAnhaenger = false;
    // Während des weichen Ausblendens der Werkbank (0,15 s): nur zeichnen, keine Klicks/Kamera.
    bool nurAnzeige = false;
    // Echte GPU-gerenderte Skin-Vorschau-Texturen aus Zeichner (id -> OpenGL-Textur-ID; "" = Standard).
    const std::unordered_map<std::string, unsigned int>* skinVorschauen = nullptr;
    // Echte Tastenbelegung des Spielers (nullptr = Standard): Die Kill-Serien-Plätze zeigen so die Taste, die im
    // Spiel wirklich auslöst (Standard 5/6/7, weil 4 seit v10 das Messer ausrüstet; Bugfix 29.11.2026).
    const TastenBelegung* tasten = nullptr;
};

struct WerkbankErgebnis {
    bool schliessen = false;        // weiterspielen
    bool schiessstand = false;      // in den Schießstand wechseln
    bool testmap = false;           // auf die Testmap wechseln
    bool wellen = false;            // eine neue Runde im Wellen-Modus (M3)
    bool beenden = false;
    bool bauGeaendert = false;      // ein Teil wurde an- oder abgebaut
    bool speicherGeaendert = false; // ein Speicherplatz wurde automatisch gespeichert, hinzugefügt oder gelöscht
    bool speicherHinzugefuegt = false; // ein neuer Loadout-Platz wurde per „+“ hinzugefügt
    bool speicherGeloescht = false; // ... und zwar gelöscht (roter Mülleimer, zweiter Klick)
    // --- M5d, Schritt 16.3 ---
    bool schiessstandTest = false;  // „Im Schießstand testen“: mit dem Umbau auf den Schießstand, B bringt zurück
    bool eingebaut = false;         // gerade wurde ein Teil angebaut (kurze Einbau-Bewegung mit Klick)
    int eingebautSlot = -1;
    // Vorschau: Die Maus zeigt auf ein Teil (oder auf „leer“); die Waffe in der Mitte soll es zeigen.
    bool vorschauAktiv = false;
    int vorschauSlot = -1;
    std::string vorschauTeil;
    // Vorschau im Waffen-Wechsler: überfahrene/markierte Waffe live in 3D zeigen, ohne sie schon auszurüsten.
    bool vorschauWaffeAktiv = false;
    WaffenKlasse vorschauWaffe = WaffenKlasse::Sturmgewehr;
    // Frisch Freigeschaltetes, das der Spieler jetzt angesehen hat: Die Marke „NEU“ verschwindet (Schlüssel wie in
    // core/progress.h, z. B. "mp:holo").
    std::vector<std::string> gesehen;
};

// Fortschritt-Menü (Ammar, 24.11.2026: ein eigenes Menü, nicht mehr in der Werkbank): Übersicht, Waffen, Statistik.
struct FortschrittMenueDaten {
    const Werte* werte = nullptr;
    const Fortschritt* fortschritt = nullptr; // nullptr = kein Spielstand (dann steht dort nur ein Satz)
    bool sandkasten = false;                  // Sandkasten oder Koop mit „alles frei“: Es wird nichts gezählt
    int heute = 0;                            // Tag-Nummer (wann es neue Wochenaufgaben gibt)
    bool imKoop = false;                      // im Koop läuft die Runde hinter dem Menü weiter
};
struct FortschrittMenueErgebnis {
    bool schliessen = false;             // „Zurück“ gedrückt
};

// Auswertung am Ende einer Runde im Wellen-Modus (M3).
struct AuswertungDaten {
    int welle = 0;
    float zeit = 0.0f; // Sekunden
    int kills = 0, kopfschuesse = 0, schuesse = 0, treffer = 0, xp = 0;
    int besteSerie = 0;                                  // M5a, Schritt 6
    std::array<int, MEDAILLEN_ANZAHL> medaillen{};       // M5a, Schritt 6: Medaillen dieser Runde
    // M4b: XP-Balken, neue Freischaltungen und Aufgaben (nullptr = ohne Fortschritt).
    const Werte* werte = nullptr;
    const Fortschritt* vorher = nullptr; // Stand zu Beginn der Runde
    const Fortschritt* nachher = nullptr;
    std::vector<std::string> meldungen;  // was in der Runde neu passiert ist
    bool zumHauptmenue = false; // M5d: der letzte Knopf heißt „Hauptmenü“ statt „Beenden“
    // M5d, Schritt 16.5: Highlights und „Fast geschafft!“
    float laengsterTreffer = 0.0f;    // weitester Treffer der Runde in Metern
    int schaden = 0;                  // Schaden an Gegnern in dieser Runde
    std::vector<NaechstesZiel> ziele; // die Ziele, denen der Spieler am nächsten ist (das nächste zuerst)
    // Koop-Einschub: Team-Tabelle in der Auswertung
    bool koop = false;
    std::string eigenerName;
    int eigeneWiederbelebungen = 0;
    // --- koop-wellen-dev: Teamplay & Rundenende-Auszeichnungen ---
    int eigeneVorlagen = 0;
    int eigeneRetterKills = 0;
    int eigeneExplosionsKills = 0;
    int eigeneSpezialistenKills = 0;
    int eigenerErlittenerSchaden = 0;
    std::vector<MitspielerZustand> team;
    // Spieler-Profil (v15): Profilbilder in der Team-Tabelle (das eigene und die der Mitspieler nach Platz).
    Aussehen eigenesProfil;
    std::array<Aussehen, MAX_KOOP_SPIELER> teamProfil;
    // v9: Hardcore-Modus aktiv (+50 % XP-Bonus-Anzeige)
    bool hardcore = false;
};
struct AuswertungErgebnis {
    bool nochmal = false, werkbank = false, beenden = false, zurueckZurLobby = false;
    bool levelTon = false; // M5d: Ein XP-Balken hat in diesem Bild ein Level überschritten (Ton abspielen)
};

// Was der Schritt beim ersten Start meldet (M5d, Schritt 17.5).
struct ErsterStartErgebnis {
    bool geaendert = false; // ein Wert wurde verstellt (er gilt sofort)
    bool fertig = false;    // „Los geht's“: weiter zum Hauptmenü
};

class Menue {
public:
    // schrift, akzent: wie in den Einstellungen (client/font.h und client/style.h).
    void starte(int fensterHoehe, int schrift = 0, int akzent = 0);
    // Passt den Maßstab nach einer Auflösungsänderung an.
    void aktualisiereMass(int fensterHoehe, int akzent);
    // Andere Akzentfarbe im laufenden Spiel.
    void setzeAkzent(int akzent);
    void beende();

    // Zwischen beginne() und ende() dürfen die Fenster gezeichnet werden.
    void beginne();
    // Skaliert die gesamte Deckkraft der Menüs (inkl. ImDrawList-Elementen) für weiche 0,15-s-Übergänge.
    // Gilt für das laufende Bild bis ende() (Debug-Fenster bleibt unberührt).
    void setzeUiDeckkraft(float deckkraft, bool interaktiv = true);
    void ende();

    // Hauptmenü und Pause (M5d, Schritt 14). „Beenden“ und „Runde beenden“ fragen selbst nach, bevor sie gemeldet werden.
    MenueAktion zeichneHauptmenue(const HauptmenueDaten& daten);
    MenueAktion zeichnePause(const PauseDaten& daten);
    // Kompaktes Experimentier-Menü im Sandkasten (F4 oder aus dem Pause-Menü).
    SandkastenErgebnis zeichneSandkasten(const SandkastenDaten& daten);
    // Schritt beim ersten Start (M5d, Schritt 17.5): Empfindlichkeit, Sichtfeld und Name, bevor das Hauptmenü kommt.
    ErsterStartErgebnis zeichneErsterStart(Einstellungen& e);
    // M6: Anmelden, Konto erstellen, Offline spielen oder Abmelden.
    KontoMenueErgebnis zeichneKonto(const KontoMenueDaten& daten);
    void leereKontoPasswoerter();
    // Spieler-Profil: Profilbild, Banner, Skin und Accessoires (client/profile_menu.cpp).
    ProfilMenueErgebnis zeichneProfil(const ProfilMenueDaten& daten);
    // Reiter der Profil-Seite: 0 = Bild, 1 = Banner, 2 = Skin, 3 = Accessoires. Öffnen setzt die Vorschau zurück.
    void oeffneProfil(int reiter = 0);
    int profilReiter() const { return profilReiter_; }
    // Was die Figur in der 3D-Vorschau gerade trägt: die Auswahl, ggf. mit einem nur angesehenen (gesperrten) Teil.
    Aussehen profilAnsicht(const Aussehen& auswahl) const;
    bool frageOffen() const { return frage_ != 0; }
    void schliesseFrage() { frage_ = 0; }
    // Das Hauptmenü beginnt wieder mit der Hauptliste (nach einer Runde).
    void hauptmenueVonVorn() { hauptSeite_ = 0; }
    // Für Testbilder: 0 = Hauptliste, 1 = Seite „Spielen“.
    void zeigeHauptmenueSeite(int seite) { hauptSeite_ = seite; }
    int hauptmenueSeite() const { return hauptSeite_; }
    // Für Testbilder: öffnet die Rückfrage „Spiel beenden?“.
    void oeffneBeendenFrage() { frage_ = 1; }
    // Überfahr- und Klick-Töne dieses Bildes abholen (nach ende()).
    MenueKlaenge nehmeKlaenge();

    MenueErgebnis zeichneEinstellungen(Einstellungen& einstellungen, const EinstellungenDaten& daten);
    // Einstellungen (M5d, Schritt 15): Reiter wählen (0=Steuerung, 1=Bild, 2=Ton, 3=Anzeige),
    // Zustand der Tasten-Erfassung / Rückfragen (damit Esc erst diese schließt).
    void setzeEinstellungenReiter(int reiter) { einstReiter_ = reiter; }
    void setzeKontoReiter(int reiter) { kontoReiter_ = reiter == 1 ? 1 : 0; } // 0 = Anmelden, 1 = Konto erstellen
    bool einstellungenFangenEsc() const {
        return tasteWartet_ >= 0 || konfliktZiel_ >= 0 || einstStandardFrage_ || bildBestaetigungOffen_;
    }
    bool bildBestaetigungAktiv() const { return bildBestaetigungOffen_; }
    double bildBestaetigungRest() const { return bildBestaetigungRest_; }
    void starteBildBestaetigung(int alterModus, int alteBreite, int alteHoehe);
    void loescheEinstellungenZustand();
    // Für Testbilder (M5d, Schritt 15): Konflikt-Warnung oder Standard-Rückfrage direkt öffnen.
    void oeffneTestTastenKonflikt();
    void oeffneTestStandardFrage();
    // Koop-Einschub: Verbindungs- und Lobby-Fenster.
    // Koop-Reiter (M5d): Name, Server, Status mit Ping und Favoriten. zurueckZumHauptmenue: Der letzte Eintrag
    // heißt „Zurück“ (sonst „Einzelspieler“, wenn das Spiel direkt im Koop-Fenster gestartet wurde).
    KoopVerbindenErgebnis zeichneKoopVerbinden(Einstellungen& einstellungen, bool verbindet, const std::string& status,
                                               const std::string& fehler, bool zurueckZumHauptmenue,
                                               const KoopOnlineDaten* online = nullptr);
    KoopLobbyErgebnis zeichneKoopLobby(const KoopLobbyDaten& daten);
    // Was der Koop-Reiter zuletzt über den Server im Adressfeld wusste (fürs Protokoll der Testbilder).
    ServerStatus koopServerStatus() const { return koopServer_.gezeigt; }
    // M5c, Schritt 12 & 13: Klangprobe-Seite (jeden Klang einzeln anhören, Alt vs. Neu, Raum/Hall, Umgebung, Musik & Stimmen).
    KlangprobeErgebnis zeichneKlangprobe(Ton& ton, Einstellungen& einstellungen, float aktuellerHall,
                                         int umgebungZone, bool musikVorschau);
    // Zeigt die Zeilen als kleines Fenster oben links.
    void zeichneDebug(const std::vector<std::string>& zeilen);
    // Werkbank: links Slots und Bauten, rechts Teile und Werte-Balken, in der Mitte die Waffe.
    WerkbankErgebnis zeichneWerkbank(WerkbankDaten& daten);
    // Auswertung nach dem Tod im Wellen-Modus, mit den Knöpfen Nochmal, Werkbank, Beenden.
    AuswertungErgebnis zeichneAuswertung(const AuswertungDaten& daten);
    int werkbankSlot() const { return slot_; }
    void setzeWerkbankSlot(int slot) { slot_ = slot; }
    // Neue Werkbank-Ansichten (Loadout-Startseite, Waffen-Wechsler, Waffen-Umbau, Skins & Anhänger).
    WerkbankSeite werkbankSeite() const { return werkbankSeite_; }
    void setzeWerkbankSeite(WerkbankSeite seite);
    // Startet die Werkbank sauber auf der Startseite (Loadout-Hauptmenü) ohne offene Popups.
    void oeffneWerkbankFrisch();
    // Verarbeitet Esc innerhalb der Werkbank: gibt true zurück, wenn Esc intern abgefangen wurde
    // (z. B. UI wieder einblenden, Popover/Picker schließen oder zurück zum Loadout); false = Werkbank schließen.
    bool werkbankVerarbeiteEsc();
    int werkbankWechslerPlatz() const { return wechslerPlatz_; }
    void setzeWerkbankWechslerPlatz(int platz);
    void setzeWerkbankPopoverOffen(bool offen) { werkbankPopoverOffen_ = offen; }
    void setzeWerkbankAlleWerte(bool offen) { werkbankAlleWerteOffen_ = offen; }
    void setzeWerkbankAnhaenger(bool an) { werkbankAnhaengerModus_ = an; }
    // Grundgerüst 29.11.2026 (Testbilder): Kill-Serien-Auswahl für einen Platz aufklappen (-1 = zu).
    void setzeWerkbankKillserienAuswahl(int platz) { offenerKillstreakPlatz_ = platz; }
    bool werkbankAnhaengerModus() const { return werkbankAnhaengerModus_; }
    // Abwärtskompatibel für alte Aufrufer: 0 = Umbau, 1 = Loadout.
    void setzeWerkbankReiter(int reiter) { setzeWerkbankSeite(reiter == 1 ? WerkbankSeite::Loadout : WerkbankSeite::Umbau); }
    // Fortschritt-Menü: Level, Aufgaben, Tarnmuster und Statistik in drei Reitern. Es zeigt nur an.
    FortschrittMenueErgebnis zeichneFortschritt(const FortschrittMenueDaten& daten);
    // Reiter des Fortschritt-Menüs: 0 = Übersicht, 1 = Waffen, 2 = Statistik.
    void setzeFortschrittReiter(int reiter) { fortschrittReiter_ = reiter; }
    // Welche Waffe der Reiter „Waffen“ zeigt (WaffenKlasse als Zahl; -1 = die meistgespielte).
    void setzeFortschrittWaffe(int waffe) { fortschrittWaffe_ = waffe; }
    // Für Testbilder: den Mülleimer dieses gespeicherten Loadouts (0..4) scharf machen.
    void machLoeschenScharf(int platz);
    // Welcher Reiter gerade offen ist (0 = Umbau/Skins, 1 = Loadout/Wechsler).
    int werkbankReiter() const {
        return (werkbankSeite_ == WerkbankSeite::Umbau || werkbankSeite_ == WerkbankSeite::Skins) ? 0 : 1;
    }
    // Werte-Ansicht rechts in der Werkbank: false = Balken, true = Praxis-Zahlen.
    bool werkbankPraxis() const { return werkbankPraxis_; }
    void setzeWerkbankPraxis(bool an) { werkbankPraxis_ = an; }
    // Nur-Waffe-Ansicht in der Werkbank (Taste H): blendet alle UI-Elemente aus.
    bool werkbankUiAusgeblendet() const { return werkbankUiAusgeblendet_; }
    void setzeWerkbankUiAusgeblendet(bool aus) { werkbankUiAusgeblendet_ = aus; }

private:
    // Rückfrage mit zwei Knöpfen: 1 = ja, -1 = nein, 0 = noch offen.
    int zeichneFrage(const char* titel, const char* text, const char* ja, const char* nein);

    // Koop-Reiter: eine Zeile mit Server-Status (das Adressfeld und jeder Favorit haben eine).
    struct ServerZeile {
        ServerAbfrage abfrage;
        ServerStatus gezeigt;        // das letzte Ergebnis (bleibt stehen, während neu gefragt wird)
        double gefragtUm = -1000.0;
    };
    void aktualisiereServerZeile(ServerZeile& zeile, const std::string& adresse, int port, double jetzt, double fruehestens);
    ServerZeile koopServer_;
    std::array<ServerZeile, KOOP_FAVORITEN_MAX> koopFavorit_;
    double koopGeaendertUm_ = -1000.0; // wann die Adresse zuletzt getippt wurde
    char koopFavoritName_[32] = {};    // Name für den nächsten Favoriten (leer = die Adresse)

    bool bereit_ = false;
    float mass_ = 1.0f;
    float uiDeckkraft_ = 1.0f;
    bool uiInteraktiv_ = true;
    int hauptSeite_ = 0;           // Hauptmenü: 0 = Hauptliste, 1 = „Spielen“ (Solo, Koop, Schießstand, Sandkasten)
    int frage_ = 0;                // offene Rückfrage: 0 keine, 1 Spiel beenden, 2 zum Hauptmenü, 3 Runde beenden
    unsigned int ueberVorher_ = 0; // worüber die Maus im letzten Bild stand (für den Überfahr-Ton)
    MenueKlaenge klaenge_;
    // Einstellungen (M5d, Schritt 15)
    int einstReiter_ = 0;                // 0 = Steuerung, 1 = Bild, 2 = Ton, 3 = Anzeige
    int tasteWartet_ = -1;               // Aktion, die gerade auf eine neue Taste wartet (-1 = keine)
    int tasteWartetUeberspringen_ = 0;   // Bilder nach Klick auf den Knopf ignorieren (sonst fängt der Klick selbst)
    int konfliktZiel_ = -1;              // Aktion, die umbelegt werden soll
    int konfliktAndere_ = -1;            // Aktion, die diese Taste bisher hatte
    int konfliktCode_ = 0;               // die gewünschte neue Taste
    bool einstStandardFrage_ = false;    // Rückfrage „Auf Standard zurücksetzen?“
    bool bildBestaetigungOffen_ = false; // 15-Sekunden-Bestätigung nach Auflösungs-/Fensterwechsel
    double bildBestaetigungRest_ = 0.0;
    int bildVorherModus_ = 0;
    int bildVorherBreite_ = 0;
    int bildVorherHoehe_ = 0;
    int slot_ = 0; // in der Werkbank gewählter Slot
    WerkbankSeite werkbankSeite_ = WerkbankSeite::Loadout;
    int wechslerPlatz_ = 0;          // 0 = Primär, 1 = Sekundär, 2 = Spezial
    int wechslerKategorie_ = -1;     // aktive Kategorie-Pill im Waffen-Wechsler
    int wechslerAuswahlWaffe_ = -1;  // markierte Waffe im Waffen-Wechsler
    int aktiverLoadoutTab_ = 0;      // aktiver Preset-Tab 0..4 (LOADOUT 1..5)
    int offenerPerkPlatz_ = -1;      // -1 = zu, 0..2 = aufgeklappter Perk-Picker
    int offenerKillstreakPlatz_ = -1;// -1 = zu, 0..2 = aufgeklappter Kill-Serien-Picker
    bool werkbankPopoverOffen_ = false;
    bool werkbankAlleWerteOffen_ = false;
    int skinKategorieFilter_ = -1;   // View 4: -1 = Alle, 0..4 = SkinKategorie
    bool werkbankAnhaengerModus_ = false; // View 4: false = Tarnmuster, true = Anhänger
    std::string werkbankSkinAuswahlId_;
    bool werkbankPraxis_ = false;    // View 3: false = Werte-Balken, true = Praxis-Zahlen
    bool werkbankUiAusgeblendet_ = false; // Werkbank (Taste H): alle UI-Elemente ausblenden
    std::uint64_t zufallsBauZaehler_ = 1;
    // Gespeicherte Loadouts löschen: Der erste Klick auf den Mülleimer macht ihn scharf, der zweite löscht.
    int loeschenScharf_ = -1;         // welcher Platz (0..4) gerade scharf ist (-1 = keiner)
    double loeschenScharfSeit_ = 0.0; // seit wann (nach 3 s entschärft er sich)
    // Fortschritt-Menü: der offene Reiter und die im Reiter „Waffen“ gewählte Waffe.
    int fortschrittReiter_ = 0;
    int fortschrittWaffe_ = -1;
    int fortschrittTarnFilter_ = -1; // Fortschritt-Menü (Reiter Waffen): -1 = Alle, 0..4 = SkinKategorie
    // Auswertung (M5d, Schritt 16.5): Die Balken füllen sich, sobald sie erscheint.
    int auswertungBildZuletzt_ = -10;
    double auswertungStart_ = 0.0;
    std::array<int, 1 + WAFFEN_ANZAHL> auswertungLevel_{};       // zuletzt gezeigtes Level je Zeile
    std::array<double, 1 + WAFFEN_ANZAHL> auswertungAufstieg_{}; // wann die Zeile zuletzt ein Level gewonnen hat
    // M6: Konto- & Online-Raum-Eingaben
    int kontoReiter_ = 0; // 0 = Anmelden, 1 = Konto erstellen
    char kontoName_[24] = {};
    char kontoPasswort_[130] = {};
    char kontoPasswort2_[130] = {};
    char kontoApi_[256] = {}; // Server-Adresse (API) im Anmelde-Fenster
    std::string kontoLokalFehler_;
    char koopRaumCode_[8] = {};
    bool koopRaumPrivat_ = false;
    double koopRaeumeGefragtUm_ = -1000.0;
    char einstKontoName_[24] = {};
    std::string einstKontoNameZuletzt_;
    std::string einstKontoFehler_;
    int sandkastenWelle_ = 1;
    // Spieler-Profil
    int profilReiter_ = 0;          // 0 = Bild, 1 = Banner, 2 = Skin, 3 = Accessoires
    int profilSlot_ = 0;            // Accessoires: 0 = Kopf, 1 = Gesicht, 2 = Rücken
    bool profilVorschauAn_ = false; // ein gesperrtes Teil wird nur angesehen
    int profilVorschauArt_ = 0;     // ProfilArt als Zahl
    int profilVorschauSlot_ = 0;
    std::string profilVorschauId_;
};

} // namespace milly
