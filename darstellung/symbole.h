// Symbole (M5d, Schritt 16): eigene SVG-Dateien aus `assets\symbole\`, gelesen mit der Bibliothek nanosvg.
// Jede Datei ist ein einfarbiges Zeichen; das Spiel benutzt nur die Form (die Deckkraft) und färbt sie beim
// Zeichnen ein. Gezeichnet wird in genau der Pixelgröße, die gebraucht wird (einmal ausgemalt, dann gemerkt),
// deshalb sind die Symbole in jeder Auflösung scharf.
//
// Die Dateien darf man mit einem Zeichenprogramm (z. B. Inkscape) ändern. Was der Leser versteht: Pfade, Rechtecke,
// Kreise, Ellipsen, Linien, Vielecke und Gruppen mit Füllung oder Umriss. Was er nicht versteht: Text (Schrift
// muss als Form gezeichnet sein), Masken, Verläufe mit Bildern und `<use>`.
#pragma once

#include <raylib.h>

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

struct ImDrawList;
struct ImVec2;

namespace milly {

class Symbole {
public:
    // Liest alle *.svg aus dem Ordner (nach InitWindow aufrufen). Liefert, wie viele gelesen wurden.
    int lade(const std::string& ordner);
    void beende();

    bool gibt(std::string_view name) const;
    int anzahl() const;
    // Alle Namen (Dateiname ohne .svg), nach dem Alphabet.
    std::vector<std::string> namen() const;
    // Namen, die das Spiel verlangt hat, für die es aber keine Datei gibt (fürs Protokoll).
    const std::vector<std::string>& fehlende() const { return fehlend_; }
    // Breite geteilt durch Höhe (1 bei quadratischen Symbolen; Waffen sind breiter).
    float verhaeltnis(std::string_view name) const;
    // Breite in Pixeln bei dieser Höhe.
    float breite(std::string_view name, float hoehe) const;

    // Das Symbol in dieser Höhe als Textur (id 0, wenn es das Symbol nicht gibt).
    Texture2D textur(std::string_view name, float hoehe);

    // Zeichnet mit raylib: (x, y) ist die linke obere Ecke. Liefert die Breite.
    float zeichne(std::string_view name, float x, float y, float hoehe, Color farbe);
    // Zeichnet mit raylib um den Mittelpunkt (mx, my).
    void zeichneMitte(std::string_view name, float mx, float my, float hoehe, Color farbe);
    // Mit dunklem Schatten darunter (für die Anzeige in der Runde, lesbar vor hellem Himmel).
    float zeichneMitSchatten(std::string_view name, float x, float y, float hoehe, Color farbe);

private:
    struct Eintrag;
    // Suche per Hash-Tabelle direkt mit string_view (Refactoring Phase 5: vorher lineare Suche über alle SVGs,
    // dazu ein neuer std::string je Aufruf mit const char*).
    struct NamenHash {
        using is_transparent = void;
        std::size_t operator()(std::string_view s) const noexcept { return std::hash<std::string_view>{}(s); }
    };
    std::vector<Eintrag*> liste_;
    std::unordered_map<std::string, Eintrag*, NamenHash, std::equal_to<>> index_;
    std::vector<std::string> fehlend_;
    Eintrag* finde(std::string_view name) const;
    Texture2D texturVon(Eintrag* e, std::string_view name, float hoehe);
};

// Malt eine SVG-Datei farbig aus (so, wie sie gezeichnet ist) und liefert ein quadratisches Bild dieser Größe.
// Für das Symbol des Programms (assets/milly.svg). Bei einem Fehler ist `data` leer. Braucht kein Fenster.
Image ladeSvgBild(const std::string& datei, int groesse);

// Die Symbole des Spiels (eine Sammlung für Anzeige und Menüs).
Symbole& symbole();

// Testbild (--test-bild symbole): alle Symbole auf einem Bild, groß und in der kleinen Größe der Anzeige, mit
// dem Dateinamen darunter. Zeichnet ins Fenster und speichert es als PNG.
bool speichereSymbolUebersicht(int schriftKandidat, int akzent, const char* bildDatei);

// --- Für die Menüs (Dear ImGui) ---------------------------------------------------------------
// Symbol als eigenes Element in der Zeile (wie ein Text). farbe 0 = Textfarbe.
void menueSymbol(const char* name, float hoehe, unsigned int farbe = 0);
// Symbol an einer festen Stelle (linke obere Ecke) in eine Zeichenliste.
void menueSymbolBei(ImDrawList* d, const char* name, float x, float y, float hoehe, unsigned int farbe);
// Symbol um einen Mittelpunkt.
void menueSymbolMitte(ImDrawList* d, const char* name, float mx, float my, float hoehe, unsigned int farbe);

} // namespace milly
