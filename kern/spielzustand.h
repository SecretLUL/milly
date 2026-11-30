// Der Zustand des Spiels (Szene „spiel“) nach einem Takt: alles, was die
// Darstellung zum Zeichnen braucht. Reine Daten, keine Regeln.
#pragma once

#include "kern/feld_neu.h"
#include "kern/figuren.h"
#include "kern/ks_geschuetz.h"
#include "kern/ks_juggernaut.h"
#include "kern/ks_luftschlag.h"
#include "kern/mathe.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace milly {

inline constexpr int MAX_KOOP_SPIELER = 10;
inline constexpr float KOOP_AUSBLUT_DAUER = 30.0f;  // Sekunden am Boden, bevor man ausblutet
inline constexpr float KOOP_AUFHEBE_DAUER = 3.0f;   // Sekunden [E] halten zum Aufheben
inline constexpr float KOOP_AUFHEBE_WEITE = 2.6f;   // Meter Abstand zum Aufheben

enum class VexBuffArt : std::uint8_t {
    Keiner = 0,
    Schaden = 1,
    Tempo = 2,
    Feuerrate = 3,
    Nachladen = 4,
};

struct SpielerZustand {
    Vec3 ort;   // Punkt zwischen den Füßen
    Vec3 tempo;  // gewolltes Tempo (aus Tasten, Sprung und Schwerkraft)
    Vec3 bewegt; // tatsächliches Tempo im letzten Takt (z. B. 0 vor einer Wand)
    float augenhoehe = 1.65f;
    float gier = 0.0f, neigung = 0.0f; // Blick laut Eingabe (ohne Rückstoß)
    // Rückstoß: wird zum Blick addiert. Dorthin schaut die Kamera und fliegt die Kugel.
    float rueckstossGier = 0.0f, rueckstossNeigung = 0.0f;
    float duckAnteil = 0.0f;   // 0 = steht, 1 = ganz geduckt
    float zielAnteil = 0.0f;   // 0 = Hüfte, 1 = ganz im Visier
    float sprintAnteil = 0.0f; // 0 = Waffe schussbereit, 1 = voller Sprint
    bool amBoden = true, rutscht = false, klettert = false, tot = false;
    float kletterAnteil = 0.0f; // M5b: Fortschritt beim Klettern (0..1, nur fürs Aussehen der Hände)
    float gesundheit = 100.0f, gesundheitMax = 100.0f;
    float neustartRest = 0.0f; // Sekunden bis zum Neustart nach dem Tod

    // --- Ausrüstung (M3; außerhalb des Wellen-Modus bleibt alles auf 0) ---
    float panzerung = 0.0f, panzerungMax = 0.0f;
    int ersatzPlatten = 0;
    float plattenAnteil = 0.0f;  // Fortschritt beim Einsetzen einer Platte (0 = setzt keine ein)
    int splitterGranaten = 0, taktischeGranaten = 0;
    int taktischArt = 2;         // GRANATE_BLEND oder GRANATE_RAUCH
    int granateInHand = 0;       // Art der Granate, deren Zünder gerade in der Hand läuft (0 = keine)
    float granateKochen = 0.0f;  // so lange läuft der Zünder schon
    float wurfAnteil = 0.0f;     // Wurfbewegung (1 direkt nach dem Wurf, fällt auf 0)
    float messerAnteil = 0.0f;   // Fortschritt des Messerstichs (0 = kein Stich)
    // --- M4 ---
    float wechselAnteil = 0.0f;  // Waffenwechsel: 0 = Waffe oben, 1 = ganz unten
    // --- M5a ---
    float inspektion = 0.0f;     // Waffe ansehen (Taste I): Sekunden seit dem Beginn, 0 = nicht. Nur fürs Auge.
    float inspektionAbbruch = 0.0f; // abgebrochen: so weit war es (die Waffe geht in INSPEKTION_ZURUECK zurück)
    float inspektionZurueck = 0.0f; // Rest der Zeit, in der die Waffe nach einem Abbruch zurückgeht
    // --- Sniper-Einschub ---
    // Wackeln im Visier (Bogenmaß). Es steckt schon in rueckstossGier/-Neigung (dorthin schauen Kamera und Kugel).
    float wackelGier = 0.0f, wackelNeigung = 0.0f;
    float atem = 1.0f;       // Luft zum Atem-Anhalten: 1 = voll, 0 = leer
    bool atemHaelt = false;  // hält gerade den Atem an (Umschalt im Visier)
    float atemNot = 0.0f;    // Rest der Zeit nach dem Anhalten, in der das Bild stärker wackelt
    // --- Koop-Einschub ---
    bool amBodenLiegt = false;      // Downed: liegt am Boden, kann aufgehoben werden
    float ausblutRest = 0.0f;       // verbleibende Sekunden bis zum Ausbluten
    bool ausgeblutet = false;       // ausgeblutet: Zuschauer bis zur nächsten Welle
    float aufhebeFortschritt = 0.0f;// 0..1: wie weit man gerade aufgehoben wird
    float hebeAufAnteil = 0.0f;     // 0..1: wie weit man selbst gerade einen Mitspieler aufhebt
    int hebeAufZiel = -1;           // Platz des Mitspielers, den man gerade aufhebt (-1 = keiner)
    bool kannAufheben = false;      // ein am Boden liegender Mitspieler ist in Reichweite für [E]
    // --- koop-wellen-dev ---
    float aufhebSchutzRest = 0.0f;  // Sekunden Schadensschutz nach erfolgreichem Aufheben (Helfer & Aufgehobener)
    // --- Mega-Update (v9): Ausrüstung, Feld, Buffs, Killstreaks ---
    std::uint8_t toedlichArt = 0;    // ToedlichArt als Zahl (0=Splitter, 1=Molotov, 2=C4, 3=Claymore)
    std::uint8_t feldArt = 0;        // FeldAusruestungArt als Zahl (0=Munition, 1=Platten, 2=Sanitäter, 3=Spezial-Mag., 4=Adrenalin)
    float feldLadung = 0.0f;         // 0..1: Ladung der Feld-Ausrüstung (C)
    float stimRest = 0.0f;           // Sekunden Restdauer des Stim-Temposchubs
    float stimAnteil = 0.0f;         // 0..1: Fortschritt der Stim-Injektionsanimation
    bool hatC4Aktiv = false;         // mindestens ein eigenes C4 liegt in der Welt
    bool kannInteragieren = false;   // interagierbares Welt-Objekt / seltene Beute in [E]-Reichweite
    std::uint8_t interaktionArt = 0; // 0=keine, 1=Munitionskiste, 2=Plattenkiste, 3=Nachschub, 4=Leihwaffe
    int killstreak = 0;              // Kills ohne Tod / Am-Boden
    std::uint8_t streakBereitMaske = 0; // Bit i = Killserien-Platz i (0..2) ist bereit (welche Serie: Loadout)
    std::uint8_t buffMaske = 0;      // Bit 0 = Schaden-Buff, Bit 1 = Tempo-Buff, Bit 2 = Overdrive
    float buffSchadenRest = 0.0f;    // Sekunden Restzeit Schaden-Buff
    float buffTempoRest = 0.0f;      // Sekunden Restzeit Tempo-Buff
    bool hatLeihwaffe = false;       // trägt eine legendäre Leih-Waffe in dieser Runde
    bool messerAusgeruestet = false; // Kampfmesser als eigener Waffenplatz (Taste 4)
    std::uint8_t messerStichArt = 0; // 0 = Schnellstich/keiner, 1 = Hieb links, 2 = Hieb rechts, 3 = schwerer Stich
    std::uint8_t leihwaffePlatz = 255; // 255 = keine, 0..2 = Waffenplatz der Leih-Waffe
    std::uint32_t leihwaffeSaat = 0;   // deterministische Attachment-Saat der Leih-Waffe
    float overdriveRest = 0.0f;        // Sekunden Restzeit Kampf-Overdrive
    bool moerserZielt = false;         // hält Mörser-Zielgerät (grüner Ziellaser, Variante A)
    Vec3 moerserZielOrt{};             // berechneter Zielpunkt auf Boden/Oberfläche
    bool moerserZielGueltig = false;   // trifft Strahl ein Ziel in 2..120 m?
    bool moerserDachBlockiert = false; // Dach/Decke über dem Zielpunkt -> Warnung „Kein freier Himmel“
    // --- Boss-Offensive Phase 1: Stun (Phantom), EMP (Techniker), Sentry-Aggro-Ziel ---
    float betaebtRest = 0.0f;          // Sekunden Restzeit der Phantom-Betäubung (0,5 s nach Teleport-Überfall)
    float empRest = 0.0f;              // Sekunden Restzeit der EMP-Störung (HUD-Flackern & Visier-Störung)
    bool sentryZielAktiv = false;      // true solange aktive Sentry Guns diesen Spieler als Prioritätsziel anvisieren
    // --- Phase 2 (Kommandant VEX): 2-Wellen-Siegerbuff ---
    VexBuffArt vexBuffArt = VexBuffArt::Keiner;
    std::uint8_t vexBuffWellen = 0;    // verbleibende Wellen (0..2)
    // --- Grundgerüst 29.11.2026: je Feature-Gruppe ein eigener Block (Felder in der jeweiligen Gruppen-Datei) ---
    FeldNeuSpieler feldNeu;            // Gruppe „feld“ (kern/feld_neu.h)
    KsLuftschlagSpieler ksLuftschlag;  // Gruppe „luftschlag“ (kern/ks_luftschlag.h)
    KsGeschuetzSpieler ksGeschuetz;    // Gruppe „geschuetz“ (kern/ks_geschuetz.h)
    KsJuggernautSpieler ksJuggernaut;  // Gruppe „juggernaut“ (kern/ks_juggernaut.h)
};

// Atem anhalten (Sniper-Einschub): so lange ganz ruhig, danach so lange stärkeres Wackeln, und so lange dauert
// es, bis die Luft wieder ganz da ist.
inline constexpr float ATEM_DAUER = 3.0f, ATEM_NOT = 2.0f, ATEM_ERHOLUNG = 2.0f;

// So lange dauert das Ansehen der Waffe (M5a, Taste I); jede andere Handlung bricht es vorher ab.
inline constexpr float INSPEKTION_DAUER = 3.2f;
// Nach einem Abbruch geht die Waffe so schnell zurück (statt in einem Bild zu springen).
inline constexpr float INSPEKTION_ZURUECK = 0.08f;

struct WaffenZustand {
    int klasse = 0;              // WaffenKlasse als Zahl (M4)
    int munition = 0, magazin = 0;
    bool laedtNach = false;
    float nachladeAnteil = 0.0f; // Fortschritt des Nachladens, 0 bis 1
    float streuungGrad = 0.0f;   // aktuelle Streuung (für das Fadenkreuz)
    float muendungsfeuer = 0.0f; // 1 direkt nach dem Schuss, fällt schnell auf 0
    int schussNummer = 0;        // zählt alle Schüsse (für wechselndes Mündungsfeuer)
    float muendungsfeuerStaerke = 1.0f; // 0 mit Schalldämpfer, klein mit Mündungsfeuerdämpfer

    // --- von Attachments abhängig (M2) ---
    int feuermodus = 0;          // 0 = Vollautomatik, 1 = 3er-Feuerstoß, 2 = Einzelfeuer
    int unterlaufArt = 0;        // 0 = keine, 1 = Granatwerfer, 2 = Schrotflinte
    bool unterlaufAktiv = false; // die Unterlauf-Waffe ist gerade gewählt (Taste X)
    int unterlaufMunition = 0, unterlaufMagazin = 0;
    bool zweibeinAufgelegt = false;
    float zweibeinAnteil = 0.0f; // 0 = eingeklappt, 1 = ausgeklappt und aufgelegt
    bool laserAn = false;
    Vec3 laserEnde;              // wo der Laserpunkt auftrifft

    // --- Reserve-Munition (M3): -1 = unbegrenzt (außerhalb des Wellen-Modus) ---
    int reserve = -1, reserveMax = -1;
    int unterlaufReserve = -1, unterlaufReserveMax = -1;

    // --- M4 ---
    float pumpAnteil = 0.0f;     // Schrotflinte: Bewegung des Pumpens (0 = in Ruhe)
    // --- M5a ---
    float nachladeZeit = 0.0f;   // Sekunden seit Beginn des Nachladens (über alle Patronen), nur fürs Aussehen
    float chambernAnteil = 0.0f; // so viel vom Ende dieses Nachladens ist Chambern (aus leer), sonst 0
};

inline constexpr int FEUERMODUS_AUTO = 0, FEUERMODUS_FEUERSTOSS = 1, FEUERMODUS_EINZEL = 2;

// Bewegung von Waffe und Kamera, die nur dem Gefühl dient.
struct AnsichtZustand {
    float wippPhase = 0.0f;      // Stand im Schritt-Zyklus
    float wippStaerke = 0.0f;    // 0 = steht, 1 = läuft
    float schwankGier = 0.0f;    // Waffe zieht beim Umsehen nach
    float schwankNeigung = 0.0f;
    float waffenRuck = 0.0f;     // Waffe schlägt beim Schuss zurück
    float kameraRuck = 0.0f;     // kurzer Ruck im Bild beim Schuss
    float kameraRolle = 0.0f;    // leichtes Kippen des Bildes beim Schuss
    float landung = 0.0f;        // Einfedern nach einem Sprung
};

using LeichenTeile = std::array<Mat4, TEILE_PRO_FIGUR>;

// Neue Typen nur hinten anhängen: Die Zahl steht im Netz-Paket (4 Bits ab Protokoll v8, bis 16 Typen) und in Aufnahmen.
// Juggernaut, Infiltrator, Grenadier und Sniper kamen am 24.11.2026 dazu (PLAN.md, Abschnitt 6).
// Schildtraeger (Breacher) als 9. Gegnertyp; Pyromane, Phantom und Techniker als Phase-1-Wellen-Bosse (10..12).
enum class GegnerTyp : std::uint8_t {
    Soldat,
    Stuermer,
    Gepanzerter,
    Juggernaut,
    Infiltrator,
    Grenadier,
    Sniper,
    Bomber,
    Schildtraeger,
    Pyromane,
    Phantom,
    Techniker,
    KommandantVex,
};
inline constexpr int GEGNER_TYPEN = 13;
// Trägt einen Helm, der erst weggeschossen werden muss, und einen Körperpanzer (Gepanzerter und Juggernaut).
inline bool istSchwerGepanzert(GegnerTyp typ) { return typ == GegnerTyp::Gepanzerter || typ == GegnerTyp::Juggernaut; }
// Wellen-Boss (Juggernaut sowie die Phase-1-Bosse und Endboss Kommandant VEX).
inline bool istBossGegner(GegnerTyp typ) {
    return typ == GegnerTyp::Juggernaut || typ == GegnerTyp::Pyromane || typ == GegnerTyp::Phantom ||
           typ == GegnerTyp::Techniker || typ == GegnerTyp::KommandantVex;
}
inline bool istEndboss(GegnerTyp typ) { return typ == GegnerTyp::KommandantVex; }
// Zählt als Spezialist (alle Gegnertypen außer Standard-Soldat und Stürmer).
inline bool istSpezialistGegner(GegnerTyp typ) {
    return typ != GegnerTyp::Soldat && typ != GegnerTyp::Stuermer;
}
// Statur der Figur dieses Typs (Figur::fuelle): Kommandant VEX (~6,52 m Gigant-Mech-Boss, 3.15), Juggernaut (1.0), Pyromane (0.40), Rest normal.
inline float gegnerFuelle(GegnerTyp typ) {
    if (typ == GegnerTyp::KommandantVex) return 3.15f;
    if (typ == GegnerTyp::Juggernaut) return 1.0f;
    if (typ == GegnerTyp::Pyromane) return 0.40f;
    return 0.0f;
}

// Womit ein Gegner getötet wurde (M4b): Nur Kills mit einer Waffe (auch mit ihrer
// Unterlauf-Waffe und ihrer Brandmunition) zählen für deren Waffenlevel.
enum class KillQuelle : std::uint8_t { Waffe, Messer, Granate, Fass, Sonstiges, Killstreak };

// Was in einem Takt für den Fortschritt zählt (M4b). Der Kern rechnet nur aus, was
// passiert ist; gebucht wird es außerhalb (nur beim echten Spielen im Wellen-Modus).
// Medaillen für besondere Kills (M5a, PLAN.md „Festlegungen für M5“). Ob ein Kill eine
// Medaille bekommt, entscheidet der Spielkern; die Darstellung zeigt sie nur.
enum class Medaille : std::uint8_t {
    Kollateral,      // 0: ein Schuss, zwei oder mehr Kills
    Weitschuss,      // 1: Kill aus mindestens 50 m
    Wandkill,        // 2: Kill durch eine Wand
    Kopfjaeger,      // 3: drei Kopfschuss-Kills hintereinander
    Lautlos,         // 4: Messer-Kill von hinten, bevor der Gegner dich entdeckt hat
    Feuerwerk,       // 5: zwei oder mehr Kills mit einem Fass
    Volltreffer,     // 6: zwei oder mehr Kills mit einer Granate
    MessersSchneide, // 7: „Auf Messers Schneide“: Kill mit weniger als 20 Gesundheit
    InBewegung,      // 8: Kill im Rutschen oder im Sprung
    Dosenoeffner,    // 9: Gepanzerter per Kopfschuss getötet
    // --- Neue Medaillen (30.11.2026) ---
    LetztePatrone,   // 10: Kill mit der allerletzten Kugel im Magazin
    EinSchussWunder, // 11: Vollen Gegner mit einem einzigen Treffer erledigt
    Blitzschuss,     // 12: Sniper-Kill kurz nach dem Anvisieren
    Schnellzieher,   // 13: Kill kurz nach dem Waffenwechsel
    Rauchgeist,      // 14: Kill durch Rauch hindurch
    UnterlaufAss,    // 15: Kill mit Unterlauf-Schrotflinte oder -Granatwerfer
    Entschaerft,     // 16: Bomber auf kurze Distanz vor dem Zünden erschossen
    Kettenreaktion,  // 17: Bomber-Tod oder Fass-Kette reißt weitere Gegner mit
    DurchsVisier,    // 18: Schildträger per Kopfschuss durchs Sichtfenster erledigt
    Gegensniper,     // 19: Feindlichen Sniper ausgeschaltet, während sein Visier zielt
    TankKnacker,     // 20: Rückentank des Pyromanen zur Explosion gebracht
    Kurzschluss,     // 21: Schutz-Drohne des Technikers abgeschossen
    Demontiert,      // 22: Zerstörbares Modul von Kommandant VEX abgesprengt
    TodVonOben,      // 23: Kill aus erhöhter Position (> 3 m über dem Gegner)
    Parkour,         // 24: Kill kurz nach dem Hochklettern (Mantle)
    Geblendet,       // 25: Von Blendgranate oder Taschenlampe geblendeten Gegner getötet
    Falle,           // 26: Kill mit Claymore oder C4
    Feuerteufel,     // 27: 2+ Feuer-Kills in kurzer Zeit
    Unantastbar,     // 28: Komplette Welle ohne eigenen Schaden überstanden
    Nachtjaeger,     // 29: 5 Kills während eines Stromausfalls
    RisikoSieger,    // 30: Angenommene Wellenrisiko-Welle überlebt
    Schutzengel,     // 31: Mitspieler im Koop aufgehoben
    LetzterAtemzug,  // 32: Im Last-Stand am Boden einen Gegner erledigt
};
inline constexpr int MEDAILLEN_ANZAHL = 33;
enum class MedaillenStufe : std::uint8_t { Bronze = 0, Silber = 1, Gold = 2 };
// Name für die Anzeige („Auf Messers Schneide“) und Kennung für Dateien („messers_schneide“).
const char* medaillenName(Medaille m);
const char* medaillenKennung(Medaille m);
MedaillenStufe medaillenStufe(Medaille m);
// Name einer Serie: 2 = „Doppel-Kill“, 3 = „Dreifach-Kill“, 4 = „Vierfach-Kill“, 5 = „Rampage“, ab 6 „Unaufhaltsam“.
const char* serienName(int kills);

struct FortschrittsEreignis {
    // BossSieg und Wiederbelebung (Spieler-Profil, 30.11.2026) hängen hinten an: Die Zahlen der älteren Arten
    // bleiben gleich, ältere Empfänger überspringen die neuen einfach.
    //   BossSieg:       ein Boss ist besiegt (gegner = Boss-Typ); im Koop für alle (spieler = -1), ohne XP.
    //   Wiederbelebung: dieser Spieler hat einen Mitspieler aufgehoben (nicht nach Friendly Fire), ohne XP.
    enum class Art : std::uint8_t { Kill, Welle, Zwischenziel, Serie, Medaille, TeamBonus, BossSieg, Wiederbelebung };
    Art art = Art::Kill;
    GegnerTyp gegner = GegnerTyp::Soldat;
    KillQuelle quelle = KillQuelle::Sonstiges;
    int waffe = -1;    // WaffenKlasse als Zahl (nur bei quelle == Waffe)
    bool kopf = false; // Kill mit Kopfschuss
    int xp = 0;        // XP des Kills (mit Kopfschuss-Bonus) oder Bonus-XP (Zwischenziel, Serie, Medaille)
    int welle = 0;     // bei Art::Welle: diese Welle hat begonnen
    int serie = 0;     // bei Art::Serie: so viele Kills in Folge (M5a)
    Medaille medaille = Medaille::Kollateral; // bei Art::Medaille (M5a)
    std::int8_t spieler = 0; // Koop: welcher Spieler-Platz (-1 = alle)
    bool hardcore = false;   // v9: im Hardcore-Modus erzielt (für Trophäen)
};

struct SoldatZustand {
    Figur figur;
    bool lebt = true;
    bool leiche = false;      // liegt als umgefallener Körper da
    LeichenTeile teile{};     // Lage der Einzelteile, wenn leiche == true
    float leichenAlter = 0.0f; // Sekunden seit dem Tod (M5a: zum Ausblenden)
    // Letzter Treffer (M5a), nur fürs Aussehen: Die Darstellung lässt die Figur darauf reagieren (Schulter
    // dreht weg, Bein knickt ein, Kopf ruckt, Taumeln). Die Trefferzonen bewegen sich dabei nicht mit.
    std::int8_t reaktionTeil = -1;  // getroffenes Teil (TeilArt als Zahl), -1 = noch nie getroffen
    Vec3 reaktionRichtung;           // Flugrichtung der Kugel bzw. Stoßrichtung (Länge 1)
    float reaktionStaerke = 0.0f;    // Wucht 0..1 (Gewehr etwa 0,45; Schrot und Explosion: taumeln)
    float reaktionAlter = 100.0f;    // Sekunden seit dem Treffer
    float trefferBlitz = 0.0f; // 1 direkt nach einem Treffer, fällt schnell auf 0
    float gesundheit = 100.0f;
    bool puppe = false;        // Übungspuppe im Schießstand
    bool gepanzert = false;
    float brennt = 0.0f;       // Rest der Brandzeit in Sekunden (Brandmunition)
    // --- M3 ---
    GegnerTyp typ = GegnerTyp::Soldat;
    bool helm = false;         // trägt einen Helm, der Kopftreffer abfängt (Gepanzerter, Juggernaut)
    bool schildFenster = false; // Schildträger: ballistisches Glas-Sichtfenster im Schild noch intakt
    float schildOffen = 0.0f;  // Schildträger: 0 = Deckung zu, 1 = durch Blendgranate/Explosion zur Seite geöffnet
    float geblendet = 0.0f;    // > 0: geblendet (Blendgranate oder Lampe)
    float wurfAnteil = 0.0f;   // M5b: Ausholen/Nachschwingen beim Granatwurf (1 -> 0, nur fürs Aussehen)
    // M5e: Tempo über Grund in m/s, leicht geglättet (nur fürs Aussehen: Die Beine treten in die Richtung, in die
    // der Gegner wirklich läuft, auch seitwärts und rückwärts). Steht nicht im Netz-Paket und nicht in der
    // Prüfsumme; im Koop rechnet der Client es aus zwei Snapshots aus.
    Vec3 lauf;
    // --- Boss-Offensive Phase 1 (Pyromane, Phantom, Techniker) ---
    float maxGesundheit = 100.0f; // maximale HP dieses Gegners (z. B. für Boss-Feedback)
    bool taumelt = false;         // true solange Taumeln/Stagger aktiv (Tank-/Drohnen-Explosion, Schildträger)
    bool tankIntakt = false;      // Pyromane: Rückentank noch intakt (false = abgesprengt, Flammenwerfer aus)
    bool flammeAktiv = false;     // Pyromane: Flammenwerfer sprüht gerade aktiv Feuerstrahl
    float teleportEffekt = 0.0f;  // Phantom: 1 direkt nach Teleport, fällt auf 0 (Schatten-/Blitz-Nachbild)
    Vec3 teleportVon{};           // Phantom: Absprungort des letzten Teleports (für VFX-Spur)
    float katanaAnteil = 0.0f;    // Phantom: 0 = Shurikens bereit & Katana am Rücken, >0 = Katana gezogen/Hieb (0..1)
    bool drohneAktiv = false;     // Techniker: schwebende Schutz-Drohne über der Schulter aktiv
    float drohneHpAnteil = 0.0f;  // Techniker: 0..1 restliche HP der Schutz-Drohne
    bool schildFeldAktiv = false; // Techniker: Schutz-/Regenerationsfeld aktiv (solange Drohne lebt)
};

// Körper bleiben liegen (M5a, PLAN.md „Festlegungen für M5“, Mengen): 30 s nach dem Tod, in der
// letzten Sekunde und halb blenden sie weich aus. Der Platz des Gegners wird davon unabhängig frei wie
// bisher (Wellen-Modus nach 12 s, Testmap beim Neuerscheinen), damit sich am Spielablauf nichts ändert;
// der Körper wandert dann in die Liste `koerper`. Liegen dort mehr als LEICHEN_MAX, blenden die
// ältesten früher aus.
inline constexpr float LEICHE_LIEGT = 30.0f;
inline constexpr float LEICHE_AUSBLENDEN = 1.5f;
inline constexpr int LEICHEN_MAX = 32;
// Wie weit ein Körper dieses Alters schon ausgeblendet ist: 0 = ganz da, 1 = weg.
inline float leichenAusblendung(float alter) {
    return std::min(std::max((alter - (LEICHE_LIEGT - LEICHE_AUSBLENDEN)) / LEICHE_AUSBLENDEN, 0.0f), 1.0f);
}

// Ein liegender Körper, dessen Gegner-Platz schon wieder frei ist (M5a). Der Spielablauf kennt ihn nicht:
// Kugeln, Sicht und Laufen gehen durch Körper hindurch (wie bisher).
struct LiegenderKoerper {
    int nummer = 0;            // Nummer des Körpers in der Physik (bleibt gleich, solange er liegt)
    LeichenTeile teile{};
    float alter = 0.0f;        // Sekunden seit dem Tod
    GegnerTyp typ = GegnerTyp::Soldat;
    bool gepanzert = false;
    bool helm = false;         // Gepanzerter: Helm noch auf
};

inline constexpr int GRANATE_WERFER = 0, GRANATE_SPLITTER = 1, GRANATE_BLEND = 2, GRANATE_RAUCH = 3, GRANATE_BOLZEN = 4,
                     GRANATE_MOLOTOV = 5, GRANATE_C4 = 6, GRANATE_CLAYMORE = 7, GRANATE_STIM = 8, GRANATE_RAKETE = 9,
                     GRANATE_EMP = 10, GRANATE_SHURIKEN = 11;

// Granate im Flug: aus dem Unterlauf- oder eigenständigen Granatwerfer (explodiert beim Aufprall),
// ein Armbrust-Bolzen (GRANATE_BOLZEN: direkter Treffer + optionale Bolzen-Wirkung)
// oder eine Handgranate (prallt ab, explodiert nach dem Zünder).
struct Granate {
    Vec3 ort, tempo;
    float alter = 0.0f;
    int art = GRANATE_WERFER;
    float zuender = 0.0f;   // Rest bis zur Explosion (Handgranaten & Sprengbolzen)
    bool vomGegner = false;
    bool liegt = false;     // rollt nicht mehr (oder Sprengbolzen klebt bis zur Zündung)
    float drehung = 0.0f;   // nur fürs Aussehen
    int waffe = -1;         // M4b: Granatwerfer/Armbrust dieser Waffe (WaffenKlasse als Zahl)
    std::int8_t besitzer = 0; // Koop: welcher Spieler-Platz (0..3) sie geworfen hat (-1 = Gegner)
    // Eigenständige Projektilwaffen (M32 GL, Taktische Armbrust): 0 = Standardwerte aus werte_->granatwerfer.
    float schaden = 0.0f;
    float radius = 0.0f;
    float schwerkraft = 0.0f;
    float eigenschadenFaktor = 0.6f;
    float brandSchaden = 0.0f;
    float brandDauer = 0.0f;
    float schadenGepanzertFaktor = 1.0f;
    float schadenUngepanzertFaktor = 1.0f;
    bool direktTreffer = false; // traf direkt auf einen Gegner (für Tarnmuster-Herausforderungen)
    bool unterlauf = false;     // aus Unterlauf-Granatwerfer abgefeuert (für Medaille „Unterlauf-Ass“)
    // Taktische Armbrust (waffen-dev): Bolzen-Direkttreffer & Haft-Sprengspitze
    std::uint8_t bolzenWirkung = 0; // ProjektilWirkung als Zahl
    float kopfFaktor = 1.0f;
    float koerperFaktor = 1.0f;
    float gliederFaktor = 1.0f;
    bool helmDurchschlag = false;
    int klebtAnSoldat = -1;
    Vec3 klebtVersatz;
};

// Rauchwolke einer Rauchgranate (M3).
struct Rauchwolke {
    Vec3 ort;
    float alter = 0.0f, dauer = 0.0f, radius = 0.0f;
    // Wie groß die Wolke gerade ist (0 bis radius).
    float aktuellerRadius(float aufbau) const {
        const float wachsen = aufbau > 0.0f ? std::min(alter / aufbau, 1.0f) : 1.0f;
        const float vergehen = std::min(std::max((dauer - alter) / 2.0f, 0.0f), 1.0f);
        return radius * wachsen * (0.6f + 0.4f * vergehen);
    }
    // Die Kugel, durch die niemand hindurchsieht: Gegner nicht (Spielkern, rauchDazwischen) und, seit M5a
    // Schritt 5, auch du nicht (die Darstellung zeichnet sie undurchsichtig). Beide benutzen diese Werte.
    float sichtRadius(float aufbau) const { return aktuellerRadius(aufbau) * 0.85f; }
    Vec3 sichtMitte(float aufbau) const { return ort + Vec3{0.0f, 0.4f * sichtRadius(aufbau), 0.0f}; }
};

// Rotes Fass (M3): explodiert nach ein paar Treffern oder durch eine Explosion.
struct Fass {
    Vec3 ort;                 // Mitte der Unterseite
    float gesundheit = 0.0f;
    bool steht = true;
    float zuendung = -1.0f;   // >= 0: so viele Sekunden bis zur Explosion
    std::int8_t besitzer = -1; // Koop: Spieler-Platz (0..3), der das Fass gezündet hat (-1 = keiner)
    bool kettenGezuendet = false; // durch andere Explosion gezündet (für Medaille „Kettenreaktion“)
};
inline constexpr float FASS_RADIUS = 0.3f, FASS_HOEHE = 0.9f;

// Was ein Gegner fallen lässt (M3 + Mega-Update v9: seltene Drops & Leih-Waffen).
inline constexpr int BEUTE_PLATTE = 0, BEUTE_MAGAZIN = 1, BEUTE_BUFF_SCHADEN = 2, BEUTE_BUFF_TEMPO = 3,
                     BEUTE_BUFF_PANZER = 4, BEUTE_LEIHWAFFE = 5;
enum class BeuteSeltenheit : std::uint8_t { Normal = 0, Selten = 1, Episch = 2, Legendaer = 3 };
struct Beute {
    int art = BEUTE_PLATTE;
    Vec3 ort;
    float alter = 0.0f;
    BeuteSeltenheit seltenheit = BeuteSeltenheit::Normal;
    int waffe = -1;            // bei BEUTE_LEIHWAFFE: WaffenKlasse als Zahl
    std::uint32_t saat = 0;    // deterministische Saat für die Attachments der Leih-Waffe
};

// Brennendes Molotov-Feuerfeld (v9).
struct Feuerfeld {
    Vec3 ort;
    float radius = 3.6f;
    float alter = 0.0f;
    float dauer = 7.0f;
    float schadenProSek = 48.0f;
    std::int8_t besitzer = 0;
};

// Platzierbare Welt-Objekte (v9): C4, Claymore, Munitionskiste, Plattenkiste, Nachschub-Kiste.
enum class WeltObjektArt : std::uint8_t { C4 = 0, Claymore = 1, Munitionskiste = 2, Plattenkiste = 3, NachschubKiste = 4 };
struct WeltObjekt {
    WeltObjektArt art = WeltObjektArt::Munitionskiste;
    std::int8_t besitzer = 0; // Spieler-Platz (0..9), -1 = Welt (Nachschub)
    Vec3 ort;
    float gier = 0.0f;
    float alter = 0.0f;
    float dauer = 60.0f;
    int ladungen = 4;
    std::uint16_t benutztMaske = 0; // Bit p = Spieler p hat Kiste benutzt
    float armRest = 0.0f;          // Claymore: Scharf-Wartezeit
    float ausloeseRest = -1.0f;    // Claymore: >= 0 = ausgelöst, explodiert gleich
};

// Kontextsensitiver Ping (v9, Solo & Koop).
enum class PingArt : std::uint8_t { Ort = 0, Gegner = 1, Fass = 2, Kiste = 3, Beute = 4 };
struct WeltPing {
    PingArt art = PingArt::Ort;
    std::int8_t spieler = 0;
    Vec3 ort;
    int zielIndex = -1; // Gegner- oder Fass-Index (sonst -1)
    float alter = 0.0f;
    float dauer = 8.0f;
};

// Angeforderter Mörser-Einschlagpunkt (v9).
struct MoerserZiel {
    Vec3 ort;
    float rest = 1.0f;
    float dauer = 1.0f;
    float radius = 6.5f;
    std::int8_t besitzer = 0;
};

// Zerstörbares Selbstschuss-Geschütz (Sentry Gun) des Technikers (Phase 1 Boss).
struct SentryZustand {
    std::uint16_t id = 0;         // stabile ID für Interpolation & Zielzuordnung
    int besitzerTechniker = -1;   // Index des Technikers in z_.soldaten (-1 = keiner)
    Vec3 ort;                     // Fußpunkt auf dem Boden
    float gier = 0.0f;            // aktuelle Ausrichtung des Geschützkopfes (Bogenmaß, 0 = +Z)
    float neigung = 0.0f;         // aktuelle Höhenneigung des Kopfes (Bogenmaß)
    float gesundheit = 130.0f;
    float gesundheitMax = 130.0f;
    float trefferBlitz = 0.0f;    // 1 nach Treffer, fällt auf 0
    float muendungsfeuer = 0.0f;  // 1 beim Schuss, fällt auf 0
    bool laserAn = false;         // roter Ziel-Laser aktiv?
    Vec3 laserEnde{};             // Auftreffpunkt des roten Ziel-Lasers
    int zielSpieler = -1;         // aktuell anvisierter Spieler-Platz (0..3, -1 = keiner)
    int prioSpielerId = -1;       // Aggro-Twist nach Drohnen-Abschuss: Prioritätsziel (0..3, -1 = keiner)
    bool prioAktiv = false;       // true solange Aggro-Twist aktiv (intensiver/pulsierender roter Laser)
    float aufbauAnteil = 1.0f;    // 0..1 beim Aufklappen (1 = einsatzbereit)
};
inline constexpr float SENTRY_RADIUS = 0.42f;
inline constexpr float SENTRY_HOEHE = 1.05f;
inline constexpr float SENTRY_MUENDUNG_HOEHE = 0.82f;

// Helm eines Gepanzerten, der weggeschossen wurde (M3).
struct FliegenderHelm {
    Vec3 ort, tempo;
    float drehung = 0.0f, drehTempo = 0.0f, alter = 0.0f;
};

// Wellen-Modus (M3).
enum class WellenPhase : std::uint8_t { Aus, Vorbereitung, Kampf, Pause, Ende };
// Optionaler Risiko-Modifikator für die nächste Welle („Doppelt oder Nichts“).
enum class WellenRisiko : std::uint8_t { Keins = 0, MehrSpezialisten = 1, Aggressiv = 2, OhneRegeneration = 3 };
inline constexpr int WELLEN_RISIKO_ANZAHL = 3;

// Spezial-Wellen (v9): angekündigt in der Pause, aktiv während der Welle.
enum class SpezialWelle : std::uint8_t { Keine = 0, Stromausfall = 1, Ueberfall = 2, JuggernautEinsatz = 3 };

// Mid-Wave Mini-Auftrag (v9): Hochwert-Ziel (HVT) oder Nachschub-Kiste.
enum class MiniAuftragArt : std::uint8_t { Keiner = 0, Hvt = 1, Nachschub = 2 };

struct WellenZustand {
    WellenPhase phase = WellenPhase::Aus;
    int welle = 0;            // laufende Welle (0 in der Vorbereitung)
    float rest = 0.0f;        // Sekunden bis zur nächsten Welle (Vorbereitung, Pause)
    int gesamt = 0;           // Gegner dieser Welle insgesamt
    int uebrig = 0;           // noch nicht besiegt (auch die, die noch nicht erschienen sind)
    float zeit = 0.0f;        // Dauer der Runde
    float seitWellenStart = 99.0f; // für die Ansage zu Beginn einer Welle
    float seitZwischenziel = 99.0f;
    int zwischenzielXp = 0;
    int schuesse = 0, treffer = 0; // für die Treffsicherheit in der Auswertung
    // M5d, Schritt 16.2 (Kompass mit Tor-Ansage). Tore: 0 = Nord, 1 = Ost, 2 = Süd, 3 = West.
    // Nur zum Anzeigen; nichts davon steht in der Prüfsumme des Spielkerns.
    int tor = -1;            // das Tor, an dem in dieser Welle zuletzt ZUM ERSTEN MAL Gegner erschienen sind (-1 = noch keins)
    float seitTor = 99.0f;   // vor so vielen Sekunden (für die Ansage „Gegner am Nordtor“: jedes Tor einmal pro Welle)
    std::array<float, 4> torSeit{99.0f, 99.0f, 99.0f, 99.0f}; // je Tor: Sekunden seit dem letzten Gegner dort (Marken im Kompass)
    std::uint8_t torMaske = 0; // Tore, die in dieser Welle schon angesagt wurden (ein Bit je Tor)
    // --- koop-wellen-dev: Wellenrisiko („Doppelt oder Nichts“) ---
    WellenRisiko risikoAngebot = WellenRisiko::Keins; // in der Pause angebotenes Risiko
    WellenRisiko risikoAktiv = WellenRisiko::Keins;   // während der laufenden Kampfwelle aktives Risiko
    bool risikoAngenommen = false;                    // wurde das Angebot in der Pause angenommen?
    std::uint16_t risikoStimmenMaske = 0;             // Bit p = Spieler p hat zugestimmt
    std::uint8_t risikoBenoetigt = 1;                 // benötigte Stimmen (Solo = 1, Koop = Mehrheit > 50 %)
    // --- Mega-Update (v9): Hardcore, Spezial-Wellen, Mini-Aufträge, UAV ---
    bool hardcore = false;
    SpezialWelle spezialVorschau = SpezialWelle::Keine;
    SpezialWelle spezialAktiv = SpezialWelle::Keine;
    MiniAuftragArt auftragArt = MiniAuftragArt::Keiner;
    bool auftragAktiv = false;
    bool auftragErledigt = false;
    int auftragZielIndex = -1; // HVT: Index in z_.soldaten (sonst -1)
    Vec3 auftragOrt;           // HVT-Position oder Nachschub-Kiste
    float auftragRest = 0.0f;
    float auftragDauer = 0.0f;
    float auftragFortschritt = 0.0f; // 0..1 beim Sichern der Nachschub-Kiste
    float uavRest = 0.0f;            // > 0: Aufklärungsdrohne aktiv (alle Gegner sichtbar)
    std::int8_t uavBesitzer = -1;    // Spieler-Platz des UAV-Auslösers (0..9, -1 = keiner/unbekannt)
    float bossStromausfallRest = 0.0f; // > 0: Boss-Stromausfall-Hack aktiv (Sekunden)
    bool pausiert = false;     // Sandkasten: automatischer Wellen-Ablauf angehalten (steht nicht in der Prüfsumme)
};
// Name des Tors für die Ansage: „Nordtor“, „Osttor“, „Südtor“, „Westtor“.
const char* torName(int tor);
// Himmelsrichtung eines Orts von der Mitte der Map aus (Norden ist -Z, Osten +X): 0 = Nord, 1 = Ost, 2 = Süd, 3 = West.
inline int himmelsrichtung(Vec3 ort) {
    if (std::abs(ort.z) >= std::abs(ort.x)) return ort.z < 0.0f ? 0 : 2;
    return ort.x > 0.0f ? 1 : 3;
}

struct Explosion {
    Vec3 ort;
    float radius = 0.0f;
    float alter = 0.0f;
};

// Einschuss auf einer Zielscheibe oder Zielwand (Schießstand).
struct Einschussmarke {
    Vec3 ort, normale;
};

// Eingeblendete Schadenszahl (nur im Schießstand).
struct SchadenZahl {
    Vec3 ort;
    float schaden = 0.0f;
    float alter = 0.0f;
    bool kopf = false, kill = false, brand = false;
    int ziel = -1; // Nummer des getroffenen Soldaten oder der Puppe
};

inline constexpr std::size_t MAX_EINSCHUSSMARKEN = 400;

// Sichtbare Flugbahn eines Schusses, nur für ein paar Bilder.
struct Leuchtspur {
    Vec3 von, nach;
    float alter = 0.0f;
    bool vomSpieler = true;
};

enum class XpArt : std::uint8_t {
    Kill,
    Kopfschuss,
    Messer,
    Zwischenziel,
    Serie,
    Medaille,
    Vorlage,
    Retter,
    Sanitaeter,
    WellenRisiko,
    Auftrag,
    Killstreak,
    Beute,
    HardcoreBonus,
    BossKill,
};

struct XpMeldung {
    XpArt art = XpArt::Kill;
    int punkte = 0;
    float alter = 0.0f;
};

struct SchadenRichtung {
    float gier = 0.0f; // Richtung zum Schützen (in der Welt)
    float alter = 0.0f;
};

// Eine Zeile im Kill-Feed (M5a): womit wer getötet wurde. Im Koop steht auch der Spielername dabei.
struct KillMeldung {
    KillQuelle quelle = KillQuelle::Sonstiges;
    int waffe = -1; // WaffenKlasse als Zahl (bei quelle == Waffe); KillstreakArt als Zahl (bei quelle == Killstreak, -1 = alt)
    GegnerTyp gegner = GegnerTyp::Soldat;
    bool puppe = false;
    bool kopf = false, durchWand = false;
    float alter = 0.0f;
    std::string spielerName; // leer im Einzelspieler
    std::string vorlageName; // Koop: Name des Spielers mit Vorlage (leer wenn keine)
};

// Eine Serie (Doppel-Kill ...) oder Medaille, die gerade eingeblendet wird (M5a).
struct Auszeichnung {
    bool serie = false; // true: Serie, false: Medaille
    int kills = 0;      // bei einer Serie: so viele Kills in Folge
    Medaille medaille = Medaille::Kollateral;
    int xp = 0;
    float alter = 0.0f;
};

// Zähler einer Runde je Waffe (M5d, Schritt 16): nur für Auswertung und Statistik, keine Regeln.
struct WaffenZaehler {
    int schuesse = 0, treffer = 0;
};
inline constexpr int WAFFEN_ZAEHLER = 17; // so viele Waffen gibt es (WAFFEN_ANZAHL in kern/werte.h)
inline constexpr int ZUSTAND_WAFFEN_PLAETZE = 3; // MAX_WAFFEN_PLAETZE in kern/werte.h

// Was auf dem Bildschirm eingeblendet wird.
struct AnzeigeZustand {
    float trefferMarke = 0.0f; // 1 direkt nach einem Treffer, fällt auf 0
    bool trefferMarkeKill = false;
    bool trefferMarkeKopf = false;
    bool trefferMarkePanzer = false; // Treffer auf Panzerung oder Helm (M5a: blauer Hitmarker)
    float schadenBlitz = 0.0f;
    std::vector<XpMeldung> xp;
    std::vector<SchadenRichtung> schaden;
    std::vector<SchadenZahl> zahlen;
    std::vector<SchadenRichtung> entdeckt; // gelbe Marke: von dort hat dich ein Gegner entdeckt (M3)
    float blendung = 0.0f;  // weißes Bild nach einer Blendgranate (1 = ganz weiß)
    float pfeifen = 0.0f;   // Pfeifton im Ohr nach einer Blendgranate
    int xpGesamt = 0;
    int kills = 0;
    int kopfschuesse = 0;
    // --- M5a ---
    std::vector<KillMeldung> killFeed;       // höchstens 5 Zeilen, jede 5 s
    std::vector<Auszeichnung> auszeichnungen; // Serien und Medaillen der letzten Sekunden
    int serie = 0;       // Kills in Folge (zählt weiter, solange zwischen zwei Kills höchstens 3 s liegen)
    int besteSerie = 0;  // längste Serie dieser Runde
    std::array<int, MEDAILLEN_ANZAHL> medaillen{}; // Medaillen dieser Runde, je Art
    // --- M5d, Schritt 16: Zähler für Auswertung und Statistik. Sie ändern nichts am Spielablauf und stehen
    // nicht in der Prüfsumme des Spielkerns.
    float laengsterTreffer = 0.0f; // weitester Treffer mit einer Kugel auf einen Gegner in dieser Runde (Meter)
    int wiederbelebungen = 0;      // Koop: so oft hat der Spieler in dieser Runde einen Mitspieler aufgehoben
    float schadenSumme = 0.0f;     // Schaden, den der Spieler in dieser Runde an Gegnern angerichtet hat
    std::array<WaffenZaehler, WAFFEN_ZAEHLER> waffen{}; // Schüsse und Treffer je Waffe (ohne Unterlauf-Waffe)
    // --- koop-wellen-dev: Teamplay & Rundenende-Auszeichnungen ---
    int vorlagen = 0;              // Koop: Vorlagen (Assists)
    int retterKills = 0;           // Koop: Retter-Kills
    int explosionsKills = 0;       // Kills durch Explosionen, Granaten, Fässer oder Granatwerfer
    int spezialistenKills = 0;     // getötete Spezialisten
    float erlittenerSchaden = 0.0f;// insgesamt erlittener Schaden (Panzerung + Gesundheit)
};

// Sichtbarer Zustand eines anderen Spielers im Koop (leer im Einzelspieler).
struct MitspielerZustand {
    int platz = 0;
    std::string name;
    Vec3 ort;
    Vec3 tempo;
    float gier = 0.0f, neigung = 0.0f;
    float duckAnteil = 0.0f, sprintAnteil = 0.0f, zielAnteil = 0.0f;
    bool amBoden = true, rutscht = false, klettert = false;
    bool amBodenLiegt = false, ausgeblutet = false, tot = false;
    float ausblutRest = 0.0f, aufhebeFortschritt = 0.0f;
    float gesundheit = 100.0f, gesundheitMax = 100.0f;
    float panzerung = 0.0f, panzerungMax = 0.0f;
    int aktiveWaffeKlasse = 0; // WaffenKlasse als Zahl
    float muendungsfeuer = 0.0f;
    bool laserAn = false; // Laser an der Waffe in der Hand leuchtet (25.11.2026: Mitspieler sehen Strahl und Punkt)
    int schussNummer = 0;
    float schrittPhase = 0.0f;
    int kills = 0, kopfschuesse = 0, wiederbelebungen = 0;
    int pingMs = 0;
    // M5d, Schritt 16: fürs Scoreboard und die Koop-Auszeichnungen
    int schaden = 0;       // Schaden an Gegnern in dieser Runde (gerundet)
    int ersatzPlatten = 0; // Ersatzplatten in der Tasche
    bool aktiv = false;
    // --- koop-wellen-dev ---
    float aufhebSchutzRest = 0.0f;
    int vorlagen = 0;
    int retterKills = 0;
    int explosionsKills = 0;
    int spezialistenKills = 0;
    int erlittenerSchaden = 0;
    bool messerAusgeruestet = false;
    bool hatLeihwaffe = false;
    std::uint32_t leihwaffeSaat = 0;
    // --- Grundgerüst 29.11.2026: je Gruppe 2 Bit für die 3.-Person-Darstellung (Bedeutung in der Gruppen-Datei) ---
    std::uint8_t feldNeuBits = 0;      // kern/feld_neu.h: Bit 0 Spezial-Magazin, Bit 1 im Heil-Ring
    std::uint8_t ksLuftschlagBits = 0; // kern/ks_luftschlag.h: Bit 0 zielt mit Napalm-Laser
    std::uint8_t ksGeschuetzBits = 0;  // kern/ks_geschuetz.h: frei
    std::uint8_t ksJuggernautBits = 0; // kern/ks_juggernaut.h: Bit 0 Anzug an, Bit 1 Minigun feuert
};

// Auszeichnungen am Rundenende (Koop & Solo): 2–4 prägnante Titel-Karten aus den echten Rundenstatistiken.
enum class RundenAuszeichnungArt : std::uint8_t {
    Sanitaeter,
    Teamplayer,
    Kopfjaeger,
    Sprengmeister,
    SpezialistenJaeger,
    Unkaputtbar,
    SchadenSpitzenreiter,
};

struct RundenAuszeichnungSpieler {
    std::string name;
    int kills = 0;
    int kopfschuesse = 0;
    int wiederbelebungen = 0;
    int vorlagen = 0;
    int retterKills = 0;
    int explosionsKills = 0;
    int spezialistenKills = 0;
    int schaden = 0;
    int erlittenerSchaden = 0;
    int welle = 0;
};

struct RundenAuszeichnung {
    RundenAuszeichnungArt art = RundenAuszeichnungArt::Kopfjaeger;
    std::string spielerName;
    int wert = 0;
    int nebenWert = 0;
};

// Berechnet deterministisch 2–4 Titel-Karten für die Auswertung am Rundenende.
std::vector<RundenAuszeichnung> berechneRundenAuszeichnungen(const std::vector<RundenAuszeichnungSpieler>& spieler,
                                                             bool koop, int maxKarten = 4);

// Vollständige 1.-Person-Sicht eines beobachteten Koop-Mitspielers (nur aktiv, wenn eigener Spieler ausgeblutet ist).
struct ZuschauerZustand {
    bool aktiv = false;
    int platz = -1;
    SpielerZustand spieler;
    WaffenZustand waffe;
    WaffenZustand ruhendeWaffe;
    std::array<WaffenZustand, ZUSTAND_WAFFEN_PLAETZE> waffenPlaetze{};
    int waffenAnzahl = 2;
    int aktiveWaffe = 0;
    AnsichtZustand ansicht;
};

// Phase 2 BIG BOSS: Kommandant VEX (Zustand für HUD, VFX & Koop-Snapshot-Sync).
struct VexZustand {
    bool aktiv = false;
    std::int16_t soldatIndex = -1;
    std::uint8_t phase = 0;         // 0 = inaktiv, 1..3 = Kampfphase
    bool ueberhitzt = false;        // Phase 3 Overdrive (rot glühend)
    bool schildAktiv = false;       // Phase 2 Schild-Überladung aktiv
    bool landungAktiv = false;      // Raketendüsen-Abstieg beim Spawn
    bool sprungAktiv = false;       // Phase 3 Exo-Sprung in der Luft
    float gesundheit = 0.0f;
    float gesundheitMax = 0.0f;
    float schild = 0.0f;
    float schildMax = 0.0f;
    std::uint8_t modulMaske = 0x0F; // Bit 0=Raketenwerfer, 1=Modul Links, 2=Modul Rechts, 3=Panzerung
    bool warnLaserAktiv = false;
    Vec3 warnLaserVon{};
    Vec3 warnLaserNach{};
    bool raketenLaserAktiv = false;
    std::array<Vec3, 3> raketenZiele{};
    bool fackelAktiv = false;
    Vec3 fackelOrt{};
    bool napalmAktiv = false;
    Vec3 napalmStart{};
    Vec3 napalmEnde{};
    float napalmRest = 0.0f;
};

// Grundgerüst 29.11.2026: welt-weiter Zustand der neuen Feld-Ausrüstungen & Killserien (je Gruppe ein Block).
// Reist NICHT im Snapshot, sondern im eigenen Paket PaketArt::FeldKsWelt (nur wenn etwas da ist), damit der
// Snapshot unter der 1.350-B-MTU bleibt. Der Snapshot sagt nur per Bit, ob es den Block gerade gibt.
struct FeldKsWelt {
    FeldNeuWelt feld;
    KsLuftschlagWelt luftschlag;
    KsGeschuetzWelt geschuetz;
    KsJuggernautWelt juggernaut;

    bool leer() const {
        return !hatFeldNeuWelt(feld) && !hatKsLuftschlagWelt(luftschlag) && !hatKsGeschuetzWelt(geschuetz) &&
               !hatKsJuggernautWelt(juggernaut);
    }
    bool operator==(const FeldKsWelt&) const = default;
};
static_assert(MAX_SANITAETER_STATIONEN >= static_cast<std::size_t>(MAX_KOOP_SPIELER), "eine Station je Spieler");
static_assert(MAX_SPIELER_SENTRIES >= static_cast<std::size_t>(MAX_KOOP_SPIELER), "ein Geschütz je Spieler");

struct SpielZustand {
    SpielerZustand spieler;
    WaffenZustand waffe;          // die Waffe in der Hand
    WaffenZustand ruhendeWaffe;   // die nächste andere Waffe des Loadouts (bei 2 Waffen die andere)
    std::array<WaffenZustand, ZUSTAND_WAFFEN_PLAETZE> waffenPlaetze{}; // alle Plätze (0 = Primär, 1 = Sekundär, 2 = Spezial)
    int waffenAnzahl = 2;         // 2 regulär, 3 mit Perk „Waffenmeister“
    int aktiveWaffe = 0;          // 0 = Primärwaffe, 1 = Sekundärwaffe, 2 = Spezialwaffe
    AnsichtZustand ansicht;
    std::vector<SoldatZustand> soldaten;
    std::vector<Leuchtspur> spuren;
    std::vector<Granate> granaten;
    std::vector<Explosion> explosionen;
    std::vector<Einschussmarke> marken;
    AnzeigeZustand anzeige;
    // --- M3 ---
    std::vector<Rauchwolke> rauch;
    std::vector<Fass> faesser;
    std::vector<Beute> beute;
    std::vector<FliegenderHelm> helme;
    WellenZustand wellen;
    // --- M5 ---
    std::vector<LiegenderKoerper> koerper; // Körper, deren Gegner schon wieder frei ist (nur fürs Aussehen)
    // --- Koop-Einschub ---
    std::vector<MitspielerZustand> mitspieler; // alle anderen verbundenen Spieler (im Solo leer)
    // --- Mega-Update (v9) ---
    std::vector<Feuerfeld> feuerfelder;     // Molotov-Feuerfelder (max 8)
    std::vector<WeltObjekt> weltObjekte;    // C4, Claymores, Feld-Kisten, Nachschub-Kiste (max 16)
    std::vector<WeltPing> pings;            // aktive Pings (max 4, 1 pro Spieler)
    std::vector<MoerserZiel> moerserZiele;  // anfliegende Mörser-Einschläge (max 8)
    std::vector<SentryZustand> sentries;    // Phase 1 Boss: aktive Sentry Guns der Techniker (max 9)
    VexZustand vex;                         // Phase 2 BIG BOSS: Kommandant VEX
    ZuschauerZustand zuschauer;             // 1.-Person-Sicht beim Zuschauen im Koop (leer wenn nicht aktiv)
    FeldKsWelt feldKs;                      // Grundgerüst 29.11.2026: Stationen, Napalm, Spieler-Sentries, Drohnen …
};

inline bool istStromausfallAktiv(const SpielZustand& z) {
    return z.wellen.spezialAktiv == SpezialWelle::Stromausfall || z.wellen.bossStromausfallRest > 0.0f;
}

// Zwischenstand zwischen zwei Takten (für weiche Zwischenbilder).
SpielZustand mische(const SpielZustand& a, const SpielZustand& b, float t);

} // namespace milly
