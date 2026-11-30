#include "core/account_api.h"
#include "core/text_helpers.h"

#include <algorithm>
#include <cctype>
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
using SockTyp = SOCKET;
inline constexpr SockTyp UNGUELTIG_SOCK = INVALID_SOCKET;
inline void schliesseSock(SockTyp s) { closesocket(s); }
inline constexpr int SEND_FLAGS = 0;
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
using SockTyp = int;
inline constexpr SockTyp UNGUELTIG_SOCK = -1;
inline void schliesseSock(SockTyp s) { ::close(s); }
#ifdef MSG_NOSIGNAL
inline constexpr int SEND_FLAGS = MSG_NOSIGNAL;
#else
inline constexpr int SEND_FLAGS = 0;
#endif
#endif

namespace milly {

namespace {

inline constexpr std::size_t MAX_HEADER_BYTES = 8 * 1024;
inline constexpr std::size_t MAX_KOERPER_BYTES = 128 * 1024;
inline constexpr int MAX_PARALLELE_WORKER = 16;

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

void setzeTimeout(SockTyp s, int sekunden) {
#ifdef _WIN32
    const DWORD ms = static_cast<DWORD>(sekunden * 1000);
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&ms), sizeof ms);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&ms), sizeof ms);
#else
    timeval tv{};
    tv.tv_sec = sekunden;
    tv.tv_usec = 0;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
#endif
}

bool sendeAlles(SockTyp s, const std::string& daten) {
    std::size_t gesendet = 0;
    while (gesendet < daten.size()) {
        const int n = static_cast<int>(
            ::send(s, daten.data() + gesendet, static_cast<int>(daten.size() - gesendet), SEND_FLAGS));
        if (n <= 0) return false;
        gesendet += static_cast<std::size_t>(n);
    }
    return true;
}

void sendeHttpAntwort(SockTyp s, int code, const std::string& json) {
    std::ostringstream aus;
    aus << "HTTP/1.1 " << code << ' ' << statusText(code) << "\r\n"
        << "Content-Type: application/json; charset=utf-8\r\n"
        << "Cache-Control: no-store\r\n"
        << "X-Content-Type-Options: nosniff\r\n"
        << "Content-Length: " << json.size() << "\r\n"
        << "Connection: close\r\n\r\n"
        << json;
    sendeAlles(s, aus.str());
}

std::string extrahiereBearerToken(const std::unordered_map<std::string, std::string>& header) {
    const auto it = header.find("authorization");
    if (it == header.end()) return {};
    const std::string& v = it->second;
    if (v.size() < 8) return {};
    if (klein(v.substr(0, 7)) != "bearer ") return {};
    return kuerzeRand(v.substr(7));
}

void fuegeUtf8An(std::string& ziel, std::uint32_t cp) {
    if (cp <= 0x7Fu) {
        ziel.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFu) {
        ziel.push_back(static_cast<char>(0xC0u | (cp >> 6)));
        ziel.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0xFFFFu) {
        ziel.push_back(static_cast<char>(0xE0u | (cp >> 12)));
        ziel.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        ziel.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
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
                fuegeUtf8An(out, cp);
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
// JSON-Helfer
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

bool jsonParseFlach(const std::string& json, std::unordered_map<std::string, std::string>& felder) {
    felder.clear();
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
        felder[std::move(key)] = std::move(val);
        skipWs();
        if (pos >= json.size()) return false;
        if (json[pos] == '}') return true;
        if (json[pos] != ',') return false;
        ++pos;
    }
    return false;
}

// ---------------------------------------------------------------------------
// KontoApiServer
// ---------------------------------------------------------------------------

KontoApiServer::KontoApiServer(std::shared_ptr<KontoSpeicher> konten, const KoopServer* spielServer,
                               std::shared_ptr<const Werte> werte, std::uint16_t udpPort)
    : konten_(std::move(konten)),
      diagnose_(konten_ ? konten_->datenOrdner() : std::string{}),
      spielServer_(spielServer),
      werte_(std::move(werte)),
      udpPort_(udpPort) {}

KontoApiServer::~KontoApiServer() {
    stoppe();
}

bool KontoApiServer::starte(const std::string& bindAdresse, std::uint16_t port, std::string* fehler) {
    stoppe();
    if (!konten_) {
        if (fehler) *fehler = "KontoSpeicher fehlt.";
        return false;
    }
    if (!netzInitialisiere()) {
        if (fehler) *fehler = "Netzwerk konnte nicht initialisiert werden.";
        return false;
    }

    SockTyp s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == UNGUELTIG_SOCK) {
        netzBeende();
        if (fehler) *fehler = "Konnte TCP-Socket nicht anlegen.";
        return false;
    }

    int ja = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&ja), sizeof ja);

    sockaddr_in adr{};
    adr.sin_family = AF_INET;
    adr.sin_port = htons(port);
    if (bindAdresse.empty() || bindAdresse == "0.0.0.0") {
        adr.sin_addr.s_addr = htonl(INADDR_ANY);
    } else if (::inet_pton(AF_INET, bindAdresse.c_str(), &adr.sin_addr) != 1) {
        schliesseSock(s);
        netzBeende();
        if (fehler) *fehler = "Ungueltige Bind-Adresse: " + bindAdresse;
        return false;
    }

    if (::bind(s, reinterpret_cast<const sockaddr*>(&adr), sizeof adr) != 0) {
        schliesseSock(s);
        netzBeende();
        if (fehler) *fehler = "API-Port " + std::to_string(port) + " konnte nicht gebunden werden.";
        return false;
    }
    if (::listen(s, 32) != 0) {
        schliesseSock(s);
        netzBeende();
        if (fehler) *fehler = "Konnte auf API-Port nicht lauschen.";
        return false;
    }

    sockaddr_in echt{};
    socklen_t len = sizeof echt;
    if (::getsockname(s, reinterpret_cast<sockaddr*>(&echt), &len) == 0) {
        port_ = ntohs(echt.sin_port);
    } else {
        port_ = port;
    }

    listenSock_ = static_cast<std::intptr_t>(s);
    laeuft_.store(true);
    acceptThread_ = std::thread(&KontoApiServer::acceptSchleife, this);
    return true;
}

void KontoApiServer::stoppe() {
    if (laeuft_.exchange(false)) {
        if (acceptThread_.joinable()) acceptThread_.join();
        if (listenSock_ != static_cast<std::intptr_t>(UNGUELTIG_SOCK) && listenSock_ != -1) {
            schliesseSock(static_cast<SockTyp>(listenSock_));
            listenSock_ = -1;
        }
        // Auf laufende Worker warten (höchstens wenige Sekunden), damit keine Zeiger hängen bleiben.
        for (int i = 0; i < 600 && aktiveWorker_.load() > 0; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        port_ = 0;
        netzBeende();
    }
}

void KontoApiServer::acceptSchleife() {
    const SockTyp ls = static_cast<SockTyp>(listenSock_);
    while (laeuft_.load()) {
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(ls, &rfds);
        timeval tv{};
        tv.tv_sec = 0;
        tv.tv_usec = 200000; // 200 ms, damit stoppe() zügig beendet
        const int r = ::select(static_cast<int>(ls) + 1, &rfds, nullptr, nullptr, &tv);
        if (r <= 0 || !laeuft_.load()) continue;

        sockaddr_in peer{};
        socklen_t peerLen = sizeof peer;
        SockTyp cs = ::accept(ls, reinterpret_cast<sockaddr*>(&peer), &peerLen);
        if (cs == UNGUELTIG_SOCK) continue;

        if (aktiveWorker_.load() >= MAX_PARALLELE_WORKER) {
            setzeTimeout(cs, 2);
            sendeHttpAntwort(cs, 503, "{\"ok\":false,\"fehler\":\"Server kurzzeitig ausgelastet.\"}");
            schliesseSock(cs);
            continue;
        }

        char ipBuf[INET_ADDRSTRLEN] = {};
        ::inet_ntop(AF_INET, &peer.sin_addr, ipBuf, sizeof ipBuf);
        std::string peerIp = ipBuf;

        ++aktiveWorker_;
        std::thread([this, cs, ip = std::move(peerIp)]() {
            behandleVerbindung(static_cast<std::intptr_t>(cs), ip);
            --aktiveWorker_;
        }).detach();
    }
}

void KontoApiServer::behandleVerbindung(std::intptr_t sockInt, std::string peerIp) {
    const SockTyp s = static_cast<SockTyp>(sockInt);
    setzeTimeout(s, 5);

    std::string puffer;
    puffer.reserve(4096);
    std::size_t headerEnde = std::string::npos;
    char tmp[2048];
    while (headerEnde == std::string::npos && puffer.size() < MAX_HEADER_BYTES) {
        const int n = static_cast<int>(::recv(s, tmp, sizeof tmp, 0));
        if (n <= 0) {
            schliesseSock(s);
            return;
        }
        puffer.append(tmp, static_cast<std::size_t>(n));
        headerEnde = puffer.find("\r\n\r\n");
    }
    if (headerEnde == std::string::npos) {
        sendeHttpAntwort(s, 400, "{\"ok\":false,\"fehler\":\"Anfrage-Kopf zu groß oder unvollständig.\"}");
        schliesseSock(s);
        return;
    }

    // Request-Zeile und Header parsen.
    std::istringstream kopf(puffer.substr(0, headerEnde));
    std::string startZeile;
    if (!std::getline(kopf, startZeile)) {
        schliesseSock(s);
        return;
    }
    if (!startZeile.empty() && startZeile.back() == '\r') startZeile.pop_back();

    std::string methode, pfad, proto;
    {
        std::istringstream sz(startZeile);
        sz >> methode >> pfad >> proto;
    }
    const std::size_t frage = pfad.find('?');
    if (frage != std::string::npos) pfad.resize(frage);

    std::unordered_map<std::string, std::string> header;
    std::string zeile;
    while (std::getline(kopf, zeile)) {
        if (!zeile.empty() && zeile.back() == '\r') zeile.pop_back();
        const std::size_t dp = zeile.find(':');
        if (dp == std::string::npos) continue;
        header[klein(kuerzeRand(zeile.substr(0, dp)))] = kuerzeRand(zeile.substr(dp + 1));
    }

    std::size_t contentLen = 0;
    if (const auto it = header.find("content-length"); it != header.end()) {
        contentLen = static_cast<std::size_t>(std::strtoull(it->second.c_str(), nullptr, 10));
    }
    if (contentLen > MAX_KOERPER_BYTES) {
        sendeHttpAntwort(s, 413, "{\"ok\":false,\"fehler\":\"Anfrage zu groß.\"}");
        schliesseSock(s);
        return;
    }

    std::string koerper = puffer.substr(headerEnde + 4);
    while (koerper.size() < contentLen) {
        const std::size_t rest = std::min<std::size_t>(sizeof tmp, contentLen - koerper.size());
        const int n = static_cast<int>(::recv(s, tmp, static_cast<int>(rest), 0));
        if (n <= 0) {
            schliesseSock(s);
            return;
        }
        koerper.append(tmp, static_cast<std::size_t>(n));
    }
    if (koerper.size() > contentLen) koerper.resize(contentLen);

    // Echte Client-IP aus NPM-Header übernehmen (NPM schützt X-Real-IP gegen Fälschung).
    std::string quelleIp = peerIp;
    if (const auto it = header.find("x-real-ip"); it != header.end() && !it->second.empty()) {
        quelleIp = it->second;
    }

    int code = 200;
    std::string antwortJson;
    verarbeiteAnfrage(methode, pfad, header, koerper, quelleIp, &code, &antwortJson);
    sendeHttpAntwort(s, code, antwortJson);
    schliesseSock(s);
}

void KontoApiServer::verarbeiteAnfrage(const std::string& methode, const std::string& pfad,
                                       const std::unordered_map<std::string, std::string>& header,
                                       const std::string& koerper, const std::string& quelleIp,
                                       int* statusCode, std::string* antwortJson) {
    auto fehlerAntwort = [&](int code, const std::string& text) {
        *statusCode = code;
        *antwortJson = "{\"ok\":false,\"fehler\":\"" + jsonEscape(text) + "\"}";
    };

    auto updateMetaJson = [&](bool mitProtokoll) -> std::string {
        std::string out;
        if (mitProtokoll) out += ",\"protokoll\":" + std::to_string(NETZ_PROTOKOLL_VERSION);
        if (spielServer_ && spielServer_->updateQuelle().bereit()) {
            const UpdateManifest& m = spielServer_->updateQuelle().manifest();
            out += ",\"update_stand\":" + std::to_string(m.stand);
            if (!m.version.empty()) {
                out += ",\"update_version\":\"" + jsonEscape(m.version) + "\"";
            }
        }
        return out;
    };

    if (methode == "GET" && pfad == "/api/gesund") {
        *statusCode = 200;
        *antwortJson = "{\"ok\":true,\"protokoll\":" + std::to_string(NETZ_PROTOKOLL_VERSION) +
                       ",\"udp_port\":" + std::to_string(udpPort_) + updateMetaJson(false) + "}";
        return;
    }

    if (methode == "POST" && pfad == "/api/registrieren") {
        std::unordered_map<std::string, std::string> felder;
        if (!jsonParseFlach(koerper, felder)) {
            fehlerAntwort(400, "Ungültiges JSON.");
            return;
        }
        std::string token, name, fehler;
        if (!konten_->registriere(felder["name"], felder["passwort"], quelleIp, &token, &name, &fehler)) {
            const int code = fehler.find("vergeben") != std::string::npos ? 409
                             : (fehler.find("Zu viele") != std::string::npos ? 429 : 400);
            fehlerAntwort(code, fehler);
            return;
        }
        *statusCode = 200;
        *antwortJson = "{\"ok\":true,\"token\":\"" + jsonEscape(token) + "\",\"name\":\"" + jsonEscape(name) + "\"}";
        return;
    }

    if (methode == "POST" && pfad == "/api/anmelden") {
        std::unordered_map<std::string, std::string> felder;
        if (!jsonParseFlach(koerper, felder)) {
            fehlerAntwort(400, "Ungültiges JSON.");
            return;
        }
        std::string token, name, fehler;
        if (!konten_->anmelden(felder["name"], felder["passwort"], quelleIp, &token, &name, &fehler)) {
            const int code = fehler.find("Zu viele") != std::string::npos ? 429 : 401;
            fehlerAntwort(code, fehler);
            return;
        }
        *statusCode = 200;
        *antwortJson = "{\"ok\":true,\"token\":\"" + jsonEscape(token) + "\",\"name\":\"" + jsonEscape(name) + "\"}";
        return;
    }

    if (methode == "POST" && pfad == "/api/abmelden") {
        const std::string token = extrahiereBearerToken(header);
        if (!token.empty()) konten_->abmelden(token);
        *statusCode = 200;
        *antwortJson = "{\"ok\":true}";
        return;
    }

    if (methode == "POST" && pfad == "/api/diagnose") {
        std::unordered_map<std::string, std::string> felder;
        if (!jsonParseFlach(koerper, felder)) {
            fehlerAntwort(400, "Ungültiges JSON.");
            return;
        }
        DiagnoseEingang ein;
        ein.typ = felder["typ"];
        ein.version = felder["version"];
        ein.sitzung = felder["sitzung"];
        ein.bericht = felder["bericht"];
        std::string dateiName, fehler;
        int code = 500;
        if (!diagnose_.speichereBericht(ein, quelleIp, &dateiName, &fehler, &code)) {
            fehlerAntwort(code, fehler);
            return;
        }
        std::printf("[Diagnose] Anonymer Bericht gespeichert: %s (typ=%s, %zu Bytes)\n",
                    dateiName.c_str(), ein.typ.c_str(), ein.bericht.size());
        std::fflush(stdout);
        *statusCode = 200;
        *antwortJson = "{\"ok\":true,\"id\":\"" + jsonEscape(dateiName) + "\"}";
        return;
    }

    // Alle folgenden Endpunkte verlangen ein gültiges Sitzungs-Token.
    const std::string token = extrahiereBearerToken(header);
    std::string kontoId, anzeigeName;
    if (token.empty() || !konten_->pruefeToken(token, &kontoId, &anzeigeName)) {
        fehlerAntwort(401, "Sitzung ungültig oder abgelaufen. Bitte neu anmelden.");
        return;
    }

    if (methode == "POST" && pfad == "/api/name") {
        std::unordered_map<std::string, std::string> felder;
        if (!jsonParseFlach(koerper, felder)) {
            fehlerAntwort(400, "Ungültiges JSON.");
            return;
        }
        if (spielServer_ && spielServer_->kontoAktiv(kontoId)) {
            fehlerAntwort(409, "Bitte verlasse zuerst deine laufende Runde oder Lobby, um deinen Namen zu ändern.");
            return;
        }
        std::string neuesToken, neuerName, fehler;
        if (!konten_->aendereName(kontoId, felder["name"], &neuesToken, &neuerName, &fehler)) {
            const int code = fehler.find("vergeben") != std::string::npos ? 409 : 400;
            fehlerAntwort(code, fehler);
            return;
        }
        *statusCode = 200;
        *antwortJson = "{\"ok\":true,\"name\":\"" + jsonEscape(neuerName) +
                       "\",\"token\":\"" + jsonEscape(neuesToken) + "\"}";
        return;
    }

    if (methode == "GET" && pfad == "/api/profil") {
        KontoProfil profil;
        std::string fehler;
        if (!konten_->ladeProfil(kontoId, &profil, &fehler)) {
            fehlerAntwort(500, fehler);
            return;
        }
        *statusCode = 200;
        *antwortJson = "{\"ok\":true,\"name\":\"" + jsonEscape(profil.anzeigeName) +
                       "\",\"fortschritt\":\"" + jsonEscape(alsText(profil.fortschritt)) +
                       "\",\"bauten\":\"" + jsonEscape(alsText(profil.bauten)) + "\"" + updateMetaJson(true) + "}";
        return;
    }

    if (methode == "PUT" && pfad == "/api/bauten") {
        std::unordered_map<std::string, std::string> felder;
        if (!jsonParseFlach(koerper, felder) || !werte_) {
            fehlerAntwort(400, "Ungültiges JSON.");
            return;
        }
        const BauSpeicher wunsch = bauSpeicherAusText(felder["bauten"], *werte_);
        BauSpeicher bereinigt;
        std::string fehler;
        if (!konten_->speichereBauten(kontoId, wunsch, &bereinigt, &fehler)) {
            fehlerAntwort(500, fehler);
            return;
        }
        *statusCode = 200;
        *antwortJson = "{\"ok\":true,\"bauten\":\"" + jsonEscape(alsText(bereinigt)) + "\"}";
        return;
    }

    if (methode == "POST" && pfad == "/api/neu-gesehen") {
        std::unordered_map<std::string, std::string> felder;
        if (!jsonParseFlach(koerper, felder)) {
            fehlerAntwort(400, "Ungültiges JSON.");
            return;
        }
        std::vector<std::string> schluessel;
        std::istringstream ein(felder["schluessel"]);
        std::string zeile;
        while (std::getline(ein, zeile)) {
            zeile = kuerzeRand(zeile);
            if (!zeile.empty()) schluessel.push_back(std::move(zeile));
        }
        std::string fehler;
        if (!konten_->markiereNeuGesehen(kontoId, schluessel, &fehler)) {
            fehlerAntwort(500, fehler);
            return;
        }
        *statusCode = 200;
        *antwortJson = "{\"ok\":true}";
        return;
    }

    if (methode == "GET" && pfad == "/api/raeume") {
        std::string zeilen;
        if (spielServer_) {
            for (const OffenerRaumInfo& r : spielServer_->offeneRaeume()) {
                zeilen += r.code + "|" + r.hostName + "|" + std::to_string(r.spieler) + "|" +
                          std::to_string(r.maxSpieler) + "|" + (r.imSpiel ? "1" : "0") + "|" +
                          std::to_string(r.welle) + "|" + (r.hardcore ? "1" : "0") + "\n";
            }
        }
        *statusCode = 200;
        *antwortJson = "{\"ok\":true,\"raeume\":\"" + jsonEscape(zeilen) + "\"" + updateMetaJson(true) + "}";
        return;
    }

    if (methode == "POST" && pfad == "/api/ticket") {
        std::unordered_map<std::string, std::string> felder;
        if (!jsonParseFlach(koerper, felder)) {
            fehlerAntwort(400, "Ungültiges JSON.");
            return;
        }
        const std::string& modusText = felder["modus"];
        SpielModusWunsch modus = SpielModusWunsch::Solo;
        if (modusText == "koop_erstellen") modus = SpielModusWunsch::KoopErstellen;
        else if (modusText == "koop_beitreten") modus = SpielModusWunsch::KoopBeitreten;
        else if (modusText != "solo" && !modusText.empty()) {
            fehlerAntwort(400, "Unbekannter Spielmodus.");
            return;
        }
        const bool privat = felder["privat"] == "1" || felder["privat"] == "true";
        const bool hardcore = felder["hardcore"] == "1" || felder["hardcore"] == "true";
        const std::string code = felder["code"];

        std::string ticket, fehler;
        if (!konten_->erzeugeSpielTicket(kontoId, modus, privat, code, &ticket, &fehler, hardcore)) {
            fehlerAntwort(500, fehler);
            return;
        }
        *statusCode = 200;
        *antwortJson = "{\"ok\":true,\"ticket\":\"" + jsonEscape(ticket) +
                       "\",\"udp_port\":\"" + std::to_string(udpPort_) + "\"" + updateMetaJson(true) + "}";
        return;
    }

    fehlerAntwort(404, "Endpunkt nicht gefunden.");
}

} // namespace milly
