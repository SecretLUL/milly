// Das 3D-Modell der Waffe mit allen angebauten Attachments, gebaut aus Quadern
// (PLAN.md, Abschnitt 5: „Jedes Attachment sieht man an der Waffe“).
//
// Dasselbe Modell wird für die Waffe in der Hand und für die Werkbank benutzt.
// Welche Form ein Teil hat, bestimmt sein Eintrag `modell` in attachments.toml.
#pragma once

#include "darstellung/formen.h"
#include "kern/bau.h"
#include "kern/mathe.h"
#include "kern/werte_typen.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace milly {

// Explizite Hinweise für den automatischen 3D-Geometrie-Prüfer (ohne Einfluss auf das Zeichnen).
enum TeilHinweis : std::uint8_t {
    TEIL_STANDARD = 0,
    TEIL_DARF_SCHWEBEN = 1u << 0,     // z. B. Leuchtpunkt im Visier, herausgezogenes Magazin, einzelne Patrone beim Laden, Hände
    TEIL_KEINE_SKIN_PRUEFUNG = 1u << 1,
    TEIL_KEIN_ZFIGHT_CHECK = 1u << 2,
};

// Ein Teil der Waffe im Raum der Waffe: x = rechts, y = oben, z = nach vorn (zur Mündung).
struct WaffenQuader {
    Mat4 lage; // bringt die Einheitsform an Ort, Lage und Größe
    unsigned int farbe = 0x808080;
    InstanzArt art = InstanzArt::Normal;
    Form form = Form::Quader;
    std::uint8_t hinweis = TEIL_STANDARD;
};

// Was sich an der Waffe bewegt.
struct WaffenHaltung {
    float magazinTief = 0.0f;    // 0 = Magazin steckt, 1 = ganz herausgezogen (Nachladen)
    float zweibeinAnteil = 0.0f; // 0 = eingeklappt, 1 = ausgeklappt
    bool schaftSichtbar = true;  // im Visier liegt der Schaft an der Wange und würde das Bild verdecken
    bool haende = true;          // Hände und Unterarme mitzeichnen (in der Werkbank nicht)
    bool unterlaufAktiv = false; // die linke Hand greift an die Unterlauf-Waffe
    float pumpAnteil = 0.0f;     // Schrotflinte: die Pumpe ist nach hinten gezogen (M4)
    // --- M5a, Schritt 4 (alle Werte in Ruhe: so sehen Werkbank und Gegnerwaffen aus) ---
    float verschluss = 0.0f;     // Verschluss bzw. Schlitten: 0 = vorn, 1 = ganz hinten (beim Schuss, leere Pistole)
    bool magazinWeg = false;     // das alte Magazin ist herausgefallen, das neue noch nicht da
    float handTief = -1.0f;      // Pistole: wie weit die linke Hand nach unten greift (-1 = wie das Magazin)
    float patrone = -1.0f;       // Schrotflinte: Fortschritt einer Patrone beim Laden (-1 = lädt nicht)
    float spannhebel = 0.0f;     // Chambern: Spannhebel zurückgezogen (0 = vorn, 1 = ganz hinten)
    float handSpannen = 0.0f;    // Chambern: die linke Hand ist am Spannhebel bzw. auf dem Schlitten (0..1)
    // --- M5b, Schritt 10 ---
    float anhaengerPendel = 0.0f; // Pendeln des Anhängers seitlich (Bogenmaß, aus Laufen/Umsehen)
    float anhaengerKipp = 0.0f;   // leichtes Vor-/Zurückschwingen

    bool operator==(const WaffenHaltung&) const = default;
};

struct WaffenModell {
    std::vector<WaffenQuader> quader;
    float visierHoehe = 0.0655f; // Höhe der Visierlinie über der Waffenmitte: Dorthin kommt beim Zielen das Auge
    Vec3 muendung;               // vorderstes Ende des Laufs (für das Mündungsfeuer)
    Vec3 seitenschiene;          // wo Laser oder Lampe sitzen
    bool hatSeitenschiene = false;
    Vec3 auswurf;                // Auswurffenster rechts: dort fliegen die Hülsen heraus (M5)
};

// Baut das Modell aus den angebauten Teilen (in beliebiger Reihenfolge). Jede
// Waffe hat ihre eigene Grundform; die Teile sitzen an ihren Anbaupunkten (M4).
void baueWaffenModell(const std::vector<const AttachmentWerte*>& teile, const WaffenHaltung& haltung,
                      WaffenModell& modell, WaffenKlasse klasse = WaffenKlasse::Sturmgewehr);

// Wo ein Slot an der Waffe liegt (für die anklickbaren Marken der Werkbank).
Vec3 slotAnker(Slot slot, WaffenKlasse klasse = WaffenKlasse::Sturmgewehr);

// Ausgelagertes RPG-7-Modell (darstellung/waffenmodell_rpg.cpp, Track A).
void baueRpg(const std::vector<const AttachmentWerte*>& teile, const WaffenHaltung& haltung, WaffenModell& modell);
Vec3 slotAnkerRpg(Slot slot);
// Helfer für Tarnmuster -> InstanzArt (auch nutzbar in waffenmodell_rpg.cpp).
InstanzArt tarnMusterZuInstanzArt(TarnMuster muster);

// --- Sonderwaffen (Grundgerüst 29.11.2026) ---------------------------------------------------------------------------
// 3D-Modelle ohne WaffenKlasse: nicht in der Werkbank wählbar, keine Attachments, keine Skins, keine Waffen-XP.
// Die Kennung gilt für --pruefe-waffen, --test-werkbank-waffe (Prüfbank, werkzeuge/waffe_pruefen.py) und
// werkzeuge/symbole_aus_modell.py. Neue Sonderwaffen hier und in waffenmodell.cpp (baueSonderwaffe) anmelden.
enum class Sonderwaffe : std::uint8_t {
    Keine = 0,
    Minigun = 1, // Juggernaut-Anzug & Juggernaut-Gegner (Gruppe „juggernaut“, darstellung/waffen/minigun.cpp)
};
inline constexpr int SONDERWAFFEN_ANZAHL = 1; // ohne „Keine“
const char* sonderwaffeKennung(Sonderwaffe w);
std::optional<Sonderwaffe> sonderwaffeAusKennung(const std::string& kennung);
void baueSonderwaffe(Sonderwaffe w, const WaffenHaltung& haltung, WaffenModell& modell);

// Minigun (darstellung/waffen/minigun.cpp, Gruppe „juggernaut“): Modell für die 1.-Person im Anzug und die Prüfbank
// (laufDrehung: Drehwinkel des 6-Lauf-Bündels in Bogenmaß).
void baueMinigun(const WaffenHaltung& haltung, WaffenModell& modell, float laufDrehung = 0.0f);
// Gehäuse der Gegner-Minigun (ohne die 6 drehenden Läufe), in Waffen-Koordinaten wie bisher in szenenbild.cpp.
void baueGegnerMinigunGehaeuse(std::vector<WaffenQuader>& quader);

} // namespace milly
