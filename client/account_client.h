// Asynchroner HTTPS-Konto-Client (Windows-Bordmittel WinHTTP, keine neue Bibliothek, M6).
// Kommuniziert verschlüsselt mit einer Konto-API (z. B. https://milly-api.example.com)
// und speichert lokal nur das Sitzungs-Token (nie das Passwort) in session.toml.
#pragma once

#include "core/build.h"
#include "core/progress.h"
#include "core/account.h"
#include "core/coop_server.h"
#include "core/values.h"

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace milly {

struct HttpAntwort {
    bool verbunden = false;
    int statusCode = 0;
    std::string koerper;
    std::string fehler;
};

// Synchroner HTTP/HTTPS-Aufruf (WinHTTP; läuft immer in einem Hintergrund-Thread oder in Tests).
HttpAntwort httpAnfrage(const std::string& basisUrl, const std::string& methode, const std::string& pfad,
                        const std::string& koerperJson = {}, const std::string& bearerToken = {});

struct GespeicherteSitzung {
    std::string token;
    std::string name;
    std::string apiUrl;
};
bool ladeSitzung(const std::string& datei, GespeicherteSitzung* out);
bool speichereSitzung(const std::string& datei, const GespeicherteSitzung& s);
void loescheSitzung(const std::string& datei);

class KontoClient {
public:
    enum class Status {
        Abgemeldet,  // noch nicht angemeldet oder abgemeldet
        Arbeitet,    // Anmeldung / Registrierung / Auto-Login läuft gerade
        Angemeldet,  // gültiges Token + Online-Profil geladen
    };

    struct TicketErgebnis {
        bool bereit = false;
        bool erfolg = false;
        std::string ticket;
        std::uint16_t udpPort = NETZ_STANDARD_PORT;
        SpielModusWunsch modus = SpielModusWunsch::Solo;
        std::string fehler;
    };

    KontoClient(std::shared_ptr<const Werte> werte, std::string sitzungsDatei = "session.toml");
    ~KontoClient() = default;

    // Prüft beim Spielstart, ob eine gespeicherte Sitzung existiert, und lädt das Online-Profil.
    // Gibt true zurück, wenn ein gespeichertes Token gefunden wurde und geprüft wird.
    bool starteAutoLogin(const std::string& apiUrl);

    void registriere(const std::string& apiUrl, const std::string& name, const std::string& passwort);
    void anmelden(const std::string& apiUrl, const std::string& name, const std::string& passwort);
    void abmelden();
    void aendereName(const std::string& neuerName);
    void ladeProfilNeu();
    void speichereBautenAsync(const BauSpeicher& bauten);
    void markiereNeuGesehenAsync(const std::vector<std::string>& schluessel);
    void frageRaeumeAb();
    void holeSpielTicket(SpielModusWunsch modus, bool privat = false, const std::string& raumCode = {},
                         bool hardcore = false);
    void brecheTicketAb();

    Status status() const;
    bool istAngemeldet() const { return status() == Status::Angemeldet; }
    bool arbeitet() const { return status() == Status::Arbeitet; }
    std::string benutzerName() const;
    std::string apiUrl() const; // Server-Adresse der laufenden/letzten Anmeldung
    std::string fehler() const;
    std::string statusText() const;
    void loescheFehler();
    bool nameAendert() const;
    std::string nameFehler() const;
    std::string nameErfolg() const;
    void loescheNameStatus();

    // Einmalige Signale für main.cpp (werden beim Abholen zurückgesetzt):
    bool nehmeProfilAktualisiert(Fortschritt* fortschritt, BauSpeicher* bauten, std::string* name);
    bool nehmeNameGeaendert(std::string* neuerName);
    bool nehmeBautenBereinigt(BauSpeicher* bauten);
    bool nehmeSitzungVerloren(std::string* grund);
    TicketErgebnis nehmeTicketErgebnis();
    bool ticketLaeuft() const;

    std::vector<OffenerRaumInfo> offeneRaeume() const;
    bool raeumeLaden() const;

private:
    struct Kern {
        mutable std::mutex sperre;
        std::shared_ptr<const Werte> werte;
        std::string sitzungsDatei;
        std::string apiUrl;
        std::string token;
        std::string name;
        Status status = Status::Abgemeldet;
        std::string statusText;
        std::string fehler;
        bool profilNeu = false;
        Fortschritt fortschritt;
        BauSpeicher bauten;
        bool bautenNeu = false;
        std::uint64_t bautenGeneration = 0;
        BauSpeicher bereinigteBauten;
        bool sitzungVerloren = false;
        std::string sitzungVerlorenGrund;

        bool ticketLaeuft = false;
        std::uint64_t ticketGeneration = 0;
        TicketErgebnis ticketErgebnis;

        bool raeumeLaden = false;
        std::vector<OffenerRaumInfo> raeume;

        bool nameAendert = false;
        bool nameNeu = false;
        std::string nameFehler;
        std::string nameErfolg;
    };

    void starteAuth(const std::string& apiUrl, const std::string& pfad,
                    const std::string& name, const std::string& passwort, const std::string& aktionText);

    std::shared_ptr<Kern> kern_;
};

} // namespace milly
