// Die 3D-Szene hinter dem Hauptmenü und der Koop-Lobby (M5d, Schritt 14.4 und 14.6).
//
// Sie steht in der Werkstatt der Werkbank (PLAN.md, M5d, Klärung 6): Auf dem Tisch liegt das echte, aktuelle
// Loadout, rechts ist ein offenes Tor mit Blick auf das Gelände, und in der Koop-Lobby stehen die verbundenen
// Spieler vor diesem Tor. Die Kamera fährt weich zwischen vier Ansichten; die Ansicht „Werkbank“ ist genau die
// Kamera der Werkbank, deshalb geht die Fahrt nahtlos in die Werkbank über.
#pragma once

#include "darstellung/szenenbild.h"

#include <array>

namespace milly {

enum class MenueAnsicht {
    Tisch,    // Hauptmenü: Die Kamera schwebt über dem Loadout auf dem Tisch
    Tor,      // „Spielen“ und „Koop“: Blick durch das offene Tor aufs Gelände
    Werkbank, // genau die Kamera der Werkbank; die Waffe schwebt wie dort
    Lobby,    // Koop-Lobby: die Spieler stehen vor dem Tor
    Profil,   // Spieler-Profil: die eigene Figur steht vor dem Tor, rechts im Bild (links liegt die Profil-Seite)
};

struct MenueSzeneDaten;
class MenueKamera;
// Baut das Bild der Menü-Szene. stimmung: Licht und Himmel dazu (später Nachmittag; auf dem Weg zur Werkbank
// geht es weich in das Licht der Werkbank über).
void baueMenueBild(const MenueSzeneDaten& daten, MenueKamera& kamera, Szenenbild& bild, Stimmung* stimmung);

// Die Kamerafahrt zwischen den Ansichten. Läuft mit der echten Zeit (Menüs stehen in keiner Aufnahme).
class MenueKamera {
public:
    // Fährt von dort, wo die Kamera gerade ist, zur Ansicht (auch mitten in einer anderen Fahrt).
    // dauer > 0 bestimmt die Fahrtdauer in Sekunden (Standard: 0,75 s; Werkbank-Taktik-Tisch: ~0,35 s).
    void fahreZu(MenueAnsicht ziel, float dauer = 0.75f);
    // Ohne Fahrt: Die Kamera steht sofort dort.
    void springeZu(MenueAnsicht ziel);
    void schritt(float sekunden);
    MenueAnsicht ziel() const { return ziel_; }
    bool angekommen() const { return anteil_ >= 1.0f; }
    float anteil() const { return anteil_; } // 0 = am Start der Fahrt, 1 = angekommen

private:
    friend void baueMenueBild(const MenueSzeneDaten&, MenueKamera&, Szenenbild&, Stimmung*);
    MenueAnsicht ziel_ = MenueAnsicht::Tisch;
    float anteil_ = 1.0f;       // 0 = am Start der Fahrt, 1 = angekommen
    float dauer_ = 0.75f;       // Dauer der laufenden Fahrt in Sekunden
    bool hatStart_ = false;     // start_ und startWerkbank_ sind gültig
    KameraDaten start_;         // wo die Fahrt begann
    float startWerkbank_ = 0.0f;
    KameraDaten jetzt_;         // wo die Kamera im letzten Bild war
    float jetztWerkbank_ = 0.0f; // 0 = die Waffe liegt auf dem Tisch, 1 = sie schwebt wie in der Werkbank
    bool hatJetzt_ = false;
    bool gesprungen_ = false;       // seit dem Sprung wurde noch kein Bild gebaut
    bool startAusAnsicht_ = false;  // start_ muss erst aus startAnsicht_ berechnet werden
    MenueAnsicht startAnsicht_ = MenueAnsicht::Tisch;
};

struct MenueSzeneDaten {
    const Welt* welt = nullptr;            // das Gelände, das man durch das Tor sieht
    const WeltZustand* zustand = nullptr;
    const Einstellungen* einstellungen = nullptr;
    const Werte* werte = nullptr;
    const Loadout* loadout = nullptr;      // liegt auf dem Tisch
    float seitenverhaeltnis = 16.0f / 9.0f;
    double zeit = 0.0;                     // Sekunden seit dem Start (für das ruhige Schweben)
    // Wohin die Fahrt zur Werkbank führt: Ansicht und Waffe, die die Werkbank danach zeigt.
    WerkbankAnsicht werkbankAnsicht;
    WaffenKlasse werkbankWaffe = WaffenKlasse::Sturmgewehr;
    // Koop-Lobby: wer auf welchem Platz steht (nur in der Ansicht „Lobby“ zu sehen).
    struct LobbyPlatz {
        bool belegt = false;
        Loadout loadout;
        Aussehen aussehen; // Spieler-Profil: Skin und Accessoires dieses Spielers
    };
    std::array<LobbyPlatz, MAX_KOOP_SPIELER> lobby{};
    // Spieler-Profil: die eigene Figur für die Vorschau der Profil-Seite (Ansicht „Profil“).
    bool profilFigur = false;
    Aussehen profilAussehen;
    float profilDrehung = 0.0f; // mit der Maus gedreht
    bool profilNah = false;     // Kamera näher an der Figur (Reiter Skin und Accessoires)
};

// Wo die Figur eines Lobby-Platzes steht (Punkt zwischen den Füßen) und wie hoch ihr Kopf ist: für die Namensschilder.
Vec3 lobbyFigurOrt(int platz);
inline constexpr float LOBBY_FIGUR_HOEHE = 1.86f;

// Fürs Protokoll der Testbilder: aus wie vielen Teilen das Loadout auf dem Tisch im letzten Bild bestand.
struct MenueSzeneZahlen {
    int primaer = 0, pistole = 0, granaten = 0, platten = 0, figuren = 0, gelaende = 0;
};
MenueSzeneZahlen letzteMenueSzeneZahlen();

} // namespace milly
