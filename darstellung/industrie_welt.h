// Aussehen des Industriegeländes (M5b, Schritt 8):
// Prozedurale Oberflächen statt Maßraster, Deko ohne Kollision (Tore, Zäune, Rohre,
// Lampen, Paletten, Schilder, Gabelstapler, runde Tanks), Staub im Licht in der Halle
// und eine Industrie-Kulisse am Horizont.
// Der Spielkern und alle Kollisionen bleiben zu 100 % unverändert.
#pragma once

#include "darstellung/zeichner.h"
#include "kern/karte.h"

#include <vector>

namespace milly {

// Hängt alle statischen Teile des Industriegeländes (veredelte Map-Blöcke, Deko und
// Kulisse) an `ziel` an (einmalig gecacht für maximale Bildrate).
// `ohneSchatten`: gibt die Anzahl der am Ende angehängten Kulissen-Teile zurück, die
// keinen Schatten werfen sollen (weit am Horizont).
void fuegeIndustrieWeltHinzu(const std::vector<Block>& bloecke, std::vector<Instanz>& ziel,
                             std::vector<Instanz>& kulisseOhneSchatten);

// Hängt dezenten Staub im Licht in der großen Halle an `weich` an (entfällt im Wärmebild).
void fuegeHallenStaubHinzu(std::vector<WeichesTeilchen>& weich, bool waermebild);

} // namespace milly
