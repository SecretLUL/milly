// Gruppe „juggernaut“: Zustand der Killserie Juggernaut-Anzug (eigene 6-läufige Minigun, dicke Bonus-Panzerung,
// langsameres Tempo).
//
// Diese Datei gehört der Gruppe „juggernaut“. Wer hier Felder ergänzt, passt auch das Packen in
// kern/spiel_ks_juggernaut.cpp an. Werte: werte/spieler.toml [ks_juggernaut]; Logik: kern/spiel_ks_juggernaut.cpp;
// Darstellung: darstellung/szene_ks_juggernaut.cpp (1.-Person, Mitspieler & Gegner-Minigun) und das 3D-Modell
// darstellung/waffen/minigun.cpp (Sonderwaffe „minigun“, nicht in der Werkbank wählbar).
//
// Ablauf (Welle 2, 29.11.2026):
//   - Auslösen: Anzug an (Ereignis AnzugAn), Anlege-Geste `anlege_zeit` Sekunden (so lange feuert die Minigun nicht).
//   - Minigun ist die einzige Waffe: kein Waffenwechsel, kein Nachladen, kein Zielen (ADS), kein Sprinten (Ammar,
//     Board #37). Linksklick lässt die Läufe
//     in `anlauf_zeit` hochdrehen, dann feuert sie mit `feuerrate`; Loslassen: Läufe drehen in `auslauf_zeit` aus.
//   - Ende: Munition leer (nach dem Auslaufen), Bonus-Panzerung aufgebraucht, Zeit um (nur bei `dauer` > 0),
//     am Boden/tot. Danach zieht der Spieler wieder seine Waffe aus dem Loadout (Ereignis AnzugAus).
//   - Ereignis AnzugTreffer: wert 0 = Bonus-Panzerung fängt ab (staerke = Anteil übrig), wert 1 = schwerer Schritt.
#pragma once

#include "kern/mathe.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace milly {

namespace netzbytes {
struct Schreiber;
struct Leser;
} // namespace netzbytes

// --- Sichtbarer Zustand je Spieler: SpielerZustand::ksJuggernaut (Snapshot des eigenen Spielers, Protokoll v14) ---
struct KsJuggernautSpieler {
    bool anzugAktiv = false;    // trägt den Anzug: die Minigun ersetzt die Waffe in der Hand
    bool feuert = false;        // Minigun schießt gerade (Läufe voll angelaufen, Abzug gedrückt, Munition da)
    int munition = 0;           // Minigun-Schuss übrig
    float panzerung = 0.0f;     // Bonus-Panzerung übrig
    float panzerungMax = 0.0f;
    float anlauf = 0.0f;        // 0..1: Läufe drehen hoch (1 = feuert)
    float rest = 0.0f;          // Sekunden übrig (0 = bis die Minigun leer ist)

    bool operator==(const KsJuggernautSpieler&) const = default;
};
// Mitspieler-Bits (MitspielerZustand::ksJuggernautBits, 2 Bit): Bit 0 = Anzug an, Bit 1 = Minigun feuert.
std::uint8_t ksJuggernautMitspielerBits(const KsJuggernautSpieler& s);
bool hatKsJuggernautSpieler(const KsJuggernautSpieler& s);
void schreibeKsJuggernautSpieler(netzbytes::Schreiber& w, const KsJuggernautSpieler& s);
bool leseKsJuggernautSpieler(netzbytes::Leser& r, KsJuggernautSpieler& s);

// --- Welt: SpielZustand::feldKs.juggernaut (Paket PaketArt::FeldKsWelt, nur wenn nicht leer) ---
struct KsJuggernautWelt {
    std::uint8_t reserviert = 0; // bisher nichts Welt-Weites; frei für die Gruppe

    bool operator==(const KsJuggernautWelt&) const = default;
};
bool hatKsJuggernautWelt(const KsJuggernautWelt& w);
void schreibeKsJuggernautWelt(netzbytes::Schreiber& w, const KsJuggernautWelt& welt);
bool leseKsJuggernautWelt(netzbytes::Leser& r, KsJuggernautWelt& welt);

// --- Nur Spielkern (nicht im Netz) ---
struct KsJuggernautSpielerIntern {
    float schussUhr = 0.0f;   // Sekunden bis zum nächsten Minigun-Schuss
    float anlegeRest = 0.0f;  // Anlege-Geste läuft noch (so lange kein Schuss)
    float leerRest = -1.0f;   // Minigun leer: Sekunden bis zum Ablegen (-1 = nicht leer)
    bool dreht = false;       // Abzug gedrückt und Läufe drehen (MinigunAnlauf gemeldet, Auslauf steht aus)
    int schussZaehler = 0;    // für die Leuchtspur (jeder n-te Schuss)
    // Koop-Client (0-ms-Vorhersage): lokal gerechnete Werte; der Snapshot überschreibt SpielerZustand::ksJuggernaut,
    // deshalb merkt sich die Vorhersage ihren Stand hier und schreibt ihn in jedem Takt zurück.
    bool clientAktiv = false;
    float clientAnlegeRest = 0.0f;
    float clientAnlauf = 0.0f;
    float clientSchussUhr = 0.0f;
    bool clientDreht = false;
    bool clientLeerGemeldet = false;
};
struct KsJuggernautWeltIntern {
    std::uint8_t reserviert = 0;
};

} // namespace milly
