// Selbst-Updater (M5d, Schritt 17; Ammar, 24.11.2026): Das Spiel der Freunde holt neue Dateien vom Koop-Server
// (derselbe UDP-Port wie das Spiel) und spielt sie ein. Jedes Update trägt eine digitale Signatur (kern/signatur.h).
//
// So ist es aufgebaut:
//   - Ein „Paket“ ist der Spielordner, wie ihn Freunde bekommen. In `paket\manifest.txt` steht die Liste aller
//     Dateien mit Prüfsumme und Größe, dazu der „Stand“ (eine Zahl, die mit jeder Veröffentlichung wächst).
//     `paket\manifest.sig` ist die Signatur dieser Liste, `paket\quelle.toml` nennt den Server.
//   - Der Server bekommt genau so einen Ordner (`milly_server --koop --update ORDNER`) und gibt daraus Stücke heraus.
//   - Das Spiel fragt beim Start nach dem Stand. Ist der des Servers neuer, lädt es Liste und Signatur, prüft die
//     Signatur, vergleicht die eigenen Dateien mit der Liste und lädt nur, was sich geändert hat, in einen
//     Wartebereich (`paket\neu`). Jede geladene Datei wird gegen ihre Prüfsumme geprüft.
//   - Erst wenn alles da und geprüft ist, wird eingespielt: alte Dateien wandern nach `paket\alt`, neue an ihren
//     Platz. Geht dabei etwas schief, wird zurückgetauscht. Ein abgebrochenes Laden ändert am Spiel nichts.
//   - Nie angefasst werden: einstellungen.toml, bauten.toml, spielstand*.toml, ergebnisse\ und paket\ selbst.
//
// Der Austausch mit dem Server hat ein eigenes, festes Format (UPDATE_FORMAT) und hängt nicht von
// NETZ_PROTOKOLL_VERSION ab: Er muss ja gerade dann klappen, wenn Spiel und Server verschieden alt sind.
#pragma once

#include "kern/netz.h"
#include "kern/sha256.h"
#include "kern/signatur.h"

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

namespace milly {

inline constexpr std::uint32_t UPDATE_FORMAT = 1;
inline constexpr std::uint32_t UPDATE_INDEX_MANIFEST = 0xFFFFFFFFu;
inline constexpr std::uint32_t UPDATE_INDEX_SIGNATUR = 0xFFFFFFFEu;
inline constexpr std::uint32_t UPDATE_STUECK_MAX = 48 * 1024;      // Bytes je Stück
inline constexpr std::size_t UPDATE_MANIFEST_MAX = 2 * 1024 * 1024; // so groß darf die Liste höchstens sein
inline constexpr std::size_t UPDATE_DATEIEN_MAX = 8000;

struct UpdateDatei {
    std::string pfad; // relativ zum Spielordner, mit „/“
    Sha256Wert summe{};
    std::uint64_t groesse = 0;
};

struct UpdateManifest {
    std::uint64_t stand = 0;  // wächst mit jeder Veröffentlichung (JJJJMMTThhmm)
    std::string version;      // Text für die Anzeige, z. B. „24.11.2026 15:30“
    std::vector<UpdateDatei> dateien;
};

// Darf diese Datei per Update geschrieben werden? Nein bei allem, was aus dem Spielordner herausführt
// (.., Laufwerk, \), bei fremden Zeichen und bei den Dateien des Spielers.
bool updatePfadErlaubt(const std::string& pfad);

std::string schreibeManifest(const UpdateManifest& m);
bool leseManifest(const std::string& text, UpdateManifest& m, std::string* fehler = nullptr);

// Sammelt alle Dateien eines Paket-Ordners (ohne paket\, ergebnisse\, Spieler-Dateien und die Laufzeit-DLLs
// im Hauptordner) zu einer Liste.
bool erzeugeManifest(const std::string& wurzel, std::uint64_t stand, const std::string& version, UpdateManifest& m,
                     std::string* fehler = nullptr);

// Ganze Datei lesen bzw. schreiben (Hilfen, auch für Werkzeuge und Tests).
bool leseDatei(const std::string& pfad, std::vector<std::uint8_t>& daten, std::size_t hoechstens = 64 * 1024 * 1024);
bool schreibeDatei(const std::string& pfad, const void* daten, std::size_t laenge);

// Was im Paket über sich selbst steht (0 / leer, wenn der Ordner kein Paket ist).
struct PaketInfo {
    bool istPaket = false;
    std::uint64_t stand = 0;
    std::string version;
    std::string server;      // aus paket\quelle.toml
    std::uint16_t port = NETZ_STANDARD_PORT;
};
PaketInfo lesePaketInfo(const std::string& wurzel);

// --- Server -------------------------------------------------------------------------------------
class UpdateQuelle {
public:
    // Liest paket\manifest.txt und paket\manifest.sig und prüft, dass jede Datei der Liste da ist und ihre
    // Prüfsumme stimmt (ein unvollständig hochgeladenes Update wird so gar nicht erst angeboten).
    bool lade(const std::string& ordner, std::string* fehler = nullptr);
    bool bereit() const { return bereit_; }
    const UpdateManifest& manifest() const { return manifest_; }
    const std::vector<std::uint8_t>& manifestBytes() const { return manifestBytes_; }
    const std::vector<std::uint8_t>& signaturBytes() const { return signaturBytes_; }
    // Liest ein Stück (index wie in der Liste, oder UPDATE_INDEX_MANIFEST / UPDATE_INDEX_SIGNATUR).
    bool liesStueck(std::uint32_t index, std::uint64_t versatz, std::uint32_t laenge, std::vector<std::uint8_t>& aus) const;

private:
    bool bereit_ = false;
    std::string ordner_;
    UpdateManifest manifest_;
    std::vector<std::uint8_t> manifestBytes_, signaturBytes_;
};

// Beantwortet eine Update-Nachricht. Liefert true, wenn msg eine war (auch ohne Quelle: Dann lautet die Antwort
// „hier gibt es keine Updates“).
bool beantworteUpdateAnfrage(NetzServer& netz, const NetzServer::Nachricht& msg, const UpdateQuelle* quelle);

// --- Pakete (festes Format) -----------------------------------------------------------------------
struct PaketUpdateInfo {
    bool vorhanden = false;
    std::uint64_t stand = 0;
    std::string version;
    std::uint32_t manifestGroesse = 0, signaturGroesse = 0, dateiAnzahl = 0;
};
struct PaketUpdateStueckAnfrage {
    std::uint64_t stand = 0;
    std::uint32_t index = 0;
    std::uint64_t versatz = 0;
    std::uint32_t laenge = 0;
};
struct PaketUpdateStueck {
    std::uint64_t stand = 0;
    std::uint32_t index = 0;
    std::uint64_t versatz = 0;
    bool ok = false;
    std::vector<std::uint8_t> daten;
};
std::vector<std::uint8_t> packeUpdateInfoAnfrage();
bool entpackeUpdateInfoAnfrage(const std::uint8_t* daten, std::size_t groesse);
std::vector<std::uint8_t> packeUpdateInfo(const PaketUpdateInfo& p);
bool entpackeUpdateInfo(const std::uint8_t* daten, std::size_t groesse, PaketUpdateInfo& p);
std::vector<std::uint8_t> packeUpdateStueckAnfrage(const PaketUpdateStueckAnfrage& p);
bool entpackeUpdateStueckAnfrage(const std::uint8_t* daten, std::size_t groesse, PaketUpdateStueckAnfrage& p);
std::vector<std::uint8_t> packeUpdateStueck(const PaketUpdateStueck& p);
bool entpackeUpdateStueck(const std::uint8_t* daten, std::size_t groesse, PaketUpdateStueck& p);

// --- Spiel (Client) -------------------------------------------------------------------------------
// Was gerade läuft; das Fenster liest es in jedem Bild, das Laden läuft in einem eigenen Thread.
struct UpdateFortschritt {
    enum Phase : int { Verbinden = 0, Pruefen = 1, Laden = 2, Fertig = 3 };
    std::atomic<int> phase{Verbinden};
    std::atomic<std::uint64_t> geladen{0}, gesamt{0};
    std::atomic<bool> abbruch{false}; // von außen gesetzt: so bald wie möglich aufhören
};

struct UpdateAuftrag {
    std::string server;
    std::uint16_t port = NETZ_STANDARD_PORT;
    std::string wurzel = "."; // der Spielordner
    OeffentlicherSchluessel schluessel{};
    int verbindenMs = 2500;   // so lange wird auf den Server gewartet
    int stilleMs = 15000;     // so lange darf beim Laden nichts ankommen
};

struct UpdateBericht {
    enum class Ergebnis {
        Aktuell,      // nichts zu tun
        KeinDienst,   // Server nicht erreichbar oder er kennt keine Updates: normal starten
        Bereit,       // alles geladen und geprüft, es liegt im Wartebereich: jetzt wendeUpdateAn()
        Abgebrochen,  // von außen abgebrochen
        Fehler,       // etwas stimmte nicht (Signatur, Prüfsumme, Verbindung): normal starten, meldung zeigen
    };
    Ergebnis ergebnis = Ergebnis::KeinDienst;
    std::string meldung;
    std::uint64_t standAlt = 0, standNeu = 0;
    std::string versionNeu;
    int dateienGeladen = 0, dateienGleich = 0;
    std::uint64_t bytesGeladen = 0;
};

// Fragt den Server, lädt bei Bedarf und prüft. Blockiert, bis es fertig ist (im eigenen Thread aufrufen).
UpdateBericht ladeUpdate(const UpdateAuftrag& auftrag, UpdateFortschritt& fortschritt);

// Liegt ein fertig geladenes Update im Wartebereich?
bool updateWartet(const std::string& wurzel);
// Spielt den Wartebereich ein (prüft Signatur und Prüfsummen vorher noch einmal). Bei einem Fehler ist alles
// wieder wie vorher. *geaendert nennt die eingespielten Dateien.
bool wendeUpdateAn(const std::string& wurzel, const OeffentlicherSchluessel& schluessel, std::string* fehler = nullptr,
                   std::vector<std::string>* geaendert = nullptr);
// Wirft die beiseitegelegten alten Dateien weg (paket\alt). Was noch gesperrt ist, bleibt bis zum nächsten Mal.
void raeumeUpdateAuf(const std::string& wurzel);

} // namespace milly
