// Interne gemeinsame Schnittstelle der 4 Werkbank-Ansichten:
//   1. Loadout-Hauptmenü   (darstellung/werkbank_loadout.cpp)
//   2. Waffen-Wechsler     (darstellung/werkbank_wechsler.cpp)
//   3. Waffen-Umbau        (darstellung/werkbank_umbau.cpp)
//   4. Skins & Anhänger    (darstellung/werkbank_skins.cpp)
// Gemeinsame Steuerung, Routing, Kopfzeile und Zeichen-Bausteine stehen in darstellung/werkbank_menue.cpp,
// die Waffenwerte-Bausteine (Balken, „Außerdem“, Werte-Liste) in darstellung/werkbank_werte.cpp.
#pragma once

#include "darstellung/menue.h"
#include "darstellung/menue_hilfe.h"

#include <imgui.h>

#include <cstdint>
#include <string>
#include <vector>

namespace milly::werkbank {

// Hinweis zur Namensgebung: `milly::WerkbankAnsicht` existiert bereits als 3D-Kamerazustand in
// `darstellung/szenenbild.h`. Die 4 UI-Ansichten heißen deshalb `milly::WerkbankSeite` (in `menue.h`).
using Ansicht = ::milly::WerkbankSeite;

// Gemeinsame Farben der Werkbank-Ansichten (abgestimmt auf die 4 Ziel-Mockups).
inline constexpr ImU32 GRUEN = IM_COL32(110, 215, 120, 255);
inline constexpr ImU32 ROT_TON = IM_COL32(235, 95, 85, 255);
inline constexpr ImU32 HELL = IM_COL32(238, 240, 244, 255);
inline constexpr ImU32 BLASS = IM_COL32(168, 174, 184, 255);
inline constexpr ImU32 DUNKEL_BG = IM_COL32(14, 18, 24, 224);
inline constexpr ImU32 KARTE_BG = IM_COL32(20, 26, 34, 226);
inline constexpr ImU32 KARTE_RAND = IM_COL32(58, 68, 82, 210);
inline constexpr ImU32 SCHRIFT_DUNKEL = IM_COL32(18, 15, 10, 255);

// Was ein Attachment bewirkt (grün = Vorteil, rot = Nachteil, neutral = 0).
struct Wirkung {
    const char* symbol = nullptr; // nullptr = reine Text-Besonderheit
    std::string kurz;             // z. B. "+10 %"
    std::string text;             // voller Erklärungssatz für Tooltip
    int wertung = 0;              // +1 Vorteil, -1 Nachteil, 0 neutral
};

// Gemeinsamer Arbeitskontext, der an alle 4 Werkbank-Ansichten übergeben wird.
struct WerkbankKontext {
    WerkbankDaten& daten;
    const Werte& werte;
    const Stil& stil;
    Loadout& loadout;
    WaffenKlasse& waffe;       // aktuell gezeigte / umgebaute Waffe
    BauSpeicher& speicher;
    WerkbankAnsicht& ansicht;  // 3D-Drehung, Kippen, Zoom, Einbau-Ruck (aus szenenbild.h)
    const Fortschritt* fortschritt = nullptr;
    WerkbankErgebnis& ergebnis;

    // Bildschirm & Skalierung
    ImVec2 fensterGroesse{};
    float m = 1.0f;            // stil.mass (1.0 bei 1080p)
    float mass = 1.0f;         // std::max(1.0f, hoehe / 1080.0f)
    float zeile = 21.0f;       // ImGui::GetTextLineHeight()

    // Gemeinsamer Zustand (lebt in Menue)
    WerkbankSeite& seite;
    int& wechslerPlatz;          // 0 = Primär, 1 = Sekundär, 2 = Spezial
    int& wechslerKategorie;      // gewählte WaffenKategorie im Wechsler (-1 = automatisch)
    int& wechslerAuswahlWaffe;   // im Wechsler markierte Waffe (-1 = Waffe des Platzes)
    int& aktiverLoadoutTab;      // 0..BAU_PLAETZE-1 (LOADOUT 1..5)
    int& offenerPerkPlatz;       // -1 = zugeklappt, 0..2 = aufgeklappter Perk-Platz
    int& offenerKillstreakPlatz; // -1 = zugeklappt, 0..2 = aufgeklappter Kill-Serien-Platz
    int& loeschenScharf;         // -1 = keiner, 0..4 = zweistufiges Löschen scharf
    double& loeschenScharfSeit;

    // Zustand für View 3 (Umbau) & View 4 (Skins & Anhänger)
    int& aktiverSlot;            // 0..SLOT_ANZAHL-1
    bool& popoverOffen;          // View 3: schwebendes Auswahl-Popover offen
    bool& alleWerteOffen;        // View 3: Details-Spalte rechts offen (Taste 1 / Knopf „Details“)
    bool& praxisAnsicht;         // (nicht mehr benutzt; bleibt für den gespeicherten Menü-Zustand)
    bool& uiAusgeblendet;        // View 3 & 4: [H] UI ausblenden
    std::uint64_t& zufallsBauZaehler;
    int& skinKategorieFilter;    // View 4: -1 = Alle, 0..SKIN_KATEGORIE_ANZAHL-1
    bool& anhaengerModus;        // View 4: false = Tarnmuster, true = Anhänger
    std::string& skinAuswahlId;  // View 4: aktuell im Info-Feld gezeigte Skin-/Anhänger-ID

    // Bequeme Helfer für Fortschritt, NEU-Marken und Test-Orte
    bool teilIstFrei(WaffenKlasse k, const std::string& id) const;
    std::string teilSperrGrund(WaffenKlasse k, const std::string& id) const;
    bool waffeIstFrei(WaffenKlasse k) const;
    bool istNeuEintrag(const std::string& schluessel) const;
    void markiereGesehen(const std::string& schluessel) const;
    void merkeOrt(const std::string& name) const;
    void merkeOrtPunkt(const std::string& name, float x, float y) const;
    unsigned int skinVorschauTextur(const std::string& id) const {
        if (!daten.skinVorschauen) return 0;
        const auto it = daten.skinVorschauen->find(id);
        return it != daten.skinVorschauen->end() ? it->second : 0;
    }
};

// --- Schriften & Fach-Helfer (implementiert in werkbank_menue.cpp) ---
ImFont* schriftFett();
ImFont* schriftNormal();
std::string slotSymbol(Slot s);
const char* kategorieKurzText(WaffenKategorie kat);
std::vector<Wirkung> wirkungenVon(const AttachmentWerte& a);
const char* kennzahlSymbol(const char* name);
std::string kurzerSperrStand(const Werte& werte, const Fortschritt* f, WaffenKlasse klasse, const std::string& id);
bool hatNeueTeileFuerWaffe(const WerkbankKontext& ctx, WaffenKlasse klasse);
bool hatNeueTeileFuerSlot(const WerkbankKontext& ctx, WaffenKlasse klasse, Slot slot);

// --- Gemeinsame UI-Bausteine (implementiert in werkbank_menue.cpp) ---
void zeichneTafelRahmen(ImDrawList* dl, ImVec2 a, ImVec2 b, float rund, float deckkraft = 0.90f,
                        bool akzent = false, float randStaerke = 1.0f);
void zeichneNeuMarke(ImDrawList* dl, float x, float y, float hoehe);
float neuMarkeBreite(float hoehe);
void zeichneXpBalken(ImDrawList* dl, ImVec2 a, float breite, float hoehe, float anteil);
bool zeichnePillKnopf(const char* id, const char* text, ImVec2 groesse, bool aktiv, bool betont = false,
                      bool deaktiviert = false, const char* symbolLinks = nullptr,
                      const char* symbolRechts = nullptr, float schriftFaktor = 0.88f);
bool zeichneSymbolKachel(const char* kennung, const char* symbol, ImVec2 groesse, int zustand,
                         float symbolHoehe, const char* unterzeile = nullptr);
bool zeichneSymbolKnopf(const char* kennung, const char* symbol, float kante, const char* hinweis,
                        bool rot = false, bool scharf = false);

// Gemeinsame Kopfzeile für View 3 (Umbau) und View 4 (Skins & Anhänger).
// Links: „← LOADOUT“ + Waffenname · Kategorie · LV N | Mitte: „UMBAU“ | „SKINS & ANHÄNGER“
// Rechts: „[H] UI ausblenden“, „Schießstand“, „ZURÜCK [B]“.
// Liefert die Höhe der Kopfzeile in Pixeln.
float zeichneWaffenHeader(WerkbankKontext& ctx);

// Gemeinsame 3D-Kamerasteuerung (Maus ziehen = drehen/kippen, Mausrad = zoomen) innerhalb eines Bühnenbereichs.
void verarbeiteWaffenKamera(WerkbankKontext& ctx, ImVec2 buehneMin, ImVec2 buehneMax);

// --- Gemeinsame Waffenwerte-Bausteine (implementiert in werkbank_werte.cpp) ---
// Die sechs Übersichts-Balken (Wechsler & Umbau). Mit `vergleich` färbt sich der Unterschied zu diesem Bau grün
// (besser) bzw. rot (schlechter); `mitDelta` schreibt die Änderung als Zahl dahinter. Zeichnet ab `ort` in das
// aktuelle Fenster (legt je Zeile ein unsichtbares Element für den Erklär-Hinweis an).
float kernBalkenBlockHoehe(const WerkbankKontext& ctx);
void zeichneKernBalkenBlock(WerkbankKontext& ctx, ImDrawList* dl, ImVec2 ort, float breite, const WaffenWerte& gezeigt,
                            const WaffenWerte* vergleich, bool mitDelta);
// Zeilen „Außerdem“: was sich von `jetzt` zu `dann` ändert und in keinem Balken steckt. Liefert die Zeilenzahl.
int zeichneWeitereAenderungen(WerkbankKontext& ctx, ImDrawList* dl, ImVec2 ort, float breite, const WaffenWerte& jetzt,
                              const WaffenWerte& dann, int maxZeilen);
// Alle genauen Werte als Liste (Details-Spalte in View 3); mit Vorschau als „alt → neu“ in Grün/Rot.
void zeichneAlleWerteListe(WerkbankKontext& ctx, const WaffenWerte& wJetzt, const WaffenWerte& wDann, bool hatVorschau);
// Praxis-Tabelle der Details-Spalte (implementiert in werkbank_menue.cpp).
void zeichnePraxisTabelle(WerkbankKontext& ctx, const WaffenWerte& wNackt, const WaffenWerte& wJetzt,
                          const WaffenWerte& wDann, bool hatVorschau);

// Wendet einen deterministisch-abwechslungsreichen Zufalls-Bau auf ctx.waffe an.
void wendeZufallsBauAn(WerkbankKontext& ctx);

// --- Die 4 Ansichten ---
void zeichneWerkbankLoadout(WerkbankKontext& ctx);   // darstellung/werkbank_loadout.cpp
void zeichneWerkbankWechsler(WerkbankKontext& ctx);  // darstellung/werkbank_wechsler.cpp
void zeichneWerkbankUmbau(WerkbankKontext& ctx);     // darstellung/werkbank_umbau.cpp
void zeichneWerkbankSkins(WerkbankKontext& ctx);     // darstellung/werkbank_skins.cpp

} // namespace milly::werkbank
