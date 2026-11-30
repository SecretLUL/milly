#include "kern/konto.h"
#include "kern/datei.h"
#include "kern/text_hilfe.h"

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

std::int64_t jetztUnix() {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

int heuteTagServer() {
    const std::time_t t = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    return tagNummer(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);
}

bool schreibeDateiAtomar(const std::string& pfad, const std::string& inhalt, std::string* fehler = nullptr) {
    std::error_code ec;
    switch (milly::schreibeDateiAtomar(pfad, inhalt, ".neu", &ec)) {
    case AtomarFehler::Keiner: return true;
    case AtomarFehler::Anlegen:
        if (fehler) *fehler = "Konnte Datei nicht schreiben: " + pfad + ".neu";
        return false;
    case AtomarFehler::Schreiben:
        if (fehler) *fehler = "Schreibfehler bei: " + pfad + ".neu";
        return false;
    case AtomarFehler::Ersetzen: break;
    }
    if (fehler) *fehler = "Konnte Datei nicht ersetzen: " + pfad + " (" + ec.message() + ")";
    return false;
}

bool leseDateiGanz(const std::string& pfad, std::string* inhalt) {
    std::ifstream ein(pfad, std::ios::binary);
    if (!ein) return false;
    inhalt->assign((std::istreambuf_iterator<char>(ein)), std::istreambuf_iterator<char>());
    return true;
}

void bereinigeZeitfenster(std::deque<std::int64_t>& zeiten, std::int64_t grenze) {
    while (!zeiten.empty() && zeiten.front() < grenze) zeiten.pop_front();
}

} // namespace

// ---------------------------------------------------------------------------
// Krypto-Bausteine
// ---------------------------------------------------------------------------

Sha256Wert hmacSha256(const void* schluessel, std::size_t schluesselLaenge,
                      const void* daten, std::size_t datenLaenge) {
    std::array<std::uint8_t, 64> block{};
    if (schluesselLaenge > 64) {
        const Sha256Wert gekuerzt = sha256(schluessel, schluesselLaenge);
        std::memcpy(block.data(), gekuerzt.data(), gekuerzt.size());
    } else if (schluesselLaenge > 0 && schluessel != nullptr) {
        std::memcpy(block.data(), schluessel, schluesselLaenge);
    }
    std::array<std::uint8_t, 64> ipad{};
    std::array<std::uint8_t, 64> opad{};
    for (std::size_t i = 0; i < 64; ++i) {
        ipad[i] = static_cast<std::uint8_t>(block[i] ^ 0x36u);
        opad[i] = static_cast<std::uint8_t>(block[i] ^ 0x5cu);
    }

    Sha256 innen;
    innen.fuege(ipad.data(), ipad.size());
    if (datenLaenge > 0 && daten != nullptr) innen.fuege(daten, datenLaenge);
    const Sha256Wert innenHash = innen.ende();

    Sha256 aussen;
    aussen.fuege(opad.data(), opad.size());
    aussen.fuege(innenHash.data(), innenHash.size());
    return aussen.ende();
}

Sha256Wert pbkdf2HmacSha256(const std::string& passwort,
                            const std::uint8_t* salt, std::size_t saltLaenge,
                            std::uint32_t runden) {
    if (runden == 0) runden = 1;
    // ipad- und opad-Anfangszustände einmal berechnen und in jeder Runde kopieren (2x schneller, bitidentisch).
    std::array<std::uint8_t, 64> keyBlock{};
    if (passwort.size() > 64) {
        const Sha256Wert kh = sha256(passwort.data(), passwort.size());
        std::memcpy(keyBlock.data(), kh.data(), kh.size());
    } else if (!passwort.empty()) {
        std::memcpy(keyBlock.data(), passwort.data(), passwort.size());
    }
    std::array<std::uint8_t, 64> ipad{};
    std::array<std::uint8_t, 64> opad{};
    for (std::size_t i = 0; i < 64; ++i) {
        ipad[i] = static_cast<std::uint8_t>(keyBlock[i] ^ 0x36u);
        opad[i] = static_cast<std::uint8_t>(keyBlock[i] ^ 0x5cu);
    }
    Sha256 basisInnen;
    basisInnen.fuege(ipad.data(), ipad.size());
    Sha256 basisAussen;
    basisAussen.fuege(opad.data(), opad.size());

    auto hmacSchnell = [&](const void* d, std::size_t n) -> Sha256Wert {
        Sha256 i = basisInnen;
        if (n > 0 && d != nullptr) i.fuege(d, n);
        const Sha256Wert ih = i.ende();
        Sha256 a = basisAussen;
        a.fuege(ih.data(), ih.size());
        return a.ende();
    };

    // Block 1 (big-endian 0x00000001) liefert direkt 32 Bytes (= 256 Bit).
    std::vector<std::uint8_t> saltBlock(saltLaenge + 4, 0);
    if (saltLaenge > 0 && salt != nullptr) std::memcpy(saltBlock.data(), salt, saltLaenge);
    saltBlock[saltLaenge + 3] = 1u;

    Sha256Wert u = hmacSchnell(saltBlock.data(), saltBlock.size());
    Sha256Wert t = u;
    for (std::uint32_t r = 1; r < runden; ++r) {
        u = hmacSchnell(u.data(), u.size());
        for (std::size_t k = 0; k < t.size(); ++k) t[k] ^= u[k];
    }
    return t;
}

bool zufallsBytes(std::uint8_t* ziel, std::size_t laenge) {
    if (laenge == 0) return true;
    if (ziel == nullptr) return false;
#ifdef _WIN32
    return BCryptGenRandom(nullptr, ziel, static_cast<ULONG>(laenge), BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
#else
    const int fd = ::open("/dev/urandom", O_RDONLY);
    if (fd < 0) return false;
    std::size_t gelesen = 0;
    while (gelesen < laenge) {
        const ssize_t n = ::read(fd, ziel + gelesen, laenge - gelesen);
        if (n <= 0) {
            ::close(fd);
            return false;
        }
        gelesen += static_cast<std::size_t>(n);
    }
    ::close(fd);
    return true;
#endif
}

bool vergleicheKonstant(const std::uint8_t* a, const std::uint8_t* b, std::size_t laenge) {
    if (!a || !b) return false;
    volatile std::uint8_t diff = 0;
    for (std::size_t i = 0; i < laenge; ++i) {
        diff = static_cast<std::uint8_t>(diff | static_cast<std::uint8_t>(a[i] ^ b[i]));
    }
    return diff == 0;
}

// ---------------------------------------------------------------------------
// Validierung
// ---------------------------------------------------------------------------

bool benutzernameGueltig(const std::string& name, std::string* fehler) {
    if (name.size() < 3 || name.size() > 20) {
        if (fehler) *fehler = "Der Benutzername muss 3 bis 20 Zeichen lang sein.";
        return false;
    }
    const unsigned char erstes = static_cast<unsigned char>(name.front());
    if (!std::isalnum(erstes)) {
        if (fehler) *fehler = "Der Benutzername muss mit einem Buchstaben oder einer Ziffer beginnen.";
        return false;
    }
    for (unsigned char c : name) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
        if (!ok) {
            if (fehler) *fehler = "Im Benutzernamen sind nur Buchstaben (A-Z), Ziffern, '_' und '-' erlaubt.";
            return false;
        }
    }
    return true;
}

std::string normalisiereBenutzername(const std::string& name) {
    std::string out;
    out.reserve(name.size());
    for (unsigned char c : name) {
        if (c >= 'A' && c <= 'Z') out.push_back(static_cast<char>(c - 'A' + 'a'));
        else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-') out.push_back(static_cast<char>(c));
    }
    return out;
}

bool passwortGueltig(const std::string& passwort, std::string* fehler) {
    if (passwort.size() < 8) {
        if (fehler) *fehler = "Das Passwort muss mindestens 8 Zeichen lang sein.";
        return false;
    }
    if (passwort.size() > 128) {
        if (fehler) *fehler = "Das Passwort darf höchstens 128 Zeichen lang sein.";
        return false;
    }
    for (unsigned char c : passwort) {
        if (c == 0 || c == '\r' || c == '\n') {
            if (fehler) *fehler = "Das Passwort enthält ein ungültiges Zeichen.";
            return false;
        }
    }
    return true;
}

// ---------------------------------------------------------------------------
// KontoSpeicher
// ---------------------------------------------------------------------------

KontoSpeicher::KontoSpeicher(std::string datenOrdner, std::shared_ptr<const Werte> werte, std::uint32_t pbkdf2Runden)
    : datenOrdner_(std::move(datenOrdner)),
      werte_(std::move(werte)),
      pbkdf2Runden_(std::max<std::uint32_t>(pbkdf2Runden, 1000)) {}

bool KontoSpeicher::initialisiere(std::string* fehler) {
    std::lock_guard<std::mutex> lock(sperre_);
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::create_directories(fs::path(datenOrdner_) / "konten", ec);
    if (ec) {
        if (fehler) *fehler = "Konnte Daten-Ordner nicht anlegen: " + datenOrdner_ + " (" + ec.message() + ")";
        return false;
    }
    return true;
}

void KontoSpeicher::setzeRateLimit(bool aktiv) {
    std::lock_guard<std::mutex> lock(sperre_);
    rateLimitAktiv_ = aktiv;
}

std::string KontoSpeicher::kontoOrdner(const std::string& kontoId) const {
    return (std::filesystem::path(datenOrdner_) / "konten" / kontoId).string();
}

bool KontoSpeicher::kontoExistiert(const std::string& nameOderId) const {
    const std::string id = normalisiereBenutzername(nameOderId);
    if (id.empty()) return false;
    std::lock_guard<std::mutex> lock(sperre_);
    return std::filesystem::exists(std::filesystem::path(kontoOrdner(id)) / "konto.toml");
}

bool KontoSpeicher::leseKontoDatei(const std::string& kontoId, KontoDatei* out) const {
    std::string inhalt;
    if (!leseDateiGanz((std::filesystem::path(kontoOrdner(kontoId)) / "konto.toml").string(), &inhalt)) return false;
    KontoDatei k;
    bool hatSalt = false, hatHash = false;
    std::istringstream ein(inhalt);
    std::string zeile;
    while (std::getline(ein, zeile)) {
        const std::size_t eq = zeile.find('=');
        if (eq == std::string::npos) continue;
        const std::string schluessel = kuerzeRand(zeile.substr(0, eq));
        const std::string wert = ohneAnfuehrung(zeile.substr(eq + 1));
        if (schluessel == "name") k.anzeigeName = wert;
        else if (schluessel == "erstellt") k.erstellt = std::strtoll(wert.c_str(), nullptr, 10);
        else if (schluessel == "passwort_runden") k.runden = static_cast<std::uint32_t>(std::strtoul(wert.c_str(), nullptr, 10));
        else if (schluessel == "passwort_salt") hatSalt = ausHex(wert, k.salt.data(), k.salt.size());
        else if (schluessel == "passwort_hash") hatHash = ausHex(wert, k.hash.data(), k.hash.size());
    }
    if (k.anzeigeName.empty() || !hatSalt || !hatHash || k.runden < 1000) return false;
    *out = std::move(k);
    return true;
}

bool KontoSpeicher::schreibeKontoDatei(const std::string& kontoId, const KontoDatei& k) const {
    std::ostringstream aus;
    aus << "# Milly-Konto (Passwort nur als PBKDF2-HMAC-SHA256-Hash gespeichert)\n";
    aus << "name = \"" << k.anzeigeName << "\"\n";
    aus << "erstellt = " << k.erstellt << "\n";
    aus << "passwort_runden = " << k.runden << "\n";
    aus << "passwort_salt = \"" << alsHex(k.salt.data(), k.salt.size()) << "\"\n";
    aus << "passwort_hash = \"" << alsHex(k.hash.data(), k.hash.size()) << "\"\n";
    return schreibeDateiAtomar((std::filesystem::path(kontoOrdner(kontoId)) / "konto.toml").string(), aus.str());
}

std::vector<KontoSpeicher::SitzungEintrag> KontoSpeicher::leseSitzungen(const std::string& kontoId) const {
    std::vector<SitzungEintrag> liste;
    std::string inhalt;
    if (!leseDateiGanz((std::filesystem::path(kontoOrdner(kontoId)) / "sitzungen.toml").string(), &inhalt)) return liste;
    const std::int64_t jetzt = jetztUnix();
    std::istringstream ein(inhalt);
    std::string zeile;
    while (std::getline(ein, zeile)) {
        zeile = kuerzeRand(zeile);
        if (zeile.empty() || zeile[0] == '#') continue;
        const std::size_t sep = zeile.find(' ');
        if (sep == std::string::npos) continue;
        SitzungEintrag e;
        e.tokenHashHex = zeile.substr(0, sep);
        e.ablauf = std::strtoll(zeile.substr(sep + 1).c_str(), nullptr, 10);
        if (e.tokenHashHex.size() == 64 && e.ablauf > jetzt) liste.push_back(std::move(e));
    }
    return liste;
}

bool KontoSpeicher::schreibeSitzungen(const std::string& kontoId, const std::vector<SitzungEintrag>& liste) const {
    std::ostringstream aus;
    aus << "# Aktive Sitzungen (nur SHA-256-Hashes der Tokens)\n";
    for (const SitzungEintrag& e : liste) {
        aus << e.tokenHashHex << ' ' << e.ablauf << '\n';
    }
    return schreibeDateiAtomar((std::filesystem::path(kontoOrdner(kontoId)) / "sitzungen.toml").string(), aus.str());
}

bool KontoSpeicher::erzeugeSitzung(const std::string& kontoId, std::string* tokenOut) {
    std::array<std::uint8_t, 32> roh{};
    if (!zufallsBytes(roh.data(), roh.size())) return false;
    // Format: "<kontoId>.<64 hex>" — damit pruefeToken O(1) direkt im richtigen Konto-Ordner sucht!
    const std::string geheimHex = alsHex(roh.data(), roh.size());
    const std::string vollToken = kontoId + "." + geheimHex;
    const Sha256Wert tokenHash = sha256(vollToken.data(), vollToken.size());
    const std::string hashHex = alsHex(tokenHash.data(), tokenHash.size());

    auto liste = leseSitzungen(kontoId);
    liste.push_back({hashHex, jetztUnix() + SITZUNG_DAUER_SEK});
    // Höchstens 8 gleichzeitige Geräte pro Konto (älteste fällt raus).
    if (liste.size() > 8) liste.erase(liste.begin(), liste.begin() + static_cast<std::ptrdiff_t>(liste.size() - 8));
    if (!schreibeSitzungen(kontoId, liste)) return false;
    *tokenOut = vollToken;
    return true;
}

bool KontoSpeicher::pruefeRateLimitLogin(const std::string& schluessel, std::int64_t jetzt) {
    if (!rateLimitAktiv_) return true;
    auto& q = loginFehlversuche_[schluessel];
    bereinigeZeitfenster(q, jetzt - 300); // 5 Minuten
    return q.size() < 10;
}

void KontoSpeicher::merkeLoginFehlversuch(const std::string& schluessel, std::int64_t jetzt) {
    if (!rateLimitAktiv_) return;
    auto& q = loginFehlversuche_[schluessel];
    bereinigeZeitfenster(q, jetzt - 300);
    q.push_back(jetzt);
}

bool KontoSpeicher::pruefeRateLimitRegistrierung(const std::string& quelleIp, std::int64_t jetzt) {
    if (!rateLimitAktiv_ || quelleIp.empty()) return true;
    auto& q = registrierungen_[quelleIp];
    bereinigeZeitfenster(q, jetzt - 3600); // 1 Stunde
    return q.size() < 5;
}

void KontoSpeicher::merkeRegistrierung(const std::string& quelleIp, std::int64_t jetzt) {
    if (!rateLimitAktiv_ || quelleIp.empty()) return;
    auto& q = registrierungen_[quelleIp];
    bereinigeZeitfenster(q, jetzt - 3600);
    q.push_back(jetzt);
}

bool KontoSpeicher::registriere(const std::string& name, const std::string& passwort, const std::string& quelleIp,
                                std::string* token, std::string* anzeigeName, std::string* fehler) {
    if (!benutzernameGueltig(name, fehler)) return false;
    if (!passwortGueltig(passwort, fehler)) return false;
    const std::string id = normalisiereBenutzername(name);

    // Salt + PBKDF2 außerhalb der Sperre rechnen, damit andere Anfragen nicht warten müssen.
    std::array<std::uint8_t, 16> salt{};
    if (!zufallsBytes(salt.data(), salt.size())) {
        if (fehler) *fehler = "Interner Zufallsfehler auf dem Server.";
        return false;
    }
    const Sha256Wert hash = pbkdf2HmacSha256(passwort, salt.data(), salt.size(), pbkdf2Runden_);

    std::lock_guard<std::mutex> lock(sperre_);
    const std::int64_t jetzt = jetztUnix();
    if (!pruefeRateLimitRegistrierung(quelleIp, jetzt)) {
        if (fehler) *fehler = "Zu viele Registrierungen in kurzer Zeit. Bitte später erneut versuchen.";
        return false;
    }
    const std::filesystem::path ordner = kontoOrdner(id);
    if (std::filesystem::exists(ordner / "konto.toml")) {
        if (fehler) *fehler = "Dieser Benutzername ist bereits vergeben.";
        return false;
    }
    std::error_code ec;
    std::filesystem::create_directories(ordner, ec);
    if (ec) {
        if (fehler) *fehler = "Konto-Ordner konnte nicht erstellt werden.";
        return false;
    }

    KontoDatei k;
    k.anzeigeName = name;
    k.erstellt = jetzt;
    k.runden = pbkdf2Runden_;
    k.salt = salt;
    k.hash = hash;
    if (!schreibeKontoDatei(id, k)) {
        if (fehler) *fehler = "Konto konnte nicht gespeichert werden.";
        return false;
    }

    // Frischer Spielstand mit Zufalls-Saat und den heutigen Aufgaben.
    Fortschritt f;
    std::uint64_t saatRoh = 0;
    if (zufallsBytes(reinterpret_cast<std::uint8_t*>(&saatRoh), sizeof saatRoh)) f.saat = saatRoh | 1ull;
    else f.saat = static_cast<std::uint64_t>(jetzt) | 1ull;
    if (werte_) aktualisiereAufgaben(f, *werte_, heuteTagServer());
    bool kaputt = false;
    if (!speichereFortschritt(f, (ordner / "spielstand.toml").string(), &kaputt, fehler)) return false;

    BauSpeicher bs;
    if (!schreibeDateiAtomar((ordner / "bauten.toml").string(), alsText(bs), fehler)) return false;

    std::string neuesToken;
    if (!erzeugeSitzung(id, &neuesToken)) {
        if (fehler) *fehler = "Sitzung konnte nicht angelegt werden.";
        return false;
    }
    merkeRegistrierung(quelleIp, jetzt);
    if (token) *token = std::move(neuesToken);
    if (anzeigeName) *anzeigeName = k.anzeigeName;
    return true;
}

bool KontoSpeicher::anmelden(const std::string& name, const std::string& passwort, const std::string& quelleIp,
                             std::string* token, std::string* anzeigeName, std::string* fehler) {
    const std::string id = normalisiereBenutzername(name);
    if (id.empty() || passwort.empty()) {
        if (fehler) *fehler = "Bitte Benutzername und Passwort eingeben.";
        return false;
    }

    KontoDatei k;
    bool gefunden = false;
    {
        std::lock_guard<std::mutex> lock(sperre_);
        const std::int64_t jetzt = jetztUnix();
        if (!pruefeRateLimitLogin("ip:" + quelleIp, jetzt) || !pruefeRateLimitLogin("u:" + id, jetzt)) {
            if (fehler) *fehler = "Zu viele Fehlversuche. Bitte 5 Minuten warten.";
            return false;
        }
        gefunden = leseKontoDatei(id, &k);
    }

    // Auch wenn das Konto fehlt: Dummy-PBKDF2 rechnen, damit die Antwortzeit keine Benutzernamen verrät!
    if (!gefunden) {
        static const std::array<std::uint8_t, 16> dummySalt{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
        (void)pbkdf2HmacSha256(passwort, dummySalt.data(), dummySalt.size(), pbkdf2Runden_);
        std::lock_guard<std::mutex> lock(sperre_);
        const std::int64_t jetzt = jetztUnix();
        merkeLoginFehlversuch("ip:" + quelleIp, jetzt);
        merkeLoginFehlversuch("u:" + id, jetzt);
        if (fehler) *fehler = "Benutzername oder Passwort falsch.";
        return false;
    }

    const Sha256Wert berechnet = pbkdf2HmacSha256(passwort, k.salt.data(), k.salt.size(), k.runden);
    const bool passt = vergleicheKonstant(berechnet.data(), k.hash.data(), k.hash.size());

    std::lock_guard<std::mutex> lock(sperre_);
    const std::int64_t jetzt = jetztUnix();
    if (!passt) {
        merkeLoginFehlversuch("ip:" + quelleIp, jetzt);
        merkeLoginFehlversuch("u:" + id, jetzt);
        if (fehler) *fehler = "Benutzername oder Passwort falsch.";
        return false;
    }
    std::string neuesToken;
    if (!erzeugeSitzung(id, &neuesToken)) {
        if (fehler) *fehler = "Sitzung konnte nicht angelegt werden.";
        return false;
    }
    if (token) *token = std::move(neuesToken);
    if (anzeigeName) *anzeigeName = k.anzeigeName;
    return true;
}

bool KontoSpeicher::abmelden(const std::string& token) {
    const std::size_t punkt = token.find('.');
    if (punkt == std::string::npos || punkt == 0) return false;
    const std::string id = normalisiereBenutzername(token.substr(0, punkt));
    if (id.empty()) return false;
    const Sha256Wert hash = sha256(token.data(), token.size());
    const std::string hashHex = alsHex(hash.data(), hash.size());

    std::lock_guard<std::mutex> lock(sperre_);
    auto liste = leseSitzungen(id);
    const std::size_t vorher = liste.size();
    liste.erase(std::remove_if(liste.begin(), liste.end(), [&](const SitzungEintrag& e) {
                    return e.tokenHashHex.size() == hashHex.size() &&
                           vergleicheKonstant(reinterpret_cast<const std::uint8_t*>(e.tokenHashHex.data()),
                                              reinterpret_cast<const std::uint8_t*>(hashHex.data()), hashHex.size());
                }),
                liste.end());
    if (liste.size() == vorher) return false;
    return schreibeSitzungen(id, liste);
}

bool KontoSpeicher::pruefeToken(const std::string& token, std::string* kontoId, std::string* anzeigeName) {
    const std::size_t punkt = token.find('.');
    if (punkt == std::string::npos || punkt == 0 || token.size() - punkt - 1 != 64) return false;
    const std::string id = normalisiereBenutzername(token.substr(0, punkt));
    if (id.empty() || id != token.substr(0, punkt)) return false;

    const Sha256Wert hash = sha256(token.data(), token.size());
    const std::string hashHex = alsHex(hash.data(), hash.size());

    std::lock_guard<std::mutex> lock(sperre_);
    KontoDatei k;
    if (!leseKontoDatei(id, &k)) return false;
    auto liste = leseSitzungen(id);
    const std::int64_t jetzt = jetztUnix();
    bool treffer = false;
    bool verlaengert = false;
    for (SitzungEintrag& e : liste) {
        if (e.tokenHashHex.size() == hashHex.size() &&
            vergleicheKonstant(reinterpret_cast<const std::uint8_t*>(e.tokenHashHex.data()),
                               reinterpret_cast<const std::uint8_t*>(hashHex.data()), hashHex.size())) {
            treffer = true;
            // Verlängern, wenn mehr als 1 Tag vergangen ist (spart unnötige Schreibzugriffe).
            if (e.ablauf - jetzt < SITZUNG_DAUER_SEK - 86400) {
                e.ablauf = jetzt + SITZUNG_DAUER_SEK;
                verlaengert = true;
            }
            break;
        }
    }
    if (!treffer) return false;
    if (verlaengert) schreibeSitzungen(id, liste);
    if (kontoId) *kontoId = id;
    if (anzeigeName) *anzeigeName = k.anzeigeName;
    return true;
}

bool KontoSpeicher::aendereName(const std::string& kontoId, const std::string& neuerName,
                                std::string* neuesToken, std::string* neuerAnzeigeName, std::string* fehler) {
    if (!benutzernameGueltig(neuerName, fehler)) return false;
    const std::string neueId = normalisiereBenutzername(neuerName);

    std::lock_guard<std::mutex> lock(sperre_);
    KontoDatei k;
    if (!leseKontoDatei(kontoId, &k)) {
        if (fehler) *fehler = "Konto nicht gefunden.";
        return false;
    }
    if (k.anzeigeName == neuerName) {
        if (neuerAnzeigeName) *neuerAnzeigeName = k.anzeigeName;
        if (neuesToken) neuesToken->clear();
        return true;
    }

    namespace fs = std::filesystem;
    if (neueId != kontoId) {
        const fs::path altOrdner = kontoOrdner(kontoId);
        const fs::path neuOrdner = kontoOrdner(neueId);
        if (fs::exists(neuOrdner / "konto.toml")) {
            if (fehler) *fehler = "Dieser Benutzername ist bereits vergeben.";
            return false;
        }
        std::error_code ec;
        fs::rename(altOrdner, neuOrdner, ec);
        if (ec) {
            if (fehler) *fehler = "Konto konnte nicht umbenannt werden (" + ec.message() + ").";
            return false;
        }
        // Alte Sitzungen für die alte Konto-ID verwerfen und frisches Token für die neue ID anlegen.
        schreibeSitzungen(neueId, {});
        // Eventuelle offene Einmal-Tickets auf die neue ID/Name aktualisieren.
        for (auto& [tok, t] : tickets_) {
            (void)tok;
            if (t.daten.kontoId == kontoId) {
                t.daten.kontoId = neueId;
                t.daten.anzeigeName = neuerName;
            }
        }
    }

    k.anzeigeName = neuerName;
    if (!schreibeKontoDatei(neueId, k)) {
        if (fehler) *fehler = "Neuer Kontoname konnte nicht gespeichert werden.";
        return false;
    }

    std::string tok;
    if (neueId != kontoId) {
        if (!erzeugeSitzung(neueId, &tok)) {
            if (fehler) *fehler = "Neue Sitzung konnte nicht erstellt werden.";
            return false;
        }
    }
    if (neuesToken) *neuesToken = std::move(tok);
    if (neuerAnzeigeName) *neuerAnzeigeName = k.anzeigeName;
    return true;
}

bool KontoSpeicher::ladeProfil(const std::string& kontoId, KontoProfil* profil, std::string* fehler) {
    std::lock_guard<std::mutex> lock(sperre_);
    KontoDatei k;
    if (!leseKontoDatei(kontoId, &k)) {
        if (fehler) *fehler = "Konto nicht gefunden.";
        return false;
    }
    const std::filesystem::path ordner = kontoOrdner(kontoId);
    LadeErgebnis geladen = ladeFortschritt((ordner / "spielstand.toml").string());
    if (geladen.neu) {
        geladen.fortschritt.saat = static_cast<std::uint64_t>(jetztUnix()) | 1ull;
    }
    if (werte_ && aktualisiereAufgaben(geladen.fortschritt, *werte_, heuteTagServer())) {
        bool kaputt = geladen.hauptKaputt;
        speichereFortschritt(geladen.fortschritt, (ordner / "spielstand.toml").string(), &kaputt, nullptr);
    }

    BauSpeicher bauten;
    if (werte_) {
        bauten = ladeBauSpeicher((ordner / "bauten.toml").string(), *werte_);
        bauten.aktuell = wirksamesLoadout(bauten.aktuell, *werte_, &geladen.fortschritt);
        for (int i = 0; i < BAU_PLAETZE; ++i) {
            if (bauten.belegt[static_cast<std::size_t>(i)]) {
                bauten.platz[static_cast<std::size_t>(i)] =
                    wirksamesLoadout(bauten.platz[static_cast<std::size_t>(i)], *werte_, &geladen.fortschritt);
            }
        }
        // Spieler-Profil: gesperrte oder unbekannte Teile fallen weg (der Server entscheidet, was frei ist).
        bauten.aussehen = wirksamesAussehen(bauten.aussehen, *werte_, &geladen.fortschritt);
    }

    if (profil) {
        profil->kontoId = kontoId;
        profil->anzeigeName = k.anzeigeName;
        profil->fortschritt = std::move(geladen.fortschritt);
        profil->bauten = std::move(bauten);
    }
    return true;
}

bool KontoSpeicher::speichereBauten(const std::string& kontoId, const BauSpeicher& wunsch,
                                    BauSpeicher* bereinigt, std::string* fehler) {
    std::lock_guard<std::mutex> lock(sperre_);
    KontoDatei k;
    if (!leseKontoDatei(kontoId, &k)) {
        if (fehler) *fehler = "Konto nicht gefunden.";
        return false;
    }
    const std::filesystem::path ordner = kontoOrdner(kontoId);
    const LadeErgebnis geladen = ladeFortschritt((ordner / "spielstand.toml").string());
    BauSpeicher sauber = wunsch;
    if (werte_) {
        bereinige(sauber.aktuell, *werte_);
        sauber.aktuell = wirksamesLoadout(sauber.aktuell, *werte_, &geladen.fortschritt);
        for (int i = 0; i < BAU_PLAETZE; ++i) {
            if (!sauber.belegt[static_cast<std::size_t>(i)]) {
                sauber.platz[static_cast<std::size_t>(i)] = Loadout{};
                continue;
            }
            bereinige(sauber.platz[static_cast<std::size_t>(i)], *werte_);
            sauber.platz[static_cast<std::size_t>(i)] =
                wirksamesLoadout(sauber.platz[static_cast<std::size_t>(i)], *werte_, &geladen.fortschritt);
        }
        sauber.aussehen = wirksamesAussehen(sauber.aussehen, *werte_, &geladen.fortschritt);
    }
    if (!schreibeDateiAtomar((ordner / "bauten.toml").string(), alsText(sauber), fehler)) return false;
    if (bereinigt) *bereinigt = std::move(sauber);
    return true;
}

bool KontoSpeicher::markiereNeuGesehen(const std::string& kontoId, const std::vector<std::string>& schluessel,
                                       std::string* fehler) {
    std::lock_guard<std::mutex> lock(sperre_);
    KontoDatei k;
    if (!leseKontoDatei(kontoId, &k)) {
        if (fehler) *fehler = "Konto nicht gefunden.";
        return false;
    }
    const std::filesystem::path datei = std::filesystem::path(kontoOrdner(kontoId)) / "spielstand.toml";
    LadeErgebnis geladen = ladeFortschritt(datei.string());
    bool geaendert = false;
    for (const std::string& s : schluessel) {
        geaendert = nimmNeu(geladen.fortschritt, s) || geaendert;
    }
    if (!geaendert) return true;
    bool kaputt = geladen.hauptKaputt;
    return speichereFortschritt(geladen.fortschritt, datei.string(), &kaputt, fehler);
}

bool KontoSpeicher::speichereServerFortschritt(const std::string& kontoId, const Fortschritt& fortschritt,
                                               std::string* fehler) {
    std::lock_guard<std::mutex> lock(sperre_);
    KontoDatei k;
    if (!leseKontoDatei(kontoId, &k)) {
        if (fehler) *fehler = "Konto nicht gefunden.";
        return false;
    }
    const std::filesystem::path datei = std::filesystem::path(kontoOrdner(kontoId)) / "spielstand.toml";
    bool kaputt = false;
    return speichereFortschritt(fortschritt, datei.string(), &kaputt, fehler);
}

bool KontoSpeicher::erzeugeSpielTicket(const std::string& kontoId, SpielModusWunsch modus, bool privat,
                                       const std::string& raumCode, std::string* ticket, std::string* fehler,
                                       bool hardcore) {
    std::lock_guard<std::mutex> lock(sperre_);
    KontoDatei k;
    if (!leseKontoDatei(kontoId, &k)) {
        if (fehler) *fehler = "Konto nicht gefunden.";
        return false;
    }
    const std::int64_t jetzt = jetztUnix();
    // Abgelaufene Tickets aufräumen.
    for (auto it = tickets_.begin(); it != tickets_.end();) {
        if (it->second.ablauf <= jetzt) it = tickets_.erase(it);
        else ++it;
    }
    std::array<std::uint8_t, 32> roh{};
    if (!zufallsBytes(roh.data(), roh.size())) {
        if (fehler) *fehler = "Konnte Spiel-Ticket nicht erzeugen.";
        return false;
    }
    const std::string ticketHex = alsHex(roh.data(), roh.size());
    TicketEintrag eintrag;
    eintrag.daten.kontoId = kontoId;
    eintrag.daten.anzeigeName = k.anzeigeName;
    eintrag.daten.modus = modus;
    eintrag.daten.privat = privat;
    eintrag.daten.raumCode = raumCode;
    eintrag.daten.hardcore = hardcore;
    eintrag.ablauf = jetzt + TICKET_DAUER_SEK;
    tickets_[ticketHex] = std::move(eintrag);
    if (ticket) *ticket = ticketHex;
    return true;
}

bool KontoSpeicher::loeseSpielTicketEin(const std::string& ticket, SpielTicketDaten* daten) {
    if (ticket.size() != 64) return false;
    std::lock_guard<std::mutex> lock(sperre_);
    const auto it = tickets_.find(ticket);
    if (it == tickets_.end()) return false;
    const std::int64_t jetzt = jetztUnix();
    const bool gueltig = it->second.ablauf > jetzt;
    SpielTicketDaten ergebnis = std::move(it->second.daten);
    tickets_.erase(it); // Einmal-Ticket: sofort entfernen!
    if (!gueltig) return false;
    if (daten) *daten = std::move(ergebnis);
    return true;
}

bool KontoSpeicher::importiereStand(const std::string& nameOderId, const std::string& spielstandText,
                                    const std::string& bautenText, std::string* fehler) {
    const std::string id = normalisiereBenutzername(nameOderId);
    if (id.empty()) {
        if (fehler) *fehler = "Ungültiger Benutzername.";
        return false;
    }
    Fortschritt f;
    std::string parseFehler;
    if (!fortschrittAusText(spielstandText, &f, &parseFehler)) {
        if (fehler) *fehler = "Spielstand nicht lesbar: " + parseFehler;
        return false;
    }
    std::lock_guard<std::mutex> lock(sperre_);
    KontoDatei k;
    if (!leseKontoDatei(id, &k)) {
        if (fehler) *fehler = "Konto nicht gefunden: " + nameOderId;
        return false;
    }
    const std::filesystem::path ordner = kontoOrdner(id);
    if (werte_) aktualisiereAufgaben(f, *werte_, heuteTagServer());
    bool kaputt = false;
    if (!speichereFortschritt(f, (ordner / "spielstand.toml").string(), &kaputt, fehler)) return false;

    if (!bautenText.empty() && werte_) {
        BauSpeicher bs = bauSpeicherAusText(bautenText, *werte_);
        bs.aktuell = wirksamesLoadout(bs.aktuell, *werte_, &f);
        for (int i = 0; i < BAU_PLAETZE; ++i) {
            if (bs.belegt[static_cast<std::size_t>(i)]) {
                bs.platz[static_cast<std::size_t>(i)] = wirksamesLoadout(bs.platz[static_cast<std::size_t>(i)], *werte_, &f);
            }
        }
        if (!schreibeDateiAtomar((ordner / "bauten.toml").string(), alsText(bs), fehler)) return false;
    }
    return true;
}

} // namespace milly
