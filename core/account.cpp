#include "core/account.h"
#include "core/file.h"
#include "core/rate_limit.h"
#include "core/text_helpers.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace milly {

namespace {

std::int64_t nowUnix() {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

int todayServerDay() {
    const std::time_t t = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    return dayNumber(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);
}

bool writeFileAtomicHelper(const std::string& path, const std::string& content, std::string* error = nullptr) {
    std::error_code ec;
    switch (milly::writeFileAtomic(path, content, ".neu", &ec)) {
    case AtomicFileError::None: return true;
    case AtomicFileError::Create:
        if (error) *error = "Could not write file: " + path + ".neu";
        return false;
    case AtomicFileError::Write:
        if (error) *error = "Write error at: " + path + ".neu";
        return false;
    case AtomicFileError::Replace: break;
    }
    if (error) *error = "Could not replace file: " + path + " (" + ec.message() + ")";
    return false;
}

bool readFileAll(const std::string& path, std::string* content) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    content->assign((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return true;
}

} // namespace

// ---------------------------------------------------------------------------
// Crypto primitives
// ---------------------------------------------------------------------------

Sha256Digest hmacSha256(const void* key, std::size_t keyLen,
                        const void* data, std::size_t dataLen) {
    std::array<std::uint8_t, 64> block{};
    if (keyLen > 64) {
        const Sha256Digest shortened = sha256(key, keyLen);
        std::memcpy(block.data(), shortened.data(), shortened.size());
    } else if (keyLen > 0 && key != nullptr) {
        std::memcpy(block.data(), key, keyLen);
    }
    std::array<std::uint8_t, 64> ipad{};
    std::array<std::uint8_t, 64> opad{};
    for (std::size_t i = 0; i < 64; ++i) {
        ipad[i] = static_cast<std::uint8_t>(block[i] ^ 0x36u);
        opad[i] = static_cast<std::uint8_t>(block[i] ^ 0x5cu);
    }

    Sha256 inner;
    inner.update(ipad.data(), ipad.size());
    if (dataLen > 0 && data != nullptr) inner.update(data, dataLen);
    const Sha256Digest innerHash = inner.finish();

    Sha256 outer;
    outer.update(opad.data(), opad.size());
    outer.update(innerHash.data(), innerHash.size());
    return outer.finish();
}

Sha256Digest pbkdf2HmacSha256(const std::string& password,
                              const std::uint8_t* salt, std::size_t saltLen,
                              std::uint32_t rounds) {
    if (rounds == 0) rounds = 1;
    // Precompute ipad and opad initial states once and copy in each round (2x faster, bit-identical).
    std::array<std::uint8_t, 64> keyBlock{};
    if (password.size() > 64) {
        const Sha256Digest kh = sha256(password.data(), password.size());
        std::memcpy(keyBlock.data(), kh.data(), kh.size());
    } else if (!password.empty()) {
        std::memcpy(keyBlock.data(), password.data(), password.size());
    }
    std::array<std::uint8_t, 64> ipad{};
    std::array<std::uint8_t, 64> opad{};
    for (std::size_t i = 0; i < 64; ++i) {
        ipad[i] = static_cast<std::uint8_t>(keyBlock[i] ^ 0x36u);
        opad[i] = static_cast<std::uint8_t>(keyBlock[i] ^ 0x5cu);
    }
    Sha256 baseInner;
    baseInner.update(ipad.data(), ipad.size());
    Sha256 baseOuter;
    baseOuter.update(opad.data(), opad.size());

    auto hmacFast = [&](const void* d, std::size_t n) -> Sha256Digest {
        Sha256 i = baseInner;
        if (n > 0 && d != nullptr) i.update(d, n);
        const Sha256Digest ih = i.finish();
        Sha256 a = baseOuter;
        a.update(ih.data(), ih.size());
        return a.finish();
    };

    // Block 1 (big-endian 0x00000001) directly yields 32 bytes (= 256 bits).
    std::vector<std::uint8_t> saltBlock(saltLen + 4, 0);
    if (saltLen > 0 && salt != nullptr) std::memcpy(saltBlock.data(), salt, saltLen);
    saltBlock[saltLen + 3] = 1u;

    Sha256Digest u = hmacFast(saltBlock.data(), saltBlock.size());
    Sha256Digest t = u;
    for (std::uint32_t r = 1; r < rounds; ++r) {
        u = hmacFast(u.data(), u.size());
        for (std::size_t k = 0; k < t.size(); ++k) t[k] ^= u[k];
    }
    return t;
}

bool randomBytes(std::uint8_t* dst, std::size_t len) {
    if (len == 0) return true;
    if (dst == nullptr) return false;
#ifdef _WIN32
    return BCryptGenRandom(nullptr, dst, static_cast<ULONG>(len), BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
#else
    const int fd = ::open("/dev/urandom", O_RDONLY);
    if (fd < 0) return false;
    std::size_t bytesRead = 0;
    while (bytesRead < len) {
        const ssize_t n = ::read(fd, dst + bytesRead, len - bytesRead);
        if (n <= 0) {
            ::close(fd);
            return false;
        }
        bytesRead += static_cast<std::size_t>(n);
    }
    ::close(fd);
    return true;
#endif
}

bool constantTimeEqual(const std::uint8_t* a, const std::uint8_t* b, std::size_t len) {
    if (!a || !b) return false;
    volatile std::uint8_t diff = 0;
    for (std::size_t i = 0; i < len; ++i) {
        diff = static_cast<std::uint8_t>(diff | static_cast<std::uint8_t>(a[i] ^ b[i]));
    }
    return diff == 0;
}

// ---------------------------------------------------------------------------
// Validation
// ---------------------------------------------------------------------------

bool isUsernameValid(const std::string& name, std::string* error) {
    if (name.size() < 3 || name.size() > 20) {
        if (error) *error = "Username must be 3 to 20 characters long.";
        return false;
    }
    const unsigned char first = static_cast<unsigned char>(name.front());
    if (!std::isalnum(first)) {
        if (error) *error = "Username must start with a letter or digit.";
        return false;
    }
    for (unsigned char c : name) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
        if (!ok) {
            if (error) *error = "Username may only contain letters (A-Z), digits, '_', and '-'.";
            return false;
        }
    }
    return true;
}

std::string normalizeUsername(const std::string& name) {
    std::string out;
    out.reserve(name.size());
    for (unsigned char c : name) {
        if (c >= 'A' && c <= 'Z') out.push_back(static_cast<char>(c - 'A' + 'a'));
        else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-') out.push_back(static_cast<char>(c));
    }
    return out;
}

bool isPasswordValid(const std::string& password, std::string* error) {
    if (password.size() < 8) {
        if (error) *error = "Password must be at least 8 characters long.";
        return false;
    }
    if (password.size() > 128) {
        if (error) *error = "Password must be at most 128 characters long.";
        return false;
    }
    for (unsigned char c : password) {
        if (c == 0 || c == '\r' || c == '\n') {
            if (error) *error = "Password contains an invalid character.";
            return false;
        }
    }
    return true;
}

// ---------------------------------------------------------------------------
// AccountStore
// ---------------------------------------------------------------------------

AccountStore::AccountStore(std::string dataDir, std::shared_ptr<const Values> values, std::uint32_t pbkdf2Rounds)
    : dataDir_(std::move(dataDir)),
      values_(std::move(values)),
      pbkdf2Rounds_(std::max<std::uint32_t>(pbkdf2Rounds, 1000)) {}

bool AccountStore::init(std::string* error) {
    std::lock_guard<std::mutex> lock(mutex_);
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::create_directories(fs::path(dataDir_) / "konten", ec);
    if (ec) {
        if (error) *error = "Could not create data directory: " + dataDir_ + " (" + ec.message() + ")";
        return false;
    }
    return true;
}

void AccountStore::setRateLimit(bool active) {
    std::lock_guard<std::mutex> lock(mutex_);
    rateLimitActive_ = active;
}

std::string AccountStore::accountFolder(const std::string& accountId) const {
    return (std::filesystem::path(dataDir_) / "konten" / accountId).string();
}

bool AccountStore::readAccountFile(const std::string& accountId, AccountFile* outFile) const {
    std::string content;
    if (!readFileAll((std::filesystem::path(accountFolder(accountId)) / "konto.toml").string(), &content)) return false;
    AccountFile k;
    bool hasSalt = false, hasHash = false;
    std::istringstream in(content);
    std::string line;
    while (std::getline(in, line)) {
        const std::size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = trim(line.substr(0, eq));
        const std::string val = stripQuotes(line.substr(eq + 1));
        if (key == "name") k.displayName = val;
        else if (key == "created" || key == "erstellt") k.created = std::strtoll(val.c_str(), nullptr, 10);
        else if (key == "password_rounds" || key == "passwort_runden") k.rounds = static_cast<std::uint32_t>(std::strtoul(val.c_str(), nullptr, 10));
        else if (key == "password_salt" || key == "passwort_salt") hasSalt = fromHex(val, k.salt.data(), k.salt.size());
        else if (key == "password_hash" || key == "passwort_hash") hasHash = fromHex(val, k.hash.data(), k.hash.size());
    }
    if (k.displayName.empty() || !hasSalt || !hasHash || k.rounds < 1000) return false;
    *outFile = std::move(k);
    return true;
}

bool AccountStore::writeAccountFile(const std::string& accountId, const AccountFile& k) const {
    std::ostringstream out;
    out << "# Milly Account (password stored only as PBKDF2-HMAC-SHA256 hash)\n";
    out << "name = \"" << k.displayName << "\"\n";
    out << "created = " << k.created << "\n";
    out << "password_rounds = " << k.rounds << "\n";
    out << "password_salt = \"" << toHex(k.salt.data(), k.salt.size()) << "\"\n";
    out << "password_hash = \"" << toHex(k.hash.data(), k.hash.size()) << "\"\n";
    return writeFileAtomicHelper((std::filesystem::path(accountFolder(accountId)) / "konto.toml").string(), out.str());
}

std::vector<AccountStore::SessionEntry> AccountStore::readSessions(const std::string& accountId) const {
    std::vector<SessionEntry> list;
    std::string content;
    if (!readFileAll((std::filesystem::path(accountFolder(accountId)) / "sitzungen.toml").string(), &content)) return list;
    const std::int64_t now = nowUnix();
    std::istringstream in(content);
    std::string line;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        const std::size_t sep = line.find(' ');
        if (sep == std::string::npos) continue;
        SessionEntry e;
        e.tokenHashHex = line.substr(0, sep);
        e.expires = std::strtoll(line.substr(sep + 1).c_str(), nullptr, 10);
        if (e.tokenHashHex.size() == 64 && e.expires > now) list.push_back(std::move(e));
    }
    return list;
}

bool AccountStore::writeSessions(const std::string& accountId, const std::vector<SessionEntry>& list) const {
    std::ostringstream out;
    out << "# Active sessions (SHA-256 hashes of tokens only)\n";
    for (const SessionEntry& e : list) {
        out << e.tokenHashHex << ' ' << e.expires << '\n';
    }
    return writeFileAtomicHelper((std::filesystem::path(accountFolder(accountId)) / "sitzungen.toml").string(), out.str());
}

bool AccountStore::createSession(const std::string& accountId, std::string* tokenOut) {
    std::array<std::uint8_t, 32> raw{};
    if (!randomBytes(raw.data(), raw.size())) return false;
    // Format: "<accountId>.<64 hex>" — so validateToken searches O(1) directly in the right account folder!
    const std::string secretHex = toHex(raw.data(), raw.size());
    const std::string fullToken = accountId + "." + secretHex;
    const Sha256Digest tokenHash = sha256(fullToken.data(), fullToken.size());
    const std::string hashHex = toHex(tokenHash.data(), tokenHash.size());

    auto list = readSessions(accountId);
    list.push_back({hashHex, nowUnix() + SESSION_DURATION_SEC});
    // At most 8 simultaneous devices per account (oldest is evicted).
    if (list.size() > 8) list.erase(list.begin(), list.begin() + static_cast<std::ptrdiff_t>(list.size() - 8));
    if (!writeSessions(accountId, list)) return false;
    *tokenOut = fullToken;
    return true;
}

bool AccountStore::checkRateLimitLogin(const std::string& key, std::int64_t now) {
    if (!rateLimitActive_) return true;
    auto& q = loginFailures_[key];
    pruneTimeWindow(q, now - 300); // 5 minutes
    return q.size() < 10;
}

void AccountStore::recordLoginFailure(const std::string& key, std::int64_t now) {
    if (!rateLimitActive_) return;
    auto& q = loginFailures_[key];
    pruneTimeWindow(q, now - 300);
    q.push_back(now);
}

bool AccountStore::checkRateLimitRegister(const std::string& sourceIp, std::int64_t now) {
    if (!rateLimitActive_ || sourceIp.empty()) return true;
    auto& q = registrations_[sourceIp];
    pruneTimeWindow(q, now - 3600); // 1 hour
    return q.size() < 5;
}

void AccountStore::recordRegister(const std::string& sourceIp, std::int64_t now) {
    if (!rateLimitActive_ || sourceIp.empty()) return;
    auto& q = registrations_[sourceIp];
    pruneTimeWindow(q, now - 3600);
    q.push_back(now);
}

bool AccountStore::registerAccount(const std::string& name, const std::string& password, const std::string& sourceIp,
                                   std::string* token, std::string* displayName, std::string* error) {
    if (!isUsernameValid(name, error)) return false;
    if (!isPasswordValid(password, error)) return false;
    const std::string id = normalizeUsername(name);

    // Compute salt + PBKDF2 outside the lock so other requests do not have to wait.
    std::array<std::uint8_t, 16> salt{};
    if (!randomBytes(salt.data(), salt.size())) {
        if (error) *error = "Internal random error on the server.";
        return false;
    }
    const Sha256Digest hash = pbkdf2HmacSha256(password, salt.data(), salt.size(), pbkdf2Rounds_);

    std::lock_guard<std::mutex> lock(mutex_);
    const std::int64_t now = nowUnix();
    if (!checkRateLimitRegister(sourceIp, now)) {
        if (error) *error = "Too many registrations in a short time. Please try again later.";
        return false;
    }
    const std::filesystem::path folder = accountFolder(id);
    if (std::filesystem::exists(folder / "konto.toml")) {
        if (error) *error = "This username is already taken.";
        return false;
    }
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    if (ec) {
        if (error) *error = "Account folder could not be created.";
        return false;
    }

    AccountFile k;
    k.displayName = name;
    k.created = now;
    k.rounds = pbkdf2Rounds_;
    k.salt = salt;
    k.hash = hash;
    if (!writeAccountFile(id, k)) {
        if (error) *error = "Account could not be saved.";
        return false;
    }

    // Fresh save with random seed and today's challenges.
    Progress f;
    std::uint64_t seedRaw = 0;
    if (randomBytes(reinterpret_cast<std::uint8_t*>(&seedRaw), sizeof seedRaw)) f.seed = seedRaw | 1ull;
    else f.seed = static_cast<std::uint64_t>(now) | 1ull;
    if (values_) refreshChallenges(f, *values_, todayServerDay());
    bool corrupt = false;
    if (!saveProgress(f, (folder / "save.toml").string(), &corrupt, error)) return false;

    BuildStore bs;
    if (!writeFileAtomicHelper((folder / "builds.toml").string(), toText(bs), error)) return false;

    std::string newToken;
    if (!createSession(id, &newToken)) {
        if (error) *error = "Session could not be created.";
        return false;
    }
    recordRegister(sourceIp, now);
    if (token) *token = std::move(newToken);
    if (displayName) *displayName = k.displayName;
    return true;
}

bool AccountStore::login(const std::string& name, const std::string& password, const std::string& sourceIp,
                         std::string* token, std::string* displayName, std::string* error) {
    const std::string id = normalizeUsername(name);
    if (id.empty() || password.empty()) {
        if (error) *error = "Please enter username and password.";
        return false;
    }

    AccountFile k;
    bool found = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const std::int64_t now = nowUnix();
        if (!checkRateLimitLogin("ip:" + sourceIp, now) || !checkRateLimitLogin("u:" + id, now)) {
            if (error) *error = "Too many failed attempts. Please wait 5 minutes.";
            return false;
        }
        found = readAccountFile(id, &k);
    }

    // Even if the account is missing: compute dummy PBKDF2 so response time does not leak usernames!
    if (!found) {
        static const std::array<std::uint8_t, 16> dummySalt{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
        (void)pbkdf2HmacSha256(password, dummySalt.data(), dummySalt.size(), pbkdf2Rounds_);
        std::lock_guard<std::mutex> lock(mutex_);
        const std::int64_t now = nowUnix();
        recordLoginFailure("ip:" + sourceIp, now);
        recordLoginFailure("u:" + id, now);
        if (error) *error = "Invalid username or password.";
        return false;
    }

    const Sha256Digest computed = pbkdf2HmacSha256(password, k.salt.data(), k.salt.size(), k.rounds);
    const bool matches = constantTimeEqual(computed.data(), k.hash.data(), k.hash.size());

    std::lock_guard<std::mutex> lock(mutex_);
    const std::int64_t now = nowUnix();
    if (!matches) {
        recordLoginFailure("ip:" + sourceIp, now);
        recordLoginFailure("u:" + id, now);
        if (error) *error = "Invalid username or password.";
        return false;
    }
    std::string newToken;
    if (!createSession(id, &newToken)) {
        if (error) *error = "Session could not be created.";
        return false;
    }
    if (token) *token = std::move(newToken);
    if (displayName) *displayName = k.displayName;
    return true;
}

bool AccountStore::logout(const std::string& token) {
    const std::size_t dot = token.find('.');
    if (dot == std::string::npos || dot == 0) return false;
    const std::string id = normalizeUsername(token.substr(0, dot));
    if (id.empty()) return false;
    const Sha256Digest hash = sha256(token.data(), token.size());
    const std::string hashHex = toHex(hash.data(), hash.size());

    std::lock_guard<std::mutex> lock(mutex_);
    auto list = readSessions(id);
    const std::size_t before = list.size();
    list.erase(std::remove_if(list.begin(), list.end(), [&](const SessionEntry& e) {
                   return e.tokenHashHex.size() == hashHex.size() &&
                          constantTimeEqual(reinterpret_cast<const std::uint8_t*>(e.tokenHashHex.data()),
                                            reinterpret_cast<const std::uint8_t*>(hashHex.data()), hashHex.size());
               }),
               list.end());
    if (list.size() == before) return false;
    return writeSessions(id, list);
}

bool AccountStore::validateToken(const std::string& token, std::string* accountId, std::string* displayName) {
    const std::size_t dot = token.find('.');
    if (dot == std::string::npos || dot == 0 || token.size() - dot - 1 != 64) return false;
    const std::string id = normalizeUsername(token.substr(0, dot));
    if (id.empty() || id != token.substr(0, dot)) return false;

    const Sha256Digest hash = sha256(token.data(), token.size());
    const std::string hashHex = toHex(hash.data(), hash.size());

    std::lock_guard<std::mutex> lock(mutex_);
    AccountFile k;
    if (!readAccountFile(id, &k)) return false;
    auto list = readSessions(id);
    const std::int64_t now = nowUnix();
    bool hit = false;
    bool extended = false;
    for (SessionEntry& e : list) {
        if (e.tokenHashHex.size() == hashHex.size() &&
            constantTimeEqual(reinterpret_cast<const std::uint8_t*>(e.tokenHashHex.data()),
                              reinterpret_cast<const std::uint8_t*>(hashHex.data()), hashHex.size())) {
            hit = true;
            // Extend if more than 1 day has passed (avoids unnecessary disk writes).
            if (e.expires - now < SESSION_DURATION_SEC - 86400) {
                e.expires = now + SESSION_DURATION_SEC;
                extended = true;
            }
            break;
        }
    }
    if (!hit) return false;
    if (extended) writeSessions(id, list);
    if (accountId) *accountId = id;
    if (displayName) *displayName = k.displayName;
    return true;
}

bool AccountStore::changeName(const std::string& accountId, const std::string& newName,
                              std::string* newToken, std::string* newDisplayName, std::string* error) {
    if (!isUsernameValid(newName, error)) return false;
    const std::string newId = normalizeUsername(newName);

    std::lock_guard<std::mutex> lock(mutex_);
    AccountFile k;
    if (!readAccountFile(accountId, &k)) {
        if (error) *error = "Account not found.";
        return false;
    }
    if (k.displayName == newName) {
        if (newDisplayName) *newDisplayName = k.displayName;
        if (newToken) newToken->clear();
        return true;
    }

    namespace fs = std::filesystem;
    if (newId != accountId) {
        const fs::path oldFolder = accountFolder(accountId);
        const fs::path newFolder = accountFolder(newId);
        if (fs::exists(newFolder / "konto.toml")) {
            if (error) *error = "This username is already taken.";
            return false;
        }
        std::error_code ec;
        fs::rename(oldFolder, newFolder, ec);
        if (ec) {
            if (error) *error = "Account could not be renamed (" + ec.message() + ").";
            return false;
        }
        // Discard old sessions for the old account ID and create a fresh token for the new ID.
        writeSessions(newId, {});
        // Update any open one-time tickets to the new ID/name.
        for (auto& [tok, t] : tickets_) {
            (void)tok;
            if (t.data.accountId == accountId) {
                t.data.accountId = newId;
                t.data.displayName = newName;
            }
        }
    }

    k.displayName = newName;
    if (!writeAccountFile(newId, k)) {
        if (error) *error = "New account name could not be saved.";
        return false;
    }

    std::string tok;
    if (newId != accountId) {
        if (!createSession(newId, &tok)) {
            if (error) *error = "New session could not be created.";
            return false;
        }
    }
    if (newToken) *newToken = std::move(tok);
    if (newDisplayName) *newDisplayName = k.displayName;
    return true;
}

bool AccountStore::loadProfile(const std::string& accountId, AccountProfile* profile, std::string* error) {
    std::lock_guard<std::mutex> lock(mutex_);
    AccountFile k;
    if (!readAccountFile(accountId, &k)) {
        if (error) *error = "Account not found.";
        return false;
    }
    const std::filesystem::path folder = accountFolder(accountId);
    ProgressLoadResult loaded = loadProgress((folder / "save.toml").string());
    if (loaded.isNew) {
        loaded.progress.seed = static_cast<std::uint64_t>(nowUnix()) | 1ull;
    }
    if (values_ && refreshChallenges(loaded.progress, *values_, todayServerDay())) {
        bool corrupt = loaded.mainCorrupt;
        saveProgress(loaded.progress, (folder / "save.toml").string(), &corrupt, nullptr);
    }

    BuildStore builds;
    if (values_) {
        builds = loadBuildStore((folder / "builds.toml").string(), *values_);
        builds.current = effectiveLoadout(builds.current, *values_, &loaded.progress);
        for (int i = 0; i < LOADOUT_PRESET_SLOTS; ++i) {
            if (builds.occupied[static_cast<std::size_t>(i)]) {
                builds.slots[static_cast<std::size_t>(i)] =
                    effectiveLoadout(builds.slots[static_cast<std::size_t>(i)], *values_, &loaded.progress);
            }
        }
        // Player profile: locked or unknown parts are stripped (the server decides what is unlocked).
        builds.appearance = effectiveAppearance(builds.appearance, *values_, &loaded.progress);
    }

    if (profile) {
        profile->accountId = accountId;
        profile->displayName = k.displayName;
        profile->progress = std::move(loaded.progress);
        profile->builds = std::move(builds);
    }
    return true;
}

bool AccountStore::saveBuilds(const std::string& accountId, const BuildStore& desired,
                              BuildStore* sanitized, std::string* error,
                              std::uint64_t revision, const std::string& clientId,
                              bool* staleRejected) {
    if (staleRejected) *staleRejected = false;
    std::lock_guard<std::mutex> lock(mutex_);
    AccountFile k;
    if (!readAccountFile(accountId, &k)) {
        if (error) *error = "Account not found.";
        return false;
    }
    if (revision > 0) {
        const auto it = buildsRevisions_.find(accountId);
        if (it != buildsRevisions_.end()) {
            const BuildsRevTracker& tracker = it->second;
            if (clientId.empty()) {
                if (revision <= tracker.defaultRev) {
                    if (staleRejected) *staleRejected = true;
                    if (error) *error = "Stale loadout revision.";
                    return false;
                }
            } else {
                for (const auto& entry : tracker.byClient) {
                    if (entry.first == clientId) {
                        if (revision <= entry.second) {
                            if (staleRejected) *staleRejected = true;
                            if (error) *error = "Stale loadout revision.";
                            return false;
                        }
                        break;
                    }
                }
            }
        }
    }
    const std::filesystem::path folder = accountFolder(accountId);
    const ProgressLoadResult loaded = loadProgress((folder / "save.toml").string());
    BuildStore clean = desired;
    if (values_) {
        sanitize(clean.current, *values_);
        clean.current = effectiveLoadout(clean.current, *values_, &loaded.progress);
        for (int i = 0; i < LOADOUT_PRESET_SLOTS; ++i) {
            if (!clean.occupied[static_cast<std::size_t>(i)]) {
                clean.slots[static_cast<std::size_t>(i)] = Loadout{};
                continue;
            }
            sanitize(clean.slots[static_cast<std::size_t>(i)], *values_);
            clean.slots[static_cast<std::size_t>(i)] =
                effectiveLoadout(clean.slots[static_cast<std::size_t>(i)], *values_, &loaded.progress);
        }
        clean.appearance = effectiveAppearance(clean.appearance, *values_, &loaded.progress);
    }
    if (!writeFileAtomicHelper((folder / "builds.toml").string(), toText(clean), error)) return false;
    if (revision > 0) {
        BuildsRevTracker& tracker = buildsRevisions_[accountId];
        if (clientId.empty()) {
            tracker.defaultRev = revision;
        } else {
            bool updated = false;
            for (auto& entry : tracker.byClient) {
                if (entry.first == clientId) {
                    entry.second = revision;
                    updated = true;
                    break;
                }
            }
            if (!updated) {
                constexpr std::size_t MAX_TRACKED_CLIENTS_PER_ACCOUNT = 16;
                if (tracker.byClient.size() >= MAX_TRACKED_CLIENTS_PER_ACCOUNT) {
                    tracker.byClient.erase(tracker.byClient.begin());
                }
                tracker.byClient.emplace_back(clientId, revision);
            }
        }
    }
    if (sanitized) *sanitized = std::move(clean);
    return true;
}

bool AccountStore::markNewSeen(const std::string& accountId, const std::vector<std::string>& keys,
                               std::string* error) {
    std::lock_guard<std::mutex> lock(mutex_);
    AccountFile k;
    if (!readAccountFile(accountId, &k)) {
        if (error) *error = "Account not found.";
        return false;
    }
    const std::filesystem::path file = std::filesystem::path(accountFolder(accountId)) / "save.toml";
    ProgressLoadResult loaded = loadProgress(file.string());
    bool changed = false;
    for (const std::string& s : keys) {
        changed = clearUnseen(loaded.progress, s) || changed;
    }
    if (!changed) return true;
    bool corrupt = loaded.mainCorrupt;
    return saveProgress(loaded.progress, file.string(), &corrupt, error);
}

bool AccountStore::saveServerProgress(const std::string& accountId, const Progress& progress,
                                      std::string* error) {
    std::lock_guard<std::mutex> lock(mutex_);
    AccountFile k;
    if (!readAccountFile(accountId, &k)) {
        if (error) *error = "Account not found.";
        return false;
    }
    const std::filesystem::path file = std::filesystem::path(accountFolder(accountId)) / "save.toml";
    bool corrupt = false;
    return saveProgress(progress, file.string(), &corrupt, error);
}

bool AccountStore::createGameTicket(const std::string& accountId, GameModeRequest mode, bool isPrivate,
                                    const std::string& roomCode, std::string* ticket, std::string* error,
                                    bool hardcore, bool mirrorRandom, bool fortress) {
    std::lock_guard<std::mutex> lock(mutex_);
    AccountFile k;
    if (!readAccountFile(accountId, &k)) {
        if (error) *error = "Account not found.";
        return false;
    }
    const std::int64_t now = nowUnix();
    // Clean up expired tickets.
    for (auto it = tickets_.begin(); it != tickets_.end();) {
        if (it->second.expires <= now) it = tickets_.erase(it);
        else ++it;
    }
    std::array<std::uint8_t, 32> raw{};
    if (!randomBytes(raw.data(), raw.size())) {
        if (error) *error = "Could not create game ticket.";
        return false;
    }
    const std::string ticketHex = toHex(raw.data(), raw.size());
    TicketEntry entry;
    entry.data.accountId = accountId;
    entry.data.displayName = k.displayName;
    entry.data.mode = mode;
    entry.data.isPrivate = isPrivate;
    entry.data.roomCode = roomCode;
    entry.data.hardcore = hardcore;
    entry.data.mirrorRandom = mirrorRandom;
    entry.data.fortress = fortress;
    entry.expires = now + TICKET_DURATION_SEC;
    tickets_[ticketHex] = std::move(entry);
    if (ticket) *ticket = ticketHex;
    return true;
}

bool AccountStore::redeemGameTicket(const std::string& ticket, GameTicketData* data) {
    if (ticket.size() != 64) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = tickets_.find(ticket);
    if (it == tickets_.end()) return false;
    const std::int64_t now = nowUnix();
    const bool valid = it->second.expires > now;
    GameTicketData result = std::move(it->second.data);
    tickets_.erase(it); // One-time ticket: remove immediately!
    if (!valid) return false;
    if (data) *data = std::move(result);
    return true;
}

bool AccountStore::importState(const std::string& nameOrId, const std::string& saveText,
                               const std::string& buildsText, std::string* error) {
    const std::string id = normalizeUsername(nameOrId);
    if (id.empty()) {
        if (error) *error = "Invalid username.";
        return false;
    }
    Progress f;
    std::string parseError;
    if (!progressFromText(saveText, &f, &parseError)) {
        if (error) *error = "Save not readable: " + parseError;
        return false;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    AccountFile k;
    if (!readAccountFile(id, &k)) {
        if (error) *error = "Account not found: " + nameOrId;
        return false;
    }
    const std::filesystem::path folder = accountFolder(id);
    if (values_) refreshChallenges(f, *values_, todayServerDay());
    bool corrupt = false;
    if (!saveProgress(f, (folder / "save.toml").string(), &corrupt, error)) return false;

    if (!buildsText.empty() && values_) {
        BuildStore bs = buildStoreFromText(buildsText, *values_);
        bs.current = effectiveLoadout(bs.current, *values_, &f);
        for (int i = 0; i < LOADOUT_PRESET_SLOTS; ++i) {
            if (bs.occupied[static_cast<std::size_t>(i)]) {
                bs.slots[static_cast<std::size_t>(i)] = effectiveLoadout(bs.slots[static_cast<std::size_t>(i)], *values_, &f);
            }
        }
        if (!writeFileAtomicHelper((folder / "builds.toml").string(), toText(bs), error)) return false;
    }
    return true;
}

} // namespace milly
