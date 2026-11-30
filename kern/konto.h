// Konten, sicheres Passwort-Hashing (PBKDF2-HMAC-SHA256), Sitzungs-Tokens,
// Einmal-Spiel-Tickets und autoritärer Server-Spielstand-Speicher (M6).
// Läuft ohne Grafik und ohne neue externe Bibliotheken unter Windows und Linux.
#pragma once

#include "kern/bau.h"
#include "kern/fortschritt.h"
#include "kern/sha256.h"
#include "kern/werte.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace milly {

// OWASP-Empfehlung für PBKDF2-HMAC-SHA256 (mind. 210.000 Runden).
inline constexpr std::uint32_t PBKDF2_STANDARD_RUNDEN = 210000;
inline constexpr std::int64_t SITZUNG_DAUER_SEK = 30ll * 24ll * 3600ll; // 30 Tage
inline constexpr std::int64_t TICKET_DAUER_SEK = 60ll;                 // 60 Sekunden

// --- Krypto-Bausteine (ohne externe Bibliothek) ------------------------------
Sha256Wert hmacSha256(const void* schluessel, std::size_t schluesselLaenge,
                      const void* daten, std::size_t datenLaenge);
Sha256Wert pbkdf2HmacSha256(const std::string& passwort,
                            const std::uint8_t* salt, std::size_t saltLaenge,
                            std::uint32_t runden);
bool zufallsBytes(std::uint8_t* ziel, std::size_t laenge);
bool vergleicheKonstant(const std::uint8_t* a, const std::uint8_t* b, std::size_t laenge);

// --- Validierung von Benutzername & Passwort ---------------------------------
// Erlaubt: 3..20 Zeichen, ASCII-Buchstaben, Ziffern, '_' und '-', beginnt mit Buchstabe/Ziffer.
bool benutzernameGueltig(const std::string& name, std::string* fehler = nullptr);
// Normalisierte eindeutige Konto-ID (nur Kleinbuchstaben [a-z0-9_-], sicher als Ordnername).
std::string normalisiereBenutzername(const std::string& name);
// Erlaubt: 8..128 Bytes, keine Steuerzeichen (\0, \r, \n).
bool passwortGueltig(const std::string& passwort, std::string* fehler = nullptr);

// --- Einmal-Ticket für den UDP-Beitritt (kein Passwort/Dauer-Token über UDP) --
enum class SpielModusWunsch : std::uint8_t {
    Solo = 0,          // privater Online-Solo-Raum (sofort starten, Esc pausiert)
    KoopErstellen = 1, // neuen Koop-Raum erstellen (öffentlich oder privat)
    KoopBeitreten = 2, // bestehendem Koop-Raum beitreten (per Raumcode oder erster offener)
};

struct SpielTicketDaten {
    std::string kontoId;
    std::string anzeigeName;
    SpielModusWunsch modus = SpielModusWunsch::Solo;
    bool privat = false;
    std::string raumCode;
    bool hardcore = false;
};

struct KontoProfil {
    std::string kontoId;
    std::string anzeigeName;
    Fortschritt fortschritt;
    BauSpeicher bauten;
};

// --- Autoritärer Konten- & Spielstand-Speicher (thread-sicher) ---------------
// Speichert pro Konto unter <datenOrdner>/konten/<kontoId>/:
//   konto.toml      (Anzeigename, PBKDF2-Salt, PBKDF2-Hash, Runden, Erstellungszeit)
//   sitzungen.toml  (SHA-256-Hashes aktiver Tokens + Ablaufzeit)
//   spielstand.toml (1:1 Fortschritt-Format)
//   bauten.toml     (1:1 BauSpeicher-Format, streng gegen Fortschritt geprüft)
class KontoSpeicher {
public:
    KontoSpeicher(std::string datenOrdner, std::shared_ptr<const Werte> werte,
                  std::uint32_t pbkdf2Runden = PBKDF2_STANDARD_RUNDEN);

    // Legt den Basisordner an und prüft, ob geschrieben werden kann.
    bool initialisiere(std::string* fehler = nullptr);

    // Rate-Limiting ein-/ausschalten (Standard: an; für bestimmte Tests abschaltbar).
    void setzeRateLimit(bool aktiv);

    // Neues Konto frei erstellen; liefert sofort ein gültiges Sitzungs-Token.
    bool registriere(const std::string& name, const std::string& passwort, const std::string& quelleIp,
                     std::string* token, std::string* anzeigeName, std::string* fehler);

    // Anmelden mit Name + Passwort; liefert ein neues Sitzungs-Token.
    bool anmelden(const std::string& name, const std::string& passwort, const std::string& quelleIp,
                  std::string* token, std::string* anzeigeName, std::string* fehler);

    // Sitzung beenden (Token ungültig machen).
    bool abmelden(const std::string& token);

    // Prüft ein Sitzungs-Token und liefert Konto-ID + Anzeigenamen (verlängert bei Bedarf).
    bool pruefeToken(const std::string& token, std::string* kontoId, std::string* anzeigeName);

    // Ändert den Benutzernamen des gesamten Kontos (Anzeigename + Login-Name).
    // Liefert bei Bedarf ein neues Sitzungs-Token, damit der Spieler angemeldet bleibt.
    bool aendereName(const std::string& kontoId, const std::string& neuerName,
                     std::string* neuesToken, std::string* neuerAnzeigeName, std::string* fehler);

    // Lädt Spielstand (inkl. automatischer Tages-/Wochenaufgaben) und Loadouts eines Kontos.
    bool ladeProfil(const std::string& kontoId, KontoProfil* profil, std::string* fehler = nullptr);

    // Speichert Loadout-Wünsche des Spielers: prüft streng gegen den echten Server-Spielstand,
    // sodass gesperrte Waffen, Teile, Rauchgranate und Perks serverseitig entfernt werden!
    bool speichereBauten(const std::string& kontoId, const BauSpeicher& wunsch,
                         BauSpeicher* bereinigt = nullptr, std::string* fehler = nullptr);

    // Entfernt angesehene „NEU“-Marken (Client darf niemals XP/Fortschritt erhöhen).
    bool markiereNeuGesehen(const std::string& kontoId, const std::vector<std::string>& schluessel,
                            std::string* fehler = nullptr);

    // NUR intern für den autoritären Spielserver: speichert den vom Server berechneten Spielstand.
    bool speichereServerFortschritt(const std::string& kontoId, const Fortschritt& fortschritt,
                                    std::string* fehler = nullptr);

    // Erzeugt ein kurzlebiges (60 s) Einmal-Ticket für den UDP-Beitritt.
    bool erzeugeSpielTicket(const std::string& kontoId, SpielModusWunsch modus, bool privat,
                            const std::string& raumCode, std::string* ticket, std::string* fehler = nullptr,
                            bool hardcore = false);

    // Löst ein Einmal-Ticket genau einmal ein und löscht es sofort.
    bool loeseSpielTicketEin(const std::string& ticket, SpielTicketDaten* daten);

    // Einmaliger Import eines bestehenden lokalen Spielstands + Loadouts (für Ammar & Freunde).
    bool importiereStand(const std::string& nameOderId, const std::string& spielstandText,
                         const std::string& bautenText, std::string* fehler = nullptr);

    bool kontoExistiert(const std::string& nameOderId) const;
    std::string datenOrdner() const { return datenOrdner_; }

private:
    struct KontoDatei {
        std::string anzeigeName;
        std::int64_t erstellt = 0;
        std::uint32_t runden = PBKDF2_STANDARD_RUNDEN;
        std::array<std::uint8_t, 16> salt{};
        Sha256Wert hash{};
    };
    struct SitzungEintrag {
        std::string tokenHashHex;
        std::int64_t ablauf = 0;
    };
    struct TicketEintrag {
        SpielTicketDaten daten;
        std::int64_t ablauf = 0;
    };

    std::string kontoOrdner(const std::string& kontoId) const;
    bool leseKontoDatei(const std::string& kontoId, KontoDatei* out) const;
    bool schreibeKontoDatei(const std::string& kontoId, const KontoDatei& k) const;
    std::vector<SitzungEintrag> leseSitzungen(const std::string& kontoId) const;
    bool schreibeSitzungen(const std::string& kontoId, const std::vector<SitzungEintrag>& liste) const;
    bool erzeugeSitzung(const std::string& kontoId, std::string* tokenOut);
    bool pruefeRateLimitLogin(const std::string& schluessel, std::int64_t jetzt);
    void merkeLoginFehlversuch(const std::string& schluessel, std::int64_t jetzt);
    bool pruefeRateLimitRegistrierung(const std::string& quelleIp, std::int64_t jetzt);
    void merkeRegistrierung(const std::string& quelleIp, std::int64_t jetzt);

    std::string datenOrdner_;
    std::shared_ptr<const Werte> werte_;
    std::uint32_t pbkdf2Runden_ = PBKDF2_STANDARD_RUNDEN;
    bool rateLimitAktiv_ = true;

    mutable std::mutex sperre_;
    std::unordered_map<std::string, TicketEintrag> tickets_;
    std::unordered_map<std::string, std::deque<std::int64_t>> loginFehlversuche_;
    std::unordered_map<std::string, std::deque<std::int64_t>> registrierungen_;
};

} // namespace milly
