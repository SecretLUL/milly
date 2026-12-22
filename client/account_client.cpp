#include "client/account_client.h"

#include "client/update_start.h"
#include "core/account_api.h"
#include "core/text_helpers.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <thread>
#include <unordered_map>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>
#elif defined(MILLY_MIT_LIBCURL)
#include <curl/curl.h>
#endif

namespace milly {

namespace {

#ifdef _WIN32
std::wstring toWide(const std::string& utf8) {
    if (utf8.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring w(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), w.data(), n);
    return w;
}
#endif

std::vector<OpenRoomInfo> parseRoomsText(const std::string& text) {
    std::vector<OpenRoomInfo> liste;
    std::istringstream ein(text);
    std::string zeile;
    while (std::getline(ein, zeile)) {
        zeile = trim(zeile);
        if (zeile.empty()) continue;
        std::vector<std::string> teile;
        std::size_t a = 0;
        while (a <= zeile.size()) {
            std::size_t e = zeile.find('|', a);
            if (e == std::string::npos) e = zeile.size();
            teile.push_back(zeile.substr(a, e - a));
            a = e + 1;
        }
        if (teile.size() < 6) continue;
        OpenRoomInfo info;
        info.code = teile[0];
        info.hostName = teile[1];
        info.players = std::atoi(teile[2].c_str());
        info.maxPlayers = std::atoi(teile[3].c_str());
        info.inGame = teile[4] == "1";
        info.wave = std::atoi(teile[5].c_str());
        if (teile.size() >= 7) info.hardcore = teile[6] == "1";
        if (teile.size() >= 8) info.isPvp1v1 = teile[7] == "1";
        if (teile.size() >= 9) info.mirrorRandom = teile[8] == "1";
        if (teile.size() >= 10) info.fortress = teile[9] == "1";
        liste.push_back(std::move(info));
    }
    return liste;
}

void checkServerUpdateMeta(const std::unordered_map<std::string, std::string>& fields) {
    unsigned protocol = 0;
    std::uint64_t revision = 0;
    std::string version;
    if (const auto it = fields.find("protocol"); it != fields.end() && !it->second.empty()) {
        protocol = static_cast<unsigned>(std::strtoul(it->second.c_str(), nullptr, 10));
    }
    if (const auto it = fields.find("update_build"); it != fields.end() && !it->second.empty()) {
        revision = static_cast<std::uint64_t>(std::strtoull(it->second.c_str(), nullptr, 10));
    }
    if (const auto it = fields.find("update_version"); it != fields.end()) {
        version = it->second;
    }
    if (protocol > 0 || revision > 0) {
        notifyServerUpdateState(protocol, revision, version);
    }
}

} // namespace

HttpResponse httpRequest(const std::string& baseUrl, const std::string& method, const std::string& path,
                        const std::string& bodyJson, const std::string& bearerToken) {
    HttpResponse res;
#ifndef _WIN32
#if defined(MILLY_MIT_LIBCURL)
    static std::once_flag curlInitEinmal;
    std::call_once(curlInitEinmal, []() { curl_global_init(CURL_GLOBAL_DEFAULT); });

    std::string vollUrl = baseUrl;
    while (!vollUrl.empty() && vollUrl.back() == '/') vollUrl.pop_back();
    if (!path.empty() && path.front() != '/') vollUrl += '/';
    vollUrl += path;

    CURL* curl = curl_easy_init();
    if (!curl) {
        res.error = "Could not open network session.";
        return res;
    }

    struct curl_slist* headers = nullptr;
    headers = curl_slist_append(headers, "Content-Type: application/json; charset=utf-8");
    headers = curl_slist_append(headers, "Cache-Control: no-cache, no-store");
    headers = curl_slist_append(headers, "Pragma: no-cache");
    if (!bearerToken.empty()) {
        const std::string auth = "Authorization: Bearer " + bearerToken;
        headers = curl_slist_append(headers, auth.c_str());
    }

    std::string daten;
    auto schreibeAntwort = +[](char* ptr, std::size_t size, std::size_t nmemb, void* userdata) -> std::size_t {
        const std::size_t bytes = size * nmemb;
        auto* ziel = static_cast<std::string*>(userdata);
        constexpr std::size_t MAX_BYTES = 512 * 1024;
        if (ziel->size() >= MAX_BYTES) return bytes;
        const std::size_t kopie = std::min(bytes, MAX_BYTES - ziel->size());
        ziel->append(ptr, kopie);
        return bytes;
    };

    curl_easy_setopt(curl, CURLOPT_URL, vollUrl.c_str());
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "Milly/1.0");
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 6000L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, 12000L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 3L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, schreibeAntwort);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &daten);

    if (method == "POST") {
        curl_easy_setopt(curl, CURLOPT_POST, 1L);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, bodyJson.data());
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(bodyJson.size()));
    } else if (method != "GET") {
        curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, method.c_str());
        if (!bodyJson.empty()) {
            curl_easy_setopt(curl, CURLOPT_POSTFIELDS, bodyJson.data());
            curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(bodyJson.size()));
        }
    }

    const CURLcode rc = curl_easy_perform(curl);
    if (rc != CURLE_OK) {
        if (rc == CURLE_OPERATION_TIMEDOUT) res.error = "Timed out while connecting to the server.";
        else if (rc == CURLE_PEER_FAILED_VERIFICATION || rc == CURLE_SSL_CONNECT_ERROR || rc == CURLE_SSL_CACERT_BADFILE)
            res.error = "Could not verify secure HTTPS connection.";
        else if (rc == CURLE_URL_MALFORMAT) res.error = "Invalid server address: " + baseUrl;
        else res.error = "Server unreachable (offline or no internet connection).";
        curl_slist_free_all(headers);
        curl_easy_cleanup(curl);
        return res;
    }

    long statusCode = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &statusCode);
    res.connected = true;
    res.statusCode = static_cast<int>(statusCode);
    res.body = std::move(daten);

    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    return res;
#else
    (void)baseUrl;
    (void)method;
    (void)path;
    (void)bodyJson;
    (void)bearerToken;
    res.error = "HTTPS client was built without libcurl.";
    return res;
#endif
#else
    std::string vollUrl = baseUrl;
    while (!vollUrl.empty() && vollUrl.back() == '/') vollUrl.pop_back();
    if (!path.empty() && path.front() != '/') vollUrl += '/';
    vollUrl += path;

    const std::wstring wUrl = toWide(vollUrl);
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof uc;
    wchar_t hostBuf[256] = {};
    wchar_t pathBuf[1024] = {};
    uc.lpszHostName = hostBuf;
    uc.dwHostNameLength = static_cast<DWORD>(std::size(hostBuf));
    uc.lpszUrlPath = pathBuf;
    uc.dwUrlPathLength = static_cast<DWORD>(std::size(pathBuf));
    if (!WinHttpCrackUrl(wUrl.c_str(), static_cast<DWORD>(wUrl.size()), 0, &uc)) {
        res.error = "Invalid server address: " + baseUrl;
        return res;
    }

    const bool isHttps = uc.nScheme == INTERNET_SCHEME_HTTPS;
    HINTERNET hSession = WinHttpOpen(L"Milly/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) {
        res.error = "Could not open network session.";
        return res;
    }
    WinHttpSetTimeouts(hSession, 5000, 6000, 6000, 12000);

    HINTERNET hConnect = WinHttpConnect(hSession, hostBuf, uc.nPort, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        res.error = "Server unreachable.";
        return res;
    }

    const std::wstring wMethod = toWide(method);
    const DWORD flags = (isHttps ? WINHTTP_FLAG_SECURE : 0) | WINHTTP_FLAG_REFRESH;
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, wMethod.c_str(), pathBuf, nullptr,
                                            WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        res.error = "Could not prepare request.";
        return res;
    }

    std::wstring headers = L"Content-Type: application/json; charset=utf-8\r\n"
                           L"Cache-Control: no-cache, no-store\r\n"
                           L"Pragma: no-cache\r\n";
    if (!bearerToken.empty()) {
        headers += L"Authorization: Bearer " + toWide(bearerToken) + L"\r\n";
    }

    const void* bodyPtr = bodyJson.empty() ? WINHTTP_NO_REQUEST_DATA : bodyJson.data();
    const DWORD bodyLen = static_cast<DWORD>(bodyJson.size());
    const BOOL sent = WinHttpSendRequest(hRequest, headers.c_str(), static_cast<DWORD>(headers.size()),
                                         const_cast<void*>(bodyPtr), bodyLen, bodyLen, 0);
    if (!sent || !WinHttpReceiveResponse(hRequest, nullptr)) {
        const DWORD err = GetLastError();
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        if (err == ERROR_WINHTTP_TIMEOUT) res.error = "Timed out while connecting to the server.";
        else if (err == ERROR_WINHTTP_SECURE_FAILURE) res.error = "Could not verify secure HTTPS connection.";
        else res.error = "Server unreachable (offline or no internet connection).";
        return res;
    }

    DWORD statusCode = 0;
    DWORD statusSize = sizeof statusCode;
    WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusSize, WINHTTP_NO_HEADER_INDEX);
    res.connected = true;
    res.statusCode = static_cast<int>(statusCode);

    std::string daten;
    for (;;) {
        DWORD verfuegbar = 0;
        if (!WinHttpQueryDataAvailable(hRequest, &verfuegbar) || verfuegbar == 0) break;
        const std::size_t alt = daten.size();
        if (alt + verfuegbar > 512 * 1024) break;
        daten.resize(alt + verfuegbar);
        DWORD gelesen = 0;
        if (!WinHttpReadData(hRequest, daten.data() + alt, verfuegbar, &gelesen) || gelesen == 0) {
            daten.resize(alt);
            break;
        }
        daten.resize(alt + gelesen);
    }
    res.body = std::move(daten);

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return res;
#endif
}

bool loadSession(const std::string& datei, SavedSession* out) {
    std::ifstream ein(datei, std::ios::binary);
    if (!ein) return false;
    SavedSession s;
    std::string zeile;
    while (std::getline(ein, zeile)) {
        const std::size_t eq = zeile.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = trim(zeile.substr(0, eq));
        const std::string v = stripQuotes(zeile.substr(eq + 1));
        if (k == "token") s.token = v;
        else if (k == "name") s.name = v;
        else if (k == "api") s.apiUrl = v;
    }
    if (s.token.empty()) return false;
    if (out) *out = std::move(s);
    return true;
}

bool saveSession(const std::string& datei, const SavedSession& s) {
    std::ofstream aus(datei, std::ios::binary | std::ios::trunc);
    if (!aus) return false;
    aus << "# Gespeicherte Online-Sitzung von Milly (nur Sitzungs-Token, kein Passwort).\n";
    aus << "name = \"" << s.name << "\"\n";
    aus << "api = \"" << s.apiUrl << "\"\n";
    aus << "token = \"" << s.token << "\"\n";
    return static_cast<bool>(aus);
}

void deleteSession(const std::string& datei) {
    std::error_code ec;
    std::filesystem::remove(datei, ec);
}

// ---------------------------------------------------------------------------
// AccountClient
// ---------------------------------------------------------------------------

AccountClient::AccountClient(std::shared_ptr<const Values> values, std::string sessionFile)
    : core_(std::make_shared<Core>()) {
    core_->values = std::move(values);
    core_->sessionFile = std::move(sessionFile);
    std::uint8_t raw[8]{};
    if (!randomBytes(raw, sizeof raw)) {
        const auto now = static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
        for (int i = 0; i < 8; ++i) raw[i] = static_cast<std::uint8_t>((now >> (i * 8)) & 0xFFu);
    }
    static constexpr char HEX[] = "0123456789abcdef";
    core_->buildsClientId.reserve(16);
    for (std::uint8_t b : raw) {
        core_->buildsClientId.push_back(HEX[(b >> 4) & 0xFu]);
        core_->buildsClientId.push_back(HEX[b & 0xFu]);
    }
}

bool AccountClient::startAutoLogin(const std::string& apiUrl) {
    if (apiUrl.empty()) {
        std::lock_guard<std::mutex> lock(core_->mutex);
        core_->apiUrl.clear();
        core_->status = Status::LoggedOut;
        return false;
    }
    SavedSession s;
    {
        std::lock_guard<std::mutex> lock(core_->mutex);
        core_->apiUrl = apiUrl;
        if (!loadSession(core_->sessionFile, &s)) {
            core_->status = Status::LoggedOut;
            return false;
        }
        core_->token = s.token;
        core_->name = s.name;
        core_->status = Status::Working;
        core_->statusText = "Signing in automatically …";
        core_->error.clear();
    }

    auto k = core_;
    const std::string url = apiUrl;
    const std::string tok = s.token;
    std::thread([k, url, tok]() {
        const HttpResponse res = httpRequest(url, "GET", "/api/profile", {}, tok);
        std::unordered_map<std::string, std::string> fields;
        const bool jsonOk = res.connected && jsonParseFlat(res.body, fields);

        std::lock_guard<std::mutex> lock(k->mutex);
        if (k->token != tok) return; // logged out / switched in the meantime
        if (!res.connected) {
            k->status = Status::LoggedOut;
            k->statusText.clear();
            k->error = res.error;
            return;
        }
        if (res.statusCode == 401) {
            deleteSession(k->sessionFile);
            k->token.clear();
            k->name.clear();
            k->status = Status::LoggedOut;
            k->statusText.clear();
            k->error = "Session expired. Please sign in again.";
            return;
        }
        if (res.statusCode != 200 || !jsonOk || fields["ok"] != "true") {
            k->status = Status::LoggedOut;
            k->statusText.clear();
            k->error = jsonOk && !fields["error"].empty() ? fields["error"] : "Could not load profile.";
            return;
        }
        checkServerUpdateMeta(fields);
        Progress f;
        std::string parseError;
        if (!progressFromText(fields["progress"], &f, &parseError)) {
            k->status = Status::LoggedOut;
            k->statusText.clear();
            k->error = "Server save data unreadable.";
            return;
        }
        k->name = fields["name"];
        k->progress = std::move(f);
        if (k->values) k->builds = buildStoreFromText(fields["builds"], *k->values);
        k->profileNew = true;
        k->status = Status::LoggedIn;
        k->statusText.clear();
        k->error.clear();
    }).detach();
    return true;
}

void AccountClient::startAuth(const std::string& apiUrl, const std::string& path,
                             const std::string& name, const std::string& passwort, const std::string& actionText) {
    if (apiUrl.empty()) {
        std::lock_guard<std::mutex> lock(core_->mutex);
        core_->apiUrl.clear();
        core_->status = Status::LoggedOut;
        core_->statusText.clear();
        core_->error = "No online account server specified (enter server address).";
        return;
    }
    {
        std::lock_guard<std::mutex> lock(core_->mutex);
        core_->apiUrl = apiUrl;
        core_->status = Status::Working;
        core_->statusText = actionText;
        core_->error.clear();
    }
    auto k = core_;
    std::thread([k, apiUrl, path, name, passwort]() {
        const std::string body = "{\"name\":\"" + jsonEscape(name) + "\",\"password\":\"" + jsonEscape(passwort) + "\"}";
        const HttpResponse res = httpRequest(apiUrl, "POST", path, body);
        std::unordered_map<std::string, std::string> fields;
        const bool jsonOk = res.connected && jsonParseFlat(res.body, fields);
        if (!res.connected || res.statusCode != 200 || !jsonOk || fields["ok"] != "true" || fields["token"].empty()) {
            std::lock_guard<std::mutex> lock(k->mutex);
            k->status = Status::LoggedOut;
            k->statusText.clear();
            if (!res.connected) k->error = res.error;
            else if (jsonOk && !fields["error"].empty()) k->error = fields["error"];
            else k->error = "Sign-in failed (HTTP " + std::to_string(res.statusCode) + ").";
            return;
        }
        const std::string tok = fields["token"];
        const std::string displayName = fields["name"].empty() ? name : fields["name"];

        // Load authoritative profile directly.
        const HttpResponse profRes = httpRequest(apiUrl, "GET", "/api/profile", {}, tok);
        std::unordered_map<std::string, std::string> pf;
        const bool pOk = profRes.connected && profRes.statusCode == 200 && jsonParseFlat(profRes.body, pf) && pf["ok"] == "true";
        if (pOk) checkServerUpdateMeta(pf);
        Progress f;
        if (!pOk || !progressFromText(pf["progress"], &f, nullptr)) {
            std::lock_guard<std::mutex> lock(k->mutex);
            k->status = Status::LoggedOut;
            k->statusText.clear();
            k->error = "Sign-in succeeded, but save data could not be loaded.";
            return;
        }

        std::lock_guard<std::mutex> lock(k->mutex);
        k->token = tok;
        k->name = pf["name"].empty() ? displayName : pf["name"];
        k->progress = std::move(f);
        if (k->values) k->builds = buildStoreFromText(pf["builds"], *k->values);
        k->profileNew = true;
        k->status = Status::LoggedIn;
        k->statusText.clear();
        k->error.clear();
        saveSession(k->sessionFile, {tok, k->name, apiUrl});
    }).detach();
}

void AccountClient::registerAccount(const std::string& apiUrl, const std::string& name, const std::string& passwort) {
    startAuth(apiUrl, "/api/register", name, passwort, "Creating account …");
}

void AccountClient::login(const std::string& apiUrl, const std::string& name, const std::string& passwort) {
    startAuth(apiUrl, "/api/login", name, passwort, "Signing in …");
}

void AccountClient::logout() {
    std::string url, tok;
    {
        std::lock_guard<std::mutex> lock(core_->mutex);
        url = core_->apiUrl;
        tok = core_->token;
        core_->token.clear();
        core_->name.clear();
        core_->status = Status::LoggedOut;
        core_->statusText.clear();
        core_->error.clear();
        core_->rooms.clear();
        core_->buildsSavePending = false;
        core_->pendingBuildsText.clear();
        ++core_->buildsGeneration;
        deleteSession(core_->sessionFile);
    }
    if (!url.empty() && !tok.empty()) {
        std::thread([url, tok]() { (void)httpRequest(url, "POST", "/api/logout", "{}", tok); }).detach();
    }
}

void AccountClient::changeName(const std::string& newName) {
    std::string url, tok;
    {
        std::lock_guard<std::mutex> lock(core_->mutex);
        if (core_->status != Status::LoggedIn || core_->token.empty() || core_->changingName) return;
        core_->changingName = true;
        core_->nameError.clear();
        core_->nameSuccess.clear();
        url = core_->apiUrl;
        tok = core_->token;
    }
    const std::string body = "{\"name\":\"" + jsonEscape(newName) + "\"}";
    auto k = core_;
    std::thread([k, url, tok, body]() {
        const HttpResponse res = httpRequest(url, "POST", "/api/name", body, tok);
        std::unordered_map<std::string, std::string> fields;
        const bool jsonOk = res.connected && jsonParseFlat(res.body, fields);

        std::lock_guard<std::mutex> lock(k->mutex);
        k->changingName = false;
        if (k->token != tok) return;
        if (!res.connected || res.statusCode != 200 || !jsonOk || fields["ok"] != "true" || fields["name"].empty()) {
            if (!res.connected) k->nameError = res.error;
            else if (jsonOk && !fields["error"].empty()) k->nameError = fields["error"];
            else k->nameError = "Could not change name.";
            return;
        }
        k->name = fields["name"];
        if (!fields["token"].empty()) k->token = fields["token"];
        saveSession(k->sessionFile, {k->token, k->name, k->apiUrl});
        k->nameNew = true;
        k->nameSuccess = "Username saved for the entire account.";
    }).detach();
}

void AccountClient::reloadProfile() {
    std::string url, tok;
    {
        std::lock_guard<std::mutex> lock(core_->mutex);
        if (core_->status != Status::LoggedIn || core_->token.empty()) return;
        url = core_->apiUrl;
        tok = core_->token;
    }
    auto k = core_;
    std::thread([k, url, tok]() {
        const HttpResponse res = httpRequest(url, "GET", "/api/profile", {}, tok);
        std::unordered_map<std::string, std::string> fields;
        if (!res.connected) return;
        if (res.statusCode == 401) {
            std::lock_guard<std::mutex> lock(k->mutex);
            if (k->token != tok) return;
            deleteSession(k->sessionFile);
            k->token.clear();
            k->status = Status::LoggedOut;
            k->sessionLost = true;
            k->sessionLostReason = "Session expired. Please sign in again.";
            return;
        }
        if (res.statusCode != 200 || !jsonParseFlat(res.body, fields) || fields["ok"] != "true") return;
        checkServerUpdateMeta(fields);
        Progress f;
        if (!progressFromText(fields["progress"], &f, nullptr)) return;
        std::lock_guard<std::mutex> lock(k->mutex);
        if (k->token != tok) return;
        k->name = fields["name"];
        k->progress = std::move(f);
        if (k->values) k->builds = buildStoreFromText(fields["builds"], *k->values);
        k->profileNew = true;
    }).detach();
}

void AccountClient::saveBuildsAsync(const BuildStore& builds) {
    const std::string buildsText = toText(builds);
    {
        std::lock_guard<std::mutex> lock(core_->mutex);
        if (core_->status != Status::LoggedIn || core_->token.empty()) return;
        const std::uint64_t gen = ++core_->buildsGeneration;
        core_->pendingBuildsUrl = core_->apiUrl;
        core_->pendingBuildsToken = core_->token;
        core_->pendingBuildsText = buildsText;
        core_->pendingBuildsGen = gen;
        core_->buildsSavePending = true;
        if (core_->buildsSaveWorkerRunning) return; // active worker will coalesce and send latest state
        core_->buildsSaveWorkerRunning = true;
    }
    auto k = core_;
    std::thread([k]() {
        for (;;) {
            std::string url, tok, text, clientId;
            std::uint64_t gen = 0;
            {
                std::lock_guard<std::mutex> lock(k->mutex);
                if (!k->buildsSavePending || k->status != Status::LoggedIn || k->token.empty() ||
                    k->token != k->pendingBuildsToken) {
                    k->buildsSavePending = false;
                    k->pendingBuildsText.clear();
                    k->buildsSaveWorkerRunning = false;
                    return;
                }
                url = k->pendingBuildsUrl;
                tok = k->pendingBuildsToken;
                text = std::move(k->pendingBuildsText);
                gen = k->pendingBuildsGen;
                clientId = k->buildsClientId;
                k->buildsSavePending = false;
            }
            const std::string body = "{\"builds\":\"" + jsonEscape(text) +
                                     "\",\"revision\":" + std::to_string(gen) +
                                     ",\"client_id\":\"" + jsonEscape(clientId) + "\"}";
            const HttpResponse res = httpRequest(url, "PUT", "/api/builds", body, tok);
            std::unordered_map<std::string, std::string> fields;
            if (res.connected && res.statusCode == 200 && jsonParseFlat(res.body, fields) && fields["ok"] == "true") {
                std::lock_guard<std::mutex> lock(k->mutex);
                if (k->token == tok && k->values && k->buildsGeneration == gen) {
                    k->cleanedBuilds = buildStoreFromText(fields["builds"], *k->values);
                    k->buildsNew = true;
                }
            }
        }
    }).detach();
}

void AccountClient::markNewSeenAsync(const std::vector<std::string>& schluessel) {
    if (schluessel.empty()) return;
    std::string url, tok;
    {
        std::lock_guard<std::mutex> lock(core_->mutex);
        if (core_->status != Status::LoggedIn || core_->token.empty()) return;
        url = core_->apiUrl;
        tok = core_->token;
    }
    std::string zeilen;
    for (const std::string& s : schluessel) zeilen += s + "\n";
    const std::string body = "{\"keys\":\"" + jsonEscape(zeilen) + "\"}";
    std::thread([url, tok, body]() { (void)httpRequest(url, "POST", "/api/mark-seen", body, tok); }).detach();
}

void AccountClient::fetchRooms() {
    std::string url, tok;
    {
        std::lock_guard<std::mutex> lock(core_->mutex);
        if (core_->status != Status::LoggedIn || core_->token.empty() || core_->loadingRooms) return;
        core_->loadingRooms = true;
        url = core_->apiUrl;
        tok = core_->token;
    }
    auto k = core_;
    std::thread([k, url, tok]() {
        const HttpResponse res = httpRequest(url, "GET", "/api/rooms", {}, tok);
        std::unordered_map<std::string, std::string> fields;
        std::vector<OpenRoomInfo> list;
        if (res.connected && res.statusCode == 200 && jsonParseFlat(res.body, fields) && fields["ok"] == "true") {
            checkServerUpdateMeta(fields);
            list = parseRoomsText(fields["rooms"]);
        }
        std::lock_guard<std::mutex> lock(k->mutex);
        k->loadingRooms = false;
        if (k->token == tok && res.connected && res.statusCode == 200) {
            k->rooms = std::move(list);
        }
    }).detach();
}

void AccountClient::requestGameTicket(GameModeRequest mode, bool isPrivate, const std::string& roomCode,
                                      bool hardcore, bool mirrorRandom, bool fortress) {
    std::string url, tok;
    std::uint64_t gen = 0;
    {
        std::lock_guard<std::mutex> lock(core_->mutex);
        if (core_->status != Status::LoggedIn || core_->token.empty()) return;
        url = core_->apiUrl;
        tok = core_->token;
        core_->ticketPending = true;
        core_->ticketResult = TicketResult{};
        gen = ++core_->ticketGeneration;
    }
    const char* modeStr = "solo";
    if (mode == GameModeRequest::CoopCreate) modeStr = "coop_create";
    else if (mode == GameModeRequest::CoopJoin) modeStr = "coop_join";
    else if (mode == GameModeRequest::Pvp1v1Create) modeStr = "pvp1v1_create";
    else if (mode == GameModeRequest::Pvp1v1Join) modeStr = "pvp1v1_join";
    const std::string body = "{\"mode\":\"" + std::string(modeStr) + "\",\"private\":\"" +
                             std::string(isPrivate ? "1" : "0") + "\",\"hardcore\":\"" +
                             std::string(hardcore ? "1" : "0") + "\",\"mirror\":\"" +
                             std::string(mirrorRandom ? "1" : "0") + "\",\"fortress\":\"" +
                             std::string(fortress ? "1" : "0") + "\",\"code\":\"" + jsonEscape(roomCode) + "\"}";
    auto k = core_;
    std::thread([k, url, tok, body, mode, gen]() {
        const HttpResponse resp = httpRequest(url, "POST", "/api/ticket", body, tok);
        std::unordered_map<std::string, std::string> fields;
        const bool jsonOk = resp.connected && jsonParseFlat(resp.body, fields);

        std::lock_guard<std::mutex> lock(k->mutex);
        if (k->ticketGeneration != gen) return;
        k->ticketPending = false;
        TicketResult res;
        res.ready = true;
        res.mode = mode;
        if (resp.connected && resp.statusCode == 200 && jsonOk && fields["ok"] == "true" && !fields["ticket"].empty()) {
            checkServerUpdateMeta(fields);
            res.success = true;
            res.ticket = fields["ticket"];
            const int p = std::atoi(fields["udp_port"].c_str());
            res.udpPort = p > 0 && p <= 65535 ? static_cast<std::uint16_t>(p) : NET_DEFAULT_PORT;
        } else {
            res.success = false;
            if (!resp.connected) res.error = resp.error;
            else if (jsonOk && !fields["error"].empty()) res.error = fields["error"];
            else res.error = "Could not fetch game ticket.";
        }
        k->ticketResult = std::move(res);
    }).detach();
}

void AccountClient::cancelTicket() {
    std::lock_guard<std::mutex> lock(core_->mutex);
    ++core_->ticketGeneration;
    core_->ticketPending = false;
    core_->ticketResult = TicketResult{};
}

AccountClient::Status AccountClient::status() const {
    std::lock_guard<std::mutex> lock(core_->mutex);
    return core_->status;
}

std::string AccountClient::username() const {
    std::lock_guard<std::mutex> lock(core_->mutex);
    return core_->name;
}

std::string AccountClient::apiUrl() const {
    std::lock_guard<std::mutex> lock(core_->mutex);
    return core_->apiUrl;
}

std::string AccountClient::error() const {
    std::lock_guard<std::mutex> lock(core_->mutex);
    return core_->error;
}

std::string AccountClient::statusText() const {
    std::lock_guard<std::mutex> lock(core_->mutex);
    return core_->statusText;
}

void AccountClient::clearError() {
    std::lock_guard<std::mutex> lock(core_->mutex);
    core_->error.clear();
}

bool AccountClient::isChangingName() const {
    std::lock_guard<std::mutex> lock(core_->mutex);
    return core_->changingName;
}

std::string AccountClient::nameError() const {
    std::lock_guard<std::mutex> lock(core_->mutex);
    return core_->nameError;
}

std::string AccountClient::nameSuccess() const {
    std::lock_guard<std::mutex> lock(core_->mutex);
    return core_->nameSuccess;
}

bool AccountClient::consumeNameChanged(std::string* newName) {
    std::lock_guard<std::mutex> lock(core_->mutex);
    if (!core_->nameNew) return false;
    core_->nameNew = false;
    if (newName) *newName = core_->name;
    return true;
}

bool AccountClient::consumeProfileUpdated(Progress* progress, BuildStore* builds, std::string* name) {
    std::lock_guard<std::mutex> lock(core_->mutex);
    if (!core_->profileNew) return false;
    core_->profileNew = false;
    if (progress) *progress = core_->progress;
    if (builds) *builds = core_->builds;
    if (name) *name = core_->name;
    return true;
}

bool AccountClient::consumeBuildsCleaned(BuildStore* builds) {
    std::lock_guard<std::mutex> lock(core_->mutex);
    if (!core_->buildsNew) return false;
    core_->buildsNew = false;
    if (builds) *builds = core_->cleanedBuilds;
    return true;
}

bool AccountClient::consumeSessionLost(std::string* reason) {
    std::lock_guard<std::mutex> lock(core_->mutex);
    if (!core_->sessionLost) return false;
    core_->sessionLost = false;
    if (reason) *reason = core_->sessionLostReason;
    return true;
}

AccountClient::TicketResult AccountClient::consumeTicketResult() {
    std::lock_guard<std::mutex> lock(core_->mutex);
    if (!core_->ticketResult.ready) return TicketResult{};
    TicketResult out = std::move(core_->ticketResult);
    core_->ticketResult = TicketResult{};
    return out;
}

bool AccountClient::isTicketPending() const {
    std::lock_guard<std::mutex> lock(core_->mutex);
    return core_->ticketPending;
}

std::vector<OpenRoomInfo> AccountClient::openRooms() const {
    std::lock_guard<std::mutex> lock(core_->mutex);
    return core_->rooms;
}

bool AccountClient::isLoadingRooms() const {
    std::lock_guard<std::mutex> lock(core_->mutex);
    return core_->loadingRooms;
}

} // namespace milly
