// Der Fortschritt des Spielers (M4b, PLAN.md Abschnitt 7 „Progression“):
// Spielerlevel, Waffenlevel, Freischaltungen, Tarnmuster als Herausforderungen,
// tägliche und wöchentliche Aufgaben und der Speicherstand.
//
// Alles hier läuft ohne Grafik im Spielkern (später rechnet es der Server auf dem NAS).
// Die Spielregeln selbst (Spiel, Waffen, Werte) wissen nichts von Schlössern: Gesperrt
// wird nur dort, wo ein Loadout ins Spiel kommt (wirksamesLoadout).
#pragma once

#include "kern/bau.h"
#include "kern/spielzustand.h"
#include "kern/werte.h"
#include "kern/zufall.h"

#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace milly {

// --- Kalender (für die täglichen und wöchentlichen Aufgaben) --------------------
// Ein Kalendertag als fortlaufende Zahl: Tage seit dem 1.1.1970. Die Uhr des PCs liest
// die Darstellung; der Kern bekommt nur diese Zahl (das Abspielen bleibt so gleich).
int tagNummer(int jahr, int monat, int tag);
// Der Montag der Woche, in der dieser Tag liegt (als Tag-Nummer).
int montagDerWoche(int tag);
// z. B. "21.11.2026"
std::string datumText(int tag);

// --- Speicherstand ---------------------------------------------------------------
struct AufgabeStand {
    AufgabenVorlage vorlage;
    int stand = 0;
    bool erledigt = false;
};

struct WaffenFortschritt {
    int xp = 0;
    std::vector<std::string> tarnFrei;               // durch Herausforderungen freigeschaltete Tarnmuster
    std::vector<std::pair<std::string, int>> tarnStand; // Fortschritt der laufenden Tarnmuster-Herausforderungen
    int kills = 0;                                   // nur zum Anzeigen
    // M5d, Schritt 16 (Statistik pro Waffe; alte Spielstände beginnen hier bei 0):
    int kopfKills = 0;             // Kills mit Kopfschuss
    int killsVorKopfzaehlung = 0;  // Kills aus der Zeit, bevor Kopfschuss-Kills je Waffe gezählt wurden (alte Spielstände)
    int schuesse = 0, treffer = 0; // für die Treffsicherheit (ohne Unterlauf-Waffe)
};

struct Statistik {
    int runden = 0, kills = 0, kopfschuesse = 0, besteWelle = 0;
    double spielzeit = 0.0; // Sekunden im Wellen-Modus
    int besteSerie = 0;     // die meisten Kills in Folge (M5a)
    std::array<int, MEDAILLEN_ANZAHL> medaillen{}; // wie oft jede Medaille (M5a)
    // M5d, Schritt 16 (Bestwerte; alte Spielstände beginnen hier bei 0):
    float laengsterTreffer = 0.0f; // weitester Treffer auf einen Gegner (Meter)
    int besteKills = 0;            // die meisten Kills in einer Runde
    // Spieler-Profil (30.11.2026; alte Spielstände beginnen hier bei 0, gezählt wird erst ab Einführung):
    std::array<int, GEGNER_TYPEN> bossSiege{}; // wie oft jeder Boss besiegt wurde (nur Boss-Typen werden gezählt)
    int besteHardcoreWelle = 0;                // beste erreichte Welle im Hardcore-Modus
    int wiederbelebungen = 0;                  // aufgehobene Mitspieler
};

struct Fortschritt {
    int spielerXp = 0;
    std::array<WaffenFortschritt, WAFFEN_ANZAHL> waffen;
    int aufgabenTag = -1;   // an diesem Tag wurden die täglichen Aufgaben gezogen
    int aufgabenWoche = -1; // Montag der Woche der wöchentlichen Aufgaben
    std::vector<AufgabeStand> taeglich, woechentlich;
    std::uint64_t saat = 1; // für das Ziehen der Aufgaben (jeder Spielstand zieht anders)
    Statistik statistik;
    // M5d, Schritt 16.3: frisch Freigeschaltetes, das der Spieler in der Werkbank noch nicht angesehen hat (Marke
    // „NEU“). Einträge wie "mp:holo" (Teil an einer Waffe), "perk:zaeh" oder "waffe:mp". Alte Spielstände haben
    // die Liste nicht: Dort ist nichts „neu“.
    std::vector<std::string> neu;
    // --- Trophäen-Anhänger (fehlen in alten Spielständen -> leer) ---
    std::vector<std::string> trophaeenFrei;                  // freigeschaltete Trophäen-Anhänger-IDs
    std::vector<std::pair<std::string, int>> trophaeenStand; // Fortschritt der Trophäen-Aufgaben

    const WaffenFortschritt& waffe(WaffenKlasse k) const { return waffen[static_cast<std::size_t>(k)]; }
    WaffenFortschritt& waffe(WaffenKlasse k) { return waffen[static_cast<std::size_t>(k)]; }
};

// --- Level ---------------------------------------------------------------------------
struct LevelStand {
    int level = 1;
    int xpImLevel = 0;      // XP seit Beginn dieses Levels
    int xpFuersLevel = 0;   // so viele XP braucht dieses Level bis zum nächsten (0 = höchstes Level)
    bool hoechstes = false;
};
LevelStand spielerLevel(const FortschrittWerte& w, int xp);
LevelStand waffenLevel(const FortschrittWerte& w, int xp);
int hoechstesSpielerLevel(const FortschrittWerte& w);
int hoechstesWaffenLevel(const FortschrittWerte& w);

// --- Was ist frei? -------------------------------------------------------------------
// Ohne fortschritt.toml (FortschrittWerte::geladen == false) ist immer alles frei.
bool teilFrei(const Werte& werte, const Fortschritt& f, WaffenKlasse klasse, const std::string& id);
// Warum ein Teil gesperrt ist, z. B. "ab Waffenlevel 7" (leer, wenn es frei ist).
std::string sperrGrund(const Werte& werte, const Fortschritt& f, WaffenKlasse klasse, const std::string& id);
// Ab welchem Waffenlevel ein Teil frei ist (1 = von Anfang an; 0 = nicht über das Waffenlevel).
int teilAbWaffenlevel(const Werte& werte, WaffenKlasse klasse, const std::string& id);
// Ab welchem Spielerlevel ein Teil (Anhänger oder Spielerlevel-Skin) frei ist (0 = nicht über das Spielerlevel).
int teilAbSpielerlevel(const Werte& werte, const std::string& id);
bool waffeFrei(const Werte& werte, const Fortschritt& f, WaffenKlasse klasse);
bool rauchFrei(const Werte& werte, const Fortschritt& f);
bool toedlichFrei(const Werte& werte, const Fortschritt& f, ToedlichArt art);
bool taktikFrei(const Werte& werte, const Fortschritt& f, TaktikArt art);
bool feldFrei(const Werte& werte, const Fortschritt& f, FeldAusruestungArt art);
// Grundgerüst 29.11.2026: Killserien werden über das Spielerlevel frei (fortschritt.toml, [spielerlevel]).
bool killstreakFrei(const Werte& werte, const Fortschritt& f, KillstreakArt art);
bool trophaeeFrei(const Werte& werte, const Fortschritt& f, const std::string& id);
std::string trophaeeSperrGrund(const Werte& werte, const Fortschritt& f, const std::string& id);
int perkPlaetze(const Werte& werte, const Fortschritt& f);
// Ist dieser Perk-Platz (0 = Tempo, 1 = Ausrüstung, 2 = Überleben) schon frei? (M5d, Schritt 16.4)
bool perkPlatzFrei(const Werte& werte, const Fortschritt& f, int platz);
bool perkFrei(const Werte& werte, const Fortschritt& f, const std::string& id);

// --- Trophäen (kern/fortschritt_trophaeen.cpp) ---------------------------------------
void bucheTrophaeen(Fortschritt& f, const Werte& werte, const FortschrittsEreignis& e,
                    std::vector<struct FortschrittsMeldung>& meldungen);

// --- Spieler-Profil (kern/fortschritt_profil.cpp, 30.11.2026) -----------------------------------------
// Skins, Accessoires, Profilbilder und Banner. Ob ein Teil frei ist, wird jedes Mal aus dem Spielstand
// berechnet (Level, Statistik, neue Zähler) und nirgends gespeichert: So zählt Erreichtes rückwirkend, und
// Client und Server können nicht auseinanderlaufen. Die leere id ist das Standard-Teil und immer frei.
const ProfilTeilWerte* findeProfilTeil(const Werte& werte, const std::string& id);
// Für das Netz: Teil dieser Art mit dieser Nummer (nullptr bei 0 = Standard oder unbekannt).
const ProfilTeilWerte* findeProfilTeilNr(const Werte& werte, ProfilArt art, int nr);
struct ProfilSperre {
    bool frei = true;
    ProfilBedingung bedingung = ProfilBedingung::Frei;
    int stand = 0, ziel = 0; // für den Fortschrittsbalken (stand ist auf ziel begrenzt)
    int gegner = -1;         // GegnerTyp als Zahl bei BossSieg
    int medaille = -1;       // Medaille als Zahl bei Medaille
};
ProfilSperre profilTeilStand(const Werte& werte, const Fortschritt& f, const std::string& id);
// Ohne fortschritt.toml ist alles frei; ein unbekanntes Teil ist nie frei.
bool profilTeilFrei(const Werte& werte, const Fortschritt& f, const std::string& id);
// Warum ein Teil gesperrt ist, z. B. "Spielerlevel 9 erreichen (4 / 9)" (leer, wenn es frei ist).
std::string profilSperrGrund(const Werte& werte, const Fortschritt& f, const std::string& id);
// Das Aussehen, mit dem gespielt wird: ohne unbekannte Teile, Teile im falschen Platz und – mit Spielstand –
// ohne gesperrte Teile (dafür jeweils das Standard-Teil). Mit f == nullptr (Sandkasten, „alles frei“) fallen
// nur unbekannte und falsch einsortierte Teile weg.
Aussehen wirksamesAussehen(const Aussehen& aussehen, const Werte& werte, const Fortschritt* f);
// Fürs Netz: Kennungen <-> feste Nummern (unbekannte Nummern werden zum Standard-Teil).
AussehenNetz aussehenZuNetz(const Werte& werte, const Aussehen& aussehen, int level);
Aussehen aussehenAusNetz(const Werte& werte, const AussehenNetz& netz);
std::string neuSchluesselProfil(const std::string& id); // "profil:kopf_baerenohren"
// Welche Profil-Teile gerade frei sind (ein Eintrag je Katalog-Teil, in dessen Reihenfolge). Vor und nach dem
// Buchen aufgerufen, zeigt der Vergleich, was neu dazugekommen ist.
std::vector<std::uint8_t> profilFreiListe(const Werte& werte, const Fortschritt& f);
// Setzt die Marke „NEU“ für alles, was seit `vorher` frei geworden ist (und meldet es, wenn gewünscht).
void bucheProfilNeu(Fortschritt& f, const Werte& werte, const std::vector<std::uint8_t>& vorher,
                    std::vector<struct FortschrittsMeldung>* meldungen);

// Das Loadout, mit dem gespielt wird: ohne gesperrte Teile, gesperrte Waffen (dann
// das Sturmgewehr), gesperrte Rauchgranate (dann Blend) und gesperrte Perks.
// Mit f == nullptr (Sandkasten) bleibt alles, wie es ist.
Loadout wirksamesLoadout(const Loadout& loadout, const Werte& werte, const Fortschritt* f);

// Erzeugt einen zufälligen, gültigen Bau für diese Waffe aus den aktuell freigeschalteten Teilen.
// Mit f == nullptr (Sandkasten) gelten alle Teile als frei; ist die Waffe selbst gesperrt, kommt ein leerer Bau zurück.
// leerAnteil (0..1): Wahrscheinlichkeit, einen Slot zur Abwechslung leer zu lassen.
Bau erzeugeZufallsBau(const Werte& werte, WaffenKlasse klasse, const Fortschritt* f, Zufall& zufall,
                      bool mitKosmetik = true, float leerAnteil = 0.22f);

// --- Buchen ------------------------------------------------------------------------
struct FortschrittsMeldung {
    enum class Art : std::uint8_t { SpielerLevel, WaffenLevel, Aufgabe, Tarnmuster, Trophaee, Profil };
    Art art = Art::SpielerLevel;
    std::string text; // fertig zum Anzeigen, z. B. "MP5 Level 4 – neu: Holo-Visier"
    int waffe = -1;   // WaffenKlasse als Zahl (Waffenlevel, Tarnmuster)
    int level = 0;
    int xp = 0;       // XP einer erledigten Aufgabe
};

// Bucht ein Ereignis aus dem Spiel: XP, Level, Tarnmuster, Aufgaben, Statistik.
// Liefert, was dabei neu passiert ist (Levelaufstieg, Aufgabe erledigt ...).
std::vector<FortschrittsMeldung> bucheEreignis(Fortschritt& f, const Werte& werte, const FortschrittsEreignis& e);
// Am Ende einer Runde (oder beim Beenden mitten in der Runde).
void bucheRundenEnde(Fortschritt& f, int welle, float sekunden);
// Dasselbe mit den Zählern der Runde (M5d, Schritt 16): Bestwerte, Schüsse und Treffer je Waffe.
void bucheRundenEnde(Fortschritt& f, int welle, float sekunden, const AnzeigeZustand& runde);
// Dasselbe und zusätzlich die Marke „NEU“ für Profil-Teile, die durch das Rundenende frei wurden (Runden,
// Spielzeit, beste Welle). Das echte Spiel und der Server nehmen diese Fassung.
void bucheRundenEnde(Fortschritt& f, const Werte& werte, int welle, float sekunden, const AnzeigeZustand& runde);

// --- Marke „NEU“ (M5d, Schritt 16.3) -------------------------------------------------------
std::string neuSchluessel(WaffenKlasse klasse, const std::string& teil); // "mp:holo"
std::string neuSchluesselPerk(const std::string& id);                    // "perk:zaeh"
std::string neuSchluesselWaffe(WaffenKlasse klasse);                     // "waffe:mp"
bool istNeu(const Fortschritt& f, const std::string& schluessel);
// Der Spieler hat es angesehen: Die Marke verschwindet. Liefert true, wenn sich etwas geändert hat.
bool nimmNeu(Fortschritt& f, const std::string& schluessel);

// --- „Fast geschafft!“ (M5d, Schritt 16.5) ---------------------------------------------------
// Die Ziele, denen der Spieler am nächsten ist: nächstes Spielerlevel, nächstes Waffenlevel, laufende
// Tarnmuster und offene Aufgaben. Sortiert: das nächste zuerst.
struct NaechstesZiel {
    enum class Art : std::uint8_t { SpielerLevel, WaffenLevel, Tarnmuster, Aufgabe };
    Art art = Art::SpielerLevel;
    int waffe = -1;      // WaffenKlasse als Zahl (Waffenlevel, Tarnmuster)
    int fehlt = 0;       // so viel fehlt noch (XP, Kills, Kopfschüsse ...)
    float anteil = 0.0f; // 0 bis 1: wie weit das Ziel schon geschafft ist
    std::string text;    // fertig zum Anzeigen, z. B. „Nur noch 4 Kopfschüsse bis Tigerstreifen (M4A1)“
};
std::vector<NaechstesZiel> naechsteZiele(const Fortschritt& f, const Werte& werte, std::size_t anzahl = 3);

// Zieht neue tägliche bzw. wöchentliche Aufgaben, wenn seit dem letzten Mal ein neuer
// Tag bzw. eine neue Woche begonnen hat. Liefert true, wenn etwas neu gezogen wurde.
bool aktualisiereAufgaben(Fortschritt& f, const Werte& werte, int heute);
// z. B. "40 Kills mit MP5"
std::string aufgabenText(const AufgabeStand& a, const Werte& werte);
// XP für eine erledigte Aufgabe.
int aufgabenXp(const AufgabeStand& a, const Werte& werte, bool woechentlich);

// --- Datei ---------------------------------------------------------------------------
std::string alsText(const Fortschritt& f);
// false bei kaputtem Text (dann bleibt *f unverändert).
bool fortschrittAusText(const std::string& text, Fortschritt* f, std::string* fehler);

struct LadeErgebnis {
    Fortschritt fortschritt;
    bool neu = false;          // es gab noch keinen Spielstand
    bool ausSicherung = false; // der Spielstand war kaputt, geladen wurde die Sicherung
    bool hauptKaputt = false;  // die Datei ist kaputt; beim Speichern wird sie beiseitegelegt, nicht zur Sicherung
    std::string meldung;       // für das Protokoll und die Einblendung
};
// Liest den Spielstand. Ist er kaputt, wird die Sicherung gelesen; ist auch die kaputt,
// beginnt ein neuer Fortschritt (die kaputten Dateien bleiben erhalten).
LadeErgebnis ladeFortschritt(const std::string& datei);
// Schreibt erst in eine Zwischendatei und ersetzt dann den Spielstand; die vorige Fassung
// wird zur Sicherung (DATEI.sicherung). War der Spielstand kaputt (hauptKaputt), wird er
// stattdessen als DATEI.kaputt beiseitegelegt, damit die gute Sicherung nicht verloren geht.
bool speichereFortschritt(const Fortschritt& f, const std::string& datei, bool* hauptKaputt, std::string* fehler);
std::string sicherungVon(const std::string& datei);
std::string kaputtVon(const std::string& datei);

} // namespace milly
