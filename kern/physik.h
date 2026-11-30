// Physik des Spielkerns: Kollisionen der Spielfigur mit der Map, Treffer-Strahlen
// gegen die Map und umfallende Körper. Dahinter steckt die Bibliothek Jolt Physics.
// Nur diese Datei und physik.cpp kennen Jolt; der Rest des Kerns nicht.
#pragma once

#include "kern/figuren.h"
#include "kern/karte.h"
#include "kern/mathe.h"
#include "kern/spielzustand.h"

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace milly {

struct FigurForm {
    float radius = 0.35f;
    float hoeheStehend = 1.8f;
    float hoeheGeduckt = 1.1f;
};

struct FigurBewegung {
    Vec3 ort;           // Punkt zwischen den Füßen
    Vec3 tempo;         // tatsächliches Tempo nach allen Kollisionen (aus der zurückgelegten Strecke)
    bool amBoden = false;
    Vec3 bodenNormale{0.0f, 1.0f, 0.0f};
};

struct StrahlTreffer {
    bool getroffen = false;
    float entfernung = 0.0f;
    Vec3 ort;
    Vec3 normale;
};

class Physik {
public:
    Physik();
    ~Physik();
    Physik(const Physik&) = delete;
    Physik& operator=(const Physik&) = delete;

    // Legt die festen Quader der Map an.
    void baueKarte(const std::vector<Block>& bloecke);
    // Ein zusätzlicher fester Quader, der später wieder verschwinden kann (z. B. ein
    // Fass, M3). Liefert eine Nummer für entferneQuader.
    int neuerQuader(const Block& block);
    void entferneQuader(int nummer);

    // --- Spielfigur (bis zu 4 Plätze für Koop; Solo benutzt immer Platz 0) ---
    void erzeugeFigur(const FigurForm& form, Vec3 ort);
    void erzeugeFigurAnPlatz(int platz, const FigurForm& form, Vec3 ort);
    void entferneFigurAnPlatz(int platz);
    void waehleFigur(int platz);
    // Bewegt die Figur einen Takt lang mit dem gewünschten Tempo. Wände, Treppen
    // und Schrägen werden berücksichtigt.
    FigurBewegung bewegeFigur(Vec3 wunschTempo, float dt, float schwerkraft);
    // Wechselt zwischen stehend und geduckt. Liefert false, wenn zum Aufstehen kein Platz ist.
    bool setzeGeduckt(bool geduckt);
    bool istGeduckt() const;
    // Stellt die Figur ohne Kollisionsprüfung an einen Ort (Klettern, Neustart).
    void versetzeFigur(Vec3 ort);
    // Ist an diesem Ort Platz für die Figur?
    bool figurPasst(Vec3 ort, bool geduckt) const;

    // --- Strahlen gegen die feste Map ----------------------------------------
    // richtung muss die Länge 1 haben. Offene Geländer (BlockArt::Gelaender) lassen
    // Schüsse, Laser, Sichtlinien und Granaten durch; nur Klettern und Zweibein-Auflage
    // tasten sie mit mitGelaender = true ab.
    StrahlTreffer strahl(Vec3 start, Vec3 richtung, float maxEntfernung, bool mitGelaender = false) const;

    // --- Umfallende Körper ----------------------------------------------------
    // Macht aus einer Figur einen umfallenden Körper aus ihren Einzelteilen.
    // tempo: Bewegung der Figur beim Tod. stoss: Stoß auf das getroffene Teil.
    // Liefert eine Nummer, unter der der Körper wiedergefunden wird.
    int erzeugeLeiche(const FigurPose& pose, Vec3 tempo, int getroffenesTeil, Vec3 stoss);
    void entferneLeiche(int nummer);
    // Aktuelle Lage aller Teile (wie FigurTeil::welt). false, wenn es die Nummer nicht gibt.
    bool leseLeiche(int nummer, LeichenTeile& teile) const;
    int anzahlLeichen() const;

    // Rechnet die Physik der umfallenden Körper einen Takt weiter.
    void schritt(float dt);

    // Fasst den Zustand zusammen (für den Vergleich zweier Läufe).
    std::uint64_t pruefsumme() const;

private:
    struct Innen;
    std::unique_ptr<Innen> innen_;
};

} // namespace milly
