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

// Tabellen werden beim Sprachwechsel nie freigegeben, sondern nur ersetzt: so bleiben alte T()-Zeiger gültig,
// falls irgendwo noch einer für ein Bild gehalten wird (ein Wechsel ist selten, der Speicher winzig).
TextTabelle* gTextePtr = new TextTabelle;
TextTabelle* gBegriffePtr = new TextTabelle;
#define gTexte (*gTextePtr)
#define gBegriffe (*gBegriffePtr)
bool gBegriffeAktiv = false;
std::set<std::string> gBegriffeFehlend;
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

// Liest eine Begriffs-Datei: jede Zeile "Deutscher Text" = "English text" (Schlüssel ist der deutsche Text).
bool ladeBegriffe(const std::string& datei, TextTabelle& ziel) {
    std::ifstream ein(datei, std::ios::binary);
    if (!ein) return false;
    std::string zeile;
    int zeileNr = 0;
    while (std::getline(ein, zeile)) {
        ++zeileNr;
        if (zeileNr == 1 && zeile.size() >= 3 && static_cast<unsigned char>(zeile[0]) == 0xEF) zeile.erase(0, 3);
        if (!zeile.empty() && zeile.back() == '\r') zeile.pop_back();
        const std::string t = trimme(zeile);
        if (t.empty() || t[0] != '"') continue; // Kommentare, Abschnitte und Leerzeilen überspringen
        std::size_t pos = 0;
        std::string schluessel, wert;
        if (!leseZeichenkette(t, pos, schluessel, nullptr, zeileNr)) continue;
        while (pos < t.size() && std::isspace(static_cast<unsigned char>(t[pos]))) ++pos;
        if (pos >= t.size() || t[pos] != '=') continue;
        ++pos;
        while (pos < t.size() && std::isspace(static_cast<unsigned char>(t[pos]))) ++pos;
        if (!leseZeichenkette(t, pos, wert, nullptr, zeileNr)) continue;
        if (!schluessel.empty() && !wert.empty()) ziel[schluessel] = std::move(wert);
    }
    return true;
}

// Ersetzt jede Zahl im Text durch {0}, {1}, ... und merkt sich die Zahlen ("5 Stürmer ausschalten" -> "{0} Stürmer ausschalten").
std::string zahlenMuster(const std::string& s, std::vector<std::string>& zahlen) {
    std::string aus;
    aus.reserve(s.size());
    for (std::size_t i = 0; i < s.size();) {
        if (std::isdigit(static_cast<unsigned char>(s[i]))) {
            std::size_t j = i;
            while (j < s.size() && (std::isdigit(static_cast<unsigned char>(s[j])) ||
                                    ((s[j] == '.' || s[j] == ',') && j + 1 < s.size() &&
                                     std::isdigit(static_cast<unsigned char>(s[j + 1])))))
                ++j;
            aus += "{" + std::to_string(zahlen.size()) + "}";
            zahlen.push_back(s.substr(i, j - i));
            i = j;
        } else {
            aus.push_back(s[i++]);
        }
    }
    return aus;
}

bool hatBuchstaben(std::string_view s) {
    for (const char c : s)
        if (std::isalpha(static_cast<unsigned char>(c)) || static_cast<unsigned char>(c) >= 0x80) return true;
    return false;
}

void merkeFehlendenBegriff(std::string_view s) {
    if (!gBegriffeAktiv || !hatBuchstaben(s)) return;
    std::lock_guard<std::mutex> sperre(gFehlendSperre);
    if (gBegriffeFehlend.size() < 2000) gBegriffeFehlend.emplace(s);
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

    gTextePtr = new TextTabelle(std::move(neu)); // alte Tabelle bleibt bewusst bestehen (siehe oben)
    // Begriffe (Namen aus werte/*.toml und feste Texte im Code): <sprache>_begriffe.toml neben der Sprachdatei.
    TextTabelle* begriffe = new TextTabelle;
    gBegriffeAktiv = false;
    if (datei.size() > 5 && datei.compare(datei.size() - 5, 5, ".toml") == 0) {
        gBegriffeAktiv = ladeBegriffe(datei.substr(0, datei.size() - 5) + "_begriffe.toml", *begriffe);
    }
    gBegriffePtr = begriffe;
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

const char* Tw(const char* deutsch) {
    if (!deutsch || !*deutsch || !gBegriffeAktiv) return deutsch ? deutsch : "";
    const auto it = gBegriffe.find(std::string_view(deutsch));
    if (it != gBegriffe.end()) return it->second.c_str();
    merkeFehlendenBegriff(deutsch);
    return deutsch;
}

// Genauer Treffer oder Treffer über das Zahlen-Muster. Liefert false, wenn der Text unbekannt ist.
static bool schlageBegriffNach(const std::string& deutsch, std::string& aus) {
    if (const auto it = gBegriffe.find(std::string_view(deutsch)); it != gBegriffe.end()) {
        aus = it->second;
        return true;
    }
    std::vector<std::string> zahlen;
    const std::string muster = zahlenMuster(deutsch, zahlen);
    if (zahlen.empty()) return false;
    const auto it = gBegriffe.find(std::string_view(muster));
    if (it == gBegriffe.end()) return false;
    const std::string& v = it->second;
    aus.clear();
    for (std::size_t i = 0; i < v.size(); ++i) {
        if (v[i] == '{' && i + 2 < v.size() && std::isdigit(static_cast<unsigned char>(v[i + 1]))) {
            std::size_t j = i + 1, idx = 0;
            while (j < v.size() && std::isdigit(static_cast<unsigned char>(v[j]))) idx = idx * 10 + static_cast<std::size_t>(v[j++] - '0');
            if (j < v.size() && v[j] == '}' && idx < zahlen.size()) {
                aus += zahlen[idx];
                i = j;
                continue;
            }
        }
        aus.push_back(v[i]);
    }
    return true;
}

// Grenze zwischen Textstücken: vor und nach einem Leerzeichen sowie vor und nach „ und “ (UTF-8: E2 80 9E / 9C).
static bool istStueckGrenze(const std::string& s, std::size_t i) {
    if (i == 0 || i >= s.size()) return true;
    if (s[i] == ' ' || s[i - 1] == ' ') return true;
    if (s[i] == ',' || s[i] == '.' || s[i] == ':' || s[i] == ';' || s[i] == ')' || s[i] == '!' || s[i - 1] == '(') return true;
    const auto zitat = [&s](std::size_t k) {
        return k + 2 < s.size() && static_cast<unsigned char>(s[k]) == 0xE2 && static_cast<unsigned char>(s[k + 1]) == 0x80 &&
               (static_cast<unsigned char>(s[k + 2]) == 0x9E || static_cast<unsigned char>(s[k + 2]) == 0x9C);
    };
    return zitat(i) || (i >= 3 && zitat(i - 3));
}

std::string Tw(const std::string& deutsch) {
    if (deutsch.empty() || !gBegriffeAktiv) return deutsch;
    // Kleiner Merkzettel je Thread: dieselben Texte werden jedes Bild erneut angefragt.
    thread_local const TextTabelle* merkTabelle = nullptr;
    thread_local std::unordered_map<std::string, std::string> merk;
    if (merkTabelle != gBegriffePtr || merk.size() > 4000) {
        merk.clear();
        merkTabelle = gBegriffePtr;
    }
    if (const auto it = merk.find(deutsch); it != merk.end()) return it->second;

    std::string aus;
    if (!schlageBegriffNach(deutsch, aus)) {
        // Zusammengesetzte Texte aus dem Spielkern ("250 XP bis " + Waffenname + " Level 13"): Stück für Stück
        // das jeweils längste bekannte Stück übersetzen; unbekannte Stücke (Zahlen, "M4A1") bleiben stehen.
        aus.clear();
        bool treffer = false;
        const std::size_t n = deutsch.size();
        for (std::size_t pos = 0; pos < n;) {
            bool gefunden = false;
            for (std::size_t ende = n; ende > pos; --ende) {
                if (!istStueckGrenze(deutsch, ende)) continue;
                const std::string stueck = deutsch.substr(pos, ende - pos);
                std::string uebersetzt;
                // Sehr kurze Stücke ("O", "NO", "Du", " in") gelten nur als ganzer Text, nie als Teilstück.
                if (stueck.size() < 4 || !hatBuchstaben(stueck) || !schlageBegriffNach(stueck, uebersetzt)) continue;
                aus += uebersetzt;
                pos = ende;
                gefunden = treffer = true;
                break;
            }
            if (gefunden) continue;
            std::size_t ende = pos + 1;
            while (ende < n && !istStueckGrenze(deutsch, ende)) ++ende;
            aus.append(deutsch, pos, ende - pos);
            pos = ende;
        }
        if (!treffer) {
            std::vector<std::string> zahlen;
            const std::string muster = zahlenMuster(deutsch, zahlen);
            merkeFehlendenBegriff(zahlen.empty() ? deutsch : muster);
            aus = deutsch;
        }
    }
    merk.emplace(deutsch, aus);
    return aus;
}

std::string sprachDateiFuer(const std::string& kennung) {
    return std::string("assets/sprachen/") + (kennung == "de" ? "de" : "en") + ".toml";
}

std::vector<std::string> fehlendeBegriffe() {
    std::lock_guard<std::mutex> sperre(gFehlendSperre);
    return std::vector<std::string>(gBegriffeFehlend.begin(), gBegriffeFehlend.end());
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
    gBegriffeFehlend.clear();
}

} // namespace milly
