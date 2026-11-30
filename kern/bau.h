// Der „Bau“ einer Waffe: welches Attachment in welchem Slot steckt, und was
// daraus für die Werte der Waffe folgt (PLAN.md, Abschnitt 5). Dazu seit M4 das
// „Loadout“: Primärwaffe, Pistole, die Bauten aller Waffen und die taktische Granate.
//
// Die Regeln stehen hier im Spielkern und nicht in der Darstellung: So lassen
// sie sich ohne Grafik testen, und im Multiplayer rechnet sie der Server.
#pragma once

#include "kern/werte_typen.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace milly {

// Pro Slot der Name eines Attachments (wie der Abschnitt in attachments.toml).
// Ein leerer Text heißt: In diesem Slot steckt nichts.
struct Bau {
    std::array<std::string, SLOT_ANZAHL> teil;
    // Taktische Granate (M3): false = Blendgranate, true = Rauchgranate.
    // Im Text steht sie als "taktisch=rauch" (fehlt der Eintrag, gilt die Blendgranate).
    // Seit M4 gehört sie zum Loadout; hier bleibt sie für alte Texte und Tests.
    bool rauch = false;

    const std::string& in(Slot slot) const { return teil[static_cast<std::size_t>(slot)]; }
    std::string& in(Slot slot) { return teil[static_cast<std::size_t>(slot)]; }
    bool leer() const;
    int anzahl() const;

    bool operator==(const Bau&) const = default;
};

// Bau als eine Zeile Text, z. B. "optik=rotpunkt,muendung=schalldaempfer".
// Die nackte Waffe ist "-". Der Text enthält keine Leerzeichen.
std::string alsText(const Bau& bau);
// Unlesbare oder unbekannte Einträge werden übersprungen.
Bau bauAusText(const std::string& text);

// Das Teil für diese Waffe (ein Teil kann an mehreren Waffen verschiedene Werte haben).
const AttachmentWerte* findeAttachment(const Werte& werte, const std::string& id,
                                       WaffenKlasse klasse = WaffenKlasse::Sturmgewehr);

// Entfernt Teile, die es (für diese Waffe) nicht gibt oder die im falschen Slot
// stecken. Liefert, wie viele entfernt wurden.
int bereinige(Bau& bau, const Werte& werte, WaffenKlasse klasse = WaffenKlasse::Sturmgewehr);

// Die angebauten Teile, in der Reihenfolge der Slots.
std::vector<const AttachmentWerte*> teileVon(const Werte& werte, const Bau& bau,
                                             WaffenKlasse klasse = WaffenKlasse::Sturmgewehr);

// Alle Teile, die an diese Waffe passen, in der Reihenfolge der Datei.
std::vector<const AttachmentWerte*> teileFuer(const Werte& werte, WaffenKlasse klasse);
// Hat diese Waffe überhaupt ein Teil für diesen Slot? (Die Pistole hat z. B. keinen Unterlauf.)
bool hatSlot(const Werte& werte, WaffenKlasse klasse, Slot slot);

// Rechnet aus der Grundwaffe und den angebauten Teilen die Werte der fertigen
// Waffe aus, einschließlich der Wirkung des Gesamtgewichts.
WaffenWerte berechneWaffe(const Werte& werte, const Bau& bau, WaffenKlasse klasse = WaffenKlasse::Sturmgewehr);

// Hat das Teil mindestens einen Vorteil? (Grundregel aus PLAN.md, Abschnitt 5.
// Kosmetik ist ausgenommen.)
bool hatVorteil(const AttachmentWerte& teil);

// Erzeugt deterministisch aus (klasse, saat) eine voll ausgestattete legendäre Leih-Waffe
// mit seltenem / animiertem Skin und passenden Attachments (ohne gespeicherte Loadouts anzufassen).
Bau generiereLeihWaffeBau(const Werte& werte, WaffenKlasse klasse, std::uint32_t saat);

// --- Loadout (M4; erweitert um Spezialwaffen und 3. Waffenplatz mit Perk „Waffenmeister“) ----
// Primärwaffe, Sekundärwaffe (Pistole oder Spezialwaffe) und – bei aktivem Perk „Waffenmeister“ –
// eine Spezialwaffe auf Platz 3, dazu der Bau jeder Waffe und die taktische Granate.
struct Loadout {
    WaffenKlasse primaer = WaffenKlasse::Sturmgewehr;
    WaffenKlasse sekundaer = WaffenKlasse::Pistole;
    WaffenKlasse spezial = WaffenKlasse::Granatwerfer; // Platz 3, nur mit Perk „Waffenmeister“
    std::array<Bau, WAFFEN_ANZAHL> baue;
    bool rauch = false; // taktische Granate (Alt-Feld, synchron zu taktik == TaktikArt::Rauch)
    ToedlichArt toedlich = ToedlichArt::Splitter;
    TaktikArt taktik = TaktikArt::Blend;
    FeldAusruestungArt feld = FeldAusruestungArt::Munitionskiste;
    // M4b: bis zu drei Perks (Kennung aus perks.toml; leer = Platz frei). Seit M5d (Schritt 16.4) gehört jeder
    // Perk fest zu einem Platz: perks[0] = „Tempo“, perks[1] = „Ausrüstung“, perks[2] = „Überleben“.
    // Direkt nach loadoutAusText stehen sie noch in der Reihenfolge des Textes; erst `bereinige` (bzw.
    // `ordnePerks`) setzt jeden auf seinen Platz.
    std::array<std::string, PERK_PLAETZE> perks;
    // Werkbank-Redesign: 3 konfigurierbare Kill-Serien-Plätze (Standard: UAV / Mörserschlag / Kampf-Overdrive).
    std::array<KillstreakArt, KILLSTREAK_PLAETZE> killstreaks = STANDARD_KILLSTREAKS;

    const Bau& bauVon(WaffenKlasse klasse) const { return baue[static_cast<std::size_t>(klasse)]; }
    Bau& bauVon(WaffenKlasse klasse) { return baue[static_cast<std::size_t>(klasse)]; }
    // Waffe im Platz 0 (Primärwaffe), 1 (Sekundärwaffe) oder 2 (Spezialwaffe mit Perk „Waffenmeister“).
    WaffenKlasse waffeImPlatz(int platz) const {
        if (platz == 0) return primaer;
        if (platz == 2) return spezial;
        return sekundaer;
    }

    TaktikArt effektiveTaktik() const { return (taktik == TaktikArt::Blend && rauch) ? TaktikArt::Rauch : taktik; }

    bool operator==(const Loadout& o) const {
        return primaer == o.primaer && sekundaer == o.sekundaer && spezial == o.spezial && baue == o.baue &&
               toedlich == o.toedlich && effektiveTaktik() == o.effektiveTaktik() && feld == o.feld &&
               perks == o.perks && killstreaks == o.killstreaks;
    }
};

// Ist diese Waffe in einem der aktiven Plätze dieses Loadouts? (Berücksichtigt den 3. Waffenplatz.)
bool istImLoadout(const Loadout& loadout, const Werte& werte, WaffenKlasse klasse);
// Wie viele Waffenplätze sind mit diesen Perks aktiv (2 oder 3)?
int anzahlWaffenPlaetze(const Loadout& loadout, const Werte& werte);

// Ein Loadout, das genau diesen Bau am Sturmgewehr hat (wie vor M4).
Loadout loadoutMit(const Bau& sturmgewehr);

// Als eine Zeile Text ohne Leerzeichen, z. B.
// "primaer=mp;taktisch=rauch;perks=sprintreflex,zaeh;mp:optik=rotpunkt;pistole:muendung=schalldaempfer".
// Ein alter Bau-Text (vor M4) wird als Bau des Sturmgewehrs gelesen.
std::string alsText(const Loadout& loadout);
// Wie alsText, aber nur mit den Bauten der Waffen, die der Spieler mitnimmt (Primär-, Sekundär-, Spezialwaffe), in
// dieser Reihenfolge (25.11.2026). Für das Netz: Ein Loadout mit vielen gebauten Waffen wird sonst länger als die
// Pakete erlauben (Lobby: 512 Zeichen je Spieler); dann fielen ausgerechnet die hinteren Waffen (SKS, AS VAL) weg.
std::string alsTextMitgenommen(const Loadout& loadout);
Loadout loadoutAusText(const std::string& text);
// Entfernt unbekannte Teile und Perks und setzt jeden Perk auf seinen Platz (siehe ordnePerks).
// Liefert, wie viele Teile und Perks entfernt wurden.
int bereinige(Loadout& loadout, const Werte& werte);

// Die Perk-Regel an einer Stelle (M5d, Schritt 16.4): Jeder Perk kommt auf seinen Platz (`platz` in perks.toml).
// Stehen zwei Perks desselben Platzes in der Liste, bleibt der erste (so werden alte Loadouts bereinigt);
// unbekannte und doppelte fallen weg. Perks ohne festen Platz (alte perks.toml) füllen die freien Plätze auf.
// Liefert, wie viele entfernt wurden.
int ordnePerks(std::array<std::string, PERK_PLAETZE>& perks, const Werte& werte);
// Passt dieser Perk in diesen Platz (0 bis 2)?
bool perkPasstInPlatz(const Werte& werte, const std::string& id, int platz);

// Stellt sicher, dass alle 3 Kill-Serien-Plätze gültige, eindeutige Einträge enthalten.
// Liefert, wie viele ungültige oder doppelte Einträge korrigiert wurden.
int ordneKillstreaks(std::array<KillstreakArt, KILLSTREAK_PLAETZE>& killstreaks);
// Setzt eine Kill-Serie in Platz 0..2; steckt sie schon in einem anderen Platz, werden beide Plätze getauscht.
void setzeKillstreakPlatz(Loadout& loadout, int platz, KillstreakArt art);

// Was die Perks des Loadouts zusammen bewirken (M4b).
PerkWirkung perkWirkung(const Werte& werte, const Loadout& loadout);

// --- Kennzahlen für die Werte-Balken der Werkbank ----------------------------
struct Kennzahl {
    const char* name = "";
    const char* einheit = "";
    float wert = 0.0f;
    float min = 0.0f, max = 1.0f; // Bereich des Balkens
    bool hoeherIstBesser = true;
    int nachkommastellen = 0;
};
// Immer dieselben Kennzahlen in derselben Reihenfolge.
std::vector<Kennzahl> kennzahlen(const WaffenWerte& waffe);

// --- Übersichts-Balken der Werkbank (Waffen-Wechsler & Umbau, 30.11.2026) -----------------
// Sechs Balken fassen die Waffe zusammen. Die Skala ist für alle Waffen dieselbe (so lassen sich Waffen
// vergleichen) und läuft nie an den Anschlag: Jede Änderung eines Teils bleibt sichtbar. Höher ist immer besser.
enum class KernBalkenArt : std::uint8_t { Schaden, Feuerrate, Reichweite, Kontrolle, Mobilitaet, Handhabung };
inline constexpr int KERNBALKEN_ANZAHL = 6;
// Ab dieser Änderung der Zahl gilt ein Balken als bewegt (dieselbe Schwelle für die Anzeige und den Test).
inline constexpr float KERNBALKEN_SCHWELLE = 0.05f;
struct KernBalken {
    KernBalkenArt art = KernBalkenArt::Schaden;
    float anteil = 0.0f;    // 0..1: Länge des Balkens
    float zahl = 0.0f;      // die Zahl neben dem Balken (Schaden je Schuss, Schuss/min, Meter bzw. Punkte 0..100)
    int kugeln = 1;         // nur Schaden: Kugeln pro Schuss (Schrot zeigt „24×8“)
    bool flugtempo = false; // nur Reichweite: Projektilwaffe, die Zahl ist das Flugtempo in m/s
};
std::array<KernBalken, KERNBALKEN_ANZAHL> kernBalken(const WaffenWerte& waffe);

// Was sich zwischen zwei Bauten ändert und in keinem der sechs Balken steckt (Zeilen „Außerdem“ in der
// Werkbank), z. B. Lautstärke, Magazin, Durchschlag oder ein Laser. Die Anzeige-Texte stehen in de.toml
// (werkbank_aenderung.<kennung>).
struct WeitereAenderung {
    const char* kennung = "";
    bool schalter = false;  // true: Eigenschaft kommt dazu (nachher = 1) oder entfällt (nachher = 0)
    float vorher = 0.0f, nachher = 0.0f;
    const char* einheit = "";
    int nachkommastellen = 0;
    int wertung = 0;        // +1 besser, -1 schlechter, 0 weder noch
};
std::vector<WeitereAenderung> weitereAenderungen(const WaffenWerte& vorher, const WaffenWerte& nachher);

// --- Echte Praxis-Zahlen für die Werkbank (dynamisch aus Waffen- und Gegnerwerten) ---
struct PraxisWerte {
    float soldatGesundheit = 100.0f; // Referenz-HP aus gegner.toml ([soldat])
    float referenzDistanz = 25.0f;   // Referenz-Entfernung in Metern für TTK
    float schadenNah = 0.0f;         // voller Körperschaden pro Schuss (alle Kugeln)
    float schadenFern = 0.0f;        // Mindest-Körperschaden pro Schuss (ab reichweiteMin)
    float schadenKopfNah = 0.0f;     // voller Kopfschaden pro Schuss
    float schadenKopfFern = 0.0f;    // Mindest-Kopfschaden pro Schuss
    int koerperTrefferNah = 1;       // Körpertreffer bis Soldat tot (<= reichweiteVoll)
    int koerperTrefferFern = 1;      // Körpertreffer bis Soldat tot (>= reichweiteMin)
    int kopfTrefferNah = 1;          // Kopftreffer bis Soldat tot (<= reichweiteVoll)
    int kopfTrefferFern = 1;         // Kopftreffer bis Soldat tot (>= reichweiteMin)
    int koerperTreffer25m = 1;       // Körpertreffer bis Soldat tot auf Referenz-Distanz
    int kopfTreffer25m = 1;          // Kopftreffer bis Soldat tot auf Referenz-Distanz
    float dps = 0.0f;                // Schaden pro Sekunde (nah, gegen Soldat)
    float ttkKoerper25m = 0.0f;      // Zeit bis Kill in Sekunden (Referenz-Distanz, Körper)
    float ttkKopf25m = 0.0f;         // Zeit bis Kill in Sekunden (Referenz-Distanz, Kopf)
    float nachladenTaktisch = 0.0f;  // Sekunden (bei Einzelnachladen: 1 Patrone)
    float nachladenLeer = 0.0f;      // Sekunden (aus leer inkl. Chambern; bei Einzelnachladen: volles Magazin aus leer)
    bool einzelnNachladen = false;   // true: Patrone für Patrone (Schrotflinte, Trommelwerfer)
    int magazin = 1;
    float gewichtKg = 0.0f;
    float hoerweiteMeter = 0.0f;     // Schuss-Hörweite für Gegner (Meter)
};
PraxisWerte berechnePraxisWerte(const Werte& werte, const WaffenWerte& waffe, float referenzDistanz = 25.0f);

// --- Aussehen des Spielers (Spieler-Profil, 30.11.2026) ----------------------------------------
// Was der Spieler im Profil gewählt hat: je eine Kennung aus [profil.<id>] in fortschritt.toml.
// Ein leerer Text heißt: das Standard-Teil (bzw. kein Accessoire). Gilt für den Spieler, nicht je Loadout.
struct Aussehen {
    std::string skin;                   // Charakter-Skin
    std::string kopf, gesicht, ruecken; // Accessoires je Platz
    std::string bild, banner;           // Profilbild und Profilbanner

    bool leer() const {
        return skin.empty() && kopf.empty() && gesicht.empty() && ruecken.empty() && bild.empty() && banner.empty();
    }
    bool operator==(const Aussehen&) const = default;
};
// Als eine Zeile Text ohne Leerzeichen, z. B. "skin=skin_wueste,kopf=kopf_baerenohren,bild=bild_vex".
// Nur belegte Plätze stehen drin; das Standard-Aussehen ist "-".
std::string alsText(const Aussehen& aussehen);
// Unlesbare Einträge und unbekannte Namen werden übersprungen. Ob es die Teile gibt und ob sie frei sind,
// prüft erst wirksamesAussehen (kern/fortschritt.h).
Aussehen aussehenAusText(const std::string& text);

// Das Aussehen fürs Netz (Protokoll v15): je Teil die feste Nummer `nr` aus fortschritt.toml (0 = Standard),
// dazu das Spielerlevel für die Plakette am Profilbild. 7 Bytes, reist nur beim Beitritt und in der Lobby.
struct AussehenNetz {
    std::uint8_t level = 0;
    std::uint8_t skin = 0, kopf = 0, gesicht = 0, ruecken = 0, bild = 0, banner = 0;
    bool operator==(const AussehenNetz&) const = default;
};

// --- Gespeicherte Loadouts -------------------------------------------------------
inline constexpr int BAU_PLAETZE = 5;

struct BauSpeicher {
    Loadout aktuell; // zuletzt benutztes Loadout, wird beim Start geladen
    std::array<Loadout, BAU_PLAETZE> platz;
    std::array<bool, BAU_PLAETZE> belegt{};
    int aktiverPlatz = 0; // aktiver Loadout-Tab (0..BAU_PLAETZE-1)
    // Spieler-Profil: steht als Zeile "aussehen = ..." in derselben Datei (fehlt bei altem Stand -> Standard).
    Aussehen aussehen;
};

// Dynamische Loadout-Plätze (Start mit 1 Slot, mit „+“ bis zu BAU_PLAETZE erweiterbar).
int anzahlLoadoutPlaetze(const BauSpeicher& speicher);
void normalisiereLoadoutPlaetze(BauSpeicher& speicher, const Loadout& fallback);
int fuegeLoadoutPlatzHinzu(BauSpeicher& speicher, const Loadout& vorlage = Loadout{});
bool loescheLoadoutPlatz(BauSpeicher& speicher, int index);

// Fehlt die Datei, kommt ein leerer Speicher zurück (nackte Waffen).
// Alte Dateien (vor M4, nur der Bau des Sturmgewehrs) werden mitgelesen.
std::string alsText(const BauSpeicher& speicher);
BauSpeicher bauSpeicherAusText(const std::string& text, const Werte& werte);
BauSpeicher ladeBauSpeicher(const std::string& datei, const Werte& werte);
bool speichereBauSpeicher(const BauSpeicher& speicher, const std::string& datei);

} // namespace milly
