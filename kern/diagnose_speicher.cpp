#include "kern/diagnose_speicher.h"

#include "kern/datei.h"
#include "kern/konto.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <vector>

namespace milly {

namespace {

inline constexpr std::size_t MAX_DIAGNOSE_BERICHT_BYTES = 64 * 1024;
inline constexpr std::size_t MAX_DIAGNOSE_DATEIEN = 200;
inline constexpr std::size_t MAX_BUNDES_PRO_IP_STUNDE = 20;
inline constexpr std::size_t MAX_BUNDES_GESAMT_STUNDE = 100;
inline constexpr std::int64_t RATE_FENSTER_SEK = 3600;

std::int64_t jetztUnixSek() {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

void utcZeitTeile(std::tm* out) {
    const std::time_t t = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    *out = tm;
}

bool istAsciiGleichIgnoriereGrossKlein(const std::string& s, std::size_t pos, const char* muster) {
    const std::size_t mLen = std::char_traits<char>::length(muster);
    if (pos + mLen > s.size()) return false;
    for (std::size_t i = 0; i < mLen; ++i) {
        const char a = static_cast<char>(std::tolower(static_cast<unsigned char>(s[pos + i])));
        const char b = static_cast<char>(std::tolower(static_cast<unsigned char>(muster[i])));
        if (a != b) return false;
    }
    return true;
}

bool istGueltigerTyp(const std::string& typ) {
    return typ == "absturz" || typ == "freeze" || typ == "ausnahme" || typ == "unerwartetes_ende";
}

std::string bereinigeVersion(const std::string& roh) {
    std::string out;
    out.reserve(std::min<std::size_t>(roh.size(), 64));
    for (unsigned char c : roh) {
        if (c >= 0x20u && c <= 0x7Eu && c != '\r' && c != '\n') {
            out.push_back(static_cast<char>(c));
            if (out.size() >= 64) break;
        }
    }
    if (out.empty()) out = "unbekannt";
    return out;
}

std::string bereinigeSitzung(const std::string& roh) {
    std::string out;
    out.reserve(std::min<std::size_t>(roh.size(), 16));
    for (unsigned char c : roh) {
        const bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F') ||
                        c == '_' || c == '-';
        if (ok) {
            out.push_back(static_cast<char>(c));
            if (out.size() >= 16) break;
        }
    }
    if (out.empty()) out = "00000000";
    return out;
}

bool schreibeDateiAtomar(const std::string& pfad, const std::string& inhalt, std::string* fehler) {
    // Bewusst ohne Pfade in den Meldungen: Sie gehen als Antwort an fremde Clients.
    switch (milly::schreibeDateiAtomar(pfad, inhalt, ".tmp")) {
    case AtomarFehler::Keiner: return true;
    case AtomarFehler::Anlegen:
        if (fehler) *fehler = "Konnte Diagnose-Datei nicht anlegen.";
        return false;
    case AtomarFehler::Schreiben:
        if (fehler) *fehler = "Schreibfehler bei Diagnose-Datei.";
        return false;
    case AtomarFehler::Ersetzen: break;
    }
    if (fehler) *fehler = "Konnte Diagnose-Datei nicht speichern.";
    return false;
}

void bereinigeZeitfenster(std::deque<std::int64_t>& zeiten, std::int64_t grenze) {
    while (!zeiten.empty() && zeiten.front() < grenze) zeiten.pop_front();
}

} // namespace

std::string anonymisiereDiagnoseText(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    std::size_t i = 0;
    const std::size_t n = text.size();

    while (i < n) {
        // 1. Windows-Benutzerpfade: [A-Za-z]:\Users\<segment> oder [A-Za-z]:/Users/<segment>
        if (i + 9 <= n && std::isalpha(static_cast<unsigned char>(text[i])) && text[i + 1] == ':' &&
            (text[i + 2] == '\\' || text[i + 2] == '/') &&
            istAsciiGleichIgnoriereGrossKlein(text, i + 3, "users") &&
            (i + 8 < n && (text[i + 8] == '\\' || text[i + 8] == '/'))) {
            std::size_t segStart = i + 9;
            std::size_t j = segStart;
            while (j < n) {
                const char c = text[j];
                if (c == '\\' || c == '/' || c == '\r' || c == '\n' || c == '\t' || c == ' ' ||
                    c == '"' || c == '\'' || c == ')' || c == ';' || c == ',' || c == '<' || c == '>') {
                    break;
                }
                ++j;
            }
            if (j > segStart) {
                out += "<BENUTZER>";
                i = j;
                continue;
            }
        }

        // 2. "Online-Konto aktiv: <name> (" -> "Online-Konto aktiv: <ANONYM> ("
        static constexpr const char* KONTO_MUSTER = "Online-Konto aktiv: ";
        static constexpr std::size_t KONTO_LEN = 20;
        if (i + KONTO_LEN <= n && text.compare(i, KONTO_LEN, KONTO_MUSTER) == 0) {
            out += KONTO_MUSTER;
            out += "<ANONYM>";
            std::size_t j = i + KONTO_LEN;
            while (j < n && text[j] != '(' && text[j] != '\r' && text[j] != '\n') ++j;
            if (j < n && text[j] == '(') out += " ";
            i = j;
            continue;
        }

        // 3. "Angemeldet als <name>" -> "Angemeldet als <ANONYM>"
        static constexpr const char* ANGEMELDET_MUSTER = "Angemeldet als ";
        static constexpr std::size_t ANGEMELDET_LEN = 15;
        if (i + ANGEMELDET_LEN <= n && text.compare(i, ANGEMELDET_LEN, ANGEMELDET_MUSTER) == 0) {
            out += ANGEMELDET_MUSTER;
            out += "<ANONYM>";
            std::size_t j = i + ANGEMELDET_LEN;
            while (j < n && text[j] != '\r' && text[j] != '\n') ++j;
            i = j;
            continue;
        }

        // 4. "Benutzername geändert zu <name>" / ASCII-Variante -> "<ANONYM>"
        static constexpr const char* NAME_AE_MUSTER = "Benutzername ge\xC3\xA4ndert zu ";
        static constexpr std::size_t NAME_AE_LEN = 26;
        static constexpr const char* NAME_ASCII_MUSTER = "Benutzername geaendert zu ";
        static constexpr std::size_t NAME_ASCII_LEN = 26;
        if (i + NAME_AE_LEN <= n && text.compare(i, NAME_AE_LEN, NAME_AE_MUSTER) == 0) {
            out += NAME_AE_MUSTER;
            out += "<ANONYM>";
            std::size_t j = i + NAME_AE_LEN;
            while (j < n && text[j] != '\r' && text[j] != '\n') ++j;
            i = j;
            continue;
        }
        if (i + NAME_ASCII_LEN <= n && text.compare(i, NAME_ASCII_LEN, NAME_ASCII_MUSTER) == 0) {
            out += NAME_ASCII_MUSTER;
            out += "<ANONYM>";
            std::size_t j = i + NAME_ASCII_LEN;
            while (j < n && text[j] != '\r' && text[j] != '\n') ++j;
            i = j;
            continue;
        }

        // 5. "Bearer <token>" -> "Bearer <ENTFERNT>"
        if (i + 7 <= n && istAsciiGleichIgnoriereGrossKlein(text, i, "bearer ") &&
            (i == 0 || !std::isalnum(static_cast<unsigned char>(text[i - 1])))) {
            out += "Bearer <ENTFERNT>";
            std::size_t j = i + 7;
            while (j < n && text[j] == ' ') ++j;
            while (j < n && !std::isspace(static_cast<unsigned char>(text[j])) &&
                   text[j] != '"' && text[j] != '\'') {
                ++j;
            }
            i = j;
            continue;
        }

        // 6. token = "..." -> token = "<ENTFERNT>"
        if (i + 5 <= n && istAsciiGleichIgnoriereGrossKlein(text, i, "token") &&
            (i == 0 || !std::isalnum(static_cast<unsigned char>(text[i - 1])))) {
            std::size_t k = i + 5;
            while (k < n && (text[k] == ' ' || text[k] == '\t')) ++k;
            if (k < n && text[k] == '=') {
                ++k;
                while (k < n && (text[k] == ' ' || text[k] == '\t')) ++k;
                if (k < n && text[k] == '"') {
                    std::size_t q = k + 1;
                    while (q < n && text[q] != '"' && text[q] != '\r' && text[q] != '\n') ++q;
                    if (q < n && text[q] == '"') {
                        out += "token = \"<ENTFERNT>\"";
                        i = q + 1;
                        continue;
                    }
                }
            }
        }

        out.push_back(text[i]);
        ++i;
    }
    return out;
}

DiagnoseSpeicher::DiagnoseSpeicher(std::string basisOrdner, bool rateLimitAktiv)
    : basisOrdner_(std::move(basisOrdner)), rateLimitAktiv_(rateLimitAktiv) {}

void DiagnoseSpeicher::setzeBasisOrdner(std::string basisOrdner) {
    std::lock_guard<std::mutex> lock(sperre_);
    basisOrdner_ = std::move(basisOrdner);
}

void DiagnoseSpeicher::setzeRateLimit(bool aktiv) {
    std::lock_guard<std::mutex> lock(sperre_);
    rateLimitAktiv_ = aktiv;
}

std::string DiagnoseSpeicher::diagnoseOrdner() const {
    if (basisOrdner_.empty()) return {};
    return (std::filesystem::path(basisOrdner_) / "diagnose").string();
}

bool DiagnoseSpeicher::pruefeRateLimit(const std::string& quelleIp, std::int64_t jetzt) {
    if (!rateLimitAktiv_) return true;
    const std::int64_t grenze = jetzt - RATE_FENSTER_SEK;
    bereinigeZeitfenster(gesamtAnfragen_, grenze);
    if (gesamtAnfragen_.size() >= MAX_BUNDES_GESAMT_STUNDE) return false;

    const std::string ipKey = quelleIp.empty() ? "unbekannt" : quelleIp;
    auto& liste = ipAnfragen_[ipKey];
    bereinigeZeitfenster(liste, grenze);
    if (liste.size() >= MAX_BUNDES_PRO_IP_STUNDE) return false;

    liste.push_back(jetzt);
    gesamtAnfragen_.push_back(jetzt);
    return true;
}

void DiagnoseSpeicher::rotiereDateien() {
    namespace fs = std::filesystem;
    if (basisOrdner_.empty()) return;
    const fs::path ordner = fs::path(basisOrdner_) / "diagnose";
    std::error_code ec;
    if (!fs::exists(ordner, ec)) return;

    std::vector<fs::path> dateien;
    for (const auto& eintrag : fs::directory_iterator(ordner, ec)) {
        if (ec) break;
        if (!eintrag.is_regular_file(ec)) continue;
        if (eintrag.path().extension() == ".txt") {
            dateien.push_back(eintrag.path());
        }
    }
    if (dateien.size() <= MAX_DIAGNOSE_DATEIEN) return;

    std::sort(dateien.begin(), dateien.end(), [](const fs::path& a, const fs::path& b) {
        return a.filename().string() < b.filename().string();
    });
    const std::size_t zuLoeschen = dateien.size() - MAX_DIAGNOSE_DATEIEN;
    for (std::size_t i = 0; i < zuLoeschen; ++i) {
        fs::remove(dateien[i], ec);
    }
}

bool DiagnoseSpeicher::speichereBericht(const DiagnoseEingang& eingang, const std::string& quelleIp,
                                        std::string* dateiNameOut, std::string* fehlerOut, int* httpCodeOut) {
    auto scheitere = [&](int code, const std::string& msg) {
        if (httpCodeOut) *httpCodeOut = code;
        if (fehlerOut) *fehlerOut = msg;
        return false;
    };

    if (!istGueltigerTyp(eingang.typ)) {
        return scheitere(400, "Ungültiger Diagnose-Typ.");
    }
    if (eingang.bericht.empty()) {
        return scheitere(400, "Diagnose-Bericht ist leer.");
    }
    if (eingang.bericht.size() > MAX_DIAGNOSE_BERICHT_BYTES) {
        return scheitere(413, "Diagnose-Bericht zu groß.");
    }

    const std::string version = bereinigeVersion(eingang.version);
    const std::string sitzung = bereinigeSitzung(eingang.sitzung);
    const std::string sauberBericht = anonymisiereDiagnoseText(eingang.bericht);

    std::lock_guard<std::mutex> lock(sperre_);
    if (basisOrdner_.empty()) {
        return scheitere(503, "Diagnose-Speicher nicht eingerichtet.");
    }
    if (!pruefeRateLimit(quelleIp, jetztUnixSek())) {
        return scheitere(429, "Zu viele Diagnose-Berichte. Bitte später erneut versuchen.");
    }

    namespace fs = std::filesystem;
    const fs::path ordner = fs::path(basisOrdner_) / "diagnose";
    std::error_code ec;
    fs::create_directories(ordner, ec);
    if (ec) {
        return scheitere(500, "Diagnose-Ordner konnte nicht angelegt werden.");
    }

    std::tm utc{};
    utcZeitTeile(&utc);

    std::string dateiName;
    fs::path zielPfad;
    for (int versuch = 0; versuch < 8; ++versuch) {
        std::uint8_t zufall[2] = {0, 0};
        if (!zufallsBytes(zufall, sizeof zufall)) {
            const auto jetztTicks = static_cast<unsigned>(std::chrono::steady_clock::now().time_since_epoch().count());
            zufall[0] = static_cast<std::uint8_t>((jetztTicks >> 8) + versuch * 17);
            zufall[1] = static_cast<std::uint8_t>(jetztTicks + versuch * 31);
        }
        char nameBuf[96];
        std::snprintf(nameBuf, sizeof nameBuf, "%04d-%02d-%02d_%02d%02d%02d_%s_%02x%02x.txt",
                      utc.tm_year + 1900, utc.tm_mon + 1, utc.tm_mday,
                      utc.tm_hour, utc.tm_min, utc.tm_sec,
                      eingang.typ.c_str(), static_cast<unsigned>(zufall[0]), static_cast<unsigned>(zufall[1]));
        dateiName = nameBuf;
        zielPfad = ordner / dateiName;
        if (!fs::exists(zielPfad, ec)) break;
    }

    char utcIso[64];
    std::snprintf(utcIso, sizeof utcIso, "%04d-%02d-%02dT%02d:%02d:%02dZ",
                  utc.tm_year + 1900, utc.tm_mon + 1, utc.tm_mday,
                  utc.tm_hour, utc.tm_min, utc.tm_sec);

    std::ostringstream aus;
    aus << "# Milly Diagnosebericht (anonym)\n"
        << "empfangen_utc = " << utcIso << "\n"
        << "typ = " << eingang.typ << "\n"
        << "version = " << version << "\n"
        << "sitzung = " << sitzung << "\n"
        << "---\n"
        << sauberBericht;
    if (!sauberBericht.empty() && sauberBericht.back() != '\n') aus << '\n';

    std::string schreibFehler;
    if (!schreibeDateiAtomar(zielPfad.string(), aus.str(), &schreibFehler)) {
        return scheitere(500, schreibFehler);
    }

    rotiereDateien();
    if (dateiNameOut) *dateiNameOut = dateiName;
    if (httpCodeOut) *httpCodeOut = 200;
    return true;
}

} // namespace milly
