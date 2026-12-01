// Prozedurale Grundformen-Meshes für den Renderer (Zylinder, Keil, abgefaster Quader, Kegel, Lichtkegel).
#pragma once

#include "core/math.h"

#include <raylib.h>

namespace milly {

// Zylinder entlang Y (Durchmesser 1, Höhe 1): weiche Mantel-Normalen, scharfe Deckel.
Mesh erzeugeZylinder(int seiten);

// Keil (Dreiecksprisma): Boden y=-0.5, Rückwand z=+0.5, Schräge von (y=-0.5, z=-0.5) nach (y=+0.5, z=+0.5).
Mesh erzeugeKeil();

// Abgefaster Quader [-0.5, 0.5]^3 mit Fase f: 6 Hauptflächen, 12 Kanten-Fasen, 8 Ecken-Dreiecke.
Mesh erzeugeFase(float f);

// Geschlossener Kegel oder Kegelstumpf entlang Y im Einheitsraum [-0.5 .. +0.5]^3.
Mesh erzeugeKegelForm(int seiten, float obenRadius);

// Offener Kegelstumpf entlang +Z (z = 0 bis z = 1) für volumetrische Lichtkegel.
Mesh erzeugeKegel(int seiten);

} // namespace milly
