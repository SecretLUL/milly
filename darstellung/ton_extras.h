// Erweiterungspunkte fuer prozedurale Klänge & Ereignis-Audio (Mega-Update v9).
// Jeder Track besitzt seine eigene .cpp-Datei (ton_ausruestung.cpp, ton_events.cpp, ton_koop_ping.cpp),
// sodass ton.cpp und haupt.cpp konfliktfrei bleiben.
#pragma once

#include "darstellung/ton.h"
#include "kern/ereignis.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace milly {

// --- Gemeinsame Bausteine der Klang-Synthese (Refactoring Phase 3: vorher je eine Kopie in den Klang-Dateien) ---
// LCG-Rauschgenerator mit Werten in -1..1. Jede Klangstelle behält ihre eigene Saat, damit alles gleich klingt.
struct LcgRauschen {
    std::uint32_t z = 1u;
    explicit LcgRauschen(std::uint32_t saat) : z(saat ? saat : 1u) {}
    double naechstes() {
        z = z * 1664525u + 1013904223u;
        return static_cast<double>(z >> 8) / 8388608.0 - 1.0;
    }
    // Dieselbe Folge in float gerechnet (für die Klänge, die schon immer in float gemischt wurden).
    float naechstesF() {
        z = z * 1664525u + 1013904223u;
        return (static_cast<float>(z >> 8) / 8388608.0f) - 1.0f;
    }
};

// Skaliert die Probe so, dass ihr lautester Wert `zielSpitze` erreicht.
inline void normalisiere(std::vector<float>& daten, float zielSpitze) {
    float spitze = 0.0f;
    for (float v : daten) spitze = std::max(spitze, std::fabs(v));
    if (spitze > 1.0e-5f) {
        const float f = zielSpitze / spitze;
        for (float& v : daten) v *= f;
    }
}

// Lautstärke-Hüllkurve: `ein` Sekunden einblenden, die letzten `aus` Sekunden von `dauer` ausblenden.
inline double einAus(double t, double dauer, double ein, double aus) {
    const double a = (ein > 0.0 && t < ein) ? (t / ein) : 1.0;
    const double b = (aus > 0.0 && (dauer - t) < aus) ? std::max(0.0, (dauer - t) / aus) : 1.0;
    return a * b;
}


class Welt;

inline constexpr int TON_EXTRA_RATE = 44100;

struct TonPcm {
    int kanaele = 1;
    std::vector<float> daten; // 44100 Hz Float-Samples (-1..1)
};

struct TonEreignisKontext {
    Ton& ton;
    const Welt& welt;
    Vec3 hoererOrt;
    int eigenerPlatz = -1;
    bool (*istVerdeckt)(const Welt&, Vec3, Vec3) = nullptr;
    float (*zufallTonhoehe)(void* nutzer, float breite) = nullptr;
    void* zufallNutzer = nullptr;

    bool verdeckt(Vec3 ort) const { return istVerdeckt ? istVerdeckt(welt, hoererOrt, ort) : false; }
    float tonhoehe(float breite) const { return zufallTonhoehe ? zufallTonhoehe(zufallNutzer, breite) : 1.0f; }
};

// --- Prozedurale Klangsynthese (von ton.cpp::erzeugeKlang() aufgerufen) ---
bool erzeugeTrackKlangAusruestung(Klang klang, TonPcm& aus);
bool erzeugeTrackKlangEvents(Klang klang, TonPcm& aus);
bool erzeugeTrackKlangKoopPing(Klang klang, TonPcm& aus);
// Grundgerüst 29.11.2026: neue Feld-Ausrüstungen & Killserien (je Gruppe in ihrer szene-Datei)
bool erzeugeTrackKlangFeldNeu(Klang klang, TonPcm& aus);
bool erzeugeTrackKlangKsLuftschlag(Klang klang, TonPcm& aus);
bool erzeugeTrackKlangKsGeschuetz(Klang klang, TonPcm& aus);
bool erzeugeTrackKlangKsJuggernaut(Klang klang, TonPcm& aus);

struct VexStimmeTaktSperre {
    bool hatStimme = false;
    std::uint64_t letzterStimmeTakt = 0;
    bool hatModul = false;
    std::uint64_t letzterModulTakt = 0;
};

struct VexStimmeTreffer {
    Klang klang = Klang::BossVexLandung;
    int linie = 0;            // 1..10 (passend zu AnzeigeZusatz::vexUntertitelLinie)
    float verzoegerung = 0.0f;
    float dauer = 0.0f;       // echte WAV-Clip-Länge + Nachlese-/Ausblend-Puffer
};

// Entscheidet zentral für Ton & HUD-Untertitel, ob Kommandant VEX bei diesem Ereignis spricht.
bool pruefeVexStimme(const Ereignis& e, const Welt& welt, VexStimmeTaktSperre& sperre, VexStimmeTreffer& aus);

// --- Ereignis-Auswertung (von spieleEreignisse() in darstellung/haupt_ton.cpp aufgerufen) ---
bool spieleTrackEreignisAusruestung(const Ereignis& e, const TonEreignisKontext& ctx);
bool spieleTrackEreignisEvents(const Ereignis& e, const TonEreignisKontext& ctx);
bool spieleTrackEreignisKoopPing(const Ereignis& e, const TonEreignisKontext& ctx);
// Grundgerüst 29.11.2026: neue Feld-Ausrüstungen & Killserien (je Gruppe in ihrer szene-Datei)
bool spieleTrackEreignisFeldNeu(const Ereignis& e, const TonEreignisKontext& ctx);
bool spieleTrackEreignisKsLuftschlag(const Ereignis& e, const TonEreignisKontext& ctx);
bool spieleTrackEreignisKsGeschuetz(const Ereignis& e, const TonEreignisKontext& ctx);
bool spieleTrackEreignisKsJuggernaut(const Ereignis& e, const TonEreignisKontext& ctx);

} // namespace milly
