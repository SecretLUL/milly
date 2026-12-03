// Lightweight built-in HTTP/1.1 JSON API server for accounts, saves & game tickets (M6).
// Runs in the same process as milly_server (behind Nginx Proxy Manager with HTTPS) without new external libraries.
#pragma once

#include "core/diagnostics_memory.h"
#include "core/account.h"
#include "core/coop_server.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace milly {

// Simple, strict JSON helpers (flat objects with strings/numbers/bools) — also used by the client.
std::string jsonEscape(const std::string& text);
bool jsonParseFlat(const std::string& json, std::unordered_map<std::string, std::string>& fields);

class AccountApiServer {
public:
    AccountApiServer(std::shared_ptr<AccountStore> accounts, const CoopServer* gameServer,
                     std::shared_ptr<const Values> values, std::uint16_t udpPort = NET_DEFAULT_PORT);
    ~AccountApiServer();

    AccountApiServer(const AccountApiServer&) = delete;
    AccountApiServer& operator=(const AccountApiServer&) = delete;

    // bindAddress: e.g. "127.0.0.1" (local tests) or "0.0.0.0" (in Docker container; host binds to shim0).
    // port == 0 automatically selects a free port (for tests).
    bool start(const std::string& bindAddress, std::uint16_t port, std::string* error = nullptr);
    void stop();
    bool running() const { return running_.load(); }
    std::uint16_t port() const { return port_; }
    void setDiagnosticsRateLimit(bool active) { diagnostics_.setRateLimit(active); }

private:
    struct WorkerEntry {
        std::thread thread;
        std::intptr_t sock = -1;
        bool finished = false;
    };

    void acceptLoop();
    void reapFinishedWorkers();
    void handleConnection(const std::shared_ptr<WorkerEntry>& entry, std::string peerIp);
    void processRequest(const std::string& method, const std::string& path,
                        const std::unordered_map<std::string, std::string>& headers,
                        const std::string& body, const std::string& sourceIp,
                        int* statusCode, std::string* responseJson);

    std::shared_ptr<AccountStore> accounts_;
    DiagnosticsStore diagnostics_;
    const CoopServer* gameServer_ = nullptr;
    std::shared_ptr<const Values> values_;
    std::uint16_t udpPort_ = NET_DEFAULT_PORT;

    std::intptr_t listenSock_ = -1;
    std::uint16_t port_ = 0;
    std::atomic<bool> running_{false};
    std::atomic<int> activeWorkers_{0};
    std::thread acceptThread_;
    std::mutex workersMutex_;
    std::vector<std::shared_ptr<WorkerEntry>> workers_;
};

} // namespace milly
