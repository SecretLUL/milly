// Accounts, secure password hashing (PBKDF2-HMAC-SHA256), session tokens,
// one-time game tickets, and authoritative server save storage (M6).
// Runs without graphics and without new external libraries on Windows and Linux.
#pragma once

#include "core/build.h"
#include "core/progress.h"
#include "core/sha256.h"
#include "core/values.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace milly {

// OWASP recommendation for PBKDF2-HMAC-SHA256 (at least 210,000 rounds).
inline constexpr std::uint32_t PBKDF2_DEFAULT_ROUNDS = 210000;
inline constexpr std::int64_t SESSION_DURATION_SEC = 30ll * 24ll * 3600ll; // 30 days
inline constexpr std::int64_t TICKET_DURATION_SEC = 60ll;                  // 60 seconds

// --- Crypto primitives (without external library) ------------------------------
Sha256Digest hmacSha256(const void* key, std::size_t keyLen,
                        const void* data, std::size_t dataLen);
Sha256Digest pbkdf2HmacSha256(const std::string& password,
                              const std::uint8_t* salt, std::size_t saltLen,
                              std::uint32_t rounds);
bool randomBytes(std::uint8_t* dst, std::size_t len);
bool constantTimeEqual(const std::uint8_t* a, const std::uint8_t* b, std::size_t len);

// --- Username & password validation ------------------------------------------
// Allowed: 3..20 chars, ASCII letters, digits, '_' and '-', starts with letter/digit.
bool isUsernameValid(const std::string& name, std::string* error = nullptr);
// Normalized unique account ID (lowercase [a-z0-9_-] only, safe as folder name).
std::string normalizeUsername(const std::string& name);
// Allowed: 8..128 bytes, no control characters (\0, \r, \n).
bool isPasswordValid(const std::string& password, std::string* error = nullptr);

// --- One-time ticket for UDP join (no password/long-lived token over UDP) ----
enum class GameModeRequest : std::uint8_t {
    Solo = 0,          // private online solo room (start immediately, Esc pauses)
    CoopCreate = 1,    // create new co-op room (public or private)
    CoopJoin = 2,      // join existing co-op room (by room code or first open)
    Pvp1v1Create = 3,  // v17: create new 1v1 PvP room (public or private)
    Pvp1v1Join = 4,    // v17: join existing 1v1 PvP room (by room code or first open)
};

struct GameTicketData {
    std::string accountId;
    std::string displayName;
    GameModeRequest mode = GameModeRequest::Solo;
    bool isPrivate = false;
    std::string roomCode;
    bool hardcore = false;
    bool mirrorRandom = false; // v17: 1v1 Mirror Random Weapon toggle
    bool fortress = false;     // v27: Operation Fortress mode (dedicated base-defense mode)
};

struct AccountProfile {
    std::string accountId;
    std::string displayName;
    Progress progress;
    BuildStore builds;
};

// --- Authoritative account & save store (thread-safe) ------------------------
// Stores per account under <dataDir>/konten/<accountId>/:
//   konto.toml      (display name, PBKDF2 salt, PBKDF2 hash, rounds, creation time)
//   sitzungen.toml  (SHA-256 hashes of active tokens + expiration time)
//   save.toml       (1:1 Progress format)
//   builds.toml     (1:1 BuildStore format, strictly validated against Progress)
class AccountStore {
public:
    AccountStore(std::string dataDir, std::shared_ptr<const Values> values,
                 std::uint32_t pbkdf2Rounds = PBKDF2_DEFAULT_ROUNDS);

    // Creates the base directory and verifies that writing is possible.
    bool init(std::string* error = nullptr);

    // Enable/disable rate limiting (default: on; can be disabled for specific tests).
    void setRateLimit(bool active);

    // Freely create a new account; immediately returns a valid session token.
    bool registerAccount(const std::string& name, const std::string& password, const std::string& sourceIp,
                         std::string* token, std::string* displayName, std::string* error);

    // Log in with name + password; returns a new session token.
    bool login(const std::string& name, const std::string& password, const std::string& sourceIp,
               std::string* token, std::string* displayName, std::string* error);

    // End session (invalidate token).
    bool logout(const std::string& token);

    // Validates a session token and returns account ID + display name (extends if needed).
    bool validateToken(const std::string& token, std::string* accountId, std::string* displayName);

    // Changes the username of the entire account (display name + login name).
    // Returns a new session token if needed so the player stays logged in.
    bool changeName(const std::string& accountId, const std::string& newName,
                    std::string* newToken, std::string* newDisplayName, std::string* error);

    // Loads save (including automatic daily/weekly challenges) and loadouts of an account.
    bool loadProfile(const std::string& accountId, AccountProfile* profile, std::string* error = nullptr);

    // Saves player's loadout wishes: strictly validates against the real server save,
    // so locked weapons, attachments, smoke grenade, and perks are stripped server-side!
    // When revision > 0, rejects stale out-of-order requests (<= last accepted revision for this clientId).
    bool saveBuilds(const std::string& accountId, const BuildStore& desired,
                    BuildStore* sanitized = nullptr, std::string* error = nullptr,
                    std::uint64_t revision = 0, const std::string& clientId = {},
                    bool* staleRejected = nullptr);

    // Removes viewed "NEW" badges (client may never increase XP/progress).
    bool markNewSeen(const std::string& accountId, const std::vector<std::string>& keys,
                     std::string* error = nullptr);

    // ONLY internal for the authoritative game server: saves the server-computed progress.
    bool saveServerProgress(const std::string& accountId, const Progress& progress,
                            std::string* error = nullptr);

    // Generates a short-lived (60 s) one-time ticket for UDP join.
    bool createGameTicket(const std::string& accountId, GameModeRequest mode, bool isPrivate,
                          const std::string& roomCode, std::string* ticket, std::string* error = nullptr,
                          bool hardcore = false, bool mirrorRandom = false, bool fortress = false);

    // Redeems a one-time ticket exactly once and deletes it immediately.
    bool redeemGameTicket(const std::string& ticket, GameTicketData* data);

    // One-time import of an existing local save + loadouts (for Ammar & friends).
    bool importState(const std::string& nameOrId, const std::string& saveText,
                     const std::string& buildsText, std::string* error = nullptr);

    std::string dataDir() const { return dataDir_; }

private:
    struct AccountFile {
        std::string displayName;
        std::int64_t created = 0;
        std::uint32_t rounds = PBKDF2_DEFAULT_ROUNDS;
        std::array<std::uint8_t, 16> salt{};
        Sha256Digest hash{};
    };
    struct SessionEntry {
        std::string tokenHashHex;
        std::int64_t expires = 0;
    };
    struct TicketEntry {
        GameTicketData data;
        std::int64_t expires = 0;
    };

    std::string accountFolder(const std::string& accountId) const;
    bool readAccountFile(const std::string& accountId, AccountFile* outFile) const;
    bool writeAccountFile(const std::string& accountId, const AccountFile& k) const;
    std::vector<SessionEntry> readSessions(const std::string& accountId) const;
    bool writeSessions(const std::string& accountId, const std::vector<SessionEntry>& list) const;
    bool createSession(const std::string& accountId, std::string* tokenOut);
    bool checkRateLimitLogin(const std::string& key, std::int64_t now);
    void recordLoginFailure(const std::string& key, std::int64_t now);
    bool checkRateLimitRegister(const std::string& sourceIp, std::int64_t now);
    void recordRegister(const std::string& sourceIp, std::int64_t now);

    std::string dataDir_;
    std::shared_ptr<const Values> values_;
    std::uint32_t pbkdf2Rounds_ = PBKDF2_DEFAULT_ROUNDS;
    bool rateLimitActive_ = true;

    struct BuildsRevTracker {
        std::uint64_t defaultRev = 0;
        std::vector<std::pair<std::string, std::uint64_t>> byClient;
    };

    mutable std::mutex mutex_;
    std::unordered_map<std::string, TicketEntry> tickets_;
    std::unordered_map<std::string, std::deque<std::int64_t>> loginFailures_;
    std::unordered_map<std::string, std::deque<std::int64_t>> registrations_;
    std::unordered_map<std::string, BuildsRevTracker> buildsRevisions_;
};

} // namespace milly
