// Grundformen und Material-/Skin-Arten für 3D-Instanzen.
// Bewusst frei von raylib/OpenGL/Windows, damit das Waffenmodell und der
// automatische 3D-Geometrie-Prüfer auch im reinen Kern-/Linux-Build laufen.
#pragma once

#include <cstdint>

namespace milly {

// Grundformen (M5b, Entscheidung 7 + Waffen-Pipeline): alle im Einheitsraum [-0,5 .. +0,5]^3, gebündelt gezeichnet.
enum class Form : std::uint8_t {
    Quader = 0,      // Einheitswürfel
    Zylinder = 1,    // Zylinder entlang Y (Durchmesser 1, Höhe 1, 16 Seiten)
    Keil = 2,        // Dreiecksprisma (Boden y=-0.5, Rückwand z=+0.5, Schräge nach vorn)
    Fase = 3,        // Quader mit abgeschrägten Kanten (Low-Poly mit Lichtkanten)
    Kegel = 4,       // Geschlossener Kegel entlang Y (Basis y=-0.5 d=1, Spitze y=+0.5, 16 Seiten)
    Kegelstumpf = 5, // Geschlossener Kegelstumpf entlang Y (Basis y=-0.5 d=1, oben y=+0.5 d=0.5, 16 Seiten)
};
inline constexpr int FORM_ANZAHL = 6;

// Wie ein Teil gezeichnet wird.
enum class InstanzArt {
    Leuchtend = 0, // ohne Licht und Schatten (Mündungsfeuer, Leuchtspur, Laser)
    Normal = 1,
    Raster = 2,    // Map: mit Maßraster (Linien alle 1 m)
    Warm = 3,      // Figuren: normal beleuchtet, im Wärmebild leuchten sie hell
    // Tarnmuster der Waffe (M4b), im Shader gezeichnet:
    Flecken = 4,
    Streifen = 5,
    Pixel = 6,
    Gold = 7,
    Diamant = 8,
    Glas = 9,      // glänzende Linsen und Visiere (M5b, Schritt 10)
    // Welt-Oberflächen des Industriegeländes (M5b, Schritt 8; 10..10.9 bleibt für ausgeblendete Körper):
    Asphalt = 12,
    Beton = 13,
    Wellblech = 14,
    Gitterrost = 15,
    Holz = 16,
    Rost = 17,
    // Waffen-Oberflächen (Waffen-Detail-Zwischenschritt):
    WaffenStahl = 18,   // gebürsteter, dunkler Waffenstahl mit klaren Kanten-Reflexen
    WaffenPolymer = 19, // mattes, fein gekörntes Taktik-Polymer / Griffstruktur
    WaffenBlank = 20,   // blanker Maschinenstahl (Verschluss, Patronenlager, Schrauben)
    // Erweiterte Waffen-Skins (Taktik 21..26, Design 27..32, Metall & Kristall 33..39, Animiert 40..49, Reaktiv 50..51):
    Arktis = 21,
    Carbon = 22,
    Splitter = 23,
    Wabe = 24,
    BlutTiger = 25,
    Warnung = 26,
    Topografie = 27,
    Prototyp = 28,
    Viper = 29,
    Marmor = 30,
    Endzeit = 31,
    Splatter = 32,
    Chrom = 33,
    Kupfer = 34,
    Damast = 35,
    Titan = 36,
    Obsidian = 37,
    Rubin = 38,
    Smaragd = 39,
    Magma = 40,
    Plasma = 41,
    Platine = 42,
    Blitz = 43,
    Datenstrom = 44,
    Galaxie = 45,
    Quecksilber = 46,
    Biohazard = 47,
    Hologramm = 48,
    DunkleMaterie = 49,
    Ueberhitzt = 50,
    SerienEnergie = 51,
    Leopard = 52,
    LeopardPink = 53,
};

} // namespace milly
