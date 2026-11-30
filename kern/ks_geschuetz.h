// Gruppe „geschuetz“ (Welle 2, 29.11.2026): Zustand der Killserien Selbstschuss-Geschütz (Spieler-Sentry) und
// Jäger-Drohnen-Schwarm.
//
// Diese Datei gehört der Gruppe „geschuetz“. Wer hier Felder ergänzt, passt auch das Packen in
// kern/spiel_ks_geschuetz.cpp an. Werte: werte/spieler.toml [ks_sentry], [ks_drohnen]; Logik:
// kern/spiel_ks_geschuetz.cpp; Darstellung: darstellung/szene_ks_geschuetz.cpp.
//
// Achtung: Die Sentry Guns des Techniker-Bosses sind etwas anderes (SentryZustand in kern/spielzustand.h, deren
// 4-Bit-Zielindex zeigt auf Spieler). Spieler-Sentries zielen auf Gegner (Index in SpielZustand::soldaten).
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

// Hinweise im HUD des eigenen Spielers (KsGeschuetzSpieler::hinweis, 2 Bit im Netz).
inline constexpr std::uint8_t KS_GESCHUETZ_HINWEIS_KEINER = 0;
inline constexpr std::uint8_t KS_GESCHUETZ_HINWEIS_KEIN_PLATZ = 1;    // vor dem Spieler ist kein Platz fürs Geschütz
inline constexpr std::uint8_t KS_GESCHUETZ_HINWEIS_STEHT_NOCH = 2;    // das eigene Geschütz arbeitet noch
inline constexpr std::uint8_t KS_GESCHUETZ_HINWEIS_LUFTRAUM_VOLL = 3; // schon zu viele Drohnen in der Luft

// --- Sichtbarer Zustand je Spieler: SpielerZustand::ksGeschuetz (Snapshot des eigenen Spielers, Protokoll v14) ---
// Im Netz genau 1 Byte (Bit 0 Aufstell-Modus, Bit 1 Platz frei, Bit 2–3 Hinweis), nur wenn etwas davon gesetzt ist.
struct KsGeschuetzSpieler {
    bool sentryVorschau = false; // Spieler ist im Aufstell-Modus (per Killserien-Taste gewählt; Ring + [LMB]/[RMB])
    bool vorschauFrei = false;   // dort ist gerade Platz (grün), sonst rot
    std::uint8_t hinweis = KS_GESCHUETZ_HINWEIS_KEINER; // kurzer HUD-Hinweis nach einem Tastendruck

    bool operator==(const KsGeschuetzSpieler&) const = default;
};
// Mitspieler-Bits (MitspielerZustand::ksGeschuetzBits, 2 Bit): Bit 0 = Aufstell-Vorschau (zur Zeit ungenutzt).
std::uint8_t ksGeschuetzMitspielerBits(const KsGeschuetzSpieler& s);
bool hatKsGeschuetzSpieler(const KsGeschuetzSpieler& s);
void schreibeKsGeschuetzSpieler(netzbytes::Schreiber& w, const KsGeschuetzSpieler& s);
bool leseKsGeschuetzSpieler(netzbytes::Leser& r, KsGeschuetzSpieler& s);

// --- Welt: SpielZustand::feldKs.geschuetz (Paket PaketArt::FeldKsWelt, nur wenn nicht leer) ---
// Eigene Listen, zählen NICHT gegen die 24 Welt-Objekte (C4/Claymore/Kisten).
inline constexpr std::size_t MAX_SPIELER_SENTRIES = 10; // höchstens eins je Spieler
inline constexpr std::size_t MAX_JAEGER_DROHNEN = 15;   // global (5 gleichzeitige Einsätze à 3 Drohnen)
struct SpielerSentry {
    std::uint16_t id = 0;
    std::int8_t besitzer = -1;    // Spieler-Platz
    Vec3 ort;                     // Fuß auf dem Boden
    float gier = 0.0f, neigung = 0.0f;
    float gesundheit = 0.0f, gesundheitMax = 0.0f;
    int munition = 0;
    float rest = 0.0f;            // Sekunden Einsatzzeit übrig
    float aufbauAnteil = 0.0f;    // 0..1 Aufklappen
    std::int16_t zielGegner = -1; // Index in SpielZustand::soldaten (-1 = kein Ziel)
    float muendungsfeuer = 0.0f;  // 1 direkt nach dem Schuss

    bool operator==(const SpielerSentry&) const = default;
};
// Drohnen-Phasen (JaegerDrohne::phase)
inline constexpr std::uint8_t JAEGER_PHASE_START = 0;   // steigt beim Spieler auf
inline constexpr std::uint8_t JAEGER_PHASE_SUCHE = 1;   // kein Ziel: kreist beim Besitzer
inline constexpr std::uint8_t JAEGER_PHASE_ANGRIFF = 2; // fliegt ein Ziel an (leuchtet rot)
struct JaegerDrohne {
    std::uint16_t id = 0;
    std::int8_t besitzer = -1;    // Spieler-Platz
    Vec3 ort;
    Vec3 tempo;                   // für weiches Weiterrechnen auf dem Client
    std::int16_t zielGegner = -1; // Index in SpielZustand::soldaten
    std::uint8_t phase = 0;       // JAEGER_PHASE_*
    float alter = 0.0f;

    bool operator==(const JaegerDrohne&) const = default;
};
struct KsGeschuetzWelt {
    std::vector<SpielerSentry> sentries;
    std::vector<JaegerDrohne> drohnen;

    bool operator==(const KsGeschuetzWelt&) const = default;
};
bool hatKsGeschuetzWelt(const KsGeschuetzWelt& w);
void schreibeKsGeschuetzWelt(netzbytes::Schreiber& w, const KsGeschuetzWelt& welt);
bool leseKsGeschuetzWelt(netzbytes::Leser& r, KsGeschuetzWelt& welt);

// Flughöhe der Jäger-Drohnen über der Lauffläche, wenn sie einem Weg folgen (Türen sind 2,3 m hoch).
inline constexpr float JAEGER_FLUGHOEHE = 1.3f;
inline constexpr float JAEGER_RADIUS = 0.22f; // Abstand, den eine Drohne zu Wänden hält

// --- Nur Spielkern (nicht im Netz) ---
struct KsGeschuetzSpielerIntern {
    float hinweisRest = 0.0f;      // so lange steht der HUD-Hinweis noch
    float feldLadungVorher = 0.0f; // erkennt [C]-Einsatz im selben Takt (Abbruch des Aufstell-Modus wie beim Napalm)
};
struct KsSentryIntern {
    std::uint16_t id = 0;
    float schussUhr = 0.0f; // bis zum nächsten Schuss
    float zielUhr = 0.0f;   // bis zur nächsten Zielsuche
};
struct KsDrohneIntern {
    std::uint16_t id = 0;
    std::vector<Vec3> weg;      // Ecken auf der Lauffläche (ohne Flughöhe)
    std::size_t wegStufe = 0;   // zu dieser Ecke fliegt sie gerade
    float wegUhr = 0.0f;        // bis der Weg neu berechnet wird
    Vec3 wegZiel;               // für dieses Ziel gilt der Weg
    float suchUhr = 0.0f;       // bis zur nächsten Zielsuche
    float summUhr = 0.0f;       // bis zum nächsten Propeller-Summen (Ereignis)
    Vec3 merkOrt;               // Ort beim letzten Fortschritts-Check
    float merkUhr = 0.0f;       // Zeit seit dem letzten Fortschritts-Check
    float stauZeit = 0.0f;      // so lange kommt sie trotz Ziel nicht voran
};
struct KsDrohnenStart {
    std::int8_t besitzer = -1;
    float uhr = 0.0f; // Sekunden bis zum Start
    int nummer = 0;   // 0, 1, 2 (seitlicher Versatz beim Start)
};
struct KsGeschuetzWeltIntern {
    std::uint16_t naechsteId = 1;
    std::vector<KsSentryIntern> sentries;  // je SpielerSentry (über die id)
    std::vector<KsDrohneIntern> drohnen;   // je JaegerDrohne (über die id)
    std::vector<KsDrohnenStart> starts;    // Drohnen, die noch starten (start_abstand)
};

} // namespace milly
