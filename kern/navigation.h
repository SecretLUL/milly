// Laufwege der Gegner (ab M3). Aus den Quadern der Map wird einmal beim Laden
// eine „Lauffläche“ berechnet: alle Stellen, an denen ein Gegner stehen und
// gehen kann, auch auf Treppen, Rampen und Laufstegen. Darauf finden Gegner
// Wege und weichen einander aus.
//
// Dahinter steckt die Bibliothek Recast/Detour. Nur diese Datei und
// navigation.cpp kennen sie; der Rest des Kerns nicht.
#pragma once

#include "kern/karte.h"
#include "kern/mathe.h"
#include "kern/zufall.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace milly {

// Maße der Gegner für die Lauffläche.
struct NavMasse {
    float radius = 0.35f;     // so viel Abstand halten Gegner zu Wänden
    float hoehe = 1.8f;       // so viel Platz brauchen sie nach oben
    // So hohe Kanten steigen sie einfach hoch. Muss deutlich über der Stufenhöhe (25 cm)
    // liegen: Recast sperrt sonst Stellen, an denen es eine Stufe hinauf- und eine
    // hinuntergeht (zusammen 50 cm), als „zu steil“.
    float stufe = 0.6f;
    float neigungGrad = 46.0f; // steilere Flächen sind nicht begehbar
    // Klettern über Kanten und auf Container (Off-Mesh-Verbindungen für kletterfähige Gegner).
    bool kletternAktiv = true;
    float kletterMinHoehe = 0.55f; // darunter reicht normales Hochsteigen
    float kletterMaxHoehe = 2.85f; // deckt Container (2,6 m), Mulden, Kisten & Kioske ab, aber keine 3-m-Zäune/Wände
};

class Navigation {
public:
    Navigation();
    ~Navigation();
    Navigation(const Navigation&) = delete;
    Navigation& operator=(const Navigation&) = delete;

    // Berechnet die Lauffläche aus den Quadern der Map. false bei einem Fehler
    // (z. B. eine Map ohne begehbare Fläche); dann steht in *fehler, was fehlt.
    // aufgaenge: Treppen, zu denen es eine zweite gibt. Jeder Läufer meidet eine der beiden Seiten
    // (abwechselnd verteilt), solange der Umweg nicht zu groß wird. So verteilen sie sich auf beide.
    // gebaeude: Grundrisse der Gebäude. Läufer, die Gebäude meiden (der Sniper), betreten sie nicht.
    bool baue(const std::vector<Block>& bloecke, const NavMasse& masse = {}, std::string* fehler = nullptr,
              const std::vector<Aufgang>& aufgaenge = {}, const std::vector<Gebaeude>& gebaeude = {});
    bool bereit() const;
    // Sperrt alle Flächenstücke, die von `saat` aus nicht zu Fuß erreichbar sind
    // (z. B. Mauerkronen und Dächer ohne Treppe). Liefert die Zahl der übrigen Stücke.
    int entferneInseln(Vec3 saat);
    // Zahl der Flächenstücke (für Tests und die Debug-Anzeige).
    int flaechen() const;
    // Zahl der erzeugten Kletter- und Übersteig-Verbindungen (für Tests und Diagnose).
    int kletterLinks() const;

    // Nächster Punkt auf der Lauffläche, höchstens `weite` Meter waagerecht und
    // 2 m senkrecht entfernt. Leer, wenn dort keine Lauffläche ist.
    // mitKlettern: berücksichtigt auch Flächen, die nur per Klettern erreichbar sind (z. B. einzelne Container).
    // meideGebaeude: ignoriert Flächenstücke innerhalb von Gebäuden (z. B. für Sniper & Kommandant VEX).
    std::optional<Vec3> naechsterPunkt(Vec3 ort, float weite = 2.0f, bool mitKlettern = false,
                                       bool meideGebaeude = false) const;
    // Weg als Liste von Eckpunkten (Start bis Ziel). Leer, wenn es keinen gibt.
    // meideGebaeude: nur Wege, die durch kein Gebäude führen (so läuft der Sniper).
    // mitKlettern: erlaubt Kletter-Verbindungen über Kanten und auf Container.
    std::vector<Vec3> weg(Vec3 von, Vec3 nach, bool meideGebaeude = false, bool mitKlettern = false) const;
    // Länge des Wegs in Metern, -1 wenn es keinen gibt.
    float wegLaenge(Vec3 von, Vec3 nach) const;
    // Zufälliger, von `mitte` aus erreichbarer Punkt im Umkreis.
    std::optional<Vec3> zufallsPunkt(Vec3 mitte, float radius, Zufall& zufall) const;
    // Zufälliger begehbarer Punkt irgendwo auf der gesamten Map (z. B. wenn der Spieler nicht erreichbar ist).
    std::optional<Vec3> zufallsPunktAufKarte(Zufall& zufall, bool meideGebaeude = false) const;
    // Kann man auf der Lauffläche geradeaus von a nach b gehen (ohne Wand dazwischen)?
    bool geradeFrei(Vec3 a, Vec3 b) const;

    // --- Läufer: Gegner, die sich auf der Lauffläche bewegen und einander ausweichen ---
    // Liefert eine Nummer (ab 0) oder -1, wenn kein Platz mehr ist.
    // meideGebaeude: Der Läufer betritt kein Gebäude der Map (der Sniper).
    // kannKlettern: Der Läufer darf Kletter-Verbindungen über Kanten und auf Container nutzen.
    int neuerLaeufer(Vec3 ort, float tempo, bool meideGebaeude = false, bool kannKlettern = false);
    void entferneLaeufer(int nummer);
    // Neues Ziel. Liegt es neben der Lauffläche, gilt der nächste Punkt darauf.
    bool setzeZiel(int nummer, Vec3 ziel);
    // Stehen bleiben (Ziel vergessen).
    void halteAn(int nummer);
    void setzeTempo(int nummer, float tempo);
    // Stellt den Läufer ohne Weg an einen Ort (z. B. nach dem Erscheinen).
    void versetze(int nummer, Vec3 ort);
    // Rechnet alle Läufer einen Takt weiter.
    void schritt(float dt);
    Vec3 ort(int nummer) const;
    Vec3 tempo(int nummer) const;
    // Klettert der Läufer gerade über eine Kante oder auf/von einem Container?
    bool klettert(int nummer) const;
    // Fortschritt des laufenden Klettervorgangs (0..1; 0 wenn er nicht klettert).
    float kletterFortschritt(int nummer) const;
    // Blickrichtung (Gier, Bogenmaß) während des Kletterns (zur Wand/Kletterrichtung).
    float kletterRichtung(int nummer) const;
    // true beim Hochklettern oder Übersteigen, false beim Herunterklettern/Abspringen.
    bool klettertHoch(int nummer) const;
    // Hat der Läufer ein Ziel und ist noch unterwegs? Wer nah am Ziel im Gedränge nicht mehr
    // weiterkommt, gilt als angekommen (sonst warten mehrere mit demselben Ziel ewig aufeinander).
    bool unterwegs(int nummer) const;
    // Steht der Läufer an einer engen Stelle (auf einer Treppe, in einer Tür, in einem schmalen Gang)
    // oder ist er gerade erst aus einer herausgekommen? Wer dort stehen bleibt, versperrt den anderen den Weg.
    bool istEng(int nummer) const;
    // Ist ein anderer Läufer im Umkreis (Meter, etwa auf gleicher Höhe), der gerade irgendwohin laufen will?
    bool andereWollenVorbei(int nummer, float umkreis) const;
    // So lange (Sekunden) kommt der Läufer nicht voran, obwohl er ein Ziel hat.
    float stauZeit(int nummer) const;
    // Welche Treppen-Seite der Läufer meidet (1 oder 2). Für Tests.
    int gemiedeneSeite(int nummer) const;
    // Ein Hindernis, das Läufer umgehen (der Spieler). Wird pro Takt gesetzt.
    void setzeHindernis(Vec3 ort, Vec3 tempo, bool aktiv);
    // Koop: bis zu 4 Spieler-Hindernisse (Platz 0..3). Platz 0 entspricht setzeHindernis.
    void setzeHindernisAnPlatz(int platz, Vec3 ort, Vec3 tempo, bool aktiv);

    // Fasst Orte und Tempo aller Läufer zusammen (für den Vergleich zweier Läufe).
    std::uint64_t pruefsumme() const;

private:
    struct Innen;
    std::unique_ptr<Innen> innen_;
};

} // namespace milly
