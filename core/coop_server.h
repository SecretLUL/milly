// Authoritative multi-room game server (M6): manages up to 12 parallel solo & co-op rooms,
// up to 10 players each, 60 Hz game core on the industrial map, 30 Hz snapshots,
// reliable events, and (with AccountStore) 100% cheat-proof server progression.
#pragma once

#include "core/build.h"
#include "core/progress.h"
#include "core/account.h"
#include "core/net.h"
#include "core/game.h"
#include "core/update.h"
#include "core/values.h"

#include <array>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace milly {

// For local co-op tests only (everything off by default; never in account/live operation).
struct CoopTestOptions {
    bool killstreaksReady = false; // All 3 killstreak slots & field equipment ready at round start
    bool testEnemies = false;      // Fixed row of standing test enemies in front of spawn area (waves paused)
};

class CoopServer {
public:
    CoopServer(std::shared_ptr<const Values> values, bool allUnlocked = false,
               std::shared_ptr<AccountStore> accounts = nullptr);
    ~CoopServer();

    void setTestOptions(CoopTestOptions opt) { testOptions_ = opt; }
    CoopTestOptions testOptions() const { return testOptions_; }

    bool start(std::uint16_t port = NET_DEFAULT_PORT, std::string* error = nullptr);
    void stop();
    bool running() const { return net_.running(); }
    std::uint16_t port() const { return net_.port(); }

    // Processes incoming network packets and computes exactly one 60 Hz tick for all active rooms.
    void step();
    // Listens for packets between two ticks (answers ENet pings immediately without CPU load).
    void listen(int waitMs);

    // Self-updater (M5d, step 17): the server serves updates to clients from this package folder.
    bool loadUpdateSource(const std::string& folder, std::string* error = nullptr);
    const UpdateSource& updateSource() const { return update_; }

    bool inGame() const;
    bool allUnlocked() const { return allUnlocked_; }
    bool hasAccounts() const { return accounts_ != nullptr; }
    int playerCount() const;
    int roomCount() const { return static_cast<int>(rooms_.size()); }
    const Game* game() const;

    // Thread-safe list of public co-op rooms for the HTTP API.
    std::vector<OpenRoomInfo> openRooms() const;
    // Thread-safely checks whether this account is currently in an active lobby or round.
    bool accountActive(const std::string& accountId) const;

private:
    struct ClientSlot {
        bool occupied = false;
        int clientId = -1;
        std::string name;
        std::string accountId;
        bool hasAccount = false;
        Progress progress;
        bool progressChanged = false;
        bool roundBooked = false;
        Loadout loadout;
        NetAppearance appearance; // v15: verified appearance (skin, accessories, avatar, banner, level)
        bool ready = false;
        Input input;
        bool hasInput = false;
        std::uint32_t lastReceivedSeq = 0;
        std::uint32_t lastProcessedSeq = 0;
        std::uint32_t lagTick = 0;
        std::deque<ClientInputEntry> inputQueue;
        int emptyTicks = 0;
        int spectatorSlot = -1;
        float joinedAtTime = 0.0f; // Round time on join (for accurate playtime booking on late-joiners)
        int pvpSpawnLookGraceTicks = 0;      // Holds round-start facing while pre-round client inputs drain
        std::uint32_t pvpRoundStartTick = 0; // Server tick when current 1v1 PvP round started
    };

    struct Room {
        std::string code;
        bool isSolo = false;
        bool isPvp1v1 = false;
        bool fortress = false;
        bool isPrivate = false;
        bool hardcore = false;
        bool mirrorRandom = false;
        std::uint8_t rematchVotesMask = 0;
        bool paused = false;
        float pauseSeconds = 0.0f;
        std::array<ClientSlot, MAX_COOP_PLAYERS> clients{};
        bool inGame = false;
        std::unique_ptr<Game> game;
        std::uint64_t roundSeed = 1;
        std::uint64_t roundCounter = 0;
        int lastSavedWave = 0;
        float endWaitTime = 0.0f;
        // Anti-exploit: accounts/names that were already downed/bled out in this combat wave and disconnected.
        std::vector<std::string> lockedThisWave;
        // Online-Solo, "End round" from pause: the world keeps running briefly (so round-end reaches
        // the player) and then stands still, like offline: behind the summary nobody shoots
        // at the living player anymore.
        bool endedManually = false;
        int ticksAfterEnd = 0;

        int playerCount() const;
        int maxPlayers() const { return isSolo ? 1 : (isPvp1v1 ? 2 : MAX_COOP_PLAYERS); }
        int freeSlot() const;
        int findSlotForClient(int clientId) const;
        bool isRoundEnded() const;
    };

    bool findClient(int clientId, std::size_t* roomIdx, int* slot) const;
    Room* findRoomByCode(const std::string& code);
    Room* findOpenCoopRoom(bool fortress = false);
    Room* findOpenPvp1v1Room();
    Room* createRoom(bool isSolo, bool isPrivate, bool isPvp1v1 = false, bool fortress = false);
    std::string generateRoomCode() const;
    void disconnectDuplicateAccount(const std::string& accountId);
    void updateRoomList();
    void cleanupRooms();

    void handleMessage(const NetServer::Message& msg);
    void sendLobbyState(const Room& room);
    NetAppearance validateAppearance(const ClientSlot& c, const NetAppearance& desired) const;
    void sendProgressSync(const ClientSlot& c, const std::vector<std::string>& messages, bool roundEnded);
    void bookRoundEndForPlayer(Room& room, int slot, bool sendSync);
    void saveRoomCheckpoint(Room& room, bool sendSync);
    void startNewRound(Room& room);
    void returnToLobby(Room& room);
    void stepRoom(Room& room);
    void sendRoundData(Room& room);
    void sendSnapshotToPlayer(Room& room, int slot, std::uint32_t sTick, std::uint32_t barrelMask,
                              const std::vector<PacketSnapshot::EnemyEntry>& inlineEnemies, bool hasEnemyBatch,
                              bool reliable);
    void sendImmediateSnapshot(Room& room, int slot);
    static std::string playerLockKey(const ClientSlot& c);
    static void recordWaveLock(Room& room, const ClientSlot& c);
    static bool hasWaveLock(const Room& room, const ClientSlot& c);

    std::shared_ptr<const Values> values_;
    bool allUnlocked_ = false;
    CoopTestOptions testOptions_{};
    std::shared_ptr<AccountStore> accounts_;
    NetServer net_;
    UpdateSource update_;
    std::vector<std::unique_ptr<Room>> rooms_;
    std::uint64_t globalRoundCounter_ = 0;
    std::uint32_t tickCounter_ = 0;
    std::size_t lastSnapBytes_ = 0;
    float maxTickMs_ = 0.0f;

    mutable std::mutex roomListMutex_;
    std::vector<OpenRoomInfo> openRoomsCache_;
    std::vector<std::string> activeAccountsCache_;
};

} // namespace milly
