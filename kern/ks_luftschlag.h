// Gruppe „luftschlag“ (Welle 2, 29.11.2026): Zustand der Killserien Stör-Impuls (EMP-Überflug) und Napalm-Schlag.
//
// Diese Datei gehört der Gruppe „luftschlag“. Wer hier Felder ergänzt, passt auch das Packen in
// kern/spiel_ks_luftschlag.cpp an. Werte: werte/spieler.toml [ks_stoerimpuls], [ks_napalm]; Logik:
// kern/spiel_ks_luftschlag.cpp; Darstellung: darstellung/szene_ks_luftschlag.cpp.
#pragma once

#include "kern/mathe.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace milly {

class Spiel;
struct Eingabe;

namespace netzbytes {
struct Schreiber;
struct Leser;
} // namespace netzbytes

// --- Sichtbarer Zustand je Spieler: SpielerZustand::ksLuftschlag (Snapshot des eigenen Spielers, Protokoll v14) ---
// Napalm wird wie der Mörser mit einem Laser-Zielgerät gesetzt (Linksklick bestätigt, Rechtsklick bricht ab).
struct KsLuftschlagSpieler {
    bool napalmZielt = false;         // hält das Napalm-Zielgerät
    bool napalmZielGueltig = false;   // Strahl trifft ein Ziel in Reichweite
    bool napalmDachBlockiert = false; // Dach über dem Zielpunkt
    Vec3 napalmZielOrt{};             // Mitte des Teppichs
    float napalmRichtung = 0.0f;      // Gier des Teppichs (Blickrichtung beim Zielen)

    bool operator==(const KsLuftschlagSpieler&) const = default;
};
// Mitspieler-Bits (MitspielerZustand::ksLuftschlagBits, 2 Bit): Bit 0 = zielt mit dem Napalm-Laser.
std::uint8_t ksLuftschlagMitspielerBits(const KsLuftschlagSpieler& s);
bool hatKsLuftschlagSpieler(const KsLuftschlagSpieler& s);
void schreibeKsLuftschlagSpieler(netzbytes::Schreiber& w, const KsLuftschlagSpieler& s);
bool leseKsLuftschlagSpieler(netzbytes::Leser& r, KsLuftschlagSpieler& s);

// --- Welt: SpielZustand::feldKs.luftschlag (Paket PaketArt::FeldKsWelt, nur wenn nicht leer) ---
inline constexpr std::size_t MAX_NAPALM_FLAECHEN = 6;
// Höchstens so viele Gegner-Plätze trägt die Stör-Impuls-Maske (32 Bytes); Plätze darüber gelten als nicht betroffen.
inline constexpr std::size_t MAX_STOER_MASKE_BYTES = 32;
// So lange (Sekunden) braucht der Napalm-Jet, um den Teppich von hinten nach vorn zu entzünden (Feuer-Front).
inline constexpr float NAPALM_ZUENDDAUER = 0.4f;
// Raster des Teppichs für die Aufschlag-Höhen (Kern und Darstellung rechnen gleich): 2 m × 2 m.
inline constexpr float NAPALM_ZELLE = 2.0f;
struct NapalmFlaeche {
    std::int8_t besitzer = -1;   // Spieler-Platz
    Vec3 mitte;                  // Mitte des Teppichs
    float richtung = 0.0f;       // Gier entlang der Länge (der Jet fliegt in diese Richtung)
    float laenge = 0.0f, breite = 0.0f;
    float vorwarnung = 0.0f;     // Sekunden bis zum Einschlag (> 0: noch im Anflug)
    float alter = 0.0f;          // Sekunden seit dem Einschlag
    float dauer = 0.0f;          // Sekunden Brennen

    bool operator==(const NapalmFlaeche&) const = default;
};
struct KsLuftschlagWelt {
    float stoerImpulsAnflug = 0.0f; // Sekunden bis zum Impuls (Überflug sichtbar)
    float stoerImpulsRest = 0.0f;   // Sekunden Restzeit des Gegner-Debuffs (global, alle Gegner)
    std::int8_t stoerImpulsBesitzer = -1;
    // Welle 2: welche Gegner-Plätze (Index wie SpielZustand::soldaten) gerade vom Stör-Impuls betroffen sind
    // (Bit i = Gegner i). Damit zeigt auch ein Koop-Client Funken an genau diesen Gegnern.
    std::vector<std::uint8_t> stoerMaske;
    std::vector<NapalmFlaeche> napalm;

    bool operator==(const KsLuftschlagWelt&) const = default;
};
bool hatKsLuftschlagWelt(const KsLuftschlagWelt& w);
void schreibeKsLuftschlagWelt(netzbytes::Schreiber& w, const KsLuftschlagWelt& welt);
bool leseKsLuftschlagWelt(netzbytes::Leser& r, KsLuftschlagWelt& welt);
// Ist Gegner `gegner` (Index wie SpielZustand::soldaten) gerade vom Stör-Impuls betroffen?
bool stoerImpulsBetroffen(const KsLuftschlagWelt& w, std::size_t gegner);

// Lage eines Punkts im Napalm-Teppich: laengs = entlang der Flugrichtung (Mitte = 0), quer = seitlich.
struct NapalmLage {
    float laengs = 0.0f;
    float quer = 0.0f;
};
NapalmLage napalmLage(const NapalmFlaeche& f, Vec3 punkt);
// Liegt der Punkt (waagerecht) im Teppich (plus `rand` Meter)?
bool imNapalmTeppich(const NapalmFlaeche& f, Vec3 punkt, float rand = 0.0f);
// Wie weit die Feuer-Front schon ist (0 = noch nichts, 1 = der ganze Teppich brennt).
float napalmZuendAnteil(const NapalmFlaeche& f);
// Brennt der Teppich an dieser Stelle schon (Einschlag erfolgt, Feuer-Front vorbei, noch nicht erloschen)?
bool napalmBrenntBei(const NapalmFlaeche& f, Vec3 punkt);
// Raster des Teppichs (Zellen entlang × quer) und Mitte einer Zelle (waagerecht, y = f.mitte.y).
int napalmZellenLaengs(const NapalmFlaeche& f);
int napalmZellenQuer(const NapalmFlaeche& f);
Vec3 napalmZellenMitte(const NapalmFlaeche& f, int i, int j);

// --- Nur Spielkern (nicht im Netz) ---
struct KsLuftschlagSpielerIntern {
    int napalmPlatz = -1; // welcher Killserien-Platz das Zielgerät gezogen hat
    float feldLadungVorher = 0.0f; // Feld-Ladung beim letzten Zielen-Takt ([C] wie beim Mörser erkennen)
};
struct KsLuftschlagWeltIntern {
    std::vector<float> gegnerDebuff; // Stör-Impuls: Rest des Debuffs je Gegner (Index wie SpielZustand::soldaten)
    std::vector<float> gegnerBrand;  // Napalm: Nachbrennen je Gegner (setzt/löscht SoldatZustand::brennt selbst)
    // Napalm: Aufschlag-Höhe je Raster-Zelle (Index wie feldKs.luftschlag.napalm; Zelle i * quer + j).
    std::vector<std::vector<float>> napalmHoehen;
};

// Über dieser Stelle der Karte (Mitte des Industriegeländes) fliegt die Stör-Drohne, dort startet die EMP-Welle.
inline constexpr Vec3 STOER_IMPULS_MITTE{0.0f, 0.0f, -8.0f};

// Helfer der Gruppe mit vollem Zugriff auf Spiel (friend in kern/spiel.h). Die Abfragen oben sind auch für Tests.
struct KsLuftschlagLogik {
    // --- Abfragen (Tests) ---
    static float debuffRest(const Spiel& spiel, std::size_t gegner);
    static float trefferFaktor(const Spiel& spiel, std::size_t gegner);
    static float tempoFaktor(const Spiel& spiel, std::size_t gegner);
    static int napalmPlatz(const Spiel& spiel); // bereiter Napalm-Platz des aktiven Spielers (-1 = keiner)
    // Aufschlag-Höhen der Raster-Zellen eines Teppichs (leer, wenn es die Fläche nicht gibt).
    static std::vector<float> napalmHoehen(const Spiel& spiel, std::size_t flaeche);

    // --- intern (kern/spiel_ks_luftschlag.cpp) ---
    static bool beschaeftigt(const Spiel& spiel, bool client);
    static void aktualisiereZiel(Spiel& spiel);
    static void beendeZielen(Spiel& spiel, float sperre);
    static void zieheZielgeraet(Spiel& spiel, int platz);
    static void bestaetige(Spiel& spiel, int platz);
    static bool bedieneZielen(Spiel& spiel, const Eingabe& e);
    static bool moerserTasteGedrueckt(const Spiel& spiel, const Eingabe& e);
    static bool starteStoerImpuls(Spiel& spiel);
    static void loeseImpulsAus(Spiel& spiel);
    static void taktStoerImpuls(Spiel& spiel);
    static bool stehtImTeppich(const NapalmFlaeche& f, const std::vector<float>& hoehen, Vec3 fuesse);
    static void taktNapalm(Spiel& spiel);
    static void pflegeZielgeraete(Spiel& spiel);
};

} // namespace milly
