// Macht aus dem Zustand der Welt das, was der Zeichner braucht:
// Kamera, Quader der Welt und Quader direkt vor der Kamera (Waffe in der Hand).
// Alle Modelle bestehen aus einfachen Quadern (PLAN.md, Abschnitt 9).
#pragma once

#include "darstellung/arm_farben.h"
#include "darstellung/einstellungen.h"
#include "darstellung/waffenmodell.h"
#include "darstellung/zeichner_typen.h"
#include "kern/bau.h"
#include "kern/welt.h"

#include <array>
#include <vector>

namespace milly {

struct PaketLobbyZustand; // kern/netz.h

struct Szenenbild {
    KameraDaten kamera;
    std::vector<Instanz> welt;
    std::vector<Instanz> nah; // Waffe und Hände
    std::vector<WeichesTeilchen> weich; // Rauch, Feuer, Staub (M5a, Schritt 5)
    Vec3 schattenMitte;
    float schattenRadius = 20.0f;
    BildEffekte effekte;      // Wärmebild, Taschenlampe
};

// Blick direkt von der Maus (wirkt sofort, nicht erst im nächsten Takt).
struct BlickLive {
    bool aktiv = false;
    float gier = 0.0f, neigung = 0.0f;
    // Koop-Zuschauer (ausgeblutet): Standard = 1. Person, mit Leertaste umschaltbar auf 3. Person;
    // mit Linksklick/Rechtsklick zwischen lebenden Mitspielern wechseln.
    bool zuschauerFirstPerson = true;
    int zuschauerIndex = 0;
    // Koop: die Lobby mit dem Loadout jedes Platzes. Damit tragen Mitspieler ihre echte Waffe (Teile, Skin, Anhänger).
    // nullptr = unbekannt (dann die nackte Waffe).
    const PaketLobbyZustand* koopLobby = nullptr;
    // Spieler-Profil: das eigene Aussehen (Skin) für die Arme der Ich-Ansicht. nullptr = Standard-Skin.
    const Aussehen* eigenesAussehen = nullptr;
    // Interpolierte Bildzeit in Sekunden für flüssige 3D-Animationen bei 165+ FPS.
    // Standard -1.0 nutzt deterministisch zustand.takt / 60.0 (Testbilder & Replays bleiben identisch).
    double zeitBild = -1.0;
};

// Sichtfeld der Waffe in der Hand (senkrecht, in Grad). Fest, damit die Waffe
// sich nicht verzerrt, wenn man das Sichtfeld der Welt ändert.
inline constexpr float WAFFEN_SICHTFELD = 50.0f;

void baueSzenenbild(const Welt& welt, const WeltZustand& zustand, const Einstellungen& einstellungen,
                    float seitenverhaeltnis, const BlickLive& live, Szenenbild& bild);

// Wo die Waffe in der Hand gerade ihre Hülse auswirft (M5): Ort in der Welt, so dass er im Bild
// am Auswurffenster liegt, und die Achsen der Kamera (für die Flugrichtung). Gerechnet aus dem
// Zustand eines Takts (nicht aus der Maus), damit Hülsen beim Abspielen genau gleich fliegen.
// Liefert false, wenn keine Waffe in der Hand ist.
struct Auswurf {
    Vec3 ort, rechts, oben, vorn;
};
bool auswurfPunkt(const Welt& welt, const SpielZustand& z, const Einstellungen& einstellungen, float seitenverhaeltnis,
                  Auswurf* auswurf);

// Beim Nachladen fällt das alte Magazin heraus (M5a), sobald das Nachladen so weit ist (Anteil 0 bis 1).
// Bis das neue kommt, steckt in der Waffe in der Hand keins; die Effekte lassen es zu Boden fallen.
inline constexpr float MAGAZIN_FAELLT_LANGWAFFE = 0.36f, MAGAZIN_FAELLT_PISTOLE = 0.20f;
// Wo das alte Magazin in diesem Moment ist (wie auswurfPunkt, nur am Magazin statt am Auswurffenster).
bool magazinPunkt(const Welt& welt, const SpielZustand& z, const Einstellungen& einstellungen, float seitenverhaeltnis,
                  Auswurf* auswurf);

// Wo gerade die Mündung der Waffe in der Hand ist (M5a, Schritt 5: Rauch aus dem Lauf), wie auswurfPunkt.
bool muendungsPunkt(const Welt& welt, const SpielZustand& z, const Einstellungen& einstellungen, float seitenverhaeltnis,
                    Auswurf* auswurf);

// Aus wie vielen Quadern die Waffe eines Gegners besteht (M5a; für das Protokoll der Testläufe).
int gegnerWaffenQuader(const Werte* werte, GegnerTyp typ);

// Wie stark das Bild des Zielfernrohrs (oder der Wärmebild-Optik) eingeblendet ist:
// 0 = gar nicht, 1 = man schaut ganz hindurch. Ohne solche Optik immer 0.
float optikBildAnteil(const WaffenWerte& waffe, float zielAnteil);

// Berechnet die vollständigen Waffenwerte eines Koop-Mitspielers (Leih-Waffe falls aktiv, sonst Lobby-Loadout, sonst nackt).
WaffenWerte berechneMitspielerWaffe(const Werte& werte, const MitspielerZustand& m, const PaketLobbyZustand* lobby);
// Berechnet die vollständigen Waffenwerte aus dem 1.-Person-Zuschauerzustand.
WaffenWerte berechneZuschauerWaffe(const Werte& werte, const ZuschauerZustand& zz, const PaketLobbyZustand* lobby);

// --- Werkbank: 3D-Werkstatt-Bühne, Licht & Slot-Projektion -------------------
// Bühnen-Modi der 3D-Werkstatt für die 4 Werkbank-Ansichten (Redesign Schritt 2):
// - Loadout:  weich abgedunkelte Werkstatt-Kulisse (Dashboard sitzt sauber davor)
// - Wechsler: Waffe im rechten Spotlight-Bereich (~55 % rechts; links ~45 % für Waffen-Karten frei)
// - Umbau:    volle Schärfe, Waffe mittig (horizontal & vertikal) mit Raum oben/unten für Blaupause-Callouts
// - Skins:    volle Schärfe, Waffe im oberen ~60 %-Bereich (unteres ~38 %-Katalog-Dock verdeckt die Waffe nie)
enum class WerkbankBuehnenModus {
    Loadout,
    Wechsler,
    Umbau,
    Skins,
};

struct WerkbankAnsicht {
    float drehung = 0.0f; // um die Hochachse (mit der Maus ziehen)
    float kippen = 0.0f;
    float zoom = 1.0f;
    // M5d, Schritt 16.3: kurze Einbau-Bewegung. einbau springt beim Anbauen eines Teils auf 1 und fällt in etwa
    // einer Drittelsekunde auf 0 (die Waffe ruckt kurz); einbauSlot: der Slot, dessen Marke dabei aufleuchtet.
    float einbau = 0.0f;
    int einbauSlot = -1;
    // Werkbank-Redesign (Schritt 2): aktiver Bühnen-Modus & weiche Kamerafahrt zwischen Modi.
    // Standard ist Umbau, damit bestehende Werkbank-Aufrufer sofort die zentrierte Umbau-Bühne erhalten.
    WerkbankBuehnenModus buehnenModus = WerkbankBuehnenModus::Umbau;
    WerkbankBuehnenModus vorherigerModus = WerkbankBuehnenModus::Umbau;
    float modusUebergang = 1.0f; // 0 = noch im vorherigen Modus, 1 = im buehnenModus angekommen
    // Umbau-Details (30.11.2026): Steht rechts die Details-Spalte, fährt die Kamera ein Stück nach rechts.
    // So rückt die Waffe in die Mitte der freien Bühne links daneben und bleibt ganz sichtbar.
    bool detailsOffen = false;   // Ziel; setzt die Werkbank in jedem Bild neu
    float detailsAnteil = 0.0f;  // 0..1, fährt weich hinterher (aktualisiereWerkbankBuehne)
    float detailsVersatz = 0.0f; // so weit rückt die Waffe nach links, in Bildhöhen (halbe Spaltenbreite / Bildhöhe)
};

// Wechselt den Bühnen-Modus weich (sofort == true springt ohne Kamerafahrt, z. B. für Testbilder).
void setzeWerkbankBuehnenModus(WerkbankAnsicht& ansicht, WerkbankBuehnenModus modus, bool sofort = false);
// Führt den weichen Übergang der Bühnen-Kamera fort (sekunden = Frame-Zeit; sofort springt ans Ziel, für Testbilder).
void aktualisiereWerkbankBuehne(WerkbankAnsicht& ansicht, float sekunden, bool sofort = false);

// Studio-/Werkstatt-Lichtstimmung passend zum Bühnen-Modus der Werkbank (für zeichner.beginneBild).
Stimmung werkbankStimmung(WerkbankBuehnenModus modus = WerkbankBuehnenModus::Umbau);
Stimmung werkbankStimmung(const WerkbankAnsicht& ansicht);

void baueWerkbankBild(const Werte& werte, const Bau& bau, const WerkbankAnsicht& ansicht, Szenenbild& bild,
                      WaffenKlasse klasse = WaffenKlasse::Sturmgewehr, Stimmung* stimmung = nullptr,
                      const Loadout* loadout = nullptr);
// Vorlage für die Waffen-Symbole (M5d): nur die nackte Waffe genau von der Seite, Lauf nach rechts, aus großer
// Entfernung mit sehr schmalem Sichtfeld (fast ohne Perspektive), ohne Werkstatt. mitWaffe == false: dasselbe
// Bild ohne die Waffe (der Unterschied der beiden Bilder ist der Umriss). Siehe werkzeuge\symbole_aus_modell.py.
void baueWaffenformBild(const Werte& werte, WaffenKlasse klasse, Szenenbild& bild, bool mitWaffe);

// Metadaten einer Waffen-Prüfbank-Ansicht (für 1-cm-Koordinatenraster & Referenzbild-Overlay in werkzeuge\waffe_pruefen.py).
struct WaffenPruefMeta {
    int teileAnzahl = 0;
    Vec3 aabbMin{};         // Meter (im Waffenraum)
    Vec3 aabbMax{};         // Meter
    Vec3 mitte{};           // Meter (3D-Mittelpunkt der Waffe am Bildzentrum)
    float sichtfeldGrad = 1.15f;
    float bildHoeheMeter = 0.8f; // sichtbare Höhe in Metern in der Waffen-Ebene
};

// Rendert eine der 7 Prüfbank-Ansichten (0=links, 1=leer, 2=rechts, 3=oben, 4=unten, 5=vorne, 6=schraeg)
// mit neutraler Studio-Beleuchtung und exakt bekanntem Meter-Maßstab.
WaffenPruefMeta baueWaffenPruefBild(const Werte& werte, const Bau& bau, WaffenKlasse klasse, int ansichtIndex,
                                    float seitenverhaeltnis, Szenenbild& bild, Stimmung* stimmung = nullptr);
// Grundgerüst 29.11.2026: Prüfbank & Waffenform-Bild zeigen statt der WaffenKlasse diese Sonderwaffe (z. B. „minigun“;
// --test-werkbank-waffe minigun). Sonderwaffe::Keine schaltet zurück.
void setzePruefbankSonderwaffe(Sonderwaffe waffe);

// Projizierter 2D-Anker eines Attachment-Slots für die Werkbank (View 3: Taktische Blaupause).
struct WerkbankSlotProjektion {
    Slot slot = Slot::Optik;
    bool verfuegbar = false;    // Waffe besitzt mindestens ein Attachment für diesen Slot
    bool funktional = false;    // funktionaler Umbau-Slot (ohne Kosmetik / Anhänger)
    bool sichtbar = false;      // Punkt liegt vor der Kamera
    bool empfohlenOben = true;  // bevorzugte Callout-Seite (über vs. unter der Waffe)
    Vec3 weltOrt;               // exakter 3D-Ankerpunkt in Weltkoordinaten
    float normX = 0.0f;         // 0..1 (links..rechts)
    float normY = 0.0f;         // 0..1 (oben..unten)
    float bildX = 0.0f;         // Pixelkoordinate X im Zielbild
    float bildY = 0.0f;         // Pixelkoordinate Y im Zielbild
    float tiefe = 0.0f;         // Abstand vor der Kamera in Metern
};

// Gesammelte 2D-Projektion aller Slots sowie der 2D-Ausdehnung der aktuellen Waffe.
struct WerkbankProjektion {
    std::array<WerkbankSlotProjektion, SLOT_ANZAHL> slots{};
    bool hatWaffenRahmen = false;
    float waffeMinX = 0.0f, waffeMaxX = 0.0f; // 2D-Pixel-Begrenzung der gesamten 3D-Waffe
    float waffeMinY = 0.0f, waffeMaxY = 0.0f;
    float waffeMitteX = 0.0f, waffeMitteY = 0.0f;
    KameraDaten kamera;
};

// Projiziert alle Attachment-Slots sowie die exakte 2D-Ausdehnung der aktiven Waffe in Bildschirm-Koordinaten.
// Berücksichtigt Bühnen-Modus, Drehung, Kippen, Zoom, Einbau-Ruck sowie Lauf-/Mündungs-Anbauten aus `bau`.
WerkbankProjektion projiziereWerkbankSlots(const Werte& werte, const Bau& bau, const WerkbankAnsicht& ansicht,
                                           WaffenKlasse klasse, float bildBreite, float bildHoehe);

// Bausteine der Werkbank für das Hauptmenü (M5d): derselbe Raum, dieselbe Kamera, dieselbe Lage der Waffe.
void fuegeWerkstattHinzu(Szenenbild& bild, WerkbankBuehnenModus modus = WerkbankBuehnenModus::Umbau);
void fuegeWerkstattHinzu(Szenenbild& bild, const WerkbankAnsicht& ansicht);
Mat4 werkbankWaffenLage(const WerkbankAnsicht& ansicht, WaffenKlasse klasse);
KameraDaten werkbankKamera(const WerkbankAnsicht& ansicht);
// Wie stark die Werkbank-Bühne gerade auf dem Taktik-Tisch ruht (1 = Loadout-Tisch, 0 = Spotlight-Bühne).
float werkbankTischAnteil(const WerkbankAnsicht& ansicht);
// Lage einer Waffe zwischen „liegt flach auf dem Tisch“ (anteil 0, an tischOrt, um tischDrehung verdreht, in
// echter Größe) und „schwebt wie in der Werkbank“ (anteil 1, genau werkbankWaffenLage).
Mat4 menueWaffenLage(const WerkbankAnsicht& ansicht, WaffenKlasse klasse, float anteil, Vec3 tischOrt, float tischDrehung);
// Gemeinsamer Loadout-Tisch (genutzt von Hauptmenü & Werkbank-Loadout, damit beim Übergang nichts verschwindet):
// Alle Waffen, Granaten und Panzerplatten liegen auf der Matte; bei heben > 0 hebt nur fokusWaffe ins Spotlight ab.
struct TischLoadoutZahlen {
    int primaer = 0, pistole = 0, granaten = 0, platten = 0;
};
TischLoadoutZahlen fuegeTischLoadoutHinzu(Szenenbild& bild, const Werte& werte, const Loadout& loadout,
                                          const WerkbankAnsicht& ansicht, WaffenKlasse fokusWaffe, float heben,
                                          const Bau* fokusBauOverride = nullptr);

// Figur eines Koop-Spielers mit seiner wirklich gebauten Primärwaffe, ruhig stehend (M5d, 3D-Lobby).
// atmen: laufende Zeit in Sekunden (für ein ganz leichtes Wiegen).
void fuegeLobbyFigurHinzu(std::vector<Instanz>& ziel, const Werte& werte, const Loadout& loadout, Vec3 ort, float gier,
                          float atmen, const Aussehen* aussehen = nullptr);

// --- Spieler-Profil (30.11.2026): Skin und Accessoires der Spieler-Figur (darstellung/szenenbild_spieler.cpp) ---
// Das aufgelöste Aussehen einer Spieler-Figur: Farben der Körperteile und der Ausrüstung, dazu die Accessoires.
struct SpielerOptik {
    static constexpr int FARBEN = 11; // Helm, Oberkörper, Hüfte, Oberarm, Unterarm, Oberschenkel, Unterschenkel,
                                      // Weste, Taschen, Rucksack, Ausrüstung (wie palette in fortschritt.toml)
    unsigned int palette[FARBEN] = {0x1E3D5C, 0x284B6E, 0x222B36, 0x314254, 0x3A4E62, 0x25303C,
                                    0x1E2630, 0x5D4530, 0x463424, 0x3C352B, 0x1D1E21}; // Standard „Spezialeinheit“
    std::string kopf, gesicht, ruecken; // Accessoires (leer = keins)
    unsigned int kopfFarbe = 0, gesichtFarbe = 0, rueckenFarbe = 0;
    bool ersetztHelm = false;           // das Kopf-Accessoire sitzt statt des Helms auf dem Kopf
    unsigned int band = 0x52C8FF;       // Leuchtfarbe des Freund-Bands am Kopf (je Skin; am Boden immer Orange)
    bool weiblich = false;              // weibliche Figur: Haare mit Zopf, schmalere Taille, schlankere Arme und Beine
    unsigned int haar = 0x5A3A22;       // Haarfarbe (nur bei weiblich)
};
// Unbekannte Teile ergeben das Standard-Aussehen („Spezialeinheit“ ohne Accessoires).
SpielerOptik spielerOptikVon(const Werte& werte, const Aussehen& aussehen);
// Arme der Ich-Ansicht: Ärmel = Palette „Unterarm“, Manschette = etwas dunkler, Handschuh und Knöchelschutz =
// Palette „Ausrüstung“. Ohne Skin (leere/unbekannte Kennung) genau die bisherigen festen Farben (ARM_STANDARD).
ArmFarben armFarbenVon(const Werte& werte, const Aussehen& aussehen);
// Zeichnet ein Körperteil der Spieler-Figur samt Ausrüstung, Freund-Band und Accessoires (die Waffe nicht).
// leuchtend: Teile ohne Licht und Schatten (Freund-Band, Heiligenschein); darf dieselbe Liste wie welt sein.
void fuegeSpielerTeilHinzu(std::vector<Instanz>& welt, std::vector<Instanz>& leuchtend, const Mat4& lage, TeilArt art,
                           const SpielerOptik& optik, bool amBoden, float zeit);

// Rechnet einen Punkt der Welt in Bildkoordinaten um: x und y von 0 bis 1,
// (0, 0) ist oben links. Liefert false, wenn der Punkt hinter der Kamera liegt.
bool projiziere(const KameraDaten& kamera, float seitenverhaeltnis, Vec3 punkt, float* x, float* y);

} // namespace milly
