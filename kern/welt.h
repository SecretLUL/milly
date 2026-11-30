// Die Spielwelt: alles, was sich pro Takt ändert, und die Regeln dafür.
// Läuft ohne Grafik. Die Darstellung liest den Zustand nur aus.
#pragma once

#include "kern/bau.h"
#include "kern/eingabe.h"
#include "kern/ereignis.h"
#include "kern/figuren.h"
#include "kern/karte.h"
#include "kern/mathe.h"
#include "kern/spielzustand.h"
#include "kern/werte.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace milly {

class Spiel;

enum class Szene {
    Probe,     // ein Würfel, Umsehen, Testton (M0.5)
    Belastung, // 50 laufende Figuren (Belastungstest, PLAN.md Abschnitt 11)
    Spiel,     // der Feel-Prototyp: Testmap, Bewegung, Waffe, Soldaten (M1)
    Schiessstand, // Schießstand zum Ausprobieren der Attachments (M2); gleiche Regeln wie Spiel
    Wellen,       // Wellen-Modus auf dem Industriegelände (M3); gleiche Regeln wie Spiel
};

// Szenen mit den Spielregeln (Bewegung, Waffe, Gegner oder Puppen).
inline bool hatSpielregeln(Szene szene) {
    return szene == Szene::Spiel || szene == Szene::Schiessstand || szene == Szene::Wellen;
}

std::optional<Szene> szeneAusName(const std::string& name);
const char* nameVon(Szene szene);

inline constexpr float AUGENHOEHE = 1.7f; // Probe und Belastungstest

// Belastungstest: Vorgaben aus PLAN.md, Abschnitt 11.
inline constexpr int BELASTUNG_FIGUREN = 50;
inline constexpr float BELASTUNG_KREIS_RADIUS = 12.0f;
inline constexpr float BODEN_GROESSE = 100.0f;

// Spieler der Szenen Probe und Belastung (die Szene Spiel hat einen eigenen Zustand).
struct Spieler {
    Vec3 pos; // Füße
    float gier = 0.0f;
    float neigung = 0.0f;
};

struct WeltZustand {
    std::uint64_t takt = 0;
    Spieler spieler;
    float wuerfelWinkel = 0.0f; // der Würfel der Probe dreht sich langsam
    std::vector<Figur> figuren; // Figuren des Belastungstests
    SpielZustand spiel;         // nur in der Szene Spiel gefüllt
};

class Welt {
public:
    // werte: nötig für die Szenen Spiel und Schießstand; die anderen brauchen keine.
    // bau: Attachments an der Waffe (nur Spiel und Schießstand).
    Welt(Szene szene, std::uint64_t saat, std::shared_ptr<const Werte> werte = nullptr, const Bau& bau = {});
    // M4: mit ganzem Loadout (Primärwaffe, Pistole, Bauten, taktische Granate).
    Welt(Szene szene, std::uint64_t saat, std::shared_ptr<const Werte> werte, const Loadout& loadout);
    ~Welt();
    Welt(const Welt&) = delete;
    Welt& operator=(const Welt&) = delete;

    // Rechnet genau einen Takt weiter.
    void schritt(const Eingabe& eingabe);

    Szene szene() const { return szene_; }
    std::uint64_t saat() const { return saat_; }
    const WeltZustand& zustand() const { return zustand_; }
    const std::vector<Block>& bloecke() const { return bloecke_; }
    // Ereignisse des letzten Takts.
    const std::vector<Ereignis>& ereignisse() const { return ereignisse_; }

    // Neue Werte übernehmen (nur Szene Spiel).
    void setzeWerte(std::shared_ptr<const Werte> werte);
    // Direkter Zugriff auf die Regeln der Szene Spiel (für Tests), sonst nullptr.
    Spiel* spiel() { return spiel_.get(); }
    // Die aktuellen Werte der Szene Spiel, sonst nullptr.
    const Werte* werte() const;
    // Neuer Bau aus der Werkbank (nur Spiel und Schießstand).
    void setzeBau(const Bau& bau);
    // Neues Loadout aus der Werkbank (M4).
    void setzeLoadout(const Loadout& loadout);
    // Übernimmt den Zustand der Spielregeln (nach Änderungen über spiel(), z. B. in Tests).
    void aktualisiereZustand();
    // Koop-Client: übernimmt einen Client-Takt samt zusammengeführten Ereignissen.
    void schrittKoopClientAbschluss(std::vector<Ereignis> ereignisse);
    // Bau und Werte der Waffe in der Hand, sonst nullptr.
    const Bau* bau() const;
    const WaffenWerte* waffe() const;
    // Das ganze Loadout (M4), sonst nullptr.
    const Loadout* loadout() const;
    // Hat die Map Puppen und Schadenszahlen (Schießstand)?
    bool schadenszahlen() const;

    // Wo der drehende Würfel der Probe steht (Mitte) und wie groß er ist.
    static Vec3 wuerfelMitte() { return {0.0f, 0.75f, 6.0f}; }
    static float wuerfelKante() { return 1.5f; }

    // Eine Zahl, die den ganzen Zustand zusammenfasst. Zwei Läufe mit
    // derselben Prüfsumme sind im Kern exakt gleich abgelaufen.
    std::uint64_t pruefsumme() const;

private:
    void schrittProbe(const Eingabe& eingabe);
    void setzeFiguren();

    Szene szene_;
    std::uint64_t saat_;
    WeltZustand zustand_;
    std::vector<Block> bloecke_;
    std::vector<Ereignis> ereignisse_;
    std::vector<float> phasenVersatz_; // pro Figur, aus der Saat
    std::uint32_t tastenVorher_ = 0;
    std::unique_ptr<Spiel> spiel_;
};

// Zwischenstand zwischen zwei Takten (für weiche Zwischenbilder).
WeltZustand mische(const WeltZustand& a, const WeltZustand& b, float t);

} // namespace milly
