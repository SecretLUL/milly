// Die leichten Grundtypen der Werte (Refactoring Phase 3, 29.11.2026): Slots, Waffenklassen, Ausrüstungs- und
// Killserien-Arten, Tarnmuster und das einzelne Attachment. Sie ändern sich selten. kern/werte.h mit den vielen
// Zahlen-Strukturen (Waffen, Gegner, Wellen, Perks) bindet diese Datei ein; wer nur Bau, Loadout oder ein Waffenmodell
// braucht (kern/bau.h, darstellung/waffenmodell.h, alle 19 Waffen-Dateien), muss so nicht bei jeder neuen Zahl in
// kern/werte.h neu übersetzt werden.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace milly {

// Nur als Referenz/Zeiger gebraucht; vollständig in kern/werte.h.
struct Werte;
struct WaffenWerte;
struct PerkWirkung;

// --- Attachments (PLAN.md, Abschnitt 5) -------------------------------------

// Die Slots einer Waffe. Pro Slot passt genau ein Teil.
enum class Slot : std::uint8_t {
    Optik,
    Muendung,
    Lauf,
    Unterlauf,
    Magazin,
    Munition,
    Schaft,
    Griff,
    Seitenschiene,
    Abzug,
    UmbauKit,
    Kosmetik,  // Tarnmuster (die Kennung bleibt "kosmetik", damit alte Bauten lesbar bleiben)
    Anhaenger, // M4b: eigener Platz, damit Tarnmuster und Anhänger zugleich passen
};
inline constexpr int SLOT_ANZAHL = 13;
// Nur Aussehen: Tarnmuster und Anhänger.
inline bool istKosmetik(Slot slot) { return slot == Slot::Kosmetik || slot == Slot::Anhaenger; }

// Name des Slots in den Textdateien, z. B. "muendung".
const char* slotKennung(Slot slot);
// Name des Slots zum Anzeigen, z. B. "Mündung".
const char* slotTitel(Slot slot);
std::optional<Slot> slotAusKennung(const std::string& kennung);

enum class OptikArt : std::uint8_t { Keine, Rotpunkt, Holo, Zielfernrohr, Waermebild };
enum class UnterlaufArt : std::uint8_t { Keine, Granatwerfer, Schrotflinte };
// Wirkung einer Projektilwaffe beim Aufprall (M32 GL = Explosion, Taktische Armbrust = Bolzen/Spreng/Blend/Rauch, RPG-7 = Rakete).
enum class ProjektilWirkung : std::uint8_t { Explosion, Bolzen, Sprengbolzen, Blendbolzen, Rauchbolzen, Rakete };

// Ausrüstungs-Typen (v9): Tödlich (G), Taktik (Q), Feld-Ausrüstung (C).
enum class ToedlichArt : std::uint8_t { Splitter = 0, Molotov = 1, C4 = 2, Claymore = 3 };
inline constexpr int TOEDLICH_ANZAHL = 4;
const char* toedlichKennung(ToedlichArt art);
std::optional<ToedlichArt> toedlichAusKennung(const std::string& kennung);

enum class TaktikArt : std::uint8_t { Blend = 0, Rauch = 1, Stim = 2 };
inline constexpr int TAKTIK_ANZAHL = 3;
const char* taktikKennung(TaktikArt art);
std::optional<TaktikArt> taktikAusKennung(const std::string& kennung);

// Feld-Ausrüstung [C]. Die Zahlenwerte stehen in Spielständen/Loadouts und im Netz: nie verschieben, nur hinten anfügen.
// Neu (Grundgerüst 29.11.2026, Gruppe „feld“): Sanitäter-Station, Spezial-Magazin, Notfall-Adrenalin.
enum class FeldAusruestungArt : std::uint8_t {
    Munitionskiste = 0,
    Plattenkiste = 1,
    SanitaeterStation = 2, // Koffer mit grünem Heil-Ring (Werte: [feld_sanitaeter] in spieler.toml)
    SpezialMagazin = 3,    // lädt sofort panzerbrechende Munition (Werte: [feld_spezialmagazin])
    NotfallAdrenalin = 4,  // einmaliges Selbst-Aufstehen bei Tod/Am-Boden (Werte: [feld_adrenalin])
};
inline constexpr int FELD_ANZAHL = 5;
const char* feldKennung(FeldAusruestungArt art);
std::optional<FeldAusruestungArt> feldAusKennung(const std::string& kennung);
// Anzeige-Daten einer Feld-Ausrüstung (Werkbank, HUD): Texte über de.toml-Schlüssel, Symbol aus assets/symbole.
struct FeldInfo {
    FeldAusruestungArt art = FeldAusruestungArt::Munitionskiste;
    const char* kennung = "";      // wie feldKennung (Loadout-Text „feld=…“)
    const char* symbol = "";       // SVG-Symbolname, z. B. "feld_munition"
    const char* kurzSchluessel = "";
    const char* kurzStandard = "";
    const char* langSchluessel = "";
    const char* langStandard = "";
    const char* infoSchluessel = "";
    const char* infoStandard = "";
};
FeldInfo feldInfo(FeldAusruestungArt art);
// Munitions- und Plattenkiste stellen eine Kiste auf; die drei neuen Feld-Ausrüstungen (Gruppe „feld“) nicht.
inline bool istFeldKiste(FeldAusruestungArt art) {
    return art == FeldAusruestungArt::Munitionskiste || art == FeldAusruestungArt::Plattenkiste;
}

// Kill-Serien (zukunftssicheres Datenmodell: 3 Plätze im Loadout, erweiterbarer Pool).
struct KillstreakWerte;
// Zahlenwerte stehen in Spielständen/Loadouts und im Netz (KillstreakBereit: wert = Art + 1): nie verschieben.
enum class KillstreakArt : std::uint8_t {
    Uav = 0,
    Moerserschlag = 1,
    Overdrive = 2,
    // --- Grundgerüst 29.11.2026 (Ammar): 5 neue Killserien ---
    StoerImpuls = 3,     // Gruppe „luftschlag“: EMP-Überflug, kartenweiter Kurz-Stun + Debuff ([ks_stoerimpuls])
    SpielerSentry = 4,   // Gruppe „geschuetz“: aufstellbares Selbstschuss-Geschütz ([ks_sentry])
    JaegerDrohnen = 5,   // Gruppe „geschuetz“: 3 Kamikaze-Drohnen ([ks_drohnen])
    Napalm = 6,          // Gruppe „luftschlag“: per Laser gesetzter Brand-Teppich ([ks_napalm])
    JuggernautAnzug = 7, // Gruppe „juggernaut“: Anzug mit eigener Minigun + Bonus-Panzerung ([ks_juggernaut])
};
inline constexpr int KILLSTREAK_ANZAHL = 8;
inline constexpr int KILLSTREAK_PLAETZE = 3;
inline constexpr std::array<KillstreakArt, KILLSTREAK_PLAETZE> STANDARD_KILLSTREAKS = {
    KillstreakArt::Uav,
    KillstreakArt::Moerserschlag,
    KillstreakArt::Overdrive,
};
struct KillstreakInfo {
    KillstreakArt art = KillstreakArt::Uav;
    const char* kennung = "";                // Serialisierung, z. B. "uav", "moerser", "overdrive"
    const char* nameSchluessel = "";         // de.toml-Schlüssel für den Anzeigenamen
    const char* kurzSchluessel = "";         // de.toml-Schlüssel für den Kurznamen
    const char* beschreibungSchluessel = ""; // de.toml-Schlüssel für die 1-Zeilen-Beschreibung
    const char* symbol = "";                 // SVG-Symbolname (z. B. "streak_uav")
    int standardKills = 5;                   // Standard-Kills ohne Werte-Datei (5 / 9 / 13)
    // Ersatztexte, falls ein de.toml-Schlüssel fehlt, und die Akzentfarbe im HUD (Grundgerüst 29.11.2026).
    const char* nameStandard = "";
    const char* kurzStandard = "";
    const char* beschreibungStandard = "";
    unsigned int farbe = 0xFFFFFF;           // 0xRRGGBB
};
const char* killstreakKennung(KillstreakArt art);
std::optional<KillstreakArt> killstreakAusKennung(const std::string& kennung);
KillstreakInfo killstreakInfo(KillstreakArt art);
int killstreakKills(const KillstreakWerte& ks, KillstreakArt art);
// Fortschritt eines (nicht bereiten) Killserien-Platzes für die Anzeige „x/N“: Ein Platz wird bei jedem Vielfachen
// seiner Kill-Zahl wieder bereit (Bugfix 29.11.2026), also zählt die Anzeige nach dem Einsatz von 0 neu hoch.
int killstreakFortschritt(int serie, int benoetigt);
const char* killstreakPlatzTaste(int platz); // 0 -> "[4]", 1 -> "[5]", 2 -> "[6]"
// Tarnmuster (M4b, erweitert): wie die Tarnfarbe auf der Waffe gezeichnet wird.
enum class TarnMuster : std::uint8_t {
    Keins,
    Flecken,
    Streifen,
    Pixel,
    Gold,
    Diamant,
    Arktis,
    Carbon,
    Splitter,
    Wabe,
    BlutTiger,
    Warnung,
    Topografie,
    Prototyp,
    Viper,
    Marmor,
    Endzeit,
    Splatter,
    Chrom,
    Kupfer,
    Damast,
    Titan,
    Obsidian,
    Rubin,
    Smaragd,
    Magma,
    Plasma,
    Platine,
    Blitz,
    Datenstrom,
    Galaxie,
    Quecksilber,
    Biohazard,
    Hologramm,
    DunkleMaterie,
    Ueberhitzt,
    SerienEnergie,
    Leopard,
    LeopardPink,
};

// Kategorien für Waffen-Skins im Kosmetik-Slot.
enum class SkinKategorie : std::uint8_t {
    Taktik = 0,
    Design = 1,
    Metall = 2,
    Animiert = 3,
    Reaktiv = 4,
};
inline constexpr int SKIN_KATEGORIE_ANZAHL = 5;
const char* skinKategorieKennung(SkinKategorie k);
const char* skinKategorieName(SkinKategorie k);

// Die Waffen des Spielers (M4). Im Programm stehen nur diese Klassen; die
// echten Namen stehen allein in waffen.toml (PLAN.md, Abschnitt 4).
// Neue Waffen stehen immer am Ende, damit die Nummern älterer Waffen in Spielständen und Aufnahmen gleich bleiben.
enum class WaffenKlasse : std::uint8_t {
    Sturmgewehr,
    Mp,
    Schrotflinte,
    Pistole,
    Scharfschuetze,
    Lmg,
    Granatwerfer,
    Dmr,
    SturmgewehrLeise,
    // --- waffen-dev: 6 neue Waffen ---
    Deagle,
    Revolver,
    Aa12,
    P90,
    Vector,
    Armbrust,
    // --- Mega-Update (v9) ---
    Rpg,
    // --- Boss-Offensive Phase 1: M2 Flammenwerfer (Spezialwaffe) ---
    Flammenwerfer
};
inline constexpr int WAFFEN_ANZAHL = 17;
inline constexpr int MAX_WAFFEN_PLAETZE = 3; // Primär + Sekundär (+ Spezialwaffe mit Perk „Waffenmeister“)

// Name der Klasse in den Textdateien, z. B. "mp".
const char* waffenKennung(WaffenKlasse klasse);
std::optional<WaffenKlasse> waffeAusKennung(const std::string& kennung);
// Rollen der Waffenklassen: Primärwaffen (Platz 1), Pistolen (Platz 2), Spezialwaffen (Platz 2 oder mit Waffenmeister Platz 3).
inline bool istPistole(WaffenKlasse klasse) {
    return klasse == WaffenKlasse::Pistole || klasse == WaffenKlasse::Deagle || klasse == WaffenKlasse::Revolver;
}
inline bool istSpezial(WaffenKlasse klasse) {
    return klasse == WaffenKlasse::Granatwerfer || klasse == WaffenKlasse::Armbrust || klasse == WaffenKlasse::Rpg ||
           klasse == WaffenKlasse::Flammenwerfer;
}
inline bool istSekundaer(WaffenKlasse klasse) { return istPistole(klasse) || istSpezial(klasse); }
inline bool istPrimaer(WaffenKlasse klasse) { return !istSekundaer(klasse); }

// --- Waffen-Kategorien (M5d, Ammar 24.11.2026: später kommen in jede Kategorie mehrere Waffen) --------
// Die Menüs zeigen erst die Kategorien und dann die Waffen der gewählten Kategorie. Zu welcher Kategorie eine
// Waffe gehört, steht an genau einer Stelle (waffenKategorie in kern/werte.cpp).
enum class WaffenKategorie : std::uint8_t {
    Sturmgewehre,
    Maschinenpistolen,
    Schrotflinten,
    Dmr,
    Scharfschuetzengewehre,
    Lmgs,
    Pistolen,
    Spezialwaffen
};
inline constexpr int KATEGORIE_ANZAHL = 8;
WaffenKategorie waffenKategorie(WaffenKlasse klasse);
// Kennung für Dateien (z. B. das Symbol `kategorie_sturmgewehre.svg`) und Name zum Anzeigen („Sturmgewehre“).
const char* kategorieKennung(WaffenKategorie kategorie);
const char* kategorieName(WaffenKategorie kategorie);
// Kurzes reines Text-Kürzel für Werkbank & Waffen-Wechsler (AR, SMG, SCHROT, DMR, SNIPER, LMG, PISTOLE, SPEZIAL).
const char* kategorieKurzName(WaffenKategorie kategorie);
inline const char* waffenKategorieKurzName(WaffenKlasse klasse) {
    return kategorieKurzName(waffenKategorie(klasse));
}
// Zu welcher Gruppe gehört die Kategorie im Loadout?
inline bool istPrimaerKategorie(WaffenKategorie kategorie) {
    return kategorie != WaffenKategorie::Pistolen && kategorie != WaffenKategorie::Spezialwaffen;
}
inline bool istSekundaerKategorie(WaffenKategorie kategorie) {
    return kategorie == WaffenKategorie::Pistolen || kategorie == WaffenKategorie::Spezialwaffen;
}
inline bool istSpezialKategorie(WaffenKategorie kategorie) { return kategorie == WaffenKategorie::Spezialwaffen; }

// Ein Attachment, so wie es in werte/attachments.toml steht. Ein Teil, das an
// mehrere Waffen passt, steht hier einmal pro Waffe (mit den Werten für diese Waffe).
// „relativ“ heißt: 0.10 = 10 % mehr, -0.15 = 15 % weniger.
struct AttachmentWerte {
    std::string id;           // Name des Abschnitts, z. B. "muendungsbremse"
    std::string name;         // zum Anzeigen, z. B. "Mündungsbremse"
    std::string beschreibung; // ein Satz für die Werkbank
    std::string modell;       // wie das Teil an der Waffe aussieht
    Slot slot = Slot::Optik;
    WaffenKlasse klasse = WaffenKlasse::Sturmgewehr; // für diese Waffe gelten die Werte
    float gewichtKg = 0.0f;

    // relative Änderungen
    float schaden = 0, feuerrate = 0, reichweite = 0;
    float rueckstossHoch = 0, rueckstossSeite = 0;
    float streuungHuefte = 0, streuungZiel = 0;
    float zielzeit = 0, sprintZuSchuss = 0, laufTempo = 0, nachladezeit = 0;
    float zielTempo = 0, rutschTempo = 0; // relativ: Lauftempo beim Zielen (ADS-Strafe) & Rutsch-Schub
    float magazin = 0, lautstaerke = 0, muendungsfeuer = 0;
    float schadenUngepanzert = 0, schadenGepanzert = 0;

    // feste Änderungen
    float durchschlag = 0; // Meter Wand, wird addiert
    float zoom = 0;        // Vergrößerung der Optik (0 = keine Änderung)

    // besonderes Verhalten
    OptikArt optik = OptikArt::Keine;
    UnterlaufArt unterlauf = UnterlaufArt::Keine;
    bool schalldaempfer = false, leuchtspurAus = false, laser = false, lampe = false, feuermodi = false;
    float zweibeinRueckstoss = 0;     // relativ, gilt nur aufgelegt (0 = kein Zweibein)
    float schnellesNachladen = 0;     // relativ, gilt für jedes zweite Nachladen
    float feuerstossFeuerrate = 0;    // relativ, gilt im Feuerstoß
    float brandSchadenProSekunde = 0, brandDauer = 0;
    bool hatFarbe = false;
    std::uint32_t farbe = 0; // 0xRRGGBB (Tarnfarbe oder Farbmarke)

    // --- M4 ---
    float ziehen = 0;         // relativ: Zeit, um die Waffe zu ziehen
    float schrotStreuung = 0; // relativ: Kegel der Schrotkugeln
    int kugeln = 0;           // fest: so viele Kugeln pro Schuss (0 = keine Änderung)
    bool ohnePumpe = false;   // Schrotflinte schießt ohne Pumpen
    int schnellePatronen = 0; // so viele Patronen jedes Nachladens gehen schneller (mit schnelles_nachladen)

    // --- M4b ---
    TarnMuster muster = TarnMuster::Keins; // Tarnmuster: Flecken, Streifen, Pixel, Gold, Diamant, ...
    SkinKategorie skinKategorie = SkinKategorie::Taktik;

    // --- Sniper-Einschub ---
    float wackeln = 0;            // relativ: Wackeln im Zielfernrohr
    bool helmDurchschlag = false; // der Schuss geht durch den Helm des Gepanzerten (L115A3 mit panzerbrechender Munition)

    // --- Neue Waffen (M249 / M32 GL) ---
    float explosionsRadius = 0;      // relativ: Explosionsradius von Projektilwaffen
    float projektilTempo = 0;        // relativ: Fluggeschwindigkeit von Projektilwaffen
    bool keinEinzelnNachladen = false; // Schnelllader-Trommel: lädt alle Kammern in einem Zug

    // --- waffen-dev: Armbrust-Bolzen & Projektil-Umbauten ---
    bool hatProjektilWirkung = false;
    ProjektilWirkung projektilWirkung = ProjektilWirkung::Explosion;
    float explosionsRadiusFest = 0.0f; // Meter: fester Explosionsradius (z. B. Sprengspitzen-Bolzen)
    float projektilZuender = 0.0f;     // Sekunden: Haft-Zünder nach Aufprall (z. B. Sprengbolzen)
};

// Perk-Plätze im Loadout (Tempo / Ausrüstung / Überleben).
inline constexpr int PERK_PLAETZE = 3;

} // namespace milly
