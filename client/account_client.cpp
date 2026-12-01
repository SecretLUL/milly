#include "client/account_client.h"

#include "client/update_start.h"
#include "core/account_api.h"
#include "core/text_helpers.h"

#include <algorithm>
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
std::wstring zuWide(const std::string& utf8) {
    if (utf8.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring w(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), w.data(), n);
    return w;
}
#endif

std::vector<OffenerRaumInfo> parseRaeumeText(const std::string& text) {
    std::vector<OffenerRaumInfo> liste;
    std::istringstream ein(text);
    std::string zeile;
    while (std::getline(ein, zeile)) {
        zeile = kuerzeRand(zeile);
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
        OffenerRaumInfo info;
        info.code = teile[0];
        info.hostName = teile[1];
        info.spieler = std::atoi(teile[2].c_str());
        info.maxSpieler = std::atoi(teile[3].c_str());
        info.imSpiel = teile[4] == "1";
        info.welle = std::atoi(teile[5].c_str());
        if (teile.size() >= 7) info.hardcore = teile[6] == "1";
        liste.push_back(std::move(info));
    }
    return liste;
}

void pruefeServerUpdateMeta(const std::unordered_map<std::string, std::string>& felder) {
    unsigned protokoll = 0;
    std::uint64_t stand = 0;
    std::string version;
    if (const auto it = felder.find("protokoll"); it != felder.end() && !it->second.empty()) {
        protokoll = static_cast<unsigned>(std::strtoul(it->second.c_str(), nullptr, 10));
    }
    if (const auto it = felder.find("update_stand"); it != felder.end() && !it->second.empty()) {
        stand = static_cast<std::uint64_t>(std::strtoull(it->second.c_str(), nullptr, 10));
    }
    if (const auto it = felder.find("update_version"); it != felder.end()) {
        version = it->second;
    }
    if (protokoll > 0 || stand > 0) {
        meldeUpdateStandVomServer(protokoll, stand, version);
    }
}

} // namespace

HttpAntwort httpAnfrage(const std::string& basisUrl, const std::string& methode, const std::string& pfad,
                        const std::string& koerperJson, const std::string& bearerToken) {
    HttpAntwort ant;
#ifndef _WIN32
#if defined(MILLY_MIT_LIBCURL)
    static std::once_flag curlInitEinmal;
    std::call_once(curlInitEinmal, []() { curl_global_init(CURL_GLOBAL_DEFAULT); });

    std::string vollUrl = basisUrl;
    while (!vollUrl.empty() && vollUrl.back() == '/') vollUrl.pop_back();
    if (!pfad.empty() && pfad.front() != '/') vollUrl += '/';
    vollUrl += pfad;

    CURL* curl = curl_easy_init();
    if (!curl) {
        ant.fehler = "Netzwerk-Sitzung konnte nicht geöffnet werden.";
        return ant;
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

    if (methode == "POST") {
        curl_easy_setopt(curl, CURLOPT_POST, 1L);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, koerperJson.data());
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(koerperJson.size()));
    } else if (methode != "GET") {
        curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, methode.c_str());
        if (!koerperJson.empty()) {
            curl_easy_setopt(curl, CURLOPT_POSTFIELDS, koerperJson.data());
            curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(koerperJson.size()));
        }
    }

    const CURLcode erg = curl_easy_perform(curl);
    if (erg != CURLE_OK) {
        if (erg == CURLE_OPERATION_TIMEDOUT) ant.fehler = "Zeitüberschreitung beim Verbinden mit dem Server.";
        else if (erg == CURLE_PEER_FAILED_VERIFICATION || erg == CURLE_SSL_CONNECT_ERROR || erg == CURLE_SSL_CACERT_BADFILE)
            ant.fehler = "Sichere HTTPS-Verbindung konnte nicht geprüft werden.";
        else if (erg == CURLE_URL_MALFORMAT) ant.fehler = "Ungültige Server-Adresse: " + basisUrl;
        else ant.fehler = "Server nicht erreichbar (offline oder keine Internetverbindung).";
        curl_slist_free_all(headers);
        curl_easy_cleanup(curl);
        return ant;
    }

    long statusCode = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &statusCode);
    ant.verbunden = true;
    ant.statusCode = static_cast<int>(statusCode);
    ant.koerper = std::move(daten);

    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    return ant;
#else
    (void)basisUrl;
    (void)methode;
    (void)pfad;
    (void)koerperJson;
    (void)bearerToken;
    ant.fehler = "HTTPS-Client wurde ohne libcurl gebaut.";
    return ant;
#endif
#else
    std::string vollUrl = basisUrl;
    while (!vollUrl.empty() && vollUrl.back() == '/') vollUrl.pop_back();
    if (!pfad.empty() && pfad.front() != '/') vollUrl += '/';
    vollUrl += pfad;

    const std::wstring wUrl = zuWide(vollUrl);
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof uc;
    wchar_t hostBuf[256] = {};
    wchar_t pathBuf[1024] = {};
    uc.lpszHostName = hostBuf;
    uc.dwHostNameLength = static_cast<DWORD>(std::size(hostBuf));
    uc.lpszUrlPath = pathBuf;
    uc.dwUrlPathLength = static_cast<DWORD>(std::size(pathBuf));
    if (!WinHttpCrackUrl(wUrl.c_str(), static_cast<DWORD>(wUrl.size()), 0, &uc)) {
        ant.fehler = "Ungültige Server-Adresse: " + basisUrl;
        return ant;
    }

    const bool istHttps = uc.nScheme == INTERNET_SCHEME_HTTPS;
    HINTERNET hSession = WinHttpOpen(L"Milly/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) {
        ant.fehler = "Netzwerk-Sitzung konnte nicht geöffnet werden.";
        return ant;
    }
    WinHttpSetTimeouts(hSession, 5000, 6000, 6000, 12000);

    HINTERNET hConnect = WinHttpConnect(hSession, hostBuf, uc.nPort, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        ant.fehler = "Server nicht erreichbar.";
        return ant;
    }

    const std::wstring wMethode = zuWide(methode);
    const DWORD flags = (istHttps ? WINHTTP_FLAG_SECURE : 0) | WINHTTP_FLAG_REFRESH;
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, wMethode.c_str(), pathBuf, nullptr,
                                            WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        ant.fehler = "Anfrage konnte nicht vorbereitet werden.";
        return ant;
    }

    std::wstring headers = L"Content-Type: application/json; charset=utf-8\r\n"
                           L"Cache-Control: no-cache, no-store\r\n"
                           L"Pragma: no-cache\r\n";
    if (!bearerToken.empty()) {
        headers += L"Authorization: Bearer " + zuWide(bearerToken) + L"\r\n";
    }

    const void* bodyPtr = koerperJson.empty() ? WINHTTP_NO_REQUEST_DATA : koerperJson.data();
    const DWORD bodyLen = static_cast<DWORD>(koerperJson.size());
    const BOOL gesendet = WinHttpSendRequest(hRequest, headers.c_str(), static_cast<DWORD>(headers.size()),
                                             const_cast<void*>(bodyPtr), bodyLen, bodyLen, 0);
    if (!gesendet || !WinHttpReceiveResponse(hRequest, nullptr)) {
        const DWORD err = GetLastError();
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        if (err == ERROR_WINHTTP_TIMEOUT) ant.fehler = "Zeitüberschreitung beim Verbinden mit dem Server.";
        else if (err == ERROR_WINHTTP_SECURE_FAILURE) ant.fehler = "Sichere HTTPS-Verbindung konnte nicht geprüft werden.";
        else ant.fehler = "Server nicht erreichbar (offline oder keine Internetverbindung).";
        return ant;
    }

    DWORD statusCode = 0;
    DWORD statusSize = sizeof statusCode;
    WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusSize, WINHTTP_NO_HEADER_INDEX);
    ant.verbunden = true;
    ant.statusCode = static_cast<int>(statusCode);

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
    ant.koerper = std::move(daten);

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return ant;
#endif
}

bool ladeSitzung(const std::string& datei, GespeicherteSitzung* out) {
    std::ifstream ein(datei, std::ios::binary);
    if (!ein) return false;
    GespeicherteSitzung s;
    std::string zeile;
    while (std::getline(ein, zeile)) {
        const std::size_t eq = zeile.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = kuerzeRand(zeile.substr(0, eq));
        const std::string v = ohneAnfuehrung(zeile.substr(eq + 1));
        if (k == "token") s.token = v;
        else if (k == "name") s.name = v;
        else if (k == "api") s.apiUrl = v;
    }
    if (s.token.empty()) return false;
    if (out) *out = std::move(s);
    return true;
}

bool speichereSitzung(const std::string& datei, const GespeicherteSitzung& s) {
    std::ofstream aus(datei, std::ios::binary | std::ios::trunc);
    if (!aus) return false;
    aus << "# Gespeicherte Online-Sitzung von Milly (nur Sitzungs-Token, kein Passwort).\n";
    aus << "name = \"" << s.name << "\"\n";
    aus << "api = \"" << s.apiUrl << "\"\n";
    aus << "token = \"" << s.token << "\"\n";
    return static_cast<bool>(aus);
}

void loescheSitzung(const std::string& datei) {
    std::error_code ec;
    std::filesystem::remove(datei, ec);
}

// ---------------------------------------------------------------------------
// KontoClient
// ---------------------------------------------------------------------------

KontoClient::KontoClient(std::shared_ptr<const Werte> werte, std::string sitzungsDatei)
    : kern_(std::make_shared<Kern>()) {
    kern_->werte = std::move(werte);
    kern_->sitzungsDatei = std::move(sitzungsDatei);
}

bool KontoClient::starteAutoLogin(const std::string& apiUrl) {
    if (apiUrl.empty()) {
        std::lock_guard<std::mutex> lock(kern_->sperre);
        kern_->apiUrl.clear();
        kern_->status = Status::Abgemeldet;
        return false;
    }
    GespeicherteSitzung s;
    {
        std::lock_guard<std::mutex> lock(kern_->sperre);
        kern_->apiUrl = apiUrl;
        if (!ladeSitzung(kern_->sitzungsDatei, &s)) {
            kern_->status = Status::Abgemeldet;
            return false;
        }
        kern_->token = s.token;
        kern_->name = s.name;
        kern_->status = Status::Arbeitet;
        kern_->statusText = "Melde automatisch an …";
        kern_->fehler.clear();
    }

    auto k = kern_;
    const std::string url = apiUrl;
    const std::string tok = s.token;
    std::thread([k, url, tok]() {
        const HttpAntwort ant = httpAnfrage(url, "GET", "/api/profil", {}, tok);
        std::unordered_map<std::string, std::string> felder;
        const bool jsonOk = ant.verbunden && jsonParseFlach(ant.koerper, felder);

        std::lock_guard<std::mutex> lock(k->sperre);
        if (k->token != tok) return; // inzwischen abgemeldet/gewechselt
        if (!ant.verbunden) {
            k->status = Status::Abgemeldet;
            k->statusText.clear();
            k->fehler = ant.fehler;
            return;
        }
        if (ant.statusCode == 401) {
            loescheSitzung(k->sitzungsDatei);
            k->token.clear();
            k->name.clear();
            k->status = Status::Abgemeldet;
            k->statusText.clear();
            k->fehler = "Sitzung abgelaufen. Bitte erneut anmelden.";
            return;
        }
        if (ant.statusCode != 200 || !jsonOk || felder["ok"] != "true") {
            k->status = Status::Abgemeldet;
            k->statusText.clear();
            k->fehler = jsonOk && !felder["fehler"].empty() ? felder["fehler"] : "Profil konnte nicht geladen werden.";
            return;
        }
        pruefeServerUpdateMeta(felder);
        Fortschritt f;
        std::string parseFehler;
        if (!fortschrittAusText(felder["fortschritt"], &f, &parseFehler)) {
            k->status = Status::Abgemeldet;
            k->statusText.clear();
            k->fehler = "Server-Spielstand unlesbar.";
            return;
        }
        k->name = felder["name"];
        k->fortschritt = std::move(f);
        if (k->werte) k->bauten = bauSpeicherAusText(felder["bauten"], *k->werte);
        k->profilNeu = true;
        k->status = Status::Angemeldet;
        k->statusText.clear();
        k->fehler.clear();
    }).detach();
    return true;
}

void KontoClient::starteAuth(const std::string& apiUrl, const std::string& pfad,
                             const std::string& name, const std::string& passwort, const std::string& aktionText) {
    if (apiUrl.empty()) {
        std::lock_guard<std::mutex> lock(kern_->sperre);
        kern_->apiUrl.clear();
        kern_->status = Status::Abgemeldet;
        kern_->statusText.clear();
        kern_->fehler = "Kein Online-Konto-Server angegeben (Server-Adresse eintragen).";
        return;
    }
    {
        std::lock_guard<std::mutex> lock(kern_->sperre);
        kern_->apiUrl = apiUrl;
        kern_->status = Status::Arbeitet;
        kern_->statusText = aktionText;
        kern_->fehler.clear();
    }
    auto k = kern_;
    std::thread([k, apiUrl, pfad, name, passwort]() {
        const std::string body = "{\"name\":\"" + jsonEscape(name) + "\",\"passwort\":\"" + jsonEscape(passwort) + "\"}";
        const HttpAntwort ant = httpAnfrage(apiUrl, "POST", pfad, body);
        std::unordered_map<std::string, std::string> felder;
        const bool jsonOk = ant.verbunden && jsonParseFlach(ant.koerper, felder);
        if (!ant.verbunden || ant.statusCode != 200 || !jsonOk || felder["ok"] != "true" || felder["token"].empty()) {
            std::lock_guard<std::mutex> lock(k->sperre);
            k->status = Status::Abgemeldet;
            k->statusText.clear();
            if (!ant.verbunden) k->fehler = ant.fehler;
            else if (jsonOk && !felder["fehler"].empty()) k->fehler = felder["fehler"];
            else k->fehler = "Anmeldung fehlgeschlagen (HTTP " + std::to_string(ant.statusCode) + ").";
            return;
        }
        const std::string tok = felder["token"];
        const std::string anzeige = felder["name"].empty() ? name : felder["name"];

        // Direkt das autoritäre Profil laden.
        const HttpAntwort profAnt = httpAnfrage(apiUrl, "GET", "/api/profil", {}, tok);
        std::unordered_map<std::string, std::string> pf;
        const bool pOk = profAnt.verbunden && profAnt.statusCode == 200 && jsonParseFlach(profAnt.koerper, pf) && pf["ok"] == "true";
        if (pOk) pruefeServerUpdateMeta(pf);
        Fortschritt f;
        if (!pOk || !fortschrittAusText(pf["fortschritt"], &f, nullptr)) {
            std::lock_guard<std::mutex> lock(k->sperre);
            k->status = Status::Abgemeldet;
            k->statusText.clear();
            k->fehler = "Anmeldung erfolgreich, aber Spielstand konnte nicht geladen werden.";
            return;
        }

        std::lock_guard<std::mutex> lock(k->sperre);
        k->token = tok;
        k->name = pf["name"].empty() ? anzeige : pf["name"];
        k->fortschritt = std::move(f);
        if (k->werte) k->bauten = bauSpeicherAusText(pf["bauten"], *k->werte);
        k->profilNeu = true;
        k->status = Status::Angemeldet;
        k->statusText.clear();
        k->fehler.clear();
        speichereSitzung(k->sitzungsDatei, {tok, k->name, apiUrl});
    }).detach();
}

void KontoClient::registriere(const std::string& apiUrl, const std::string& name, const std::string& passwort) {
    starteAuth(apiUrl, "/api/registrieren", name, passwort, "Erstelle Konto …");
}

void KontoClient::anmelden(const std::string& apiUrl, const std::string& name, const std::string& passwort) {
    starteAuth(apiUrl, "/api/anmelden", name, passwort, "Melde an …");
}

void KontoClient::abmelden() {
    std::string url, tok;
    {
        std::lock_guard<std::mutex> lock(kern_->sperre);
        url = kern_->apiUrl;
        tok = kern_->token;
        kern_->token.clear();
        kern_->name.clear();
        kern_->status = Status::Abgemeldet;
        kern_->statusText.clear();
        kern_->fehler.clear();
        kern_->raeume.clear();
        loescheSitzung(kern_->sitzungsDatei);
    }
    if (!url.empty() && !tok.empty()) {
        std::thread([url, tok]() { (void)httpAnfrage(url, "POST", "/api/abmelden", "{}", tok); }).detach();
    }
}

void KontoClient::aendereName(const std::string& neuerName) {
    std::string url, tok;
    {
        std::lock_guard<std::mutex> lock(kern_->sperre);
        if (kern_->status != Status::Angemeldet || kern_->token.empty() || kern_->nameAendert) return;
        kern_->nameAendert = true;
        kern_->nameFehler.clear();
        kern_->nameErfolg.clear();
        url = kern_->apiUrl;
        tok = kern_->token;
    }
    const std::string body = "{\"name\":\"" + jsonEscape(neuerName) + "\"}";
    auto k = kern_;
    std::thread([k, url, tok, body]() {
        const HttpAntwort ant = httpAnfrage(url, "POST", "/api/name", body, tok);
        std::unordered_map<std::string, std::string> felder;
        const bool jsonOk = ant.verbunden && jsonParseFlach(ant.koerper, felder);

        std::lock_guard<std::mutex> lock(k->sperre);
        k->nameAendert = false;
        if (k->token != tok) return;
        if (!ant.verbunden || ant.statusCode != 200 || !jsonOk || felder["ok"] != "true" || felder["name"].empty()) {
            if (!ant.verbunden) k->nameFehler = ant.fehler;
            else if (jsonOk && !felder["fehler"].empty()) k->nameFehler = felder["fehler"];
            else k->nameFehler = "Name konnte nicht geändert werden.";
            return;
        }
        k->name = felder["name"];
        if (!felder["token"].empty()) k->token = felder["token"];
        speichereSitzung(k->sitzungsDatei, {k->token, k->name, k->apiUrl});
        k->nameNeu = true;
        k->nameErfolg = "Benutzername für das gesamte Konto gespeichert.";
    }).detach();
}

void KontoClient::ladeProfilNeu() {
    std::string url, tok;
    {
        std::lock_guard<std::mutex> lock(kern_->sperre);
        if (kern_->status != Status::Angemeldet || kern_->token.empty()) return;
        url = kern_->apiUrl;
        tok = kern_->token;
    }
    auto k = kern_;
    std::thread([k, url, tok]() {
        const HttpAntwort ant = httpAnfrage(url, "GET", "/api/profil", {}, tok);
        std::unordered_map<std::string, std::string> felder;
        if (!ant.verbunden) return;
        if (ant.statusCode == 401) {
            std::lock_guard<std::mutex> lock(k->sperre);
            if (k->token != tok) return;
            loescheSitzung(k->sitzungsDatei);
            k->token.clear();
            k->status = Status::Abgemeldet;
            k->sitzungVerloren = true;
            k->sitzungVerlorenGrund = "Sitzung abgelaufen. Bitte neu anmelden.";
            return;
        }
        if (ant.statusCode != 200 || !jsonParseFlach(ant.koerper, felder) || felder["ok"] != "true") return;
        pruefeServerUpdateMeta(felder);
        Fortschritt f;
        if (!fortschrittAusText(felder["fortschritt"], &f, nullptr)) return;
        std::lock_guard<std::mutex> lock(k->sperre);
        if (k->token != tok) return;
        k->name = felder["name"];
        k->fortschritt = std::move(f);
        if (k->werte) k->bauten = bauSpeicherAusText(felder["bauten"], *k->werte);
        k->profilNeu = true;
    }).detach();
}

void KontoClient::speichereBautenAsync(const BauSpeicher& bauten) {
    std::string url, tok;
    std::uint64_t gen = 0;
    {
        std::lock_guard<std::mutex> lock(kern_->sperre);
        if (kern_->status != Status::Angemeldet || kern_->token.empty()) return;
        url = kern_->apiUrl;
        tok = kern_->token;
        gen = ++kern_->bautenGeneration;
    }
    const std::string body = "{\"bauten\":\"" + jsonEscape(alsText(bauten)) + "\"}";
    auto k = kern_;
    std::thread([k, url, tok, body, gen]() {
        const HttpAntwort ant = httpAnfrage(url, "PUT", "/api/bauten", body, tok);
        std::unordered_map<std::string, std::string> felder;
        if (!ant.verbunden || ant.statusCode != 200 || !jsonParseFlach(ant.koerper, felder) || felder["ok"] != "true") return;
        std::lock_guard<std::mutex> lock(k->sperre);
        if (k->token != tok || !k->werte || k->bautenGeneration != gen) return;
        k->bereinigteBauten = bauSpeicherAusText(felder["bauten"], *k->werte);
        k->bautenNeu = true;
    }).detach();
}

void KontoClient::markiereNeuGesehenAsync(const std::vector<std::string>& schluessel) {
    if (schluessel.empty()) return;
    std::string url, tok;
    {
        std::lock_guard<std::mutex> lock(kern_->sperre);
        if (kern_->status != Status::Angemeldet || kern_->token.empty()) return;
        url = kern_->apiUrl;
        tok = kern_->token;
    }
    std::string zeilen;
    for (const std::string& s : schluessel) zeilen += s + "\n";
    const std::string body = "{\"schluessel\":\"" + jsonEscape(zeilen) + "\"}";
    std::thread([url, tok, body]() { (void)httpAnfrage(url, "POST", "/api/neu-gesehen", body, tok); }).detach();
}

void KontoClient::frageRaeumeAb() {
    std::string url, tok;
    {
        std::lock_guard<std::mutex> lock(kern_->sperre);
        if (kern_->status != Status::Angemeldet || kern_->token.empty() || kern_->raeumeLaden) return;
        kern_->raeumeLaden = true;
        url = kern_->apiUrl;
        tok = kern_->token;
    }
    auto k = kern_;
    std::thread([k, url, tok]() {
        const HttpAntwort ant = httpAnfrage(url, "GET", "/api/raeume", {}, tok);
        std::unordered_map<std::string, std::string> felder;
        std::vector<OffenerRaumInfo> liste;
        if (ant.verbunden && ant.statusCode == 200 && jsonParseFlach(ant.koerper, felder) && felder["ok"] == "true") {
            pruefeServerUpdateMeta(felder);
            liste = parseRaeumeText(felder["raeume"]);
        }
        std::lock_guard<std::mutex> lock(k->sperre);
        k->raeumeLaden = false;
        if (k->token == tok && ant.verbunden && ant.statusCode == 200) {
            k->raeume = std::move(liste);
        }
    }).detach();
}

void KontoClient::holeSpielTicket(SpielModusWunsch modus, bool privat, const std::string& raumCode, bool hardcore) {
    std::string url, tok;
    std::uint64_t gen = 0;
    {
        std::lock_guard<std::mutex> lock(kern_->sperre);
        if (kern_->status != Status::Angemeldet || kern_->token.empty()) return;
        url = kern_->apiUrl;
        tok = kern_->token;
        kern_->ticketLaeuft = true;
        kern_->ticketErgebnis = TicketErgebnis{};
        gen = ++kern_->ticketGeneration;
    }
    const char* modusStr = modus == SpielModusWunsch::KoopErstellen
                               ? "koop_erstellen"
                               : (modus == SpielModusWunsch::KoopBeitreten ? "koop_beitreten" : "solo");
    const std::string body = "{\"modus\":\"" + std::string(modusStr) + "\",\"privat\":\"" +
                             std::string(privat ? "1" : "0") + "\",\"hardcore\":\"" +
                             std::string(hardcore ? "1" : "0") + "\",\"code\":\"" + jsonEscape(raumCode) + "\"}";
    auto k = kern_;
    std::thread([k, url, tok, body, modus, gen]() {
        const HttpAntwort ant = httpAnfrage(url, "POST", "/api/ticket", body, tok);
        std::unordered_map<std::string, std::string> felder;
        const bool jsonOk = ant.verbunden && jsonParseFlach(ant.koerper, felder);

        std::lock_guard<std::mutex> lock(k->sperre);
        if (k->ticketGeneration != gen) return;
        k->ticketLaeuft = false;
        TicketErgebnis res;
        res.bereit = true;
        res.modus = modus;
        if (ant.verbunden && ant.statusCode == 200 && jsonOk && felder["ok"] == "true" && !felder["ticket"].empty()) {
            pruefeServerUpdateMeta(felder);
            res.erfolg = true;
            res.ticket = felder["ticket"];
            const int p = std::atoi(felder["udp_port"].c_str());
            res.udpPort = p > 0 && p <= 65535 ? static_cast<std::uint16_t>(p) : NETZ_STANDARD_PORT;
        } else {
            res.erfolg = false;
            if (!ant.verbunden) res.fehler = ant.fehler;
            else if (jsonOk && !felder["fehler"].empty()) res.fehler = felder["fehler"];
            else res.fehler = "Spiel-Ticket konnte nicht geholt werden.";
        }
        k->ticketErgebnis = std::move(res);
    }).detach();
}

void KontoClient::brecheTicketAb() {
    std::lock_guard<std::mutex> lock(kern_->sperre);
    ++kern_->ticketGeneration;
    kern_->ticketLaeuft = false;
    kern_->ticketErgebnis = TicketErgebnis{};
}

KontoClient::Status KontoClient::status() const {
    std::lock_guard<std::mutex> lock(kern_->sperre);
    return kern_->status;
}

std::string KontoClient::benutzerName() const {
    std::lock_guard<std::mutex> lock(kern_->sperre);
    return kern_->name;
}

std::string KontoClient::apiUrl() const {
    std::lock_guard<std::mutex> lock(kern_->sperre);
    return kern_->apiUrl;
}

std::string KontoClient::fehler() const {
    std::lock_guard<std::mutex> lock(kern_->sperre);
    return kern_->fehler;
}

std::string KontoClient::statusText() const {
    std::lock_guard<std::mutex> lock(kern_->sperre);
    return kern_->statusText;
}

void KontoClient::loescheFehler() {
    std::lock_guard<std::mutex> lock(kern_->sperre);
    kern_->fehler.clear();
}

bool KontoClient::nameAendert() const {
    std::lock_guard<std::mutex> lock(kern_->sperre);
    return kern_->nameAendert;
}

std::string KontoClient::nameFehler() const {
    std::lock_guard<std::mutex> lock(kern_->sperre);
    return kern_->nameFehler;
}

std::string KontoClient::nameErfolg() const {
    std::lock_guard<std::mutex> lock(kern_->sperre);
    return kern_->nameErfolg;
}

void KontoClient::loescheNameStatus() {
    std::lock_guard<std::mutex> lock(kern_->sperre);
    kern_->nameFehler.clear();
    kern_->nameErfolg.clear();
}

bool KontoClient::nehmeNameGeaendert(std::string* neuerName) {
    std::lock_guard<std::mutex> lock(kern_->sperre);
    if (!kern_->nameNeu) return false;
    kern_->nameNeu = false;
    if (neuerName) *neuerName = kern_->name;
    return true;
}

bool KontoClient::nehmeProfilAktualisiert(Fortschritt* fortschritt, BauSpeicher* bauten, std::string* name) {
    std::lock_guard<std::mutex> lock(kern_->sperre);
    if (!kern_->profilNeu) return false;
    kern_->profilNeu = false;
    if (fortschritt) *fortschritt = kern_->fortschritt;
    if (bauten) *bauten = kern_->bauten;
    if (name) *name = kern_->name;
    return true;
}

bool KontoClient::nehmeBautenBereinigt(BauSpeicher* bauten) {
    std::lock_guard<std::mutex> lock(kern_->sperre);
    if (!kern_->bautenNeu) return false;
    kern_->bautenNeu = false;
    if (bauten) *bauten = kern_->bereinigteBauten;
    return true;
}

bool KontoClient::nehmeSitzungVerloren(std::string* grund) {
    std::lock_guard<std::mutex> lock(kern_->sperre);
    if (!kern_->sitzungVerloren) return false;
    kern_->sitzungVerloren = false;
    if (grund) *grund = kern_->sitzungVerlorenGrund;
    return true;
}

KontoClient::TicketErgebnis KontoClient::nehmeTicketErgebnis() {
    std::lock_guard<std::mutex> lock(kern_->sperre);
    if (!kern_->ticketErgebnis.bereit) return TicketErgebnis{};
    TicketErgebnis out = std::move(kern_->ticketErgebnis);
    kern_->ticketErgebnis = TicketErgebnis{};
    return out;
}

bool KontoClient::ticketLaeuft() const {
    std::lock_guard<std::mutex> lock(kern_->sperre);
    return kern_->ticketLaeuft;
}

std::vector<OffenerRaumInfo> KontoClient::offeneRaeume() const {
    std::lock_guard<std::mutex> lock(kern_->sperre);
    return kern_->raeume;
}

bool KontoClient::raeumeLaden() const {
    std::lock_guard<std::mutex> lock(kern_->sperre);
    return kern_->raeumeLaden;
}

} // namespace milly
