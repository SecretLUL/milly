#include "core/account_api.h"
#include "core/text_helpers.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <sstream>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
using SockType = SOCKET;
inline constexpr SockType INVALID_SOCK = INVALID_SOCKET;
inline void closeSock(SockType s) { closesocket(s); }
inline void shutdownSock(SockType s) { ::shutdown(s, SD_BOTH); }
inline constexpr int SEND_FLAGS = 0;
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
using SockType = int;
inline constexpr SockType INVALID_SOCK = -1;
inline void closeSock(SockType s) { ::close(s); }
inline void shutdownSock(SockType s) { ::shutdown(s, SHUT_RDWR); }
#ifdef MSG_NOSIGNAL
inline constexpr int SEND_FLAGS = MSG_NOSIGNAL;
#else
inline constexpr int SEND_FLAGS = 0;
#endif
#endif

namespace milly {

namespace {

inline constexpr std::size_t MAX_HEADER_BYTES = 8 * 1024;
inline constexpr std::size_t MAX_BODY_BYTES = 128 * 1024;
inline constexpr int MAX_PARALLEL_WORKERS = 16;

int waitReadable(SockType s, int timeoutMs) {
#ifdef _WIN32
    fd_set rfds;
    FD_ZERO(&rfds);
    FD_SET(s, &rfds);
    timeval tv{};
    tv.tv_sec = timeoutMs / 1000;
    tv.tv_usec = (timeoutMs % 1000) * 1000;
    return ::select(0, &rfds, nullptr, nullptr, &tv);
#else
    pollfd pfd{};
    pfd.fd = s;
    pfd.events = POLLIN;
    return ::poll(&pfd, 1, timeoutMs);
#endif
}

int recvWithShutdown(SockType s, char* buf, int len, const std::atomic<bool>& running,
                     std::chrono::steady_clock::time_point deadline) {
    while (running.load()) {
        const auto now = std::chrono::steady_clock::now();
        if (now >= deadline) return -1;
        const auto remMs = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count();
        const int waitMs = static_cast<int>(std::clamp<long long>(remMs, 1, 100));
        const int r = waitReadable(s, waitMs);
        if (r < 0) {
#ifndef _WIN32
            if (errno == EINTR) continue;
#endif
            return -1;
        }
        if (r == 0) continue;
        if (!running.load()) return -1;
        return static_cast<int>(::recv(s, buf, len, 0));
    }
    return -1;
}

std::string statusText(int code) {
    switch (code) {
    case 200: return "OK";
    case 400: return "Bad Request";
    case 401: return "Unauthorized";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 409: return "Conflict";
    case 413: return "Payload Too Large";
    case 429: return "Too Many Requests";
    case 503: return "Service Unavailable";
    default: return "Internal Server Error";
    }
}

void setTimeout(SockType s, int seconds) {
#ifdef _WIN32
    const DWORD ms = static_cast<DWORD>(seconds * 1000);
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&ms), sizeof ms);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&ms), sizeof ms);
#else
    timeval tv{};
    tv.tv_sec = seconds;
    tv.tv_usec = 0;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
#endif
}

bool sendAll(SockType s, const std::string& data) {
    std::size_t sent = 0;
    while (sent < data.size()) {
        const int n = static_cast<int>(
            ::send(s, data.data() + sent, static_cast<int>(data.size() - sent), SEND_FLAGS));
        if (n <= 0) return false;
        sent += static_cast<std::size_t>(n);
    }
    return true;
}

void sendHttpResponse(SockType s, int code, const std::string& json) {
    std::ostringstream out;
    out << "HTTP/1.1 " << code << ' ' << statusText(code) << "\r\n"
        << "Content-Type: application/json; charset=utf-8\r\n"
        << "Cache-Control: no-store\r\n"
        << "X-Content-Type-Options: nosniff\r\n"
        << "Content-Length: " << json.size() << "\r\n"
        << "Connection: close\r\n\r\n"
        << json;
    sendAll(s, out.str());
}

std::string extractBearerToken(const std::unordered_map<std::string, std::string>& headers) {
    const auto it = headers.find("authorization");
    if (it == headers.end()) return {};
    const std::string& v = it->second;
    if (v.size() < 8) return {};
    if (toLower(v.substr(0, 7)) != "bearer ") return {};
    return trim(v.substr(7));
}

void appendUtf8(std::string& dst, std::uint32_t cp) {
    if (cp <= 0x7Fu) {
        dst.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFu) {
        dst.push_back(static_cast<char>(0xC0u | (cp >> 6)));
        dst.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0xFFFFu) {
        dst.push_back(static_cast<char>(0xE0u | (cp >> 12)));
        dst.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        dst.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    }
}

bool parseJsonString(const std::string& s, std::size_t& pos, std::string& out) {
    if (pos >= s.size() || s[pos] != '"') return false;
    ++pos;
    out.clear();
    while (pos < s.size()) {
        const char c = s[pos++];
        if (c == '"') return true;
        if (c == '\\') {
            if (pos >= s.size()) return false;
            const char e = s[pos++];
            switch (e) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u': {
                if (pos + 4 > s.size()) return false;
                std::uint32_t cp = 0;
                for (int i = 0; i < 4; ++i) {
                    const char h = s[pos++];
                    cp <<= 4;
                    if (h >= '0' && h <= '9') cp |= static_cast<std::uint32_t>(h - '0');
                    else if (h >= 'a' && h <= 'f') cp |= static_cast<std::uint32_t>(10 + h - 'a');
                    else if (h >= 'A' && h <= 'F') cp |= static_cast<std::uint32_t>(10 + h - 'A');
                    else return false;
                }
                appendUtf8(out, cp);
                break;
            }
            default: return false;
            }
        } else {
            out.push_back(c);
        }
    }
    return false;
}

} // namespace

// ---------------------------------------------------------------------------
// JSON helpers
// ---------------------------------------------------------------------------

std::string jsonEscape(const std::string& text) {
    std::string out;
    out.reserve(text.size() + 16);
    for (unsigned char c : text) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20u) {
                char buf[8];
                std::snprintf(buf, sizeof buf, "\\u%04x", static_cast<unsigned>(c));
                out += buf;
            } else {
                out.push_back(static_cast<char>(c));
            }
            break;
        }
    }
    return out;
}

bool jsonParseFlat(const std::string& json, std::unordered_map<std::string, std::string>& fields) {
    fields.clear();
    std::size_t pos = 0;
    auto skipWs = [&]() {
        while (pos < json.size() && std::isspace(static_cast<unsigned char>(json[pos]))) ++pos;
    };
    skipWs();
    if (pos >= json.size() || json[pos] != '{') return false;
    ++pos;
    skipWs();
    if (pos < json.size() && json[pos] == '}') return true;

    while (pos < json.size()) {
        skipWs();
        std::string key;
        if (!parseJsonString(json, pos, key)) return false;
        skipWs();
        if (pos >= json.size() || json[pos] != ':') return false;
        ++pos;
        skipWs();
        if (pos >= json.size()) return false;

        std::string val;
        if (json[pos] == '"') {
            if (!parseJsonString(json, pos, val)) return false;
        } else {
            const std::size_t start = pos;
            while (pos < json.size() && json[pos] != ',' && json[pos] != '}' &&
                   !std::isspace(static_cast<unsigned char>(json[pos]))) {
                ++pos;
            }
            if (pos == start) return false;
            val = json.substr(start, pos - start);
        }
        fields[std::move(key)] = std::move(val);
        skipWs();
        if (pos >= json.size()) return false;
        if (json[pos] == '}') return true;
        if (json[pos] != ',') return false;
        ++pos;
    }
    return false;
}

// ---------------------------------------------------------------------------
// AccountApiServer
// ---------------------------------------------------------------------------

AccountApiServer::AccountApiServer(std::shared_ptr<AccountStore> accounts, const CoopServer* gameServer,
                                   std::shared_ptr<const Values> values, std::uint16_t udpPort)
    : accounts_(std::move(accounts)),
      diagnostics_(accounts_ ? accounts_->dataDir() : std::string{}),
      gameServer_(gameServer),
      values_(std::move(values)),
      udpPort_(udpPort) {}

AccountApiServer::~AccountApiServer() {
    stop();
}

bool AccountApiServer::start(const std::string& bindAddress, std::uint16_t port, std::string* error) {
    stop();
    if (!accounts_) {
        if (error) *error = "AccountStore missing.";
        return false;
    }
    if (!netInit()) {
        if (error) *error = "Network could not be initialized.";
        return false;
    }

    SockType s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCK) {
        netShutdown();
        if (error) *error = "Could not create TCP socket.";
        return false;
    }

    int yes = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&yes), sizeof yes);

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (bindAddress.empty() || bindAddress == "0.0.0.0") {
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
    } else if (::inet_pton(AF_INET, bindAddress.c_str(), &addr.sin_addr) != 1) {
        closeSock(s);
        netShutdown();
        if (error) *error = "Invalid bind address: " + bindAddress;
        return false;
    }

    if (::bind(s, reinterpret_cast<const sockaddr*>(&addr), sizeof addr) != 0) {
        closeSock(s);
        netShutdown();
        if (error) *error = "API port " + std::to_string(port) + " could not be bound.";
        return false;
    }
    if (::listen(s, 32) != 0) {
        closeSock(s);
        netShutdown();
        if (error) *error = "Could not listen on API port.";
        return false;
    }

    sockaddr_in actual{};
    socklen_t len = sizeof actual;
    if (::getsockname(s, reinterpret_cast<sockaddr*>(&actual), &len) == 0) {
        port_ = ntohs(actual.sin_port);
    } else {
        port_ = port;
    }

    listenSock_ = static_cast<std::intptr_t>(s);
    running_.store(true);
    acceptThread_ = std::thread(&AccountApiServer::acceptLoop, this);
    return true;
}

void AccountApiServer::stop() {
    if (running_.exchange(false)) {
        if (acceptThread_.joinable()) acceptThread_.join();
        if (listenSock_ != static_cast<std::intptr_t>(INVALID_SOCK) && listenSock_ != -1) {
            closeSock(static_cast<SockType>(listenSock_));
            listenSock_ = -1;
        }
        std::vector<std::shared_ptr<WorkerEntry>> toJoin;
        {
            std::lock_guard<std::mutex> lock(workersMutex_);
            for (auto& entry : workers_) {
                if (entry->sock != static_cast<std::intptr_t>(INVALID_SOCK) && entry->sock != -1) {
                    shutdownSock(static_cast<SockType>(entry->sock));
                }
            }
            toJoin.swap(workers_);
        }
        for (auto& entry : toJoin) {
            if (entry->thread.joinable()) entry->thread.join();
        }
        port_ = 0;
        netShutdown();
    }
}

void AccountApiServer::reapFinishedWorkers() {
    std::vector<std::shared_ptr<WorkerEntry>> done;
    {
        std::lock_guard<std::mutex> lock(workersMutex_);
        auto it = workers_.begin();
        while (it != workers_.end()) {
            if ((*it)->finished) {
                done.push_back(std::move(*it));
                it = workers_.erase(it);
            } else {
                ++it;
            }
        }
    }
    for (auto& entry : done) {
        if (entry->thread.joinable()) entry->thread.join();
    }
}

void AccountApiServer::acceptLoop() {
    const SockType ls = static_cast<SockType>(listenSock_);
    while (running_.load()) {
        const int r = waitReadable(ls, 200); // 200 ms so stop() finishes promptly
        reapFinishedWorkers();
        if (r <= 0 || !running_.load()) continue;

        sockaddr_in peer{};
        socklen_t peerLen = sizeof peer;
        SockType cs = ::accept(ls, reinterpret_cast<sockaddr*>(&peer), &peerLen);
        if (cs == INVALID_SOCK) continue;

        if (!running_.load()) {
            closeSock(cs);
            break;
        }

        if (activeWorkers_.load() >= MAX_PARALLEL_WORKERS) {
            setTimeout(cs, 2);
            sendHttpResponse(cs, 503, "{\"ok\":false,\"error\":\"Server temporarily busy.\"}");
            closeSock(cs);
            continue;
        }

        char ipBuf[INET_ADDRSTRLEN] = {};
        ::inet_ntop(AF_INET, &peer.sin_addr, ipBuf, sizeof ipBuf);
        std::string peerIp = ipBuf;

        auto entry = std::make_shared<WorkerEntry>();
        entry->sock = static_cast<std::intptr_t>(cs);
        ++activeWorkers_;
        {
            std::lock_guard<std::mutex> lock(workersMutex_);
            workers_.push_back(entry);
            entry->thread = std::thread([this, entry, ip = std::move(peerIp)]() {
                handleConnection(entry, ip);
                {
                    std::lock_guard<std::mutex> finishLock(workersMutex_);
                    entry->finished = true;
                }
                --activeWorkers_;
            });
        }
    }
}

void AccountApiServer::handleConnection(const std::shared_ptr<WorkerEntry>& entry, std::string peerIp) {
    const SockType s = static_cast<SockType>(entry->sock);
    struct SockGuard {
        AccountApiServer* self;
        std::shared_ptr<WorkerEntry> entry;
        SockType sock;
        ~SockGuard() {
            {
                std::lock_guard<std::mutex> lock(self->workersMutex_);
                entry->sock = static_cast<std::intptr_t>(INVALID_SOCK);
            }
            closeSock(sock);
        }
    } sockGuard{this, entry, s};

    setTimeout(s, 5);
    const auto readDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);

    std::string buffer;
    buffer.reserve(4096);
    std::size_t headerEnd = std::string::npos;
    char tmp[2048];
    while (headerEnd == std::string::npos && buffer.size() < MAX_HEADER_BYTES) {
        const int n = recvWithShutdown(s, tmp, static_cast<int>(sizeof tmp), running_, readDeadline);
        if (n <= 0) return;
        buffer.append(tmp, static_cast<std::size_t>(n));
        headerEnd = buffer.find("\r\n\r\n");
    }
    if (headerEnd == std::string::npos) {
        sendHttpResponse(s, 400, "{\"ok\":false,\"error\":\"Request header too large or incomplete.\"}");
        return;
    }

    // Parse request line and headers.
    std::istringstream head(buffer.substr(0, headerEnd));
    std::string startLine;
    if (!std::getline(head, startLine)) return;
    if (!startLine.empty() && startLine.back() == '\r') startLine.pop_back();

    std::string method, path, proto;
    {
        std::istringstream sz(startLine);
        sz >> method >> path >> proto;
    }
    const std::size_t queryPos = path.find('?');
    if (queryPos != std::string::npos) path.resize(queryPos);

    std::unordered_map<std::string, std::string> headers;
    std::string line;
    while (std::getline(head, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const std::size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        headers[toLower(trim(line.substr(0, colon)))] = trim(line.substr(colon + 1));
    }

    std::size_t contentLen = 0;
    if (const auto it = headers.find("content-length"); it != headers.end()) {
        contentLen = static_cast<std::size_t>(std::strtoull(it->second.c_str(), nullptr, 10));
    }
    if (contentLen > MAX_BODY_BYTES) {
        sendHttpResponse(s, 413, "{\"ok\":false,\"error\":\"Request too large.\"}");
        return;
    }

    std::string body = buffer.substr(headerEnd + 4);
    while (body.size() < contentLen) {
        const std::size_t rest = std::min<std::size_t>(sizeof tmp, contentLen - body.size());
        const int n = recvWithShutdown(s, tmp, static_cast<int>(rest), running_, readDeadline);
        if (n <= 0) return;
        body.append(tmp, static_cast<std::size_t>(n));
    }
    if (body.size() > contentLen) body.resize(contentLen);
    if (!running_.load()) return;

    // Take real client IP from NPM header (NPM protects X-Real-IP against spoofing).
    std::string sourceIp = peerIp;
    if (const auto it = headers.find("x-real-ip"); it != headers.end() && !it->second.empty()) {
        sourceIp = it->second;
    }

    int code = 200;
    std::string responseJson;
    processRequest(method, path, headers, body, sourceIp, &code, &responseJson);
    if (!running_.load()) return;
    sendHttpResponse(s, code, responseJson);
}

void AccountApiServer::processRequest(const std::string& method, const std::string& path,
                                      const std::unordered_map<std::string, std::string>& headers,
                                      const std::string& body, const std::string& sourceIp,
                                      int* statusCode, std::string* responseJson) {
    auto errorResponse = [&](int code, const std::string& text) {
        *statusCode = code;
        *responseJson = "{\"ok\":false,\"error\":\"" + jsonEscape(text) + "\"}";
    };

    auto updateMetaJson = [&](bool withProtocol) -> std::string {
        std::string out;
        if (withProtocol) out += ",\"protocol\":" + std::to_string(NET_PROTOCOL_VERSION);
        if (gameServer_ && gameServer_->updateSource().ready()) {
            const UpdateManifest& m = gameServer_->updateSource().manifest();
            out += ",\"update_build\":" + std::to_string(m.revision);
            if (!m.version.empty()) {
                out += ",\"update_version\":\"" + jsonEscape(m.version) + "\"";
            }
        }
        return out;
    };

    if (method == "GET" && path == "/api/health") {
        *statusCode = 200;
        *responseJson = "{\"ok\":true,\"protocol\":" + std::to_string(NET_PROTOCOL_VERSION) +
                        ",\"udp_port\":" + std::to_string(udpPort_) + updateMetaJson(false) + "}";
        return;
    }

    if (method == "POST" && path == "/api/register") {
        std::unordered_map<std::string, std::string> fields;
        if (!jsonParseFlat(body, fields)) {
            errorResponse(400, "Invalid JSON.");
            return;
        }
        std::string token, name, error;
        if (!accounts_->registerAccount(fields["name"], fields["password"], sourceIp, &token, &name, &error)) {
            const int code = error.find("already taken") != std::string::npos ? 409
                             : (error.find("Too many") != std::string::npos ? 429 : 400);
            errorResponse(code, error);
            return;
        }
        *statusCode = 200;
        *responseJson = "{\"ok\":true,\"token\":\"" + jsonEscape(token) + "\",\"name\":\"" + jsonEscape(name) + "\"}";
        return;
    }

    if (method == "POST" && path == "/api/login") {
        std::unordered_map<std::string, std::string> fields;
        if (!jsonParseFlat(body, fields)) {
            errorResponse(400, "Invalid JSON.");
            return;
        }
        std::string token, name, error;
        if (!accounts_->login(fields["name"], fields["password"], sourceIp, &token, &name, &error)) {
            const int code = error.find("Too many") != std::string::npos ? 429 : 401;
            errorResponse(code, error);
            return;
        }
        *statusCode = 200;
        *responseJson = "{\"ok\":true,\"token\":\"" + jsonEscape(token) + "\",\"name\":\"" + jsonEscape(name) + "\"}";
        return;
    }

    if (method == "POST" && path == "/api/logout") {
        const std::string token = extractBearerToken(headers);
        if (!token.empty()) accounts_->logout(token);
        *statusCode = 200;
        *responseJson = "{\"ok\":true}";
        return;
    }

    if (method == "POST" && path == "/api/diagnostics") {
        std::unordered_map<std::string, std::string> fields;
        if (!jsonParseFlat(body, fields)) {
            errorResponse(400, "Invalid JSON.");
            return;
        }
        DiagnosticsEntry in;
        in.type = fields["type"];
        in.version = fields["version"];
        in.session = fields["session"];
        in.report = fields["report"];
        std::string fileName, error;
        int code = 500;
        if (!diagnostics_.saveReport(in, sourceIp, &fileName, &error, &code)) {
            errorResponse(code, error);
            return;
        }
        std::printf("[Diagnostics] Anonymous report saved: %s (type=%s, %zu bytes)\n",
                    fileName.c_str(), in.type.c_str(), in.report.size());
        std::fflush(stdout);
        *statusCode = 200;
        *responseJson = "{\"ok\":true,\"id\":\"" + jsonEscape(fileName) + "\"}";
        return;
    }

    // All following endpoints require a valid session token.
    const std::string token = extractBearerToken(headers);
    std::string accountId, displayName;
    if (token.empty() || !accounts_->validateToken(token, &accountId, &displayName)) {
        errorResponse(401, "Session invalid or expired. Please log in again.");
        return;
    }

    if (method == "POST" && path == "/api/name") {
        std::unordered_map<std::string, std::string> fields;
        if (!jsonParseFlat(body, fields)) {
            errorResponse(400, "Invalid JSON.");
            return;
        }
        if (gameServer_ && gameServer_->accountActive(accountId)) {
            errorResponse(409, "Please leave your active match or lobby before changing your name.");
            return;
        }
        std::string newToken, newName, error;
        if (!accounts_->changeName(accountId, fields["name"], &newToken, &newName, &error)) {
            const int code = error.find("already taken") != std::string::npos ? 409 : 400;
            errorResponse(code, error);
            return;
        }
        *statusCode = 200;
        *responseJson = "{\"ok\":true,\"name\":\"" + jsonEscape(newName) +
                        "\",\"token\":\"" + jsonEscape(newToken) + "\"}";
        return;
    }

    if (method == "GET" && path == "/api/profile") {
        AccountProfile profile;
        std::string error;
        if (!accounts_->loadProfile(accountId, &profile, &error)) {
            errorResponse(500, error);
            return;
        }
        *statusCode = 200;
        *responseJson = "{\"ok\":true,\"name\":\"" + jsonEscape(profile.displayName) +
                        "\",\"progress\":\"" + jsonEscape(toText(profile.progress)) +
                        "\",\"builds\":\"" + jsonEscape(toText(profile.builds)) + "\"" + updateMetaJson(true) + "}";
        return;
    }

    if (method == "PUT" && path == "/api/builds") {
        std::unordered_map<std::string, std::string> fields;
        if (!jsonParseFlat(body, fields) || !values_) {
            errorResponse(400, "Invalid JSON.");
            return;
        }
        std::uint64_t revision = 0;
        if (const auto it = fields.find("revision"); it != fields.end() && !it->second.empty()) {
            const std::string& revText = it->second;
            const bool allDigits = std::all_of(revText.begin(), revText.end(),
                                               [](unsigned char ch) { return ch >= '0' && ch <= '9'; });
            if (!allDigits) {
                errorResponse(400, "Invalid revision.");
                return;
            }
            errno = 0;
            char* endPtr = nullptr;
            const unsigned long long parsed = std::strtoull(revText.c_str(), &endPtr, 10);
            if (errno == ERANGE || endPtr != revText.c_str() + revText.size()) {
                errorResponse(400, "Invalid revision.");
                return;
            }
            revision = static_cast<std::uint64_t>(parsed);
        }
        std::string clientId;
        if (const auto it = fields.find("client_id"); it != fields.end()) {
            clientId = it->second.substr(0, 64);
        }
        const BuildStore desired = buildStoreFromText(fields["builds"], *values_);
        BuildStore sanitized;
        std::string error;
        bool staleRejected = false;
        if (!accounts_->saveBuilds(accountId, desired, &sanitized, &error, revision, clientId, &staleRejected)) {
            errorResponse(staleRejected ? 409 : 500, error);
            return;
        }
        *statusCode = 200;
        *responseJson = "{\"ok\":true,\"builds\":\"" + jsonEscape(toText(sanitized)) + "\"}";
        return;
    }

    if (method == "POST" && path == "/api/mark-seen") {
        std::unordered_map<std::string, std::string> fields;
        if (!jsonParseFlat(body, fields)) {
            errorResponse(400, "Invalid JSON.");
            return;
        }
        std::vector<std::string> keys;
        std::istringstream in(fields["keys"]);
        std::string line;
        while (std::getline(in, line)) {
            line = trim(line);
            if (!line.empty()) keys.push_back(std::move(line));
        }
        std::string error;
        if (!accounts_->markNewSeen(accountId, keys, &error)) {
            errorResponse(500, error);
            return;
        }
        *statusCode = 200;
        *responseJson = "{\"ok\":true}";
        return;
    }

    if (method == "GET" && path == "/api/rooms") {
        std::string lines;
        if (gameServer_) {
            for (const OpenRoomInfo& r : gameServer_->openRooms()) {
                lines += r.code + "|" + r.hostName + "|" + std::to_string(r.players) + "|" +
                         std::to_string(r.maxPlayers) + "|" + (r.inGame ? "1" : "0") + "|" +
                         std::to_string(r.wave) + "|" + (r.hardcore ? "1" : "0") + "|" +
                         (r.isPvp1v1 ? "1" : "0") + "|" + (r.mirrorRandom ? "1" : "0") + "|" +
                         (r.fortress ? "1" : "0") + "\n";
            }
        }
        *statusCode = 200;
        *responseJson = "{\"ok\":true,\"rooms\":\"" + jsonEscape(lines) + "\"" + updateMetaJson(true) + "}";
        return;
    }

    if (method == "POST" && path == "/api/ticket") {
        std::unordered_map<std::string, std::string> fields;
        if (!jsonParseFlat(body, fields)) {
            errorResponse(400, "Invalid JSON.");
            return;
        }
        const std::string& modeText = fields["mode"];
        GameModeRequest mode = GameModeRequest::Solo;
        if (modeText == "coop_create") mode = GameModeRequest::CoopCreate;
        else if (modeText == "coop_join") mode = GameModeRequest::CoopJoin;
        else if (modeText == "pvp1v1_create") mode = GameModeRequest::Pvp1v1Create;
        else if (modeText == "pvp1v1_join") mode = GameModeRequest::Pvp1v1Join;
        else if (modeText != "solo" && !modeText.empty()) {
            errorResponse(400, "Unknown game mode.");
            return;
        }
        const bool isPrivate = fields["private"] == "1" || fields["private"] == "true";
        const bool hardcore = fields["hardcore"] == "1" || fields["hardcore"] == "true";
        const bool mirrorRandom = fields["mirror"] == "1" || fields["mirror"] == "true";
        const bool fortress = fields["fortress"] == "1" || fields["fortress"] == "true";
        const std::string code = fields["code"];

        std::string ticket, error;
        if (!accounts_->createGameTicket(accountId, mode, isPrivate, code, &ticket, &error, hardcore, mirrorRandom,
                                         fortress)) {
            errorResponse(500, error);
            return;
        }
        *statusCode = 200;
        *responseJson = "{\"ok\":true,\"ticket\":\"" + jsonEscape(ticket) +
                        "\",\"udp_port\":\"" + std::to_string(udpPort_) + "\"" + updateMetaJson(true) + "}";
        return;
    }

    errorResponse(404, "Endpoint not found.");
}

} // namespace milly
