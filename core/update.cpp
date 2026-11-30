#include "core/update.h"

#include "core/net_bytes.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <thread>

namespace milly {

namespace fs = std::filesystem;

namespace {

// --- kleine Hilfen ---------------------------------------------------------------------------------
std::string klein(std::string text) {
    for (char& c : text) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return text;
}

fs::path unter(const std::string& wurzel, const std::string& pfad) {
    return fs::path(wurzel.empty() ? "." : wurzel) / fs::path(pfad);
}

std::string paketPfad(const std::string& wurzel, const char* name) {
    return unter(wurzel, std::string("paket/") + name).string();
}

// Schreiber und Leser für die Update-Pakete: die gemeinsamen aus core/net_bytes.h (Little-Endian wie der Rest
// des Netzwerks), hier mit der PaketArt als erstem Byte.
struct Schreiber : netzbytes::Schreiber {
    explicit Schreiber(PaketArt art) : netzbytes::Schreiber(static_cast<std::uint8_t>(art)) {}
};

struct Leser : netzbytes::Leser {
    Leser(const std::uint8_t* daten, std::size_t groesse, PaketArt erwartet)
        : netzbytes::Leser(daten, groesse, static_cast<std::uint8_t>(erwartet)) {}
};

bool istSpielerDatei(const std::string& pfadKlein) {
    const std::string erster = pfadKlein.substr(0, pfadKlein.find('/'));
    if (erster == "output" || erster == "ergebnisse" || erster == "paket") return true;
    if (erster == "settings.toml" || erster == "builds.toml" || erster == "session.toml") return true;
    if (erster == "save.toml" || erster.rfind("save.", 0) == 0) return true;
    // Alte deutsche Namen (bis v1.1.0): bleiben bei bestehenden Installationen unangetastet liegen.
    if (erster == "einstellungen.toml" || erster == "bauten.toml" || erster == "sitzung.toml") return true;
    if (erster.rfind("spielstand", 0) == 0) return true;
    return false;
}

bool paketDateienVollstaendig(const std::string& wurzel) {
    std::vector<std::uint8_t> daten;
    if (!leseDatei(paketPfad(wurzel, "manifest.txt"), daten, UPDATE_MANIFEST_MAX)) return false;
    UpdateManifest m;
    if (!leseManifest(std::string(daten.begin(), daten.end()), m)) return false;
    for (const UpdateDatei& d : m.dateien) {
        Sha256Wert summe{};
        std::uint64_t groesse = 0;
        if (!sha256Datei(unter(wurzel, d.pfad).string(), summe, &groesse) || groesse != d.groesse || summe != d.summe) {
            return false;
        }
    }
    return true;
}

} // namespace

// --- Dateien ---------------------------------------------------------------------------------------
bool leseDatei(const std::string& pfad, std::vector<std::uint8_t>& daten, std::size_t hoechstens) {
    daten.clear();
    std::ifstream ein(pfad, std::ios::binary);
    if (!ein) return false;
    ein.seekg(0, std::ios::end);
    const std::streamoff groesse = ein.tellg();
    if (groesse < 0 || static_cast<std::uint64_t>(groesse) > hoechstens) return false;
    ein.seekg(0, std::ios::beg);
    daten.resize(static_cast<std::size_t>(groesse));
    if (groesse > 0) ein.read(reinterpret_cast<char*>(daten.data()), groesse);
    return static_cast<bool>(ein) || ein.eof();
}

bool schreibeDatei(const std::string& pfad, const void* daten, std::size_t laenge) {
    std::error_code ec;
    const fs::path p(pfad);
    if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
    std::ofstream aus(pfad, std::ios::binary | std::ios::trunc);
    if (!aus) return false;
    if (laenge > 0) aus.write(static_cast<const char*>(daten), static_cast<std::streamsize>(laenge));
    aus.flush();
    return static_cast<bool>(aus);
}

// --- Liste (Manifest) ------------------------------------------------------------------------------
bool updatePfadErlaubt(const std::string& pfad) {
    if (pfad.empty() || pfad.size() > 200) return false;
    if (pfad.front() == '/' || pfad.back() == '/' || pfad.front() == ' ' || pfad.back() == ' ') return false;
    for (const char c : pfad) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (u < 0x20 || u > 0x7E) return false;
        if (c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') return false;
    }
    // Kein Teil darf leer, „.“ oder „..“ sein oder mit Punkt bzw. Leerzeichen enden (Windows würde das umdeuten).
    std::size_t start = 0;
    while (start <= pfad.size()) {
        const std::size_t strich = pfad.find('/', start);
        const std::string teil = pfad.substr(start, strich == std::string::npos ? std::string::npos : strich - start);
        if (teil.empty() || teil == "." || teil == "..") return false;
        if (teil.back() == '.' || teil.back() == ' ') return false;
        if (strich == std::string::npos) break;
        start = strich + 1;
    }
    return !istSpielerDatei(klein(pfad));
}

std::string schreibeManifest(const UpdateManifest& m) {
    std::string text = "milly-update 1\n";
    text += "stand " + std::to_string(m.stand) + "\n";
    text += "version " + m.version + "\n";
    for (const UpdateDatei& d : m.dateien) {
        text += "datei " + alsHex(d.summe.data(), d.summe.size()) + " " + std::to_string(d.groesse) + " " + d.pfad + "\n";
    }
    text += "ende " + std::to_string(m.dateien.size()) + "\n";
    return text;
}

bool leseManifest(const std::string& text, UpdateManifest& m, std::string* fehler) {
    m = UpdateManifest{};
    auto scheitere = [&](const std::string& grund) {
        if (fehler) *fehler = grund;
        m = UpdateManifest{};
        return false;
    };
    std::istringstream ein(text);
    std::string zeile;
    int nummer = 0;
    bool kopf = false, ende = false, hatStand = false;
    while (std::getline(ein, zeile)) {
        ++nummer;
        if (!zeile.empty() && zeile.back() == '\r') zeile.pop_back();
        if (ende) return scheitere("Text nach dem Ende der Liste (Zeile " + std::to_string(nummer) + ").");
        if (nummer == 1) {
            if (zeile != "milly-update 1") return scheitere("Das ist keine Update-Liste (erste Zeile).");
            kopf = true;
            continue;
        }
        const std::size_t leer = zeile.find(' ');
        const std::string wort = zeile.substr(0, leer);
        const std::string rest = leer == std::string::npos ? std::string() : zeile.substr(leer + 1);
        if (wort == "stand") {
            if (rest.empty() || rest.size() > 18 || rest.find_first_not_of("0123456789") != std::string::npos) {
                return scheitere("Der Stand ist keine Zahl.");
            }
            m.stand = std::stoull(rest);
            hatStand = true;
        } else if (wort == "version") {
            if (rest.size() > 64) return scheitere("Der Versions-Text ist zu lang.");
            m.version = rest;
        } else if (wort == "datei") {
            // datei <64 Hex-Ziffern> <Größe> <Pfad bis zum Zeilenende>
            const std::size_t a = rest.find(' ');
            const std::size_t b = a == std::string::npos ? a : rest.find(' ', a + 1);
            if (a != 64 || b == std::string::npos) return scheitere("Zeile " + std::to_string(nummer) + " ist unvollständig.");
            UpdateDatei d;
            if (!ausHex(rest.substr(0, 64), d.summe.data(), d.summe.size())) {
                return scheitere("Zeile " + std::to_string(nummer) + ": Die Prüfsumme ist nicht lesbar.");
            }
            const std::string zahl = rest.substr(a + 1, b - a - 1);
            if (zahl.empty() || zahl.size() > 12 || zahl.find_first_not_of("0123456789") != std::string::npos) {
                return scheitere("Zeile " + std::to_string(nummer) + ": Die Größe ist keine Zahl.");
            }
            d.groesse = std::stoull(zahl);
            d.pfad = rest.substr(b + 1);
            if (!updatePfadErlaubt(d.pfad)) return scheitere("Zeile " + std::to_string(nummer) + ": Dieser Pfad ist nicht erlaubt: " + d.pfad);
            if (m.dateien.size() >= UPDATE_DATEIEN_MAX) return scheitere("Die Liste hat zu viele Dateien.");
            m.dateien.push_back(std::move(d));
        } else if (wort == "ende") {
            if (rest != std::to_string(m.dateien.size())) return scheitere("Die Liste ist unvollständig (Anzahl am Ende passt nicht).");
            ende = true;
        } else {
            return scheitere("Zeile " + std::to_string(nummer) + " ist unbekannt.");
        }
    }
    if (!kopf || !ende || !hatStand) return scheitere("Die Liste ist unvollständig.");
    // Kein Pfad doppelt (ohne Rücksicht auf Groß- und Kleinschreibung, wie Windows es sieht).
    std::vector<std::string> pfade;
    for (const UpdateDatei& d : m.dateien) pfade.push_back(klein(d.pfad));
    std::sort(pfade.begin(), pfade.end());
    if (std::adjacent_find(pfade.begin(), pfade.end()) != pfade.end()) return scheitere("Ein Pfad steht doppelt in der Liste.");
    return true;
}

bool erzeugeManifest(const std::string& wurzel, std::uint64_t stand, const std::string& version, UpdateManifest& m,
                     std::string* fehler) {
    m = UpdateManifest{};
    m.stand = stand;
    m.version = version;
    std::error_code ec;
    const fs::path basis(wurzel.empty() ? "." : wurzel);
    if (!fs::is_directory(basis, ec)) {
        if (fehler) *fehler = "Ordner nicht gefunden: " + wurzel;
        return false;
    }
    std::vector<std::string> pfade;
    for (fs::recursive_directory_iterator it(basis, ec), ende; !ec && it != ende; it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        std::string pfad = fs::relative(it->path(), basis, ec).generic_string();
        if (ec) break;
        const std::string k = klein(pfad);
        if (istSpielerDatei(k)) continue;
        // Die Laufzeit-DLLs im Hauptordner sind beim Spielen geladen und gehören nicht zum Update.
        if (k.find('/') == std::string::npos && k.size() > 4 && k.compare(k.size() - 4, 4, ".dll") == 0) continue;
        if (!updatePfadErlaubt(pfad)) {
            if (fehler) *fehler = "Dieser Dateiname geht nicht ins Update (nur einfache Zeichen ohne Umlaute erlaubt): " + pfad;
            return false;
        }
        pfade.push_back(std::move(pfad));
    }
    if (ec) {
        if (fehler) *fehler = "Der Ordner konnte nicht gelesen werden: " + ec.message();
        return false;
    }
    std::sort(pfade.begin(), pfade.end());
    for (const std::string& pfad : pfade) {
        UpdateDatei d;
        d.pfad = pfad;
        if (!sha256Datei(unter(wurzel, pfad).string(), d.summe, &d.groesse)) {
            if (fehler) *fehler = "Datei nicht lesbar: " + pfad;
            return false;
        }
        m.dateien.push_back(std::move(d));
    }
    if (m.dateien.empty() || m.dateien.size() > UPDATE_DATEIEN_MAX) {
        if (fehler) *fehler = m.dateien.empty() ? "Im Ordner liegen keine Dateien." : "Zu viele Dateien.";
        return false;
    }
    return true;
}

PaketInfo lesePaketInfo(const std::string& wurzel) {
    PaketInfo info;
    std::vector<std::uint8_t> daten;
    if (!leseDatei(paketPfad(wurzel, "manifest.txt"), daten, UPDATE_MANIFEST_MAX)) return info;
    UpdateManifest m;
    if (!leseManifest(std::string(daten.begin(), daten.end()), m)) return info;
    info.istPaket = true;
    info.stand = m.stand;
    info.version = m.version;
    // paket\quelle.toml: zwei Zeilen „server = "…"“ und „port = N“.
    std::ifstream quelle(paketPfad(wurzel, "quelle.toml"));
    std::string zeile;
    while (std::getline(quelle, zeile)) {
        const std::size_t gleich = zeile.find('=');
        if (gleich == std::string::npos || zeile.find('#') < gleich) continue;
        auto putze = [](std::string t) {
            const char* weg = " \t\r\n\"";
            const std::size_t a = t.find_first_not_of(weg);
            const std::size_t b = t.find_last_not_of(weg);
            return a == std::string::npos ? std::string() : t.substr(a, b - a + 1);
        };
        const std::string name = putze(zeile.substr(0, gleich));
        const std::string wert = putze(zeile.substr(gleich + 1));
        if (name == "server") info.server = wert;
        else if (name == "port") {
            const int port = std::atoi(wert.c_str());
            if (port > 0 && port < 65536) info.port = static_cast<std::uint16_t>(port);
        }
    }
    return info;
}

// --- Server ----------------------------------------------------------------------------------------
bool UpdateQuelle::lade(const std::string& ordner, std::string* fehler) {
    bereit_ = false;
    ordner_ = ordner;
    manifest_ = UpdateManifest{};
    auto scheitere = [&](const std::string& grund) {
        if (fehler) *fehler = grund;
        return false;
    };
    if (!leseDatei(paketPfad(ordner, "manifest.txt"), manifestBytes_, UPDATE_MANIFEST_MAX) || manifestBytes_.empty()) {
        return scheitere("paket/manifest.txt fehlt im Update-Ordner \"" + ordner + "\".");
    }
    if (!leseDatei(paketPfad(ordner, "manifest.sig"), signaturBytes_, 4096) || signaturBytes_.size() != SIGNATUR_BYTES) {
        return scheitere("paket/manifest.sig fehlt oder hat die falsche Größe.");
    }
    std::string grund;
    if (!leseManifest(std::string(manifestBytes_.begin(), manifestBytes_.end()), manifest_, &grund)) {
        return scheitere("paket/manifest.txt ist nicht lesbar: " + grund);
    }
    for (const UpdateDatei& d : manifest_.dateien) {
        Sha256Wert summe{};
        std::uint64_t groesse = 0;
        if (!sha256Datei(unter(ordner, d.pfad).string(), summe, &groesse)) return scheitere("Datei aus der Liste fehlt: " + d.pfad);
        if (groesse != d.groesse || summe != d.summe) return scheitere("Datei passt nicht zur Liste (unvollständig hochgeladen?): " + d.pfad);
    }
    bereit_ = true;
    return true;
}

bool UpdateQuelle::liesStueck(std::uint32_t index, std::uint64_t versatz, std::uint32_t laenge, std::vector<std::uint8_t>& aus) const {
    aus.clear();
    if (!bereit_ || laenge == 0 || laenge > UPDATE_STUECK_MAX) return false;
    const std::vector<std::uint8_t>* imSpeicher = nullptr;
    if (index == UPDATE_INDEX_MANIFEST) imSpeicher = &manifestBytes_;
    else if (index == UPDATE_INDEX_SIGNATUR) imSpeicher = &signaturBytes_;
    if (imSpeicher) {
        if (versatz > imSpeicher->size() || laenge > imSpeicher->size() - versatz) return false;
        aus.assign(imSpeicher->begin() + static_cast<std::ptrdiff_t>(versatz),
                   imSpeicher->begin() + static_cast<std::ptrdiff_t>(versatz + laenge));
        return true;
    }
    if (index >= manifest_.dateien.size()) return false;
    const UpdateDatei& d = manifest_.dateien[index];
    if (versatz > d.groesse || laenge > d.groesse - versatz) return false;
    std::ifstream ein(unter(ordner_, d.pfad), std::ios::binary);
    if (!ein) return false;
    ein.seekg(static_cast<std::streamoff>(versatz), std::ios::beg);
    aus.resize(laenge);
    ein.read(reinterpret_cast<char*>(aus.data()), laenge);
    if (ein.gcount() != static_cast<std::streamsize>(laenge)) {
        aus.clear();
        return false;
    }
    return true;
}

bool beantworteUpdateAnfrage(NetzServer& netz, const NetzServer::Nachricht& msg, const UpdateQuelle* quelle) {
    if (msg.art != NetzServer::Nachricht::Art::Paket) return false;
    if (msg.paketArt == PaketArt::UpdateInfoAnfrage) {
        if (!entpackeUpdateInfoAnfrage(msg.daten.data(), msg.daten.size())) return true;
        PaketUpdateInfo info;
        if (quelle && quelle->bereit()) {
            info.vorhanden = true;
            info.stand = quelle->manifest().stand;
            info.version = quelle->manifest().version;
            info.manifestGroesse = static_cast<std::uint32_t>(quelle->manifestBytes().size());
            info.signaturGroesse = static_cast<std::uint32_t>(quelle->signaturBytes().size());
            info.dateiAnzahl = static_cast<std::uint32_t>(quelle->manifest().dateien.size());
        }
        netz.sendeAn(msg.clientId, packeUpdateInfo(info), true);
        netz.flushe();
        return true;
    }
    if (msg.paketArt == PaketArt::UpdateStueckAnfrage) {
        PaketUpdateStueckAnfrage a;
        if (!entpackeUpdateStueckAnfrage(msg.daten.data(), msg.daten.size(), a)) return true;
        PaketUpdateStueck s;
        s.stand = a.stand;
        s.index = a.index;
        s.versatz = a.versatz;
        // Der Stand muss passen: Wurde zwischendurch ein neues Update aufgespielt, beginnt das Spiel von vorn.
        s.ok = quelle && quelle->bereit() && quelle->manifest().stand == a.stand &&
               quelle->liesStueck(a.index, a.versatz, a.laenge, s.daten);
        netz.sendeAn(msg.clientId, packeUpdateStueck(s), true);
        netz.flushe();
        return true;
    }
    return false;
}

// --- Pakete ----------------------------------------------------------------------------------------
std::vector<std::uint8_t> packeUpdateInfoAnfrage() {
    Schreiber w(PaketArt::UpdateInfoAnfrage);
    w.u32(UPDATE_FORMAT);
    return w.buf;
}

bool entpackeUpdateInfoAnfrage(const std::uint8_t* daten, std::size_t groesse) {
    Leser r(daten, groesse, PaketArt::UpdateInfoAnfrage);
    std::uint32_t format = 0;
    return r.u32(format) && format == UPDATE_FORMAT;
}

std::vector<std::uint8_t> packeUpdateInfo(const PaketUpdateInfo& p) {
    Schreiber w(PaketArt::UpdateInfo);
    w.u32(UPDATE_FORMAT);
    w.u8(p.vorhanden ? 1 : 0);
    w.u64(p.stand);
    w.text(p.version, 64);
    w.u32(p.manifestGroesse);
    w.u32(p.signaturGroesse);
    w.u32(p.dateiAnzahl);
    return w.buf;
}

bool entpackeUpdateInfo(const std::uint8_t* daten, std::size_t groesse, PaketUpdateInfo& p) {
    Leser r(daten, groesse, PaketArt::UpdateInfo);
    std::uint32_t format = 0;
    std::uint8_t vorhanden = 0;
    const bool gut = r.u32(format) && format == UPDATE_FORMAT && r.u8(vorhanden) && r.u64(p.stand) && r.text(p.version, 64) &&
                     r.u32(p.manifestGroesse) && r.u32(p.signaturGroesse) && r.u32(p.dateiAnzahl);
    p.vorhanden = vorhanden != 0;
    return gut;
}

std::vector<std::uint8_t> packeUpdateStueckAnfrage(const PaketUpdateStueckAnfrage& p) {
    Schreiber w(PaketArt::UpdateStueckAnfrage);
    w.u64(p.stand);
    w.u32(p.index);
    w.u64(p.versatz);
    w.u32(p.laenge);
    return w.buf;
}

bool entpackeUpdateStueckAnfrage(const std::uint8_t* daten, std::size_t groesse, PaketUpdateStueckAnfrage& p) {
    Leser r(daten, groesse, PaketArt::UpdateStueckAnfrage);
    return r.u64(p.stand) && r.u32(p.index) && r.u64(p.versatz) && r.u32(p.laenge);
}

std::vector<std::uint8_t> packeUpdateStueck(const PaketUpdateStueck& p) {
    Schreiber w(PaketArt::UpdateStueck);
    w.buf.reserve(p.daten.size() + 32);
    w.u64(p.stand);
    w.u32(p.index);
    w.u64(p.versatz);
    w.u8(p.ok ? 1 : 0);
    w.u32(static_cast<std::uint32_t>(p.daten.size()));
    w.buf.insert(w.buf.end(), p.daten.begin(), p.daten.end());
    return w.buf;
}

bool entpackeUpdateStueck(const std::uint8_t* daten, std::size_t groesse, PaketUpdateStueck& p) {
    Leser r(daten, groesse, PaketArt::UpdateStueck);
    std::uint8_t ok = 0;
    std::uint32_t n = 0;
    if (!(r.u64(p.stand) && r.u32(p.index) && r.u64(p.versatz) && r.u8(ok) && r.u32(n))) return false;
    if (n > UPDATE_STUECK_MAX || !r.hat(n) || r.pos + n != r.ende) return false;
    p.ok = ok != 0;
    p.daten.assign(r.p + r.pos, r.p + r.pos + n);
    return true;
}

// --- Spiel (Client) --------------------------------------------------------------------------------
UpdateBericht ladeUpdate(const UpdateAuftrag& auftrag, UpdateFortschritt& fortschritt) {
    using Uhr = std::chrono::steady_clock;
    using Ms = std::chrono::milliseconds;
    using Ergebnis = UpdateBericht::Ergebnis;
    UpdateBericht bericht;
    auto ende = [&](Ergebnis e, const std::string& meldung) {
        bericht.ergebnis = e;
        bericht.meldung = meldung;
        fortschritt.phase.store(UpdateFortschritt::Fertig);
        return bericht;
    };
    fortschritt.phase.store(UpdateFortschritt::Verbinden);
    const PaketInfo lokal = lesePaketInfo(auftrag.wurzel);
    bericht.standAlt = lokal.stand;
    if (!lokal.istPaket) return ende(Ergebnis::Fehler, "Dieser Ordner ist kein Milly-Paket (paket/manifest.txt fehlt oder ist nicht lesbar).");
    if (auftrag.server.empty()) return ende(Ergebnis::KeinDienst, "Im Paket steht kein Update-Server (paket/quelle.toml).");

    NetzClient netz;
    std::string netzFehler;
    if (!netz.verbinde(auftrag.server, auftrag.port, &netzFehler)) return ende(Ergebnis::KeinDienst, netzFehler);
    std::vector<NetzClient::Nachricht> post;

    // 1. Verbinden.
    bool verbunden = false, getrennt = false;
    Uhr::time_point bis = Uhr::now() + Ms(auftrag.verbindenMs);
    while (!verbunden && !getrennt && Uhr::now() < bis) {
        if (fortschritt.abbruch.load()) return ende(Ergebnis::Abgebrochen, "Abgebrochen.");
        netz.aktualisiereMitWartezeit(post, 20);
        for (const NetzClient::Nachricht& n : post) {
            if (n.art == NetzClient::Nachricht::Art::Verbunden) verbunden = true;
            if (n.art == NetzClient::Nachricht::Art::Getrennt) getrennt = true;
        }
    }
    if (!verbunden) return ende(Ergebnis::KeinDienst, "Der Update-Server ist nicht erreichbar.");

    // 2. Nach dem Stand fragen. Ein älterer Server kennt die Frage nicht und schweigt.
    netz.sende(packeUpdateInfoAnfrage(), true);
    PaketUpdateInfo info;
    bool hatInfo = false;
    bis = Uhr::now() + Ms(std::max(auftrag.verbindenMs, 1000));
    while (!hatInfo && !getrennt && Uhr::now() < bis) {
        if (fortschritt.abbruch.load()) return ende(Ergebnis::Abgebrochen, "Abgebrochen.");
        netz.aktualisiereMitWartezeit(post, 20);
        for (const NetzClient::Nachricht& n : post) {
            if (n.art == NetzClient::Nachricht::Art::Getrennt) getrennt = true;
            if (n.art == NetzClient::Nachricht::Art::Paket && n.paketArt == PaketArt::UpdateInfo) {
                hatInfo = entpackeUpdateInfo(n.daten.data(), n.daten.size(), info);
            }
        }
    }
    if (!hatInfo) return ende(Ergebnis::KeinDienst, "Der Server bietet keine Updates an (älterer Server).");
    if (!info.vorhanden) return ende(Ergebnis::KeinDienst, "Auf dem Server ist kein Update hinterlegt.");
    bericht.standNeu = info.stand;
    bericht.versionNeu = info.version;
    if (info.stand < lokal.stand) return ende(Ergebnis::Aktuell, "Das Spiel ist aktuell.");
    const bool reparaturNoetig = (info.stand == lokal.stand) && !paketDateienVollstaendig(auftrag.wurzel);
    if (info.stand == lokal.stand && !reparaturNoetig) return ende(Ergebnis::Aktuell, "Das Spiel ist aktuell.");
    if (info.manifestGroesse == 0 || info.manifestGroesse > UPDATE_MANIFEST_MAX || info.signaturGroesse != SIGNATUR_BYTES) {
        return ende(Ergebnis::Fehler, "Der Server hat unbrauchbare Angaben zum Update geschickt.");
    }

    // Holt einen Bereich Stück für Stück; mehrere Anfragen sind gleichzeitig unterwegs. Die Antworten kommen
    // auf dem zuverlässigen Kanal in derselben Reihenfolge wie die Fragen.
    enum class Hol { Gut, Abbruch, Fehler };
    std::string holFehler;
    auto hole = [&](std::uint32_t index, std::uint64_t groesse, const std::function<bool(const std::uint8_t*, std::size_t)>& senke) {
        std::deque<std::pair<std::uint64_t, std::uint32_t>> offen;
        std::uint64_t naechster = 0, empfangen = 0;
        Uhr::time_point letzter = Uhr::now();
        while (empfangen < groesse) {
            if (fortschritt.abbruch.load()) return Hol::Abbruch;
            while (offen.size() < 4 && naechster < groesse) {
                PaketUpdateStueckAnfrage a;
                a.stand = info.stand;
                a.index = index;
                a.versatz = naechster;
                a.laenge = static_cast<std::uint32_t>(std::min<std::uint64_t>(UPDATE_STUECK_MAX, groesse - naechster));
                if (!netz.sende(packeUpdateStueckAnfrage(a), true)) {
                    holFehler = "Die Verbindung zum Server ist abgebrochen.";
                    return Hol::Fehler;
                }
                offen.emplace_back(a.versatz, a.laenge);
                naechster += a.laenge;
            }
            netz.aktualisiereMitWartezeit(post, 20);
            for (const NetzClient::Nachricht& n : post) {
                if (n.art == NetzClient::Nachricht::Art::Getrennt) {
                    holFehler = "Die Verbindung zum Server ist abgebrochen.";
                    return Hol::Fehler;
                }
                if (n.art != NetzClient::Nachricht::Art::Paket || n.paketArt != PaketArt::UpdateStueck) continue;
                PaketUpdateStueck s;
                if (!entpackeUpdateStueck(n.daten.data(), n.daten.size(), s) || !s.ok) {
                    holFehler = "Der Server konnte ein Stück des Updates nicht liefern.";
                    return Hol::Fehler;
                }
                if (offen.empty() || s.stand != info.stand || s.index != index || s.versatz != offen.front().first ||
                    s.daten.size() != offen.front().second) {
                    holFehler = "Der Server hat etwas Unerwartetes geschickt.";
                    return Hol::Fehler;
                }
                if (!senke(s.daten.data(), s.daten.size())) {
                    holFehler = "Eine Datei konnte nicht geschrieben werden (ist der Spielordner schreibgeschützt oder die Platte voll?).";
                    return Hol::Fehler;
                }
                empfangen += s.daten.size();
                offen.pop_front();
                letzter = Uhr::now();
            }
            if (Uhr::now() - letzter > Ms(auftrag.stilleMs)) {
                holFehler = "Der Server antwortet nicht mehr.";
                return Hol::Fehler;
            }
        }
        return Hol::Gut;
    };
    auto endeNachHol = [&](Hol h) {
        return h == Hol::Abbruch ? ende(Ergebnis::Abgebrochen, "Abgebrochen.") : ende(Ergebnis::Fehler, holFehler);
    };

    // 3. Liste und Signatur holen und prüfen. Vorher wird nichts auf die Platte geschrieben.
    fortschritt.phase.store(UpdateFortschritt::Pruefen);
    std::vector<std::uint8_t> listeBytes, signatur;
    Hol h = hole(UPDATE_INDEX_MANIFEST, info.manifestGroesse, [&](const std::uint8_t* d, std::size_t n) {
        listeBytes.insert(listeBytes.end(), d, d + n);
        return true;
    });
    if (h != Hol::Gut) return endeNachHol(h);
    h = hole(UPDATE_INDEX_SIGNATUR, info.signaturGroesse, [&](const std::uint8_t* d, std::size_t n) {
        signatur.insert(signatur.end(), d, d + n);
        return true;
    });
    if (h != Hol::Gut) return endeNachHol(h);
    if (!pruefeSignatur(listeBytes.data(), listeBytes.size(), signatur.data(), signatur.size(), auftrag.schluessel)) {
        return ende(Ergebnis::Fehler, "Die Signatur des Updates ist ungültig: Es stammt nicht von Ammar oder wurde verändert. "
                                      "Es wurde nichts geändert.");
    }
    UpdateManifest neu;
    std::string grund;
    if (!leseManifest(std::string(listeBytes.begin(), listeBytes.end()), neu, &grund)) {
        return ende(Ergebnis::Fehler, "Die Liste des Updates ist nicht lesbar: " + grund);
    }
    if (neu.stand != info.stand || neu.stand < lokal.stand || (neu.stand == lokal.stand && !reparaturNoetig)) {
        return ende(Ergebnis::Fehler, "Der Stand in der Liste passt nicht zur Auskunft des Servers.");
    }

    // 4. Eigene Dateien mit der Liste vergleichen: Geladen wird nur, was fehlt oder anders ist.
    const std::string neuOrdner = paketPfad(auftrag.wurzel, "neu");
    std::error_code ec;
    fs::remove(fs::path(neuOrdner) / "fertig.txt", ec); // ein älterer, fertiger Wartebereich gilt nicht mehr
    std::vector<std::size_t> zuLaden;
    std::uint64_t gesamt = 0;
    for (std::size_t i = 0; i < neu.dateien.size(); ++i) {
        if (fortschritt.abbruch.load()) return ende(Ergebnis::Abgebrochen, "Abgebrochen.");
        const UpdateDatei& d = neu.dateien[i];
        Sha256Wert summe{};
        std::uint64_t groesse = 0;
        if (sha256Datei(unter(auftrag.wurzel, d.pfad).string(), summe, &groesse) && groesse == d.groesse && summe == d.summe) {
            ++bericht.dateienGleich;
            fs::remove(fs::path(neuOrdner) / "dateien" / d.pfad, ec); // falls noch ein Rest von früher wartet
            continue;
        }
        // Schon bei einem früheren, abgebrochenen Versuch geladen?
        const std::string wartend = (fs::path(neuOrdner) / "dateien" / d.pfad).string();
        if (sha256Datei(wartend, summe, &groesse) && groesse == d.groesse && summe == d.summe) continue;
        zuLaden.push_back(i);
        gesamt += d.groesse;
    }
    fortschritt.gesamt.store(gesamt);
    fortschritt.geladen.store(0);
    fortschritt.phase.store(UpdateFortschritt::Laden);

    // 5. Laden in den Wartebereich; jede Datei wird gegen ihre Prüfsumme geprüft.
    for (const std::size_t i : zuLaden) {
        const UpdateDatei& d = neu.dateien[i];
        const fs::path ziel = fs::path(neuOrdner) / "dateien" / d.pfad;
        const fs::path teil = fs::path(ziel.string() + ".teil");
        fs::create_directories(ziel.parent_path(), ec);
        std::ofstream datei(teil, std::ios::binary | std::ios::trunc);
        if (!datei) return ende(Ergebnis::Fehler, "Im Spielordner kann nicht geschrieben werden (" + teil.string() + ").");
        Sha256 summe;
        h = hole(static_cast<std::uint32_t>(i), d.groesse, [&](const std::uint8_t* daten, std::size_t n) {
            datei.write(reinterpret_cast<const char*>(daten), static_cast<std::streamsize>(n));
            if (!datei) return false;
            summe.fuege(daten, n);
            fortschritt.geladen.fetch_add(n);
            bericht.bytesGeladen += n;
            return true;
        });
        datei.close();
        const bool geschlossen = !datei.fail();
        if (h != Hol::Gut || !geschlossen) {
            fs::remove(teil, ec);
            if (h == Hol::Gut) holFehler = "Eine Datei konnte nicht fertig geschrieben werden.";
            return endeNachHol(h == Hol::Gut ? Hol::Fehler : h);
        }
        if (summe.ende() != d.summe) {
            fs::remove(teil, ec);
            return ende(Ergebnis::Fehler, "Eine geladene Datei ist beschädigt oder verändert (" + d.pfad + "). Es wurde nichts geändert.");
        }
        fs::remove(ziel, ec);
        fs::rename(teil, ziel, ec);
        if (ec) return ende(Ergebnis::Fehler, "Eine geladene Datei konnte nicht abgelegt werden (" + d.pfad + ").");
        ++bericht.dateienGeladen;
    }

    // 5b. Vollstaendigkeitspruefung vor dem Abschluss: Jede Datei aus dem Manifest muss jetzt entweder
    // bereits unveraendert und exakt passend im Spielordner liegen oder geprueft im Wartebereich.
    for (const UpdateDatei& d : neu.dateien) {
        Sha256Wert summe{};
        std::uint64_t groesse = 0;
        const fs::path wartend = fs::path(neuOrdner) / "dateien" / d.pfad;
        if (fs::exists(wartend, ec)) {
            if (!sha256Datei(wartend.string(), summe, &groesse) || groesse != d.groesse || summe != d.summe) {
                return ende(Ergebnis::Fehler, "Eine geladene Datei fehlt oder wurde veraendert (" + d.pfad + "). Es wurde nichts geaendert.");
            }
            continue;
        }
        if (!sha256Datei(unter(auftrag.wurzel, d.pfad).string(), summe, &groesse) || groesse != d.groesse || summe != d.summe) {
            return ende(Ergebnis::Fehler,
                        "Eine benoetigte Update-Datei fehlt nach dem Laden (" + d.pfad +
                            " – eventuell vom Virenscanner entfernt?). Es wurde nichts geaendert.");
        }
    }

    // 6. Liste und Signatur dazulegen; „fertig.txt“ zuletzt: Erst damit gilt der Wartebereich als vollständig.
    if (!schreibeDatei((fs::path(neuOrdner) / "manifest.txt").string(), listeBytes.data(), listeBytes.size()) ||
        !schreibeDatei((fs::path(neuOrdner) / "manifest.sig").string(), signatur.data(), signatur.size())) {
        return ende(Ergebnis::Fehler, "Im Spielordner kann nicht geschrieben werden.");
    }
    const std::string marke = std::to_string(neu.stand) + "\n";
    if (!schreibeDatei((fs::path(neuOrdner) / "fertig.txt").string(), marke.data(), marke.size())) {
        return ende(Ergebnis::Fehler, "Im Spielordner kann nicht geschrieben werden.");
    }
    return ende(Ergebnis::Bereit, "Update geladen.");
}

bool updateWartet(const std::string& wurzel) {
    std::error_code ec;
    return fs::exists(fs::path(paketPfad(wurzel, "neu")) / "fertig.txt", ec);
}

bool wendeUpdateAn(const std::string& wurzel, const OeffentlicherSchluessel& schluessel, std::string* fehler,
                   std::vector<std::string>* geaendert) {
    auto scheitere = [&](const std::string& grund) {
        if (fehler) *fehler = grund;
        return false;
    };
    std::error_code ec;
    const fs::path neuOrdner(paketPfad(wurzel, "neu"));
    if (!fs::exists(neuOrdner / "fertig.txt", ec)) return scheitere("Es wartet kein fertig geladenes Update.");

    // Noch einmal prüfen, was eingespielt wird: Zwischen Laden und Einspielen kann jemand an den Dateien gewesen sein.
    std::vector<std::uint8_t> listeBytes, signatur;
    if (!leseDatei((neuOrdner / "manifest.txt").string(), listeBytes, UPDATE_MANIFEST_MAX) ||
        !leseDatei((neuOrdner / "manifest.sig").string(), signatur, 4096)) {
        return scheitere("Der Wartebereich ist unvollständig.");
    }
    if (!pruefeSignatur(listeBytes.data(), listeBytes.size(), signatur.data(), signatur.size(), schluessel)) {
        fs::remove(neuOrdner / "fertig.txt", ec);
        return scheitere("Die Signatur des wartenden Updates ist ungültig. Es wurde nichts geändert.");
    }
    UpdateManifest neu;
    std::string grund;
    if (!leseManifest(std::string(listeBytes.begin(), listeBytes.end()), neu, &grund)) return scheitere("Die Liste ist nicht lesbar: " + grund);
    const PaketInfo lokal = lesePaketInfo(wurzel);
    if (lokal.istPaket && neu.stand < lokal.stand) {
        fs::remove(neuOrdner / "fertig.txt", ec);
        return scheitere("Das wartende Update ist älter als das Spiel.");
    }
    std::vector<const UpdateDatei*> wartend;
    for (const UpdateDatei& d : neu.dateien) {
        const fs::path quelle = neuOrdner / "dateien" / d.pfad;
        Sha256Wert summe{};
        std::uint64_t groesse = 0;
        if (!fs::exists(quelle, ec)) {
            // Nur zulässig, wenn die Datei im Spielordner bereits exakt dem neuen Manifest entspricht (unverändert).
            // Fehlt sie im Wartebereich (z. B. vom Virenscanner gelöscht) UND passt im Spielordner nicht,
            // darf sie NIEMALS stillschweigend übersprungen und der Stand nicht als „aktuell“ markiert werden!
            const fs::path ziel = unter(wurzel, d.pfad);
            if (sha256Datei(ziel.string(), summe, &groesse) && groesse == d.groesse && summe == d.summe) {
                continue;
            }
            fs::remove(neuOrdner / "fertig.txt", ec);
            return scheitere("Eine benötigte Update-Datei fehlt im Wartebereich (" + d.pfad +
                             " – eventuell vom Virenscanner entfernt?). Es wurde nichts geändert.");
        }
        if (!sha256Datei(quelle.string(), summe, &groesse) || groesse != d.groesse || summe != d.summe) {
            fs::remove(neuOrdner / "fertig.txt", ec);
            return scheitere("Eine wartende Datei ist beschädigt oder verändert (" + d.pfad + "). Es wurde nichts geändert.");
        }
        wartend.push_back(&d);
    }

    // Einspielen: alte Datei beiseite (paket\alt), neue an ihren Platz. Bei einem Fehler alles zurück.
    // Wiederholung beim Umbenennen: Direkt nach einem Neustart kann der alte Milly-Prozess oder der
    // Windows-Virenscanner eine Datei noch für einige hundert Millisekunden sperren (ERROR_SHARING_VIOLATION).
    auto benenneUmMitWiederholung = [](const fs::path& von, const fs::path& nach, std::error_code& fehlerCode,
                                       int maxVersuche = 16, int warteMs = 100) {
        for (int versuch = 0; versuch < maxVersuche; ++versuch) {
            fehlerCode.clear();
            fs::rename(von, nach, fehlerCode);
            if (!fehlerCode) return true;
            if (versuch + 1 < maxVersuche) {
                std::this_thread::sleep_for(std::chrono::milliseconds(warteMs));
            }
        }
        return false;
    };
    const fs::path altOrdner = fs::path(paketPfad(wurzel, "alt")) / std::to_string(neu.stand);
    struct Zug {
        fs::path ziel, quelle, sicherung;
        bool hatteAlt = false;
    };
    std::vector<Zug> zuege;
    auto zurueck = [&]() {
        for (auto it = zuege.rbegin(); it != zuege.rend(); ++it) {
            std::error_code e2;
            benenneUmMitWiederholung(it->ziel, it->quelle, e2, 6, 50);
            if (it->hatteAlt) benenneUmMitWiederholung(it->sicherung, it->ziel, e2, 6, 50);
        }
    };
    for (const UpdateDatei* d : wartend) {
        Zug z;
        z.ziel = unter(wurzel, d->pfad);
        z.quelle = neuOrdner / "dateien" / d->pfad;
        z.sicherung = altOrdner / d->pfad;
        fs::create_directories(z.ziel.parent_path(), ec);
        z.hatteAlt = fs::exists(z.ziel, ec);
        if (z.hatteAlt) {
            fs::create_directories(z.sicherung.parent_path(), ec);
            fs::remove(z.sicherung, ec);
            if (!benenneUmMitWiederholung(z.ziel, z.sicherung, ec)) {
                zurueck();
                return scheitere("Die Datei " + d->pfad + " konnte nicht ersetzt werden (" + ec.message() + "). Es wurde nichts geändert.");
            }
        }
        if (!benenneUmMitWiederholung(z.quelle, z.ziel, ec)) {
            const std::string meldung = ec.message();
            std::error_code e2;
            if (z.hatteAlt) benenneUmMitWiederholung(z.sicherung, z.ziel, e2, 6, 50);
            zurueck();
            return scheitere("Die Datei " + d->pfad + " konnte nicht eingespielt werden (" + meldung + "). Es wurde nichts geändert.");
        }
        zuege.push_back(std::move(z));
        if (geaendert) geaendert->push_back(d->pfad);
    }

    // Was es im neuen Stand nicht mehr gibt, kommt weg (beiseite, nicht gelöscht). Fehler hier sind unwichtig.
    std::vector<std::uint8_t> alteListe;
    UpdateManifest alt;
    if (leseDatei(paketPfad(wurzel, "manifest.txt"), alteListe, UPDATE_MANIFEST_MAX) &&
        leseManifest(std::string(alteListe.begin(), alteListe.end()), alt)) {
        for (const UpdateDatei& d : alt.dateien) {
            const std::string k = klein(d.pfad);
            const bool bleibt = std::any_of(neu.dateien.begin(), neu.dateien.end(),
                                            [&](const UpdateDatei& n) { return klein(n.pfad) == k; });
            if (bleibt) continue;
            const fs::path ziel = unter(wurzel, d.pfad);
            if (!fs::exists(ziel, ec)) continue;
            const fs::path sicherung = altOrdner / d.pfad;
            fs::create_directories(sicherung.parent_path(), ec);
            fs::remove(sicherung, ec);
            fs::rename(ziel, sicherung, ec);
        }
    }

    // Zuletzt die Liste selbst: Erst jetzt hat das Spiel den neuen Stand.
    if (!schreibeDatei(paketPfad(wurzel, "manifest.sig"), signatur.data(), signatur.size()) ||
        !schreibeDatei(paketPfad(wurzel, "manifest.txt"), listeBytes.data(), listeBytes.size())) {
        zurueck();
        return scheitere("Die neue Liste konnte nicht gespeichert werden.");
    }
    fs::remove_all(neuOrdner, ec);
    return true;
}

void raeumeUpdateAuf(const std::string& wurzel) {
    std::error_code ec;
    const fs::path alt(paketPfad(wurzel, "alt"));
    if (!fs::exists(alt, ec)) return;
    // Einzeln löschen: Eine noch gesperrte Datei (das alte Programm kurz nach dem Neustart) hält den Rest nicht auf.
    std::vector<fs::path> dateien;
    for (fs::recursive_directory_iterator it(alt, ec), ende; !ec && it != ende; it.increment(ec)) {
        if (it->is_regular_file(ec)) dateien.push_back(it->path());
    }
    for (const fs::path& d : dateien) fs::remove(d, ec);
    // Leere Ordner von innen nach außen.
    std::vector<fs::path> ordner;
    for (fs::recursive_directory_iterator it(alt, ec), ende; !ec && it != ende; it.increment(ec)) {
        if (it->is_directory(ec)) ordner.push_back(it->path());
    }
    std::sort(ordner.begin(), ordner.end(), [](const fs::path& a, const fs::path& b) { return a.string().size() > b.string().size(); });
    for (const fs::path& o : ordner) fs::remove(o, ec);
    fs::remove(alt, ec);
}

} // namespace milly
