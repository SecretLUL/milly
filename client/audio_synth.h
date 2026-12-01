// Prozedurale Klang-Synthese & Schuss-Formung ohne miniaudio-Abhängigkeit (aus client/audio.cpp ausgelagert).
#pragma once

#include "client/audio.h"

#include <cstddef>
#include <vector>

namespace milly {

inline constexpr int TON_RATE = 48000;

// Ein Klang als fertige Zahlenreihe im Speicher.
struct Aufnahme {
    std::vector<float> daten;
    int kanaele = 1;
    std::size_t laenge() const { return daten.size() / static_cast<std::size_t>(kanaele); }
};

Aufnahme erzeugeKlang(Klang klang);
Aufnahme daempfe(const Aufnahme& schuss);
Aufnahme vertiefeLmg(const Aufnahme& schuss);
Aufnahme formeDmr(const Aufnahme& schuss);
Aufnahme formeVal(const Aufnahme& schuss);
Aufnahme formeSchussVariante(const Aufnahme& schuss, double faktor, double maxDauer, float druckFreq, float druckStark,
                             float knackFreq, float knackStark, float drive);
void verstaerkeKopfschussKill(Aufnahme& a);

} // namespace milly
