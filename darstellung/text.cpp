#include "darstellung/text.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <mutex>
#include <set>
#include <string_view>
#include <unordered_map>

namespace milly {

namespace {

// Suche direkt mit dem const char* / string_view, ohne für jeden T()-Aufruf einen std::string anzulegen
// (Refactoring Phase 5: die meisten Schlüssel sind länger als der kleine String-Puffer, das war je Aufruf ein new).
struct TextHash {
    using is_transparent = void;
    std::size_t operator()(std::string_view s) const noexcept { return std::hash<std::string_view>{}(s); }
};
using TextTabelle = std::unordered_map<std::string, std::string, TextHash, std::equal_to<>>;

TextTabelle gTexte;
std::string gDatei;
bool gGeladen = false;
std::set<std::string> gFehlend;
std::mutex gFehlendSperre;

std::string trimme(const std::string& s) {
    std::size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

bool leseZeichenkette(const std::string& s, std::size_t& pos, std::string& aus, std::string* fehler, int zeileNr) {
    if (pos >= s.size() || s[pos] != '"') {
        if (fehler) *fehler = "Zeile " + std::to_string(zeileNr) + ": Wert muss mit \" beginnen.";
        return false;
    }
    ++pos;
    aus.clear();
    while (pos < s.size()) {
        const char c = s[pos++];
        if (c == '"') return true;
        if (c == '\\') {
            if (pos >= s.size()) {
                if (fehler) *fehler = "Zeile " + std::to_string(zeileNr) + ": Unvollständige Escape-Folge am Zeilenende.";
                return false;
            }
            const char e = s[pos++];
            switch (e) {
            case 'n': aus.push_back('\n'); break;
            case 'r': aus.push_back('\r'); break;
            case 't': aus.push_back('\t'); break;
            case '"': aus.push_back('"'); break;
            case '\\': aus.push_back('\\'); break;
            default:
                if (fehler) *fehler = "Zeile " + std::to_string(zeileNr) + ": Unbekannte Escape-Folge \\" + std::string(1, e) + ".";
                return false;
            }
        } else {
            aus.push_back(c);
        }
    }
    if (fehler) *fehler = "Zeile " + std::to_string(zeileNr) + ": Schließendes \" fehlt.";
    return false;
}

} // namespace

bool ladeTexte(const std::string& datei, std::string* fehler) {
    std::ifstream ein(datei, std::ios::binary);
    if (!ein) {
        if (fehler) *fehler = "Sprachdatei nicht gefunden: " + datei;
        return false;
    }
    TextTabelle neu;
    std::string abschnitt;
    std::string zeile;
    int zeileNr = 0;
    while (std::getline(ein, zeile)) {
        ++zeileNr;
        if (zeileNr == 1 && zeile.size() >= 3 && static_cast<unsigned char>(zeile[0]) == 0xEF &&
            static_cast<unsigned char>(zeile[1]) == 0xBB && static_cast<unsigned char>(zeile[2]) == 0xBF) {
            zeile.erase(0, 3); // UTF-8 BOM entfernen
        }
        if (!zeile.empty() && zeile.back() == '\r') zeile.pop_back();
        const std::string t = trimme(zeile);
        if (t.empty() || t[0] == '#') continue;

        if (t[0] == '[') {
            const std::size_t zu = t.find(']');
            if (zu == std::string::npos) {
                if (fehler) *fehler = datei + ", Zeile " + std::to_string(zeileNr) + ": Schließende ] fehlt.";
                return false;
            }
            const std::string rest = trimme(t.substr(zu + 1));
            if (!rest.empty() && rest[0] != '#') {
                if (fehler) *fehler = datei + ", Zeile " + std::to_string(zeileNr) + ": Unerwarteter Text nach ].";
                return false;
            }
            abschnitt = trimme(t.substr(1, zu - 1));
            continue;
        }

        const std::size_t gleich = t.find('=');
        if (gleich == std::string::npos) {
            if (fehler) *fehler = datei + ", Zeile " + std::to_string(zeileNr) + ": '=' erwartet.";
            return false;
        }
        const std::string schluessel = trimme(t.substr(0, gleich));
        if (schluessel.empty()) {
            if (fehler) *fehler = datei + ", Zeile " + std::to_string(zeileNr) + ": Leerer Schlüssel.";
            return false;
        }
        std::size_t pos = gleich + 1;
        while (pos < t.size() && std::isspace(static_cast<unsigned char>(t[pos]))) ++pos;
        std::string wert;
        if (!leseZeichenkette(t, pos, wert, fehler, zeileNr)) {
            if (fehler) *fehler = datei + ", " + *fehler;
            return false;
        }
        const std::string rest = trimme(t.substr(pos));
        if (!rest.empty() && rest[0] != '#') {
            if (fehler) *fehler = datei + ", Zeile " + std::to_string(zeileNr) + ": Unerwarteter Text nach dem Wert.";
            return false;
        }
        const std::string voll = abschnitt.empty() ? schluessel : (abschnitt + "." + schluessel);
        neu[voll] = std::move(wert);
    }

    gTexte = std::move(neu);
    gDatei = datei;
    gGeladen = true;
    leereFehlendeTexte();
    return true;
}

int anzahlTexte() {
    return static_cast<int>(gTexte.size());
}

const std::string& geladeneSprachDatei() {
    return gDatei;
}

const char* T(const char* schluessel, const char* ersatz) {
    if (!schluessel || !*schluessel) return ersatz ? ersatz : "";
    const auto it = gTexte.find(std::string_view(schluessel));
    if (it != gTexte.end()) return it->second.c_str();
    if (gGeladen) {
        std::lock_guard<std::mutex> sperre(gFehlendSperre);
        gFehlend.insert(schluessel);
    }
    return ersatz ? ersatz : schluessel;
}

std::string Tf(const char* schluessel, const char* ersatz, std::initializer_list<std::string> werte) {
    const std::string_view vorlage = T(schluessel, ersatz); // gültig bis zum nächsten ladeTexte()
    const std::string* liste = werte.begin();
    const std::size_t anzahl = werte.size();
    std::string aus;
    aus.reserve(vorlage.size() + 32);
    for (std::size_t i = 0; i < vorlage.size(); ++i) {
        if (vorlage[i] == '{' && i + 2 < vorlage.size() && std::isdigit(static_cast<unsigned char>(vorlage[i + 1]))) {
            std::size_t j = i + 1;
            std::size_t idx = 0;
            while (j < vorlage.size() && std::isdigit(static_cast<unsigned char>(vorlage[j]))) {
                idx = idx * 10 + static_cast<std::size_t>(vorlage[j] - '0');
                ++j;
            }
            if (j < vorlage.size() && vorlage[j] == '}' && idx < anzahl) {
                aus += liste[idx];
                i = j;
                continue;
            }
        }
        aus.push_back(vorlage[i]);
    }
    return aus;
}

std::vector<std::string> fehlendeTexte() {
    std::lock_guard<std::mutex> sperre(gFehlendSperre);
    return std::vector<std::string>(gFehlend.begin(), gFehlend.end());
}

void leereFehlendeTexte() {
    std::lock_guard<std::mutex> sperre(gFehlendSperre);
    gFehlend.clear();
}

} // namespace milly
