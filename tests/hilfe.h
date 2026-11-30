// Gemeinsame Helfer für die Tests der Szene „spiel“.
#pragma once

#include "kern/eingabe.h"
#include "kern/karte.h"
#include "kern/spiel.h"
#include "kern/takt.h"
#include "kern/werte.h"

#include <cmath>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>

namespace testhilfe {

using namespace milly;

// Ordner mit den echten Werte-Dateien des Projekts. Die Tests rechnen mit den
// Werten, die auch das Spiel benutzt.
inline std::string werteOrdner() {
    return std::string(MILLY_QUELLORDNER) + "/werte";
}

inline std::string liesDatei(const std::string& name) {
    std::ifstream ein(werteOrdner() + "/" + name, std::ios::binary);
    std::ostringstream inhalt;
    inhalt << ein.rdbuf();
    return inhalt.str();
}

inline std::shared_ptr<const Werte> ladeTestWerte() {
    std::string fehler;
    const auto werte = ladeWerte(werteOrdner(), &fehler);
    if (!werte) throw std::runtime_error("Werte nicht lesbar: " + fehler);
    return std::make_shared<const Werte>(*werte);
}

// Wie ladeTestWerte, aber mit einer festen Zahl von Soldaten.
inline std::shared_ptr<const Werte> werteMitSoldaten(int anzahl) {
    Werte werte = *ladeTestWerte();
    werte.soldat.anzahl = anzahl;
    return std::make_shared<const Werte>(werte);
}

inline Block wand(Vec3 mitte, Vec3 groesse) {
    Block b;
    b.mitte = mitte;
    b.groesse = groesse;
    return b;
}

// Lässt das Spiel einige Takte mit denselben Tasten und demselben Blick laufen.
inline void laufe(Spiel& spiel, std::uint32_t tasten, int takte, float gier = 0.0f, float neigung = 0.0f) {
    for (int i = 0; i < takte; ++i) spiel.schritt({tasten, gier, neigung});
}

inline int sekunden(float s) {
    return static_cast<int>(std::ceil(s * TAKTE_PRO_SEKUNDE));
}

inline float tempoFlach(const Spiel& spiel) {
    const Vec3 t = spiel.zustand().spieler.bewegt; // das tatsächliche Tempo
    return std::sqrt(t.x * t.x + t.z * t.z);
}

inline int zaehle(const Spiel& spiel, EreignisArt art) {
    int anzahl = 0;
    for (const Ereignis& e : spiel.ereignisse()) anzahl += e.art == art ? 1 : 0;
    return anzahl;
}

// Blickwinkel, um vom Auge des Spielers genau auf einen Punkt zu zielen.
struct Blick {
    float gier = 0.0f, neigung = 0.0f;
};
inline Blick zieleAuf(const Spiel& spiel, Vec3 punkt) {
    const SpielerZustand& s = spiel.zustand().spieler;
    const Vec3 auge = s.ort + Vec3{0.0f, s.augenhoehe, 0.0f};
    const Vec3 d = punkt - auge;
    return {std::atan2(d.x, d.z), std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z))};
}

// Ein Loadout, in dem diese Waffe mit diesem Bau steckt, und zwar dort, wo sie auch im Spiel steckt:
// Primärwaffen im ersten Platz, Pistole und Spezialwaffen im zweiten. (Bis zum 24.11.2026 durfte für die
// Tests auch die Pistole im ersten Platz stecken. Seit es den dritten Waffenplatz gibt, räumt das Spiel
// so ein Loadout auf und gibt dem Spieler stattdessen das Sturmgewehr; die Tests hätten dann das falsche
// Gewehr gemessen.)
inline Loadout loadoutMitWaffe(WaffenKlasse klasse, const Bau& bau = {}) {
    Loadout l;
    if (istPrimaer(klasse)) {
        l.primaer = klasse;
    } else {
        l.sekundaer = klasse;
    }
    l.bauVon(klasse) = bau;
    return l;
}

// Nimmt diese Waffe in die Hand (Taste 2, falls sie im zweiten Platz steckt) und wartet, bis sie schussbereit
// ist. Liefert false, wenn der Spieler sie danach nicht in der Hand hat; die Tests prüfen das mit REQUIRE,
// damit keine Messung unbemerkt an einer anderen Waffe gemacht wird.
inline bool nimmInDieHand(Spiel& spiel, WaffenKlasse klasse) {
    if (spiel.waffe().klasse != klasse) {
        spiel.schritt({TASTE_WAFFE_2, 0.0f, 0.0f});
        for (int i = 0; i < 600 && spiel.zustand().spieler.wechselAnteil > 0.0f; ++i) spiel.schritt({0, 0.0f, 0.0f});
    }
    return spiel.waffe().klasse == klasse && spiel.zustand().waffe.klasse == static_cast<int>(klasse) &&
           spiel.zustand().spieler.wechselAnteil <= 0.0f;
}

} // namespace testhilfe
