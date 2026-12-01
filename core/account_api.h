// Schlanker, eingebauter HTTP/1.1-JSON-API-Server für Konten, Spielstände & Spiel-Tickets (M6).
// Läuft im selben Prozess wie milly_server (hinter Nginx Proxy Manager mit HTTPS) ohne neue externe Bibliothek.
#pragma once

#include "core/diagnostics_memory.h"
#include "core/account.h"
#include "core/coop_server.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>
#include <unordered_map>

namespace milly {

// Einfache, strikte JSON-Helfer (flache Objekte mit Strings/Zahlen/Bools) — auch vom Client genutzt.
std::string jsonEscape(const std::string& text);
bool jsonParseFlach(const std::string& json, std::unordered_map<std::string, std::string>& felder);

class KontoApiServer {
public:
    KontoApiServer(std::shared_ptr<KontoSpeicher> konten, const KoopServer* spielServer,
                   std::shared_ptr<const Werte> werte, std::uint16_t udpPort = NETZ_STANDARD_PORT);
    ~KontoApiServer();

    KontoApiServer(const KontoApiServer&) = delete;
    KontoApiServer& operator=(const KontoApiServer&) = delete;

    // bindAdresse: z. B. "127.0.0.1" (lokale Tests) oder "0.0.0.0" (im Docker-Container; Host bindet an shim0).
    // port == 0 wählt automatisch einen freien Port (für Tests).
    bool starte(const std::string& bindAdresse, std::uint16_t port, std::string* fehler = nullptr);
    void stoppe();
    bool laeuft() const { return laeuft_.load(); }
    std::uint16_t port() const { return port_; }
    void setzeDiagnoseRateLimit(bool aktiv) { diagnose_.setzeRateLimit(aktiv); }

private:
    void acceptSchleife();
    void behandleVerbindung(std::intptr_t sock, std::string peerIp);
    void verarbeiteAnfrage(const std::string& methode, const std::string& pfad,
                           const std::unordered_map<std::string, std::string>& header,
                           const std::string& koerper, const std::string& quelleIp,
                           int* statusCode, std::string* antwortJson);

    std::shared_ptr<KontoSpeicher> konten_;
    DiagnoseSpeicher diagnose_;
    const KoopServer* spielServer_ = nullptr;
    std::shared_ptr<const Werte> werte_;
    std::uint16_t udpPort_ = NETZ_STANDARD_PORT;

    std::intptr_t listenSock_ = -1;
    std::uint16_t port_ = 0;
    std::atomic<bool> laeuft_{false};
    std::atomic<int> aktiveWorker_{0};
    std::thread acceptThread_;
};

} // namespace milly
