// Spieler-Profil (30.11.2026): Profilbilder und Banner zeichnen – an einer Stelle für alle Orte, an denen sie
// vorkommen (Profilkarte im Hauptmenü, Profil-Seite, Lobby-Liste, Tab-Tabelle, Auswertung).
//
//  - Profilbild als Emblem: ein Symbol aus assets\symbole in einer Farbe auf einem farbigen Grund mit Rahmen.
//    Es wird jedes Mal direkt gezeichnet (keine eigene Textur), ist also in jeder Größe scharf.
//  - Profilbild als eigene Farb-SVG aus assets\profil: einmal ausgemalt, dann als Textur gemerkt.
//  - Banner: das Tarnmuster als echte GPU-Vorschau (Zeichner::aktualisiereSkinVorschauen mit banner = true);
//    ohne Muster eine einfarbige Fläche.
//
// Was es gibt, steht in werte\fortschritt.toml ([profil.<id>]); die leere Kennung ist das Standard-Teil.
#pragma once

#include "kern/fortschritt.h" // (zieht kern/mathe.h vor raylib herein: raylib definiert PI als Makro)
#include "kern/werte.h"

#include <raylib.h>

#include <string>
#include <unordered_map>
#include <vector>

struct ImDrawList;

namespace milly {

struct SkinVorschauWunsch;

// Texturen aus dem Zeichner (Kennung -> OpenGL-Textur): Zeichner::skinVorschauTexturen().
using ProfilTexturen = std::unordered_map<std::string, unsigned int>;

// Unter dieser Kennung liegt das Banner eines Tarnmusters in den Texturen des Zeichners.
std::string profilBannerSchluessel(const std::string& musterId);
// Hängt den Auftrag für das Banner dieses Profil-Teils an (nichts bei einfarbigen Bannern und unbekannten Teilen).
// Jedes Bild neu aufrufen, solange das Banner zu sehen ist: Feste Muster werden nur einmal gemalt, bewegte laufen
// so lange mit, wie sie verlangt werden.
void sammleBannerWunsch(const Werte& werte, const std::string& bannerId, std::vector<SkinVorschauWunsch>& wuensche);

// --- Für die Menüs (Dear ImGui) --------------------------------------------------------------------
// Quadratisches Profilbild mit der linken oberen Ecke (x, y). helligkeit < 1 dunkelt ab (gesperrt).
void menueProfilBild(ImDrawList* d, const Werte& werte, const std::string& bildId, float x, float y, float groesse,
                     float helligkeit = 1.0f);
// Banner im Rechteck (ax, ay)-(bx, by); das Muster wird mittig beschnitten, nie verzerrt.
void menueProfilBanner(ImDrawList* d, const Werte& werte, const std::string& bannerId, const ProfilTexturen* texturen,
                       float ax, float ay, float bx, float by, float rundung = 0.0f, float helligkeit = 1.0f);

// --- Für die Anzeige in der Runde (raylib) ----------------------------------------------------------
void zeichneProfilBild(const Werte& werte, const std::string& bildId, float x, float y, float groesse, float deckkraft = 1.0f);
void zeichneProfilBanner(const Werte& werte, const std::string& bannerId, const ProfilTexturen* texturen, Rectangle r,
                         float deckkraft = 1.0f);

// Farbe eines Rahmens als 0xRRGGBB.
unsigned int profilRahmenFarbe(ProfilRahmen rahmen);
// Dateien aus assets\profil, die das Spiel verlangt hat, die aber fehlen oder unlesbar sind (fürs Protokoll).
const std::vector<std::string>& profilGrafikFehlende();
// Gibt die gemerkten Texturen frei (vor CloseWindow).
void beendeProfilGrafik();

} // namespace milly
