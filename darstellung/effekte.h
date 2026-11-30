// Effekte (M5a): Einschusslöcher, Staub, Brocken, Funken, Splitter, Hülsen und Treffer auf Gegnern.
//
// Reiner Schmuck der Darstellung: Der Spielkern meldet nur Ereignisse (Einschlag mit Fläche und
// Flugrichtung, Schuss, Pumpen); alles Weitere entsteht hier. Ein Effekt kann den Spielablauf
// deshalb nie verändern, und der Server (M6) rechnet davon nichts.
//
// Abspielen bleibt pixelgleich (PLAN.md, „Festlegungen für M5“): Neue Effekte entstehen nur nach
// jedem Takt aus dessen Ereignissen, mit einer eigenen Zufallsfolge (getrennt von der des Spielkerns).
// Wo ein Teilchen gerade ist, wird beim Zeichnen aus seiner Startzeit ausgerechnet (geschlossene
// Formel, ohne Uhr und ohne Bildrate). Dasselbe Bild zum selben Takt sieht deshalb immer gleich aus,
// egal ob in Echtzeit oder im Schnelldurchlauf gespielt wurde.
#pragma once

#include "darstellung/ton.h"
#include "darstellung/zeichner_typen.h"
#include "kern/karte.h"
#include "kern/mathe.h"

#include <cstdint>
#include <vector>

namespace milly {

class Welt;
struct Einstellungen;
struct Ereignis;

// Startwerte (Regel 4, PLAN.md „Festlegungen für M5“, Mengen).
inline constexpr int EFFEKT_MAX_LOECHER = 300;   // so viele Einschusslöcher gleichzeitig; die ältesten verblassen
inline constexpr float HUELSE_LIEGT = 8.0f;      // so lange bleiben Hülsen liegen (Sekunden)
inline constexpr int EFFEKT_MAX_HUELSEN = 160;
inline constexpr int EFFEKT_MAX_TEILCHEN = 2000;
inline constexpr float MAGAZIN_LIEGT = 15.0f;    // so lange bleiben leere Magazine liegen (M5a)
inline constexpr int EFFEKT_MAX_MAGAZINE = 24;
// M5a, Schritt 5: weiche Teilchen (Feuer, Rauch, Staub) und Brandflecken.
inline constexpr int EFFEKT_MAX_FEUER = 1500;    // kurzlebig: Feuer, Staub, Rauchfahnen
inline constexpr int EFFEKT_MAX_RAUCH = 400;     // langlebiger Rauch (eigene Grenze, damit Funken ihn nicht verdrängen)
inline constexpr float BRANDFLECK_LIEGT = 45.0f; // so lange bleibt ein Brandfleck am Boden (Sekunden)
inline constexpr int EFFEKT_MAX_BRANDFLECKEN = 24;
inline constexpr float NACHBRENNEN = 3.0f;       // so lange brennt ein Körper nach, wenn der Gegner brennend starb
// M5e (Ammar, 24.11.2026: „etwas mehr Gore“): Blutflecken an Boden und Wand bleiben so lange liegen wie die Körper.
inline constexpr float BLUT_LIEGT = 30.0f;
inline constexpr int EFFEKT_MAX_BLUTFLECKEN = 260;
inline constexpr float XP_KETTE = 2.0f;          // M5a, Schritt 6: so lange zählt die XP-Liste unter dem Fadenkreuz zusammen

// Ein Klang, den ein Effekt auslöst (Hülse fällt auf den Boden, Kugel trifft Metall).
struct EffektKlang {
    Klang klang = Klang::MetallKlang;
    Vec3 ort;
    float lautstaerke = 1.0f;
    float tonhoehe = 1.0f;
    float verzoegerung = 0.0f; // Sekunden nach dem Beginn des Takts
};

// Woraus eine Fläche ist: bestimmt Loch, Teilchen und Klang.
enum class Flaeche : std::uint8_t { Beton, Metall, Holz, Ziel };
Flaeche flaecheVon(BlockArt art);

class Effekte {
public:
    // Alles weg (neue Runde, neue Szene). saat: Anfang der eigenen Zufallsfolge.
    void zuruecksetzen(std::uint64_t saat);

    // Nach jedem Takt aufrufen (auch ohne Ton und ohne Bild): macht aus den Ereignissen des Takts
    // neue Effekte und räumt abgelaufene weg. eigenerPlatz >= 0 im Koop (sonst -1 im Solo).
    void verarbeite(const Welt& welt, const Einstellungen& einstellungen, float seitenverhaeltnis, int eigenerPlatz = -1);

    // Klänge, die im zuletzt verarbeiteten Takt entstanden sind.
    const std::vector<EffektKlang>& klaenge() const { return klaenge_; }

    // Hängt alle sichtbaren Effekte als Quader an. zeit: Sekunden seit Beginn der Runde
    // (Takt mal Taktdauer, zwischen zwei Takten weich aufgefüllt).
    // fliegendeHuelsen = false: Hülsen vor ihrem ersten Aufprall weglassen. Gilt, solange man durch
    // ein Zielfernrohr schaut: Die Welt ist dann vergrößert, und eine Hülse direkt vor dem Auge
    // würde riesig durchs Bild fliegen (durch eine echte Optik sieht man sie nicht).
    void zeichne(double zeit, std::vector<Instanz>& instanzen, bool fliegendeHuelsen = true) const;
    // Weiche Teilchen (M5a, Schritt 5): Feuer, Rauch, Staub, Brandflecken.
    // durchOptik: Rauch aus dem eigenen Lauf weglassen (wie fliegende Hülsen). waermebild: nur, was leuchtet.
    void zeichneWeich(double zeit, std::vector<WeichesTeilchen>& weich, bool durchOptik, bool waermebild) const;

    // Kamera-Wackeln nach Explosionen (M5a, Schritt 5), in Bogenmaß, je nach Entfernung beim Knall.
    // Nur fürs Bild: Wohin du zielst, ändert sich nicht. Hängt nur von der Zeit ab (geschlossene Formel).
    void wackeln(double zeit, float* gier, float* neigung, float* rolle) const;
    // Rucke (M5a, Schritt 6): bei einem Kopfschuss-Kill und wenn du getroffen wirst. Nur Kippen (Rolle, Bogenmaß)
    // und Sichtfeld (Faktor um 1): Die Bildmitte bleibt dort, wohin du zielst.
    void ruck(double zeit, float* rolle, float* sichtfeldFaktor) const;
    // Kurze Lichtblitze von Mündungsfeuer und Explosionen (M5b, Entscheidung 10): füllt bis zu MAX_LICHTER
    // der stärksten aktiven Lichter in ziel (rein deterministisch aus der Taktzeit).
    void lichter(double zeit, BildEffekte& ziel, Vec3 kameraOrt) const;

    // Für die Anzeige (M5a, Schritt 6), pro Takt aus dem Zustand gerechnet:
    // XP der laufenden Kette (zählt zusammen, solange höchstens XP_KETTE Sekunden zwischen zwei Einträgen liegen)
    // und wann zuletzt etwas dazukam; wann zuletzt eine Platte zerbrochen ist.
    int xpKette() const { return xpKette_; }
    double xpKetteZuletzt() const { return xpKetteZuletzt_; }
    double plattenBruch() const { return plattenBruch_; }

    int loecher() const { return static_cast<int>(loecher_.size()); }
    int teilchen() const { return static_cast<int>(teilchen_.size()); }
    int huelsen() const { return static_cast<int>(huelsen_.size()); }
    int magazine() const { return static_cast<int>(magazine_.size()); }
    int schwaden() const { return static_cast<int>(feuer_.size() + rauch_.size()); }
    int brandflecken() const { return static_cast<int>(flecken_.size()); }

    struct Loch {
        double start = 0.0, weg = -1.0; // weg >= 0: verblasst ab dieser Zeit
        Mat4 basis;                     // Ort auf der Fläche und Lage (z = Normale), ohne Größe
        float groesse = 0.05f, kern = 0.4f, drehung = 0.0f;
        float ring[3] = {0, 0, 0}, mitte[3] = {0, 0, 0}; // lineare Farben
    };
    struct Teilchen {
        double start = 0.0;
        float dauer = 0.5f;
        Vec3 ort, tempo;
        float bremse = 0.0f;   // Luftwiderstand (1/s)
        float schwere = 9.81f; // nach unten (negativ: steigt auf)
        float bodenY = -1.0e6f;
        Vec3 form{0.02f, 0.02f, 0.02f};
        float farbe[3] = {1, 1, 1};
        InstanzArt art = InstanzArt::Normal;
        std::uint8_t verlauf = 0; // 0 Brocken (schrumpft am Ende), 1 Staub (wächst, dann weg), 2 Funke (Strich), 3 Blitz
        float dreh = 0.0f, drehTempo = 0.0f;
    };
    struct Huelse {
        double start = 0.0;
        int typ = 0;            // 0 Gewehr, 1 Pistole und MP (9 mm), 2 Schrot, 3 Sniper
        Vec3 p[4], v[3];        // Ort zu Beginn jedes Abschnitts (Flug, Aufprall 1, Aufprall 2, liegt) und Tempo danach
        float t[4] = {0, 0, 0, 0};
        bool landet = false;
        float gier = 0.0f, gierTempo = 0.0f, rollTempo = 0.0f;
        float tonhoehe = 1.0f;  // Klang beim Aufprall
    };

    // Ein leeres Magazin, das beim Nachladen herausfällt (M5a): fällt, prallt einmal auf und bleibt liegen.
    struct Magazin {
        double start = 0.0;
        int typ = 0;           // 0 Gewehr, 1 MP, 2 Pistole, 3 Sniper
        Vec3 p0, v0;           // Start
        float tLande = 0.0f;   // erster Aufprall
        Vec3 p1, v1;           // danach (ein kleiner Hüpfer)
        float tLiegt = 0.0f;   // ab hier liegt es
        Vec3 p2;
        bool landet = false;
        float gier = 0.0f, kippTempo = 0.0f;
    };

    // Ein weiches Teilchen der Effekte (M5a, Schritt 5): Feuer, Rauch, Staub, Brandfleck.
    // Wo es ist und wie groß, folgt aus der Zeit seit dem Start (geschlossene Formel, wie bei den Teilchen).
    struct Schwaden {
        double start = 0.0;
        float dauer = 1.0f;
        Vec3 ort, tempo;
        float bremse = 0.0f;       // Luftwiderstand (1/s)
        float auftrieb = 0.0f;     // nach oben (m/s²); negativ: fällt
        float bodenY = -1.0e6f;
        float r0 = 0.1f, r1 = 0.3f; // Radius am Anfang und am Ende
        float wachsen = 2.0f;      // wie schnell r0 -> r1 geht (größer: schneller am Anfang)
        Vec3 form{1.0f, 1.0f, 1.0f}; // Streckung (z. B. Flammen höher als breit)
        float farbe0[3] = {1, 1, 1}, farbe1[3] = {1, 1, 1}; // linear, am Anfang und am Ende
        float farbWechsel = 1.0f;  // wie schnell farbe0 -> farbe1 geht (1 = gleichmäßig)
        float deckung = 1.0f;      // wie dicht durch die Mitte (1 = 63 % verdeckt, 3 = 95 %)
        float leuchten0 = 0.0f, leuchten1 = 0.0f;
        float aufhellen = 0.0f;    // Feuer: hellt nur auf
        float rauschen = 0.5f;
        float saat = 0.0f;
        float einblenden = 0.04f;  // Anteil der Lebenszeit am Anfang, in dem es dichter wird
        float ausblenden = 0.5f;   // ... am Ende, in dem es dünner wird
        float dreh = 0.0f, drehTempo = 0.0f; // um die Hochachse
        bool ausDemLauf = false;   // Rauch aus dem eigenen Lauf: durchs Zielfernrohr nicht zeichnen
    };

    // Ein Blutfleck auf dem Boden oder an einer Wand (M5e): flach, eckig, wird beim Trocknen dunkler.
    struct Blutfleck {
        double start = 0.0;     // kann etwas in der Zukunft liegen (der Spritzer ist noch unterwegs)
        Mat4 basis;             // Ort auf der Fläche und Lage (z = Normale), ohne Größe
        float breite = 0.1f, laenge = 0.1f; // in der Fläche
        float drehung = 0.0f;
        float hoehe = 0.002f;   // Abstand zur Fläche (jeder Fleck etwas anders, damit nichts flimmert)
        float wachsen = 0.08f;  // Sekunden, bis er ganz da ist
        bool stern = true;      // aus zwei verdrehten Rechtecken (false: ein einzelner Tropfen)
    };

    // Ein Ruck (M5a, Schritt 6): kurzes Kippen und ein Stoß im Sichtfeld.
    struct Ruck {
        double start = 0.0;
        float dauer = 0.25f;
        float rolle = 0.0f;     // Bogenmaß, größter Ausschlag
        float sichtfeld = 0.0f; // Anteil, z. B. -0,05 = 5 % enger (heranzoomen)
    };

    // Ein Kamera-Stoß nach einer Explosion (M5a, Schritt 5).
    struct Stoss {
        double start = 0.0;
        float staerke = 0.0f; // 0..1, je nach Entfernung
        float phase[3] = {0, 0, 0};
    };

    // Ein kurzer Lichtblitz (M5b, Entscheidung 10: Mündungsfeuer und Explosionen).
    struct BlitzLicht {
        double start = 0.0;
        float dauer = 0.08f;
        Vec3 ort;
        float farbe[3] = {1.0f, 0.72f, 0.28f};
        float staerke = 2.0f;
        float radius = 8.0f;
    };

    // Lange, helle Überschall-Leuchtspur für Scharfschützengewehre (0,18 s sichtbar).
    struct SniperSpur {
        double start = 0.0;
        float dauer = 0.18f;
        Vec3 von, nach;
    };

private:
    void magazin(const Welt& welt, int klasse, const Einstellungen& einstellungen, float seitenverhaeltnis, double zeit);
    void einschlag(const Welt& welt, Vec3 ort, Vec3 normale, Vec3 richtung, float staerke, bool austritt, double zeit);
    void huelse(const Welt& welt, int klasse, const Einstellungen& einstellungen, float seitenverhaeltnis, double zeit);
    // Treffer auf einen Gegner (M5a, Entscheidung 2): kleine rote Wolke aus eckigen Teilchen, die sofort verfliegt;
    // auf Panzerung und Helm stattdessen Funken; auf Übungspuppen Stofffetzen und Staub.
    // blut (M5e, Einstellung „Blut“): 0 = nichts Rotes, 1 = nur die Wolke, 2 = dazu Spritzer, beim Kill ein
    // kräftiger Blutstoß und Flecken an Boden und Wand.
    void gegnerTreffer(const Welt& welt, Vec3 ort, Vec3 richtung, float staerke, int art, int blut, double zeit);
    void blutfleck(const Mat4& basis, float breite, float laenge, float drehung, float wachsen, bool stern, double start);
    // M5a, Schritt 5: Explosion (Feuerball, Rauch, Trümmer, Funken, Staubring, Brandfleck, Kamera-Stoß);
    // beim Fass zusätzlich die Stichflamme. quelle: EXPLOSION_GRANATE, _FASS oder _GRANATWERFER.
    void explosion(const Welt& welt, Vec3 ort, float radius, int quelle, double zeit);
    void brandfleck(Vec3 ort, float radius, double zeit);
    // Brennende Gegner (pro Takt): Flammen und Rauch am Körper; nach dem Tod brennt der Körper kurz nach.
    void brennendeGegner(const Welt& welt, double beginn);
    // Juggernaut (pro Takt): Warnsignal beim Erfassen, Minigun-Anlauf, rotes Bedrohungslicht, Dampf & Tod-Funken.
    void verfolgeJuggernauts(const Welt& welt, double beginn, double ende);
    // Phase-1-Bosse (pro Takt): qualmender zerstörter Pyromane-Tank, Drohnen-Funken, beschädigte Sentries, EMP-Funken.
    void verfolgeBosse(const Welt& welt, double beginn, double ende);
    void flamme(Vec3 ort, float groesse, double zeit);
    // Rauch aus dem Lauf nach langem Dauerfeuer (pro Takt).
    void laufRauch(const Welt& welt, const Einstellungen& einstellungen, float seitenverhaeltnis, double beginn, double ende);
    Schwaden& neuesFeuer(double zeit);
    Schwaden& neuerRauch(double zeit);

    // --- Teile von verarbeite (Reihenfolge der Aufrufe wie dort) ---
    // Kill, Medaille und eigener Schaden: Kamera-Rucke (beim Sniper-Kopfschuss dazu ein Lichtblitz).
    void ruckEreignis(const Welt& welt, const Ereignis& e, double zeit, bool fremderSpieler);
    // Schüsse: Mündungsblitz, Sniper-Leuchtspur, Laufhitze und Hülse (bei Mitspielern nur der Blitz).
    void schussEreignis(const Welt& welt, const Ereignis& e, const Einstellungen& einstellungen, float seitenverhaeltnis,
                        double zeit, bool fremderSpieler);
    // Gegnerfeuer: Juggernaut-Minigun und schwere Schritte, Lichtblitz bei Gegner- und Sniperschüssen.
    void gegnerSchussEreignis(const Welt& welt, const Ereignis& e, double zeit);
    // Molotov zerschellt (Glas, Feuer, Brandfleck) und RPG-Abschuss (Blitz, Rauch, Funken).
    void molotovRaketeEreignis(const Welt& welt, const Ereignis& e, double zeit);
    // Phase-1-Bosse: Pyromane, Phantom, Techniker (Sentry, Drohne) und EMP-Granate.
    void bossEreignis(const Welt& welt, const Ereignis& e, double zeit, bool fremderSpieler);
    // Phase-2-Boss Kommandant VEX: Landung, Phasenwechsel, Module, Exo-Sprung, Schild, Fackel, Raketen, Sieg.
    void vexEreignis(const Welt& welt, const Ereignis& e, double zeit);
    // XP-Kette für die Liste unter dem Fadenkreuz (pro Takt).
    void zaehleXp(const Welt& welt, double ende);
    // Molotov-Feuerfelder und Rauchspur fliegender RPG-Raketen (pro Takt).
    void feuerfelderUndRaketen(const Welt& welt, double beginn);
    // Erkennt den Takt, in dem beim Nachladen das leere Magazin herausfällt.
    void magazinFaellt(const Welt& welt, const Einstellungen& einstellungen, float seitenverhaeltnis, double ende);
    // Klänge von Magazinen und Hülsen, die in diesem Takt aufschlagen.
    void aufprallKlaenge(double beginn, double ende);
    // Zischen naher Gegnerkugeln und Klänge fallender Körper und Waffen (M5c).
    void zischenUndFallen(const Welt& welt);
    // Räumt Abgelaufenes weg und hält die Grenzen der Effekt-Listen ein.
    void aufraeumen(const Einstellungen& einstellungen, double beginn, double ende);

    float zufall();                        // 0 bis 1
    float bereich(float a, float b) { return a + (b - a) * zufall(); }
    float klangZufall01();                 // eigene Folge nur für Klänge (ändert keine Teilchen/Bilder)
    Vec3 zufallsRichtung();

    std::uint64_t zustand_ = 1;
    std::uint64_t klangZufall_ = 0x517CC1B727220A95ull;
    std::vector<std::uint8_t> leicheAufprall_; // M5c: Bit 0 = Körper gefallen, Bit 1 = Waffe gefallen
    std::vector<Loch> loecher_;
    std::vector<Teilchen> teilchen_;
    std::vector<Huelse> huelsen_;
    std::vector<Magazin> magazine_;
    std::vector<EffektKlang> klaenge_;
    float letzterNachladeAnteil_ = -1.0f; // um den Moment zu erkennen, in dem das Magazin herausfällt (M5a)
    int letzteNachladeKlasse_ = -1;
    // --- M5a, Schritt 5 ---
    std::vector<Schwaden> feuer_;   // kurzlebig
    std::vector<Schwaden> rauch_;   // langlebig
    std::vector<Schwaden> flecken_; // Brandflecken am Boden
    std::vector<Blutfleck> blutflecken_; // M5e
    std::vector<Stoss> stoesse_;
    // --- M5a, Schritt 6 ---
    std::vector<Ruck> rucke_;
    // --- M5b, Schritt 7 ---
    std::vector<BlitzLicht> lichter_;
    std::vector<SniperSpur> sniperSpuren_;
    int xpKette_ = 0;
    double xpKetteZuletzt_ = -100.0;
    double plattenBruch_ = -100.0;
    std::vector<float> brannte_;       // je Gegner: brannte er im letzten Takt? (Rest der Brandzeit)
    std::vector<double> nachbrennen_;  // je Gegner: bis wann sein Körper nachbrennt
    struct JuggernautEffekt {
        bool warLebend = false;
        bool hornGespielt = false;
        float letzterAnschlag = 0.0f;
        float anlaufSperre = 0.0f;
        float dampfRest = 0.0f;
    };
    std::vector<JuggernautEffekt> juggernauts_;
    float hitze_ = 0.0f;               // wie heiß der Lauf der Waffe in der Hand ist (Schüsse, klingt ab)
    int hitzeKlasse_ = -1;
    double letzterSchuss_ = -10.0;
    float laufRauchRest_ = 0.0f;
};

} // namespace milly
