// Asynchronous HTTPS account client (Windows WinHTTP, no extra library).
// Communicates encrypted with an account API (e.g. https://milly-api.example.com)
// and stores only the session token locally (never the password) in session.toml.
#pragma once

#include "core/account.h"
#include "core/build.h"
#include "core/coop_server.h"
#include "core/progress.h"
#include "core/values.h"

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace milly {

struct HttpResponse {
    bool connected = false;
    int statusCode = 0;
    std::string body;
    std::string error;
};

// Synchronous HTTP/HTTPS request (WinHTTP; always runs on a background thread or in tests).
HttpResponse httpRequest(const std::string& baseUrl, const std::string& method, const std::string& path,
                         const std::string& bodyJson = {}, const std::string& bearerToken = {});

struct SavedSession {
    std::string token;
    std::string name;
    std::string apiUrl;
};
bool loadSession(const std::string& file, SavedSession* out);
bool saveSession(const std::string& file, const SavedSession& s);
void deleteSession(const std::string& file);

class AccountClient {
public:
    enum class Status {
        LoggedOut, // not logged in or logged out
        Working,   // login / registration / auto-login in progress
        LoggedIn,  // valid token + online profile loaded
    };

    struct TicketResult {
        bool ready = false;
        bool success = false;
        std::string ticket;
        std::uint16_t udpPort = NET_DEFAULT_PORT;
        GameModeRequest mode = GameModeRequest::Solo;
        std::string error;
    };

    AccountClient(std::shared_ptr<const Values> values, std::string sessionFile = "session.toml");
    ~AccountClient() = default;

    // Checks on startup whether a saved session exists and loads the online profile.
    // Returns true if a saved token was found and is being verified.
    bool startAutoLogin(const std::string& apiUrl);

    void registerAccount(const std::string& apiUrl, const std::string& name, const std::string& password);
    void login(const std::string& apiUrl, const std::string& name, const std::string& password);
    void logout();
    void changeName(const std::string& newName);
    void reloadProfile();
    void saveBuildsAsync(const BuildStore& builds);
    void markNewSeenAsync(const std::vector<std::string>& keys);
    void fetchRooms();
    void requestGameTicket(GameModeRequest mode, bool isPrivate = false, const std::string& roomCode = {},
                           bool hardcore = false, bool mirrorRandom = false, bool fortress = false);
    void cancelTicket();

    Status status() const;
    bool isLoggedIn() const { return status() == Status::LoggedIn; }
    bool isWorking() const { return status() == Status::Working; }
    std::string username() const;
    std::string apiUrl() const; // server address of current/last login
    std::string error() const;
    std::string statusText() const;
    void clearError();
    bool isChangingName() const;
    std::string nameError() const;
    std::string nameSuccess() const;

    // One-shot signals for main.cpp (reset when consumed):
    bool consumeProfileUpdated(Progress* progress, BuildStore* builds, std::string* name);
    bool consumeNameChanged(std::string* newName);
    bool consumeBuildsCleaned(BuildStore* builds);
    bool consumeSessionLost(std::string* reason);
    TicketResult consumeTicketResult();
    bool isTicketPending() const;

    std::vector<OpenRoomInfo> openRooms() const;
    bool isLoadingRooms() const;

private:
    struct Core {
        mutable std::mutex mutex;
        std::shared_ptr<const Values> values;
        std::string sessionFile;
        std::string apiUrl;
        std::string token;
        std::string name;
        Status status = Status::LoggedOut;
        std::string statusText;
        std::string error;
        bool profileNew = false;
        Progress progress;
        BuildStore builds;
        bool buildsNew = false;
        std::uint64_t buildsGeneration = 0;
        std::string buildsClientId;
        bool buildsSaveWorkerRunning = false;
        bool buildsSavePending = false;
        std::string pendingBuildsUrl;
        std::string pendingBuildsToken;
        std::string pendingBuildsText;
        std::uint64_t pendingBuildsGen = 0;
        BuildStore cleanedBuilds;
        bool sessionLost = false;
        std::string sessionLostReason;

        bool ticketPending = false;
        std::uint64_t ticketGeneration = 0;
        TicketResult ticketResult;

        bool loadingRooms = false;
        std::vector<OpenRoomInfo> rooms;

        bool changingName = false;
        bool nameNew = false;
        std::string nameError;
        std::string nameSuccess;
    };

    void startAuth(const std::string& apiUrl, const std::string& path,
                   const std::string& name, const std::string& password, const std::string& actionText);

    std::shared_ptr<Core> core_;
};

} // namespace milly
