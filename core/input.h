// Eingaben pro Takt und ihre Aufnahme.
//
// Der Spielkern bekommt in jedem Takt genau eine „Eingabe“: welche Tasten
// gedrückt sind und wohin der Spieler schaut. Eine Aufnahme ist einfach die
// Liste dieser Eingaben. Spielt man sie wieder ab, läuft das Spiel exakt
// gleich ab (PLAN.md, Abschnitt 9 „Testmodus“).
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace milly {

// Tasten als Bits, damit eine Eingabe klein bleibt (wichtig fürs Netzwerk später).
enum Taste : std::uint32_t {
    TASTE_VOR = 1u << 0,
    TASTE_ZURUECK = 1u << 1,
    TASTE_LINKS = 1u << 2,
    TASTE_RECHTS = 1u << 3,
    TASTE_SPRINGEN = 1u << 4,
    TASTE_DUCKEN = 1u << 5,
    TASTE_SPRINTEN = 1u << 6,
    TASTE_FEUERN = 1u << 7,
    TASTE_ZIELEN = 1u << 8,
    TASTE_TESTTON = 1u << 9,
    TASTE_NACHLADEN = 1u << 10,
    TASTE_FEUERMODUS = 1u << 11, // Einzelfeuer / Feuerstoß / Vollautomatik (mit Feuermodus-Umbau)
    TASTE_UNTERLAUF = 1u << 12,  // auf die Unterlauf-Waffe umschalten und zurück
    TASTE_MESSER = 1u << 13,     // Messer (M3)
    TASTE_GRANATE = 1u << 14,    // Splittergranate: halten = Zünder läuft, loslassen = werfen (M3)
    TASTE_TAKTISCH = 1u << 15,   // taktische Granate (Blend oder Rauch) (M3)
    TASTE_PLATTE = 1u << 16,     // Panzerplatte einsetzen (M3)
    TASTE_WAFFE_1 = 1u << 17,    // Primärwaffe nehmen (M4)
    TASTE_WAFFE_2 = 1u << 18,    // Sekundärwaffe nehmen (M4)
    TASTE_WAFFE_WECHSEL = 1u << 19, // zur nächsten Waffe wechseln (Mausrad, M4)
    TASTE_INSPIZIEREN = 1u << 20,   // Waffe ansehen (Taste I, M5a): nur fürs Auge
    TASTE_WAFFE_3 = 1u << 21,    // 3. Waffe (Spezialwaffe mit Perk „Waffenmeister“, Taste 3)
    // --- koop-wellen-dev ---
    TASTE_WELLEN_RISIKO = 1u << 22,    // Wellenrisiko in der Wellenpause annehmen (Taste H)
    // --- Mega-Update (v9) ---
    TASTE_FELD_AUSRUESTUNG = 1u << 23, // Feld-Ausrüstung platzieren (Taste C: Munitions-/Plattenkiste)
    TASTE_PING = 1u << 24,             // Kontextsensitiver Ping (Taste T / MMB)
    TASTE_STREAK_1 = 1u << 25,         // Killstreak 1: Aufklärungsdrohne / UAV (Taste 4)
    TASTE_STREAK_2 = 1u << 26,         // Killstreak 2: Mörserschlag (Taste 5)
    TASTE_STREAK_3 = 1u << 27,         // Killstreak 3: Kampf-Overdrive (Taste 6)
    TASTE_C4_ZUENDEN = 1u << 28,       // C4 manuell zünden (Taste J / Maus 4 / Doppel-G)
    TASTE_WAFFE_MESSER = 1u << 29,     // Kampfmesser als eigenen Waffenplatz ausrüsten (Taste 4)
};

struct Eingabe {
    std::uint32_t tasten = 0;
    float gier = 0.0f;    // Blick links/rechts (Bogenmaß)
    float neigung = 0.0f; // Blick hoch/runter (Bogenmaß)

    bool operator==(const Eingabe&) const = default;
};

// Der Bau der Waffe wurde in der Werkbank geändert. Gilt ab diesem Takt.
struct BauWechsel {
    std::uint64_t takt = 0;
    std::string bau = "-"; // wie alsText(Bau) in build.h

    bool operator==(const BauWechsel&) const = default;
};

struct Aufnahme {
    std::string szene = "probe";
    std::uint64_t saat = 1;
    int takteProSekunde = 60;
    // Prüfsumme der Werte-Dateien bei der Aufnahme (0 = unbekannt). Mit anderen
    // Werten läuft dieselbe Aufnahme anders ab.
    std::uint64_t wertePruefsumme = 0;
    // Bau der Waffe zu Beginn (Text wie alsText(Bau) in build.h; "-" = nackte Waffe)
    // und alle Wechsel während der Aufnahme. Ohne sie liefe die Aufnahme mit
    // einer anderen Waffe ab als beim Aufnehmen.
    std::string bau = "-";
    std::vector<BauWechsel> bauWechsel;
    std::vector<Eingabe> takte;

    // Eingabe für einen Takt. Nach dem Ende der Aufnahme: keine Taste gedrückt,
    // der Blick bleibt, wo er zuletzt war.
    Eingabe fuerTakt(std::size_t takt) const;

    bool operator==(const Aufnahme&) const = default;
};

// Aufnahme als gut lesbaren Text (eine Zeile pro Takt) und zurück.
// Die Zahlen werden so geschrieben, dass beim Einlesen exakt dieselben Werte herauskommen.
std::string alsText(const Aufnahme& aufnahme);
std::optional<Aufnahme> ausText(const std::string& text, std::string* fehler = nullptr);

bool speichere(const Aufnahme& aufnahme, const std::string& datei);
std::optional<Aufnahme> lade(const std::string& datei, std::string* fehler = nullptr);

// Erzeugt eine künstliche Aufnahme („Bot“). Gleiche Saat ergibt dieselbe Aufnahme.
// Szene „probe“: läuft herum, schaut sich um, löst den Testton aus.
// Szenen „spiel“ und „schiessstand“: läuft, sprintet, springt, rutscht, zielt, schießt und lädt nach.
Aufnahme erzeugeTestAufnahme(std::uint64_t saat, int takte, const std::string& szene = "probe");

} // namespace milly
