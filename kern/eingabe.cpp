#include "kern/eingabe.h"

#include "kern/mathe.h"
#include "kern/zufall.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace milly {

namespace {
const char* const KENNUNG = "MILLY-AUFNAHME";
const int FORMAT_VERSION = 2; // Version 1 (ohne Bau) wird weiter gelesen

void setzeFehler(std::string* fehler, const std::string& text) {
    if (fehler) *fehler = text;
}
} // namespace

Eingabe Aufnahme::fuerTakt(std::size_t takt) const {
    if (takt < takte.size()) return takte[takt];
    Eingabe e;
    if (!takte.empty()) {
        e.gier = takte.back().gier;
        e.neigung = takte.back().neigung;
    }
    return e;
}

std::string alsText(const Aufnahme& aufnahme) {
    std::ostringstream aus;
    aus << KENNUNG << ' ' << FORMAT_VERSION << '\n';
    aus << "szene " << aufnahme.szene << '\n';
    aus << "saat " << aufnahme.saat << '\n';
    aus << "takte_pro_sekunde " << aufnahme.takteProSekunde << '\n';
    aus << "werte " << aufnahme.wertePruefsumme << '\n';
    aus << "bau " << (aufnahme.bau.empty() ? "-" : aufnahme.bau) << '\n';
    for (const BauWechsel& wechsel : aufnahme.bauWechsel) {
        aus << "bau_wechsel " << wechsel.takt << ' ' << (wechsel.bau.empty() ? "-" : wechsel.bau) << '\n';
    }
    aus << "takte " << aufnahme.takte.size() << '\n';
    aus << "# tasten gier neigung\n";
    char zeile[96];
    for (const Eingabe& e : aufnahme.takte) {
        // %.9g reicht, damit eine float-Zahl beim Einlesen exakt wiederkommt.
        std::snprintf(zeile, sizeof zeile, "%u %.9g %.9g\n", e.tasten,
                      static_cast<double>(e.gier), static_cast<double>(e.neigung));
        aus << zeile;
    }
    return aus.str();
}

std::optional<Aufnahme> ausText(const std::string& text, std::string* fehler) {
    std::istringstream ein(text);
    std::string kennung;
    int version = 0;
    if (!(ein >> kennung >> version) || kennung != KENNUNG) {
        setzeFehler(fehler, "Das ist keine Milly-Aufnahme (Kennung fehlt).");
        return std::nullopt;
    }
    if (version != 1 && version != FORMAT_VERSION) {
        setzeFehler(fehler, "Unbekannte Version der Aufnahme: " + std::to_string(version));
        return std::nullopt;
    }

    Aufnahme aufnahme;
    std::size_t anzahl = 0;
    std::string wort;
    bool anzahlGelesen = false;
    while (!anzahlGelesen && (ein >> wort)) {
        if (wort == "szene") {
            ein >> aufnahme.szene;
        } else if (wort == "saat") {
            ein >> aufnahme.saat;
        } else if (wort == "takte_pro_sekunde") {
            ein >> aufnahme.takteProSekunde;
        } else if (wort == "werte") {
            ein >> aufnahme.wertePruefsumme;
        } else if (wort == "bau") {
            ein >> aufnahme.bau;
        } else if (wort == "bau_wechsel") {
            BauWechsel wechsel;
            ein >> wechsel.takt >> wechsel.bau;
            aufnahme.bauWechsel.push_back(wechsel);
        } else if (wort == "takte") {
            ein >> anzahl;
            anzahlGelesen = true;
        } else {
            setzeFehler(fehler, "Unbekannter Eintrag im Kopf der Aufnahme: " + wort);
            return std::nullopt;
        }
    }
    if (!ein || !anzahlGelesen) {
        setzeFehler(fehler, "Der Kopf der Aufnahme ist unvollständig.");
        return std::nullopt;
    }

    std::string zeile;
    std::getline(ein, zeile); // Rest der „takte“-Zeile
    aufnahme.takte.reserve(anzahl);
    while (std::getline(ein, zeile)) {
        if (zeile.empty() || zeile[0] == '#') continue;
        Eingabe e;
        const char* anfang = zeile.c_str();
        char* ende = nullptr;
        e.tasten = static_cast<std::uint32_t>(std::strtoul(anfang, &ende, 10));
        bool lesbar = ende != anfang;
        anfang = ende;
        e.gier = std::strtof(anfang, &ende);
        lesbar = lesbar && ende != anfang;
        anfang = ende;
        e.neigung = std::strtof(anfang, &ende);
        lesbar = lesbar && ende != anfang;
        if (!lesbar) {
            setzeFehler(fehler, "Unlesbare Zeile in der Aufnahme: " + zeile);
            return std::nullopt;
        }
        aufnahme.takte.push_back(e);
    }
    if (aufnahme.takte.size() != anzahl) {
        setzeFehler(fehler, "Die Aufnahme ist abgeschnitten: " + std::to_string(aufnahme.takte.size()) +
                                " von " + std::to_string(anzahl) + " Takten vorhanden.");
        return std::nullopt;
    }
    return aufnahme;
}

bool speichere(const Aufnahme& aufnahme, const std::string& datei) {
    std::ofstream aus(datei, std::ios::binary);
    if (!aus) return false;
    aus << alsText(aufnahme);
    return static_cast<bool>(aus);
}

std::optional<Aufnahme> lade(const std::string& datei, std::string* fehler) {
    std::ifstream ein(datei, std::ios::binary);
    if (!ein) {
        setzeFehler(fehler, "Datei nicht gefunden: " + datei);
        return std::nullopt;
    }
    std::ostringstream inhalt;
    inhalt << ein.rdbuf();
    return ausText(inhalt.str(), fehler);
}

namespace {

// Bot für die Szene „spiel“: benutzt alle Tasten, damit ein Abspiel-Vergleich
// möglichst viel vom Spiel abdeckt.
Aufnahme erzeugeSpielAufnahme(std::uint64_t saat, int takte, const std::string& szene) {
    Aufnahme aufnahme;
    aufnahme.szene = szene;
    aufnahme.saat = saat;
    aufnahme.takte.reserve(static_cast<std::size_t>(std::max(takte, 0)));

    Zufall zufall(saat ^ 0x5F17E1ull);
    float gier = 0.0f, neigung = -0.10f;
    float gierTempo = 0.0f, neigungTempo = 0.0f;
    std::uint32_t tasten = 0;
    int restTakte = 0;

    for (int t = 0; t < takte; ++t) {
        if (restTakte <= 0) {
            restTakte = 15 + static_cast<int>(zufall.ganzzahl(55));
            tasten = 0;
            const std::uint32_t lauf = zufall.ganzzahl(8);
            if (lauf <= 3) tasten |= TASTE_VOR;
            if (lauf == 4) tasten |= TASTE_VOR | TASTE_LINKS;
            if (lauf == 5) tasten |= TASTE_VOR | TASTE_RECHTS;
            if (lauf == 6) tasten |= TASTE_ZURUECK;
            if (zufall.ganzzahl(2) == 0) tasten |= TASTE_SPRINTEN;
            if (zufall.ganzzahl(3) == 0) tasten |= TASTE_FEUERN;
            if (zufall.ganzzahl(4) == 0) tasten |= TASTE_ZIELEN;
            if (zufall.ganzzahl(5) == 0) tasten |= TASTE_DUCKEN;
            if (zufall.ganzzahl(4) == 0) tasten |= TASTE_SPRINGEN;
            gierTempo = zufall.bereich(-0.035f, 0.035f);
            neigungTempo = zufall.bereich(-0.006f, 0.006f);
        }
        --restTakte;

        gier += gierTempo;
        neigung = std::clamp(neigung + neigungTempo, -0.35f, 0.05f);

        Eingabe e;
        e.tasten = tasten;
        if (t % 240 == 200) e.tasten |= TASTE_NACHLADEN;
        if (t % 400 == 150) e.tasten |= TASTE_FEUERMODUS;
        if (t % 500 == 320) e.tasten |= TASTE_UNTERLAUF;
        e.gier = gier;
        e.neigung = neigung;
        aufnahme.takte.push_back(e);
    }
    return aufnahme;
}

} // namespace

Aufnahme erzeugeTestAufnahme(std::uint64_t saat, int takte, const std::string& szene) {
    if (szene == "spiel" || szene == "schiessstand") return erzeugeSpielAufnahme(saat, takte, szene);

    Aufnahme aufnahme;
    aufnahme.szene = "probe";
    aufnahme.saat = saat;
    aufnahme.takte.reserve(static_cast<std::size_t>(std::max(takte, 0)));

    Zufall zufall(saat);
    // Der Bot schaut immer etwas nach unten. So ist der Boden im Bild und
    // jeder Unterschied in Ort oder Blick aendert viele Pixel (ein Bild nur
    // aus Himmel waere als Nachweis wertlos).
    float gier = 0.0f, neigung = -0.20f;
    float gierTempo = 0.0f, neigungTempo = 0.0f; // Bogenmaß pro Takt
    std::uint32_t tasten = 0;
    int restTakte = 0; // wie lange der aktuelle Abschnitt noch dauert

    for (int t = 0; t < takte; ++t) {
        if (restTakte <= 0) {
            // Neuer Abschnitt: andere Tasten, andere Drehung.
            restTakte = 20 + static_cast<int>(zufall.ganzzahl(50));
            tasten = 0;
            const std::uint32_t lauf = zufall.ganzzahl(6);
            if (lauf == 0 || lauf == 1) tasten |= TASTE_VOR;
            if (lauf == 2) tasten |= TASTE_ZURUECK;
            if (lauf == 3) tasten |= TASTE_LINKS | TASTE_VOR;
            if (lauf == 4) tasten |= TASTE_RECHTS;
            if (zufall.ganzzahl(4) == 0) tasten |= TASTE_SPRINTEN;
            gierTempo = zufall.bereich(-0.03f, 0.03f);
            neigungTempo = zufall.bereich(-0.008f, 0.008f);
        }
        --restTakte;

        gier += gierTempo;
        neigung = std::clamp(neigung + neigungTempo, -0.45f, -0.08f);

        Eingabe e;
        e.tasten = tasten;
        if (t % 90 == 30) e.tasten |= TASTE_TESTTON;
        e.gier = gier;
        e.neigung = neigung;
        aufnahme.takte.push_back(e);
    }
    return aufnahme;
}

} // namespace milly
