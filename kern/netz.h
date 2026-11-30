// Netzwerk-Protokoll & ENet-Schicht für den Koop-Multiplayer (M6-Einschub).
// Läuft ohne Grafik unter Windows und Linux (milly_server und milly).
#pragma once

#include "kern/bau.h"
#include "kern/eingabe.h"
#include "kern/ereignis.h"
#include "kern/spielzustand.h"

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace milly {

// v3 (M5d, Schritt 14): Die Lobby schickt das ganze Loadout jedes Spielers mit (3D-Lobby), und der Server
// beantwortet eine Status-Abfrage, ohne einen Platz zu vergeben.
// v4 (M5d, Schritt 16): Zähler im Snapshot, Perk-Plätze.
// v5 (M6): Konten/Einmal-Ticket, mehrere parallele Solo-/Koop-Räume, Online-Solo-Pause, autoritärer Fortschritt-Sync.
// v6: M249 (LMG), M32 GL (Granatwerfer), Perk „Waffenmeister“ (3. Waffenplatz), 7 Waffen-Zähler im Snapshot.
// v7: SKS (DMR), AS VAL (gedämpftes Sturmgewehr), 9 Waffen-Zähler im Snapshot.
// v8: 6 neue Waffen (15 Waffen-Zähler im Snapshot), Schildträger (4-Bit-GegnerTyp + Sichtfenster-/Schild-Status im 23-Byte-Gegnerblock),
//     Wellenrisiko, Koop-Aufheb-Schutz, Vorlagen/Retter & Auszeichnungs-Zähler (kompakte Mitspieler-Packung).
// v9: Mega-Update: RPG-7 (16 Waffen), Tödlich/Taktik/Feld-Ausrüstung, Spezial-Wellen, Mini-Aufträge (HVT/Nachschub),
//     Seltene Beute & Leih-Waffen, Killstreaks (UAV/Mörser/Overdrive), Ping-System, Downed-Pistole, Hardcore-Modus,
//     SpielerZustand-Quantisierung spart 37 B für MTU < 1350 B.
// v10: Ausgerüstetes Messer (Slot 4 / Flag-Bit & Stichart), Leihwaffen-Sync (Platz+Saat für Spieler & Mitspieler),
//      Rückstoß-Sync (Gier/Neigung), eigener Overdrive-Timer, Sub-Tick Lag-Compensation (zielTaktFrac).
// v11: Kommandant VEX (kompakter VexZustand, Boss-Stromausfall-Rest, 2-Wellen-Buffs ohne Mehrkosten bei Inaktivität).
// v12: Koop bis 10 Spieler (MAX_KOOP_SPIELER = 10), 16-Bit-Masken (risikoStimmenMaske, benutztMaske),
//      4-Bit-Sentry-Zielindizes, bis zu 10 Pings / 24 Welt-Objekte, kompakte Mitspieler-Packung (Ort16/Varint), 160 ENet-Peers.
// v13: Mini-Boss-HP & maxGesundheit in 1-HP-u16 (Juggernaut/Pyromane/Phantom/Techniker bis 65535 HP, +2 B nur für Mini-Bosse),
//      VEX-Schild & schildMax in 1-HP-u16 (bis 65535 HP für 10-Spieler-Koop ohne 6500-Cap).
// v14 (Grundgerüst 29.11.2026): 3 neue Feld-Ausrüstungen & 5 neue Killserien: Feldart 3 Bit (flags3), Killserie-Zähler
//      als Varint (> 255), je Feature-Gruppe ein bedingter Block im eigenen Spieler (0 Extra-Bytes ohne Wirkung),
//      2 Bit je Gruppe im Mitspieler (+1 B), Welt-Block im eigenen Paket FeldKsWelt (nur wenn nicht leer; Snapshot-Bit 5
//      der Phase sagt, ob es ihn gibt).
// v15 (Spieler-Profil, 30.11.2026): Aussehen jedes Spielers (Skin, Accessoires, Profilbild, Banner, Level; 7 Bytes als
//      feste Nummern) im Hallo und je Spieler im LobbyZustand (statt des reservierten Bytes), neues Paket AussehenUpdate.
//      Der Snapshot bleibt unverändert: Das Aussehen der Mitspieler kommt in der Runde aus dem letzten LobbyZustand.
// v16 (30.11.2026): 33 Medaillen (statt 10), sparsam codiert im Snapshot (nur Einträge > 0 als u8-ID + u16-Anzahl).
inline constexpr std::uint32_t NETZ_PROTOKOLL_VERSION = 16;
inline constexpr std::uint16_t NETZ_STANDARD_PORT = 27015;
inline constexpr int NETZ_KANAL_ZUVERLAESSIG = 0;
inline constexpr int NETZ_KANAL_SCHNELL = 1;
inline constexpr int NETZ_KANAL_ANZAHL = 2;

enum class PaketArt : std::uint8_t {
    Hallo = 1,
    LoadoutUpdate = 2,
    LobbyAktion = 3,
    ClientEingabe = 4,
    StatusAnfrage = 5, // „Wer ist da?“ ohne Beitritt (M5d): Der Server antwortet mit StatusAntwort
    AussehenUpdate = 6, // v15: neues Aussehen (Skin, Accessoires, Bild, Banner); der Server prüft und verteilt es

    Willkommen = 10,
    LobbyZustand = 11,
    RundeStart = 12,
    Snapshot = 13,
    EreignisPaket = 14,
    StatusAntwort = 15,
    FortschrittSync = 16, // M6: autoritärer Server-Spielstand + Meldungen an den Spieler
    FeldKsWelt = 17,      // v14: Stationen, Napalm, Spieler-Sentries, Drohnen … (unzuverlässig, nur wenn nicht leer)

    // Selbst-Updater (M5d, Schritt 17): eigenes, festes Format, unabhängig von NETZ_PROTOKOLL_VERSION
    // (kern/update.h). Diese vier Nummern dürfen sich nie ändern, sonst finden alte Spiele kein Update mehr.
    UpdateInfoAnfrage = 20,
    UpdateStueckAnfrage = 21,
    UpdateInfo = 30,
    UpdateStueck = 31,
};

struct PaketHallo {
    std::uint32_t version = NETZ_PROTOKOLL_VERSION;
    std::string name;
    std::string loadoutText;
    std::string ticket; // M6: 64-Hex Einmal-Ticket aus der HTTPS-API (leer bei lokalem Server ohne Konten)
    // v15: das gewünschte Aussehen (der Server prüft es bei Konten gegen den Spielstand). Fehlt der Block (hatAussehen
    // == false), nimmt der Server bei Konten das gespeicherte Aussehen, sonst den Standard.
    bool hatAussehen = false;
    AussehenNetz aussehen;
};

struct PaketLobbyAktion {
    bool bereit = false;
    bool starten = false;
    bool zurueckZurLobby = false;
    bool pauseSetzen = false;    // M6: im Online-Solo-Raum die Runde pausieren / fortsetzen
    bool pausiert = false;
    bool rundeBeenden = false;   // M6: „Runde beenden“ -> Server bucht & speichert sofort
    bool hardcoreSetzen = false; // v9: Hardcore-Modus in der Lobby umschalten (Host / Platz 0)
    bool hardcore = false;
};

struct ClientEingabeEintrag {
    std::uint32_t seq = 0;
    std::uint32_t zielTakt = 0; // gesehener Server-Takt (Lag-Compensation)
    Eingabe eingabe;
    std::uint8_t zielTaktFrac = 0; // v10: Sub-Tick-Anteil (0..255) zwischen zielTakt und zielTakt+1
};

struct PaketClientEingabe {
    std::uint32_t seq = 0;
    std::uint32_t zielTakt = 0; // letzter gesehener Server-Takt (Lag-Compensation)
    std::uint8_t zielTaktFrac = 0; // v10: Sub-Tick-Anteil (0..255) zwischen zielTakt und zielTakt+1
    Eingabe eingabe;
    // Bis zu 3 ältere Eingaben zur Redundanz gegen UDP-Paketverlust (0 % verlorene Schüsse).
    std::vector<ClientEingabeEintrag> verlauf;
    // Optionales Zuschauer-Ziel (Mitspieler-Platz 0..9; -1 = nicht im Zuschauermodus).
    std::int8_t zuschauerPlatz = -1;
};

struct PaketWillkommen {
    bool angenommen = false;
    std::int8_t eigenerPlatz = -1;
    bool allesFrei = false;
    bool istSolo = false;
    bool mitKonto = false;
    bool raumPrivat = false;
    std::string raumCode;
    std::string grund;
};

struct LobbySpielerInfo {
    bool belegt = false;
    std::string name;
    std::uint8_t primaerWaffe = 0;
    bool bereit = false;
    std::uint16_t pingMs = 0;
    std::string loadoutText; // das ganze Loadout (für die Figuren in der 3D-Lobby, M5d)
    AussehenNetz aussehen;   // v15: Skin, Accessoires, Profilbild, Banner und Level (vom Server geprüft)
};

// Antwort auf die Status-Abfrage: so sieht es auf dem Server gerade aus.
struct PaketStatusAntwort {
    std::uint32_t version = NETZ_PROTOKOLL_VERSION;
    std::uint8_t spieler = 0;
    std::uint8_t maxSpieler = MAX_KOOP_SPIELER;
    bool imSpiel = false;
    bool allesFrei = false;
    std::uint16_t welle = 0;
    bool kontoPflicht = false;
    std::uint8_t aktiveRaeume = 0;
};

struct PaketLobbyZustand {
    bool imSpiel = false;
    bool allesFrei = false;
    bool raumPrivat = false;
    bool hardcore = false; // v9: Hardcore-Modus der Lobby
    std::string raumCode;
    std::array<LobbySpielerInfo, MAX_KOOP_SPIELER> spieler{};
};

struct PaketRundeStart {
    std::uint64_t saat = 1;
    bool allesFrei = false;
    std::int8_t eigenerPlatz = 0;
    bool istSolo = false;
    bool hardcore = false; // v9: Hardcore-Modus der gestarteten Runde
};

// M6: Autoritärer Spielstand & Meldungen vom Server (nur lesend auf dem Client).
struct PaketFortschrittSync {
    std::string fortschrittText;
    std::vector<std::string> meldungen;
    bool rundeBeendet = false;
};

struct PaketSnapshot {
    std::uint32_t serverTakt = 0;
    std::uint32_t bestaetigteSeq = 0;
    WellenZustand wellen;
    SpielerZustand spieler;
    // Im Paket reisen nur die Waffenplätze. `waffe` (in der Hand) und `ruhendeWaffe` (weggesteckt) füllt
    // entpackeSnapshot daraus: Platz `aktiveWaffe` und der Platz danach. Was der Absender hier einträgt, zählt nicht.
    WaffenZustand waffe;
    WaffenZustand ruhendeWaffe;
    std::array<WaffenZustand, ZUSTAND_WAFFEN_PLAETZE> waffenPlaetze{};
    int waffenAnzahl = 2;
    int aktiveWaffe = 0;
    int kills = 0, kopfschuesse = 0, xpGesamt = 0, serie = 0, besteSerie = 0;
    std::array<int, MEDAILLEN_ANZAHL> medaillen{};
    // M5d, Schritt 16 (Protokoll v4): Zähler für Auswertung und Statistik
    float laengsterTreffer = 0.0f, schaden = 0.0f;
    int wiederbelebungen = 0; // so oft hat dieser Spieler einen Mitspieler aufgehoben
    // --- koop-wellen-dev (Protokoll v8): Teamplay & Rundenende-Auszeichnungen ---
    int vorlagen = 0, retterKills = 0, explosionsKills = 0, spezialistenKills = 0, erlittenerSchaden = 0;
    std::array<WaffenZaehler, WAFFEN_ZAEHLER> waffenZaehler{};
    float blendung = 0.0f, pfeifen = 0.0f;
    std::vector<MitspielerZustand> mitspieler;
    // Lebende Gegner mit ihrem festen Platz in SpielZustand::soldaten.
    struct GegnerEintrag {
        std::uint16_t index = 0;
        SoldatZustand zustand;
    };
    std::vector<GegnerEintrag> gegner;
    std::vector<Granate> granaten;
    std::vector<Rauchwolke> rauch;
    std::uint32_t faesserStehenMaske = 0; // Bit i = Fass i steht
    std::vector<Beute> beute;
    std::vector<FliegenderHelm> helme;
    // --- Mega-Update (v9) ---
    std::vector<Feuerfeld> feuerfelder;
    std::vector<WeltObjekt> weltObjekte;
    std::vector<WeltPing> pings;
    std::vector<MoerserZiel> moerserZiele;
    std::vector<SentryZustand> sentries; // Phase 1 Boss: aktive Sentry Guns (nur wenn !empty)
    VexZustand vex;                      // Phase 2 BIG BOSS: Kommandant VEX (nur wenn vex.aktiv)
    ZuschauerZustand zuschauer;          // nur gesetzt, wenn Empfänger ausgeblutet zuschaut
    bool hatFeldKs = false;              // v14: Es gibt gerade einen FeldKsWelt-Block (kommt im Paket FeldKsWelt)
};

// v14 (Grundgerüst 29.11.2026): welt-weiter Zustand der neuen Feld-Ausrüstungen & Killserien. Eigenes Paket, damit der
// Snapshot unter der 1.350-B-MTU bleibt; je Gruppe ein bedingter Block (Packen in kern/spiel_feld_neu.cpp, spiel_ks_*.cpp).
struct PaketFeldKsWelt {
    std::uint32_t serverTakt = 0;
    FeldKsWelt welt;
};

struct PaketEreignis {
    std::uint32_t serverTakt = 0;
    std::vector<Ereignis> ereignisse;
    std::vector<Leuchtspur> spuren;
    std::vector<KillMeldung> killFeed;
    std::vector<XpMeldung> xp;
    std::vector<Auszeichnung> auszeichnungen;
    std::vector<SchadenRichtung> schaden;
    std::vector<SchadenRichtung> entdeckt;
    std::vector<FortschrittsEreignis> fortschritt;
    bool trefferMarke = false, trefferKill = false, trefferKopf = false, trefferPanzer = false;
    float schadenBlitz = 0.0f;
};

// Serialisierung (mit Längen- und Grenzen-Prüfung).
std::vector<std::uint8_t> packeHallo(const PaketHallo& p);
bool entpackeHallo(const std::uint8_t* daten, std::size_t groesse, PaketHallo& p);

std::vector<std::uint8_t> packeLoadoutUpdate(const std::string& loadoutText);
bool entpackeLoadoutUpdate(const std::uint8_t* daten, std::size_t groesse, std::string& loadoutText);

std::vector<std::uint8_t> packeAussehenUpdate(const AussehenNetz& aussehen);
bool entpackeAussehenUpdate(const std::uint8_t* daten, std::size_t groesse, AussehenNetz& aussehen);

std::vector<std::uint8_t> packeLobbyAktion(const PaketLobbyAktion& p);
bool entpackeLobbyAktion(const std::uint8_t* daten, std::size_t groesse, PaketLobbyAktion& p);

std::vector<std::uint8_t> packeClientEingabe(const PaketClientEingabe& p);
bool entpackeClientEingabe(const std::uint8_t* daten, std::size_t groesse, PaketClientEingabe& p);

std::vector<std::uint8_t> packeWillkommen(const PaketWillkommen& p);
bool entpackeWillkommen(const std::uint8_t* daten, std::size_t groesse, PaketWillkommen& p);

std::vector<std::uint8_t> packeLobbyZustand(const PaketLobbyZustand& p);
bool entpackeLobbyZustand(const std::uint8_t* daten, std::size_t groesse, PaketLobbyZustand& p);

std::vector<std::uint8_t> packeStatusAnfrage();
bool entpackeStatusAnfrage(const std::uint8_t* daten, std::size_t groesse);
std::vector<std::uint8_t> packeStatusAntwort(const PaketStatusAntwort& p);
bool entpackeStatusAntwort(const std::uint8_t* daten, std::size_t groesse, PaketStatusAntwort& p);

std::vector<std::uint8_t> packeRundeStart(const PaketRundeStart& p);
bool entpackeRundeStart(const std::uint8_t* daten, std::size_t groesse, PaketRundeStart& p);

std::vector<std::uint8_t> packeSnapshot(const PaketSnapshot& p);
bool entpackeSnapshot(const std::uint8_t* daten, std::size_t groesse, PaketSnapshot& p);

std::vector<std::uint8_t> packeFeldKsWelt(const PaketFeldKsWelt& p);
bool entpackeFeldKsWelt(const std::uint8_t* daten, std::size_t groesse, PaketFeldKsWelt& p);
std::vector<std::uint8_t> packeEreignis(const PaketEreignis& p);
bool entpackeEreignis(const std::uint8_t* daten, std::size_t groesse, PaketEreignis& p);

std::vector<std::uint8_t> packeFortschrittSync(const PaketFortschrittSync& p);
bool entpackeFortschrittSync(const std::uint8_t* daten, std::size_t groesse, PaketFortschrittSync& p);

// Initialisiert ENet einmalig (referenzgezählt, sicher für Tests und Programm).
bool netzInitialisiere();
void netzBeende();

// --- ENet-Client -------------------------------------------------------------
class NetzClient {
public:
    NetzClient();
    ~NetzClient();
    NetzClient(const NetzClient&) = delete;
    NetzClient& operator=(const NetzClient&) = delete;

    bool verbinde(const std::string& adresse, std::uint16_t port, std::string* fehler = nullptr);
    void trenne();

    enum class Status { Getrennt, Verbindet, Verbunden };
    Status status() const { return status_; }
    int pingMs() const;

    struct Nachricht {
        enum class Art { Verbunden, Getrennt, Paket } art = Art::Paket;
        PaketArt paketArt = PaketArt::Hallo;
        std::vector<std::uint8_t> daten;
    };
    // Liest alle anstehenden ENet-Ereignisse aus (nicht blockierend).
    void aktualisiere(std::vector<Nachricht>& ausgabe);
    // Wartet bis zu warteMs Millisekunden auf das erste Ereignis (für den Updater, der in einem eigenen Thread läuft).
    void aktualisiereMitWartezeit(std::vector<Nachricht>& ausgabe, int warteMs);
    bool sende(const std::vector<std::uint8_t>& daten, bool zuverlaessig);

private:
    struct Innen;
    std::unique_ptr<Innen> innen_;
    Status status_ = Status::Getrennt;
};

// --- ENet-Server -------------------------------------------------------------
class NetzServer {
public:
    NetzServer();
    ~NetzServer();
    NetzServer(const NetzServer&) = delete;
    NetzServer& operator=(const NetzServer&) = delete;

    bool starte(std::uint16_t port, std::string* fehler = nullptr);
    void stoppe();
    bool laeuft() const;
    std::uint16_t port() const { return port_; }

    struct Nachricht {
        enum class Art { Verbunden, Getrennt, Paket } art = Art::Paket;
        int clientId = -1; // stabile Verbindungs-ID
        PaketArt paketArt = PaketArt::Hallo;
        std::vector<std::uint8_t> daten;
    };
    void aktualisiere(std::vector<Nachricht>& ausgabe);
    // Wartet bis zu warteMs Millisekunden im Kernel-poll auf Pakete (für niedrigen Ping ohne CPU-Last).
    void aktualisiereMitWartezeit(std::vector<Nachricht>& ausgabe, int warteMs);
    bool sendeAn(int clientId, const std::vector<std::uint8_t>& daten, bool zuverlaessig);
    void flushe();
    void trenneClient(int clientId);
    int pingMs(int clientId) const;

private:
    struct Innen;
    std::unique_ptr<Innen> innen_;
    std::uint16_t port_ = 0;
};

inline constexpr int MAX_KOOP_RAEUME = 12;

// Ein offener Online-Raum, wie ihn die Raumliste zeigt (Server: KoopServer::offeneRaeume, Spiel: Koop-Reiter).
struct OffenerRaumInfo {
    std::string code;
    std::string hostName;
    int spieler = 0;
    int maxSpieler = MAX_KOOP_SPIELER;
    bool imSpiel = false;
    int welle = 0;
    bool hardcore = false;
};

// --- Status-Abfrage ohne Beitritt (M5d, Schritt 14.5) --------------------------
// Was der Koop-Reiter im Hauptmenü über einen Server zeigt.
struct ServerStatus {
    enum class Lage : std::uint8_t {
        Unbekannt,       // noch nie gefragt
        Fragt,           // die Abfrage läuft
        Erreichbar,      // der Server hat geantwortet
        NichtErreichbar, // keine Antwort in 3 s, oder die Adresse gibt es nicht
    };
    Lage lage = Lage::Unbekannt;
    bool fertig = false;  // die Abfrage ist zu Ende (das Ergebnis ändert sich nicht mehr)
    bool angaben = false; // der Server hat Spielerzahl und Stand genannt (ältere Server tun das nicht)
    int pingMs = 0;       // Dauer des Verbindungsaufbaus: einmal hin und zurück
    std::uint32_t version = 0;
    int spieler = 0, maxSpieler = 0;
    bool imSpiel = false, allesFrei = false;
    int welle = 0;
    std::string fehler;   // bei „nicht erreichbar“: der Grund in einem Satz
};

// Fragt einen Server im Hintergrund (eigener Thread) und blockiert den Aufrufer nie, auch nicht, wenn die
// Adresse erst nachgeschlagen werden muss oder der Server schweigt.
class ServerAbfrage {
public:
    ServerAbfrage();
    ~ServerAbfrage();
    ServerAbfrage(const ServerAbfrage&) = delete;
    ServerAbfrage& operator=(const ServerAbfrage&) = delete;

    // Startet eine neue Abfrage; eine noch laufende wird fallen gelassen.
    void starte(const std::string& adresse, std::uint16_t port);
    // Der Stand der laufenden bzw. letzten Abfrage.
    ServerStatus status() const;
    const std::string& adresse() const { return adresse_; }
    std::uint16_t port() const { return port_; }

    struct Gemeinsam;

private:
    std::shared_ptr<Gemeinsam> gemeinsam_;
    std::string adresse_;
    std::uint16_t port_ = 0;
};

} // namespace milly
