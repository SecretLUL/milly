// Ein einfacher Bot für die Szene „spiel“: Er läuft über die Testmap, zielt auf
// den nächsten Soldaten und schießt. Daraus entsteht eine Aufnahme, die sich
// abspielen lässt wie die eines Menschen.
//
// Wozu: Abspiel-Vergleiche und Messungen sollen echte Kämpfe abdecken (Treffer,
// Kills, umfallende Körper, Schaden, Tod und Neustart), nicht nur Herumlaufen.
#pragma once

#include "core/build.h"
#include "core/input.h"
#include "core/values.h"

#include "core/math.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace milly {

class Spiel;

// Bot für den Wellen-Modus (M3): sucht Gegner über die Laufwege, schießt,
// wirft Granaten, sticht zu und setzt Platten ein. Rechnet Takt für Takt, damit
// er auch live mitspielen kann (NAS-Lasttest). Gleiche Saat und gleiches Spiel
// ergeben dieselben Eingaben.
class WellenBot {
public:
    explicit WellenBot(std::uint64_t saat);
    Eingabe naechste(const Spiel& spiel);

private:
    std::uint64_t zufallsZustand_;
    float zufall();
    bool angefangen_ = false;
    float gier_ = 0.0f, neigung_ = 0.0f;
    int seiteRest_ = 0;
    std::uint32_t seite_ = 0;
    int wegUhr_ = 0;
    std::vector<Vec3> weg_;
    int granatenUhr_ = 600, taktischUhr_ = 900, messerUhr_ = 0;
    int halteGranate_ = 0;
    std::uint32_t granatenTaste_ = 0;
    int festRest_ = 0;
    int wechselUhr_ = 0; // M4: kurz warten nach einem Waffenwechsel
    Vec3 letzterOrt_;
    Vec3 wanderZiel_;
    bool hatWanderZiel_ = false;
};

// Gleiche Werte, gleiche Saat und gleicher Bau ergeben dieselbe Aufnahme.
// szene: "spiel" (Testmap mit Soldaten), "schiessstand" (Puppen) oder
// "wellen" (Wellen-Modus auf dem Industriegelände, mit dem WellenBot).
// bau: Attachments an der Waffe. Hat sie eine Unterlauf-Waffe oder den
// Feuermodus-Umbau, benutzt der Bot auch die Tasten X und V.
Aufnahme erzeugeKampfAufnahme(std::shared_ptr<const Werte> werte, std::uint64_t saat, int takte,
                              const std::string& szene = "spiel", const Bau& bau = {});
// M4: mit ganzem Loadout (Primärwaffe, Pistole, Bauten). Außerhalb des
// Wellen-Modus wechselt der Bot dann auch regelmäßig die Waffe (Tasten 1, 2, Mausrad).
Aufnahme erzeugeKampfAufnahme(std::shared_ptr<const Werte> werte, std::uint64_t saat, int takte,
                              const std::string& szene, const Loadout& loadout);

} // namespace milly
