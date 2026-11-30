// Die Map: feste Quader, Startpunkt des Spielers und Wege der Gegner.
// In M1 gibt es eine graue Testmap, die im Code gebaut wird.
#pragma once

#include "kern/mathe.h"

#include <cstdint>
#include <string>
#include <vector>

namespace milly {

// Wofür ein Quader gedacht ist. Die Darstellung wählt danach das Aussehen.
enum class BlockArt : std::uint8_t {
    Boden,
    Wand,
    Kiste,
    Rampe,
    Kletterwand, // darüber kann man klettern
    Markierung,  // Entfernungsmarken und Ähnliches, nur zur Orientierung
    Zielscheibe, // Schießstand: Einschüsse bleiben als Marken sichtbar
    Zielwand,    // Schießstand: große Wand mit Maßraster, Einschüsse bleiben sichtbar
    Metall,      // Laufsteg, Container, Metalltreppe: Schritte klingen nach Metall (M3)
    Gelaender,   // dünnes Geländer an Laufstegen (M3)
};

// Ein fester Quader der Map.
struct Block {
    Vec3 mitte;
    Vec3 groesse;
    std::uint32_t farbe = 0x808080; // 0xRRGGBB
    float kippen = 0.0f;            // Kippen um die X-Achse (für Rampen), Bogenmaß
    float drehen = 0.0f;            // Drehen um die Hochachse, Bogenmaß
    BlockArt art = BlockArt::Wand;

    // Nur Verschiebung und Drehung, ohne Größe.
    Mat4 ortUndDrehung() const { return verschiebung(mitte) * drehungY(drehen) * drehungX(kippen); }
    // Bringt den Einheitswürfel an Ort, Lage und Größe dieses Quaders.
    Mat4 lage() const { return ortUndDrehung() * skalierung(groesse); }
};

// Platz einer Übungspuppe (Schießstand).
struct PuppenPlatz {
    Vec3 ort;
    float richtung = 0.0f; // wohin sie schaut (Gier)
    bool gepanzert = false;
};

// Ein Aufgang, zu dem es einen zweiten gibt (z. B. die Ost- und die West-Treppen im Bürogebäude).
// Die Gegner teilen sich auf: Die eine Hälfte meidet Seite 1, die andere Seite 2 (kern\navigation).
// So kommen sie über beide Treppen statt alle über die kürzere (Ammar, 24.11.2026).
struct Aufgang {
    Vec3 von, bis; // Kasten um die Treppe (kleinste und größte Ecke)
    int seite = 1; // 1 oder 2
};

// Grundriss eines Gebäudes (von oben gesehen, alle Stockwerke und das Dach). Der Sniper geht in kein Gebäude
// hinein: Er sucht sich seine Stellung draußen (Ammar, 25.11.2026).
struct Gebaeude {
    float x0 = 0.0f, x1 = 0.0f, z0 = 0.0f, z1 = 0.0f;
    bool enthaelt(Vec3 p) const { return p.x >= x0 && p.x <= x1 && p.z >= z0 && p.z <= z1; }
};

struct Karte {
    std::vector<Block> bloecke;
    // Treppen, zu denen es eine zweite gibt (für die Laufwege der Gegner).
    std::vector<Aufgang> aufgaenge;
    // Grundrisse der Gebäude (für den Sniper, der draußen bleibt).
    std::vector<Gebaeude> gebaeude;
    Vec3 spielerStart;
    float spielerStartGier = 0.0f;
    // Feste Wege der Gegner. Ein Weg mit nur einem Punkt heißt: Der Gegner steht dort.
    std::vector<std::vector<Vec3>> patrouillen;
    // Übungspuppen. Hat eine Map Puppen, gibt es auf ihr keine Soldaten.
    std::vector<PuppenPlatz> puppen;
    // Schaden jedes Treffers als Zahl einblenden (nur im Schießstand).
    bool schadenszahlen = false;

    // --- Wellen-Modus (M3) ---
    bool wellen = false;
    // Hier erscheinen die Gegner (in den Schleusen vor den Toren).
    std::vector<Vec3> eingaenge;
    // Explodierende Fässer (Punkt in der Mitte der Unterseite).
    std::vector<Vec3> faesser;
};

// Die graue Testmap von M1: etwa 60 x 60 m mit Kisten, Rampe, Treppe,
// Mauern zum Klettern, einer erhöhten Plattform und einem niedrigen Durchgang.
Karte baueTestkarte();

// Der Schießstand von M2: Zielscheiben auf 10, 25, 50 und 100 m, eine Wand für
// das Rückstoß-Muster, gepanzerte und ungepanzerte Puppen, eine dünne und eine
// dicke Wand mit Puppe dahinter, eine Kante zum Auflegen und eine Puppengruppe.
Karte baueSchiessstand();

// Wichtige Orte des Schießstands (für Tests und Beschriftungen).
// Der Spieler startet im Nullpunkt und schaut nach -Z: Die Sonne steht ihm im
// Rücken, Scheiben und Wände sind dadurch hell beleuchtet. Vom Start aus
// gesehen liegt +X rechts.
namespace schiessstand {
inline constexpr float SCHUSSRICHTUNG_GIER = PI;    // Blick die Bahnen entlang (nach -Z)
// Die Scheibe Nummer i steht bei x = SCHEIBEN_X[i], z = -SCHEIBEN_ENTFERNUNG[i].
// Sniper-Einschub: dazu eine Scheibe auf 150 m (etwa die längste Strecke im Industriegelände), so weit rechts,
// dass die 100-m-Scheibe sie vom Standplatz und vom Start aus nicht verdeckt.
inline constexpr int SCHEIBEN_ANZAHL = 5;
inline constexpr float SCHEIBEN_ENTFERNUNG[SCHEIBEN_ANZAHL] = {10.0f, 25.0f, 50.0f, 100.0f, 150.0f};
inline constexpr float SCHEIBEN_X[SCHEIBEN_ANZAHL] = {4.5f, 5.5f, 6.3f, 8.0f, 10.5f};
// Standplätze (gelbe Platten am Boden): Von hier stimmen die Entfernungen genau.
inline constexpr Vec3 STAND_SCHEIBEN{6.0f, 0.0f, 0.0f};
inline constexpr Vec3 STAND_RUECKSTOSS{15.0f, 0.0f, 0.0f};
inline constexpr Vec3 STAND_PUPPEN{-7.25f, 0.0f, 0.0f};
inline constexpr Vec3 STAND_WAENDE{-14.5f, 0.0f, 0.0f};
inline constexpr float SCHEIBEN_HOEHE = 1.5f;      // Mitte der Scheibe
inline constexpr Vec3 RUECKSTOSS_WAND{15.0f, 2.5f, -15.0f}; // Mitte der Wand
inline constexpr float RUECKSTOSS_WAND_VORN = -14.75f;      // z der Seite, auf die man schießt
inline constexpr Vec3 AUFLAGE{-3.0f, 1.3f, -3.0f};  // Mitte der Oberkante der Auflage (2 m breit, links vom Start)
inline constexpr int PUPPE_30M = 0, PUPPE_60M = 1, PUPPE_UNGEPANZERT = 2, PUPPE_GEPANZERT = 3;
inline constexpr int PUPPE_HINTER_DUENN = 4, PUPPE_HINTER_DICK = 5, PUPPE_GRUPPE = 6; // 6 bis 10
inline constexpr int PUPPE_150M = 11; // Sniper-Einschub: Mittelbahn, 150 m
inline constexpr float DUENNE_WAND = 0.12f, DICKE_WAND = 0.45f;
} // namespace schiessstand

// Das Industriegelände (M3, PLAN.md Abschnitt 8 und „Festlegungen für M3“):
// ca. 120 x 90 m mit Zaun, große Halle mit Laufsteg, Bürogebäude mit Dach,
// Containerhof, Rohrbrücke, Verladerampe, Tanklager, vier Tore mit Schleusen.
// Norden ist -Z: Der Spieler startet im Hof und schaut nach Norden auf die
// Halle. Die Sonne steht ihm dabei im Rücken.
Karte baueIndustriegelaende();

namespace industrie {
inline constexpr float ZAUN_X = 60.0f, ZAUN_Z = 45.0f; // Zaun bei |x| = 60, |z| = 45
inline constexpr float LAUFSTEG_HOEHE = 5.2f;          // Laufsteg in der Halle und Rohrbrücke
inline constexpr Vec3 START{0.0f, 0.0f, 4.0f};
// Orte zum Prüfen der Laufwege (Tests): oben auf dem Laufsteg, auf dem Bürodach,
// auf den gestapelten Containern und auf der Verladerampe.
inline constexpr Vec3 AUF_DEM_LAUFSTEG{0.0f, LAUFSTEG_HOEHE, -37.75f};
inline constexpr Vec3 AUF_DEM_DACH{-42.0f, 7.0f, -16.0f};
inline constexpr Vec3 AUF_DEN_CONTAINERN{34.5f, LAUFSTEG_HOEHE, -26.0f};
inline constexpr Vec3 AUF_DER_RAMPE{-40.0f, 1.2f, 34.0f};
} // namespace industrie

// Eine leere Fläche mit wenigen Hindernissen (für automatische Tests).
Karte baueLeereKarte();

// Map zu einer Szene: "spiel" = Testmap, "schiessstand" = Schießstand,
// "wellen" = Industriegelände.
Karte baueKarte(const std::string& szene);

} // namespace milly
