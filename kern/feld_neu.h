// Gruppe „feld“ (Grundgerüst 29.11.2026): Zustand der drei neuen Feld-Ausrüstungen
// Sanitäter-Station, Spezial-Magazin und Notfall-Adrenalin.
//
// Diese Datei gehört der Gruppe „feld“. Wer hier Felder ergänzt, passt auch das Packen in kern/spiel_feld_neu.cpp an
// (schreibe…/lese…). Werte stehen in werte/spieler.toml ([feld_sanitaeter], [feld_spezialmagazin], [feld_adrenalin],
// Abklingzeiten in [feld_ausruestung]); Logik in kern/spiel_feld_neu.cpp; Darstellung in darstellung/szene_feld_neu.cpp.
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

// --- Sichtbarer Zustand je Spieler: SpielerZustand::feldNeu (reist im Snapshot des eigenen Spielers, Protokoll v14) ---
struct FeldNeuSpieler {
    int spezialMagazinSchuss = 0;     // > 0: so viele Schuss Spezialmunition sind noch geladen
    float adrenalinSchutzRest = 0.0f; // Sekunden kurze Unverwundbarkeit nach dem Selbst-Aufstehen
    float aufstehAnteil = 0.0f;       // 0..1: Aufsteh-Animation nach dem Adrenalin (1.-Person)
    bool imHeilRing = false;          // steht gerade im Ring einer Sanitäter-Station (grünes HUD-Leuchten)

    bool operator==(const FeldNeuSpieler&) const = default;
};
// Mitspieler sehen davon 2 Bit (MitspielerZustand::feldNeuBits): Bit 0 = Spezial-Magazin geladen, Bit 1 = im Heil-Ring.
std::uint8_t feldNeuMitspielerBits(const FeldNeuSpieler& s);
// Nur senden, wenn etwas da ist (sonst 0 Extra-Bytes).
bool hatFeldNeuSpieler(const FeldNeuSpieler& s);
void schreibeFeldNeuSpieler(netzbytes::Schreiber& w, const FeldNeuSpieler& s);
bool leseFeldNeuSpieler(netzbytes::Leser& r, FeldNeuSpieler& s);

// --- Welt: SpielZustand::feldKs.feld (reist im eigenen Paket PaketArt::FeldKsWelt, nur wenn nicht leer) ---
// Höchstens eine Station je Spieler (MAX_KOOP_SPIELER = 10). Eigene Liste, zählt NICHT gegen die 24 Welt-Objekte.
inline constexpr std::size_t MAX_SANITAETER_STATIONEN = 10;
struct SanitaeterStation {
    std::int8_t besitzer = -1; // Spieler-Platz
    Vec3 ort;
    float gier = 0.0f;
    float alter = 0.0f;        // Sekunden seit dem Aufstellen
    float dauer = 0.0f;        // Sekunden Lebensdauer (aus [feld_sanitaeter])
    float gesundheit = 0.0f;   // 0 = unzerstörbar

    bool operator==(const SanitaeterStation&) const = default;
};
struct FeldNeuWelt {
    std::vector<SanitaeterStation> stationen;

    bool operator==(const FeldNeuWelt&) const = default;
};
bool hatFeldNeuWelt(const FeldNeuWelt& w);
void schreibeFeldNeuWelt(netzbytes::Schreiber& w, const FeldNeuWelt& welt);
bool leseFeldNeuWelt(netzbytes::Leser& r, FeldNeuWelt& welt);

// --- Nur Spielkern (nicht im Netz) ---
// Je Spieler (wird mit dem Spieler-Kontext im Koop geladen/gespeichert: Spiel::feldNeuSpieler_ <-> SpielerSlot::feldNeu).
struct FeldNeuSpielerIntern {
    // Spezial-Magazin: Die Spezialpatronen stecken im Magazin EINER Waffe (Platz + Klasse). Beim Waffenwechsel bleiben
    // sie in diesem Magazin stecken und wirken nach dem Rückwechsel weiter; Nachladen oder ein neues Magazin beendet sie.
    int smPlatz = -1;             // Waffenplatz mit Spezialmunition (-1 = keiner)
    int smKlasse = -1;            // WaffenKlasse beim Laden (andere Waffe im Platz, z. B. Leihwaffe, beendet die Wirkung)
    int smSchuss = 0;             // Spezialpatronen, die noch im Magazin stecken
    int smMagazineRest = 0;       // weitere volle Spezial-Magazine nach dem Nachladen ([feld_spezialmagazin] magazine - 1)
    int smLetzteMunition = 0;     // Munition beim letzten Abgleich (mehr Munition = neues Magazin)
    bool smNachfuellen = false;   // Nachladen läuft, und das nächste Magazin ist wieder Spezialmunition
    bool smLaedtSpezial = false;  // [C] Spezial-Magazin-Nachlade-Animation läuft gerade (erst am Ende wird geladen)
    int smLadePlatz = -1;         // Waffenplatz, für den gerade das Spezial-Magazin nachgeladen wird
    int smLadeKlasse = -1;        // WaffenKlasse beim Start des Spezial-Nachladens
    // Notfall-Adrenalin
    bool adrenalinWarBereit = false; // für die Meldung „wieder bereit“ (nur beim Wechsel auf bereit)
};
// Einmal je Spiel (Spiel::feldNeuWelt_).
struct FeldNeuWeltIntern {
    // Alter aller Explosionen in SpielZustand::explosionen beim letzten Welt-Takt (in Listen-Reihenfolge). Daran erkennt
    // der nächste Takt, welche Explosionen schon verarbeitet sind; jede trifft die Stationen genau einmal, auch zwei
    // Explosionen am selben Ort.
    std::vector<float> explosionAlter;
};

} // namespace milly
