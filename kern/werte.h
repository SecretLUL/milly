// Werte aus den Textdateien im Ordner `werte\` (PLAN.md, Abschnitt 9
// „Werte live ändern“). Der Kern rechnet nur mit diesen Werten; echte
// Waffennamen und Zahlen stehen nicht im Programmcode.
#pragma once

#include "kern/werte_typen.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace milly {

struct SpielerWerte {
    // [bewegung]
    float laufTempo = 0, sprintTempo = 0, duckTempo = 0, zielTempoFaktor = 0;
    float beschleunigung = 0, bremsen = 0, luftSteuerung = 0;
    float sprungHoehe = 0, schwerkraft = 0;
    // [rutschen]
    float rutschMindestTempo = 0, rutschStartTempo = 0, rutschReibung = 0, rutschEndeTempo = 0;
    float rutschAbklingzeit = 0;
    // [klettern]
    float kletterMinHoehe = 0, kletterMaxHoehe = 0, kletterReichweite = 0, kletterDauer = 0;
    // [koerper]
    float radius = 0, hoeheStehend = 0, hoeheGeduckt = 0;
    float augenhoeheStehend = 0, augenhoeheGeduckt = 0, duckDauer = 0;
    // [gesundheit]
    float gesundheitMax = 0, regenerationVerzoegerung = 0, regenerationProSekunde = 0;
    float neustartNachTod = 0;
};

struct RueckstossSchritt {
    float seite = 0; // plus = nach rechts
    float hoch = 0;
};

// Wie stark das Gesamtgewicht die Waffe bremst (pro Kilogramm über dem Grundgewicht).
struct GewichtWerte {
    float zielzeitProKg = 0, sprintZuSchussProKg = 0, laufTempoProKg = 0;
};

// Unterlauf-Granatwerfer: Die Granate fliegt im Bogen und explodiert beim Aufprall.
struct GranatwerferWerte {
    float schaden = 0, radius = 0, tempo = 0, schwerkraft = 0;
    int magazin = 0;
    float nachladezeit = 0, eigenschadenFaktor = 0, rueckstossHoch = 0;
};

// Unterlauf-Schrotflinte: mehrere Kugeln pro Schuss.
struct SchrotWerte {
    float schaden = 0; // pro Kugel
    int kugeln = 0;
    float streuung = 0; // Grad
    float reichweiteVoll = 0, reichweiteMin = 0, schadenMinFaktor = 0;
    int magazin = 0;
    float nachladezeit = 0, feuerabstand = 0, rueckstossHoch = 0;
};

struct WaffenWerte {
    std::string name;
    WaffenKlasse klasse = WaffenKlasse::Sturmgewehr;
    float schaden = 0, kopfFaktor = 0, koerperFaktor = 0, gliederFaktor = 0;
    float reichweiteVoll = 0, reichweiteMin = 0, schadenMinFaktor = 0;
    float feuerrate = 0; // Schuss pro Minute
    int magazin = 0;
    float nachladezeit = 0;
    float zielzeit = 0, sprintZuSchuss = 0, laufTempoFaktor = 0;
    float zielSichtfeld = 0, zielEmpfindlichkeit = 0;
    float streuungHuefte = 0, streuungZiel = 0, streuungBewegung = 0, streuungLuft = 0; // Grad
    float rueckstossHoch = 0, rueckstossSeite = 0, rueckstossZielFaktor = 0; // Grad
    float rueckstossErholung = 0, rueckstossTempo = 0, kameraRuck = 0;
    std::vector<RueckstossSchritt> rueckstossMuster;
    float gewichtKg = 0, lautstaerke = 0, durchschlag = 0;
    float durchschlagSchadenFaktor = 0; // Schaden nach einer durchschlagenen Wand

    // --- M4: Unterschiede zwischen den Waffen ---
    bool automatisch = true;       // false: ein Schuss pro Klick (Pistole, Schrotflinte)
    int kugeln = 1;                // Kugeln pro Schuss (Schrotflinte: mehrere)
    float schrotStreuung = 0;      // Grad: Kegel, in dem die Schrotkugeln auseinandergehen
    bool pumpe = false;            // nach jedem Schuss wird gepumpt
    bool einzelnNachladen = false; // Patrone für Patrone; nachladezeit gilt dann pro Patrone
    // M5a (Ammar, 22.11.2026): Chambern. So viele Sekunden dauert das Nachladen aus leer länger, weil erst eine
    // Patrone ins Patronenlager muss (Spannhebel, Schlitten bzw. bei der Schrotflinte einmal pumpen).
    float nachladenLeer = 0.0f;
    float ziehen = 0;              // Sekunden, um die Waffe zu ziehen (Waffenwechsel)
    int reserveMagazine = 0;       // volle Magazine in Reserve (Wellen-Modus)
    int schnellePatronen = 0;      // so viele Patronen pro Nachladen gehen schneller (Patronenhalter)
    // --- Sniper-Einschub ---
    float wackeln = 0;             // Grad: so weit schwankt das Bild im Visier (im Stehen), 0 = gar nicht
    int durchschussGegner = 0;     // durch so viele Gegner geht die Kugel hindurch (und trifft den nächsten)
    float durchschussFaktor = 1;   // Schaden hinter einem durchschossenen Gegner: mal diesem Wert
    bool helmDurchschlag = false;  // der Schuss geht durch den Helm (sonst fängt er den ersten Kopftreffer ab)

    // --- Projektilwaffen (M32 GL, Taktische Armbrust) ---
    bool projektil = false;           // true: feuert ein Projektil im Bogen statt sofortigem Treffer (Hitscan)
    bool ohneKammer = false;          // true: Trommel/Revolver/Armbrust ohne +1 Patrone im Patronenlager
    ProjektilWirkung projektilWirkung = ProjektilWirkung::Explosion;
    float projektilTempo = 55.0f;     // Meter pro Sekunde beim Abschuss
    float projektilSchwerkraft = 9.81f; // Schwerkraft für den Flugbogen
    float explosionsRadius = 0.0f;    // Meter: Explosionsradius beim Aufprall
    float projektilZuender = 0.0f;    // Sekunden: kurzer Haft-Zünder nach Aufprall (Sprengbolzen)
    float eigenschadenFaktor = 0.6f;  // so viel vom Explosionsschaden bekommst du selbst ab

    // --- Ab hier: von den Attachments bestimmt (siehe berechneWaffe in bau.h). ---
    // Ohne Attachments stehen hier die neutralen Werte.
    float gewichtGesamt = 0;            // Waffe plus alle Teile
    float zielTempoFaktor = 1.0f;       // Faktor auf spieler.ziel_tempo_faktor (Bewegung im Visier)
    float rutschTempoFaktor = 1.0f;     // Faktor auf Rutsch-Starttempo & Gleiten
    float zoom = 0;                     // Vergrößerung der Optik (0 = Kimme und Korn)
    OptikArt optik = OptikArt::Keine;
    UnterlaufArt unterlauf = UnterlaufArt::Keine;
    bool schalldaempfer = false, leuchtspur = true, laser = false, lampe = false, feuermodi = false;
    bool zweibein = false;
    float zweibeinFaktor = 1;            // Rückstoß mal diesem Wert, wenn aufgelegt
    float schnellesNachladenFaktor = 1;  // Nachladezeit mal diesem Wert, bei jedem zweiten Nachladen
    float feuerstossFeuerrateFaktor = 1; // Feuerrate mal diesem Wert, im Feuerstoß
    float muendungsfeuerFaktor = 1;
    float schadenUngepanzertFaktor = 1, schadenGepanzertFaktor = 1;
    float brandSchadenProSekunde = 0, brandDauer = 0;
};

// --- Ausrüstung des Spielers (M3) ---------------------------------------------

// Panzerung: Platten fangen Schaden ab, bevor die Gesundheit sinkt.
struct PanzerWerte {
    int platten = 0;              // so viele Platten passen in die Weste
    float punkteProPlatte = 0;
    int ersatzStart = 0, ersatzMax = 0; // Ersatzplatten zu Beginn / höchstens
    float einsetzenDauer = 0;     // Sekunden pro Platte
};

struct MesserWerte {
    float schaden = 0, reichweite = 0, ausfallReichweite = 0, dauer = 0, trefferNach = 0;
    float rueckseiteWinkel = 0; // Grad: so weit hinter dem Gegner gilt ein Stich als „von hinten“
    // Ausgerüstetes Kampfmesser (Taste 4): Mobilität, schnelles Ziehen, LMB-Hieb & RMB-Schwerstich.
    float ausgeruestetTempoFaktor = 1.15f;
    float ausgeruestetRutschFaktor = 1.08f;
    float ziehen = 0.28f;
    float schnellDauer = 0.34f;
    float schnellTrefferNach = 0.11f;
    float schnellSchaden = 110.0f;
    float schnellReichweite = 2.3f;
    float schwerDauer = 0.56f;
    float schwerTrefferNach = 0.17f;
    float schwerSchaden = 180.0f;
    float schwerReichweite = 3.1f;
};

// Begrenzte Munition (nur im Wellen-Modus). Die Reserve der Waffen selbst steht
// seit M4 bei jeder Waffe in waffen.toml (reserve_magazine).
struct MunitionWerte {
    int granatwerferReserve = 0, schrotReserve = 0;
};

// Serien (M5a): mehrere Kills kurz nacheinander. Die Bonus-XP zählen nur fürs Spielerlevel.
struct SerienWerte {
    float fenster = 3.0f; // Sekunden: so lange nach einem Kill zählt der nächste zur Serie
    int xpDoppel = 0, xpDreifach = 0, xpVierfach = 0, xpRampage = 0;
    int xpUnaufhaltsam = 0; // je weiterem Kill ab dem sechsten
};

// Medaillen für besondere Kills (M5a + Ausbau 30.11.2026): Bonus-XP (nur fürs Spielerlevel) und Grenzen.
struct MedaillenWerte {
    float weitschussAb = 50.0f;         // Meter
    float messersSchneideUnter = 20.0f; // Gesundheit des Spielers
    float blitzschussBis = 0.65f;       // Sekunden im Visier
    float schnellzieherBis = 2.0f;      // Sekunden nach Waffenwechsel
    float entschaerftUnter = 5.0f;      // Meter Abstand zum Bomber
    float todVonObenAb = 3.0f;          // Meter Höhenunterschied über dem Gegner
    float parkourBis = 2.5f;            // Sekunden nach dem Klettern
    float feuertaufeFenster = 4.0f;     // Sekunden zwischen 2 Feuer-Kills
    int nachtjaegerKills = 5;           // Kills während Stromausfall
    std::array<int, 33> xp{};
    template <typename T>
    int xpFuer(T m) const {
        const auto idx = static_cast<std::size_t>(m);
        return idx < xp.size() ? xp[idx] : 0;
    }
};

// Handgranaten: Wurf, Abprallen und Zünder (gilt für alle drei Arten).
struct HandgranatenWerte {
    float wurfTempo = 0, wurfAnheben = 0, schwerkraft = 0, abprall = 0, reibung = 0, zuender = 0;
    int splitterAnzahl = 0, taktischAnzahl = 0;
};
struct SplitterWerte {
    float schaden = 0, radius = 0, eigenschadenFaktor = 0;
};
struct BlendWerte {
    float radius = 0, blindDauer = 0, spielerDauer = 0;
};
struct RauchWerte {
    float radius = 0, dauer = 0, aufbau = 0;
};

// --- Mega-Update (v9): Neue Ausrüstung (waffen.toml / spieler.toml) ---
struct MolotovWerte {
    float schadenProSek = 48.0f, radius = 3.6f, dauer = 7.0f;
    float eigenschadenFaktor = 0.35f, aufprallSchaden = 35.0f;
};
struct C4Werte {
    float schaden = 280.0f, radius = 7.2f, wurfTempo = 10.5f;
    int maxAktiv = 2;
    float eigenschadenFaktor = 0.55f, panzerFaktor = 1.5f;
};
struct ClaymoreWerte {
    float schaden = 240.0f, radius = 5.5f, winkelGrad = 60.0f;
    float ausloeseReichweite = 3.2f, ausloeseZeit = 0.15f, armZeit = 0.6f;
    int maxAktiv = 2;
    float eigenschadenFaktor = 0.40f;
};
struct StimWerte {
    float heilung = 75.0f, speedFaktor = 1.20f, speedDauer = 5.0f, anwendungDauer = 0.45f;
};
struct FeldAusruestungWerte {
    float cooldownMunition = 60.0f, cooldownPlatten = 75.0f;
    // Grundgerüst 29.11.2026: Abklingzeiten der drei neuen Feld-Ausrüstungen (übrige Zahlen je Feature unten).
    float cooldownSanitaeter = 80.0f, cooldownSpezialMagazin = 60.0f, cooldownAdrenalin = 150.0f;
    float killBonus = 1.5f, aufhebenBonus = 5.0f;
    float startLadung = 1.0f, dauer = 40.0f, reichweite = 2.4f;
    int ladungen = 4, plattenBonus = 2;
};
inline float feldCooldownSekunden(const FeldAusruestungWerte& fw, FeldAusruestungArt art) {
    float s = fw.cooldownMunition;
    switch (art) {
    case FeldAusruestungArt::Munitionskiste: s = fw.cooldownMunition; break;
    case FeldAusruestungArt::Plattenkiste: s = fw.cooldownPlatten; break;
    case FeldAusruestungArt::SanitaeterStation: s = fw.cooldownSanitaeter; break;
    case FeldAusruestungArt::SpezialMagazin: s = fw.cooldownSpezialMagazin; break;
    case FeldAusruestungArt::NotfallAdrenalin: s = fw.cooldownAdrenalin; break;
    }
    return std::max(s, 1.0f);
}

// --- Grundgerüst 29.11.2026: je Feature ein eigener Werte-Abschnitt in werte/spieler.toml ---
// Startwerte zum Feintunen; die Feature-Gruppen verfeinern nur die Zahlen (Bedeutung steht in spieler.toml).
// Gruppe „feld“
struct SanitaeterWerte {           // [feld_sanitaeter]
    float radius = 4.5f;           // Meter: grüner Heil-Ring
    float dauer = 19.0f;           // Sekunden, die die Station steht
    float heilungProSek = 14.0f;   // HP pro Sekunde im Ring (überbrückt die Regenerationspause)
    float aufhebenFaktor = 0.6f;   // Aufhebe-Dauer im Ring × Faktor (0,6 = 40 % schneller)
    float stationHp = 250.0f;      // Explosionen können die Station zerstören (0 = unzerstörbar)
    float explosionSchaden = 160.0f; // Schaden einer Explosion an der Station (in der Mitte; zum Rand hin 0)
};
struct SpezialMagazinWerte {       // [feld_spezialmagazin]
    float schadenFaktor = 1.37f;   // +37 % Schaden
    float helmDurchschlag = 1.0f;  // 1 = voller Helm-Durchschlag
    float panzerDurchschlag = 1.0f; // 1 = voller Körperpanzer-Durchschlag
    int magazine = 1;              // so viele volle Magazine Spezialmunition
};
struct AdrenalinWerte {            // [feld_adrenalin]
    float hpAnteil = 0.5f;         // Anteil der max. Gesundheit nach dem Selbst-Aufstehen
    float unverwundbar = 1.5f;     // Sekunden kurze Unverwundbarkeit danach
    float aufstehDauer = 0.6f;     // Sekunden Aufsteh-Animation
};
// Gruppe „luftschlag“
struct StoerImpulsWerte {          // [ks_stoerimpuls]
    int kills = 6;
    float vorwarnung = 1.2f;       // Sekunden Überflug bis zum Impuls
    float stunDauer = 1.5f;        // Sekunden kartenweiter Kurz-Stun
    float debuffDauer = 15.0f;     // Sekunden ungenauer/langsamer
    float genauigkeitFaktor = 0.55f; // Trefferchance der Gegner × Faktor
    float tempoFaktor = 0.70f;     // Lauftempo der Gegner × Faktor
    float bossFaktor = 0.5f;       // Bosse: Stun- & Debuff-Dauer × Faktor
};
struct NapalmWerte {               // [ks_napalm]
    int kills = 10;
    float laenge = 22.0f;          // Meter Teppich-Länge (entlang der Blickrichtung)
    float breite = 6.0f;           // Meter Teppich-Breite
    float dauer = 12.0f;           // Sekunden Brennen
    float schadenProSek = 45.0f;   // Brandschaden pro Sekunde an Gegnern
    float vorwarnung = 1.5f;       // Sekunden vom Bestätigen bis zum Einschlag
    float zielReichweite = 120.0f; // Meter Laser-Reichweite
    float spielerSchadenFaktor = 0.0f; // Brandschaden für Spieler × Faktor (0 = keiner)
};
// Gruppe „geschuetz“
struct SpielerSentryWerte {        // [ks_sentry]
    int kills = 7;
    float dauer = 45.0f;           // Sekunden Einsatzzeit
    int schuss = 120;              // Munition
    float schaden = 26.0f;         // Schaden pro Schuss
    float feuerrate = 600.0f;      // Schuss pro Minute
    float reichweite = 35.0f;      // Meter
    float schwenkTempo = 240.0f;   // Grad pro Sekunde
    float streuung = 1.6f;         // Grad
    float hp = 400.0f;             // Gegner können sie zerstören
    float aufbauZeit = 1.2f;       // Sekunden Aufklappen
    float aufstellAbstand = 1.5f;  // Meter vor dem Spieler
    float gegnerTrefferNah = 0.7f; // Trefferchance eines Gegners auf das Geschütz (nah, bis 10 m)
    float gegnerTrefferFern = 0.35f; // ... und auf große Entfernung (gegner_reichweite)
    float gegnerReichweite = 35.0f;  // Meter: so weit beschießen Gegner das Geschütz
};
struct JaegerDrohnenWerte {        // [ks_drohnen]
    int kills = 8;
    int anzahl = 3;
    float tempo = 14.0f;           // m/s
    float sprengRadius = 4.5f;     // Meter
    float sprengSchaden = 420.0f;
    float lebensdauer = 25.0f;     // Sekunden bis zur Selbstzerstörung
    float startAbstand = 0.35f;    // Sekunden zwischen zwei Starts
    float suchRadius = 70.0f;      // Meter
    float flugHoehe = 1.3f;        // Meter über der Lauffläche, wenn sie einem Weg folgen (Türen: 2,3 m)
    float zuenderAbstand = 1.2f;   // Meter: so nah an einem Gegner explodiert sie
    // Ziel-Prioritäten (größer = wichtiger)
    float prioSniper = 5.0f, prioGrenadier = 4.0f, prioHvt = 6.0f, prioBoss = 3.0f, prioGruppe = 2.0f;
};
// Gruppe „juggernaut“
struct JuggernautAnzugWerte {      // [ks_juggernaut]
    int kills = 15;
    int munition = 300;            // Minigun-Schuss
    float schaden = 30.0f;         // pro Schuss
    float feuerrate = 1100.0f;     // Schuss pro Minute
    float anlaufZeit = 0.45f;      // Sekunden Hochdrehen
    float streuung = 2.4f;         // Grad
    float bonusPanzerung = 750.0f; // dicke Bonus-Panzerung (fängt vor Platten & HP ab)
    float tempoFaktor = 0.80f;     // Lauftempo × Faktor
    float schadenFaktor = 0.6f;    // eingehender Schaden × Faktor
    float dauer = 0.0f;            // Sekunden (0 = bis die Minigun leer ist)
    // Welle 2 (Gruppe „juggernaut“): Anlegen, Auslaufen, Treffer-Zonen und Reichweite der Minigun
    float anlegeZeit = 0.8f;       // Sekunden Anlege-Geste (so lange kein Schuss)
    float auslaufZeit = 0.9f;      // Sekunden, bis die Läufe nach dem Loslassen stehen
    float kopfFaktor = 2.0f;       // Kopftreffer × Faktor
    float gliederFaktor = 0.8f;    // Arme/Beine × Faktor
    float reichweiteVoll = 35.0f;  // Meter voller Schaden
    float reichweiteMin = 80.0f;   // ab hier nur noch der Mindestschaden
    float schadenMinFaktor = 0.6f;
    int leuchtspurJede = 3;        // jeder n-te Schuss zieht eine Leuchtspur
};
struct KillstreakWerte {
    int uavKills = 5;
    float uavDauer = 25.0f;
    int moerserKills = 9, moerserSalven = 5;
    float moerserDauer = 1.6f, moerserVorwarnung = 0.50f, moerserStreuung = 5.2f;
    float moerserSchaden = 240.0f, moerserRadius = 6.5f;
    int overdriveKills = 13;
    float overdriveDauer = 15.0f, overdriveSchadenFaktor = 1.25f, overdriveTempoFaktor = 1.20f;
    float overdriveFeuerrateFaktor = 1.25f;
    // Grundgerüst 29.11.2026: die fünf neuen Killserien (Kill-Zahl steht jeweils in ihrem eigenen Abschnitt)
    StoerImpulsWerte stoerImpuls;
    SpielerSentryWerte sentry;
    JaegerDrohnenWerte drohnen;
    NapalmWerte napalm;
    JuggernautAnzugWerte juggernaut;
};

// --- Gegner (M3) ----------------------------------------------------------------

struct StuermerWerte {
    float gesundheit = 0, laufTempo = 0, rennTempo = 0;
    float schaden = 0; // pro Schrotkugel
    int kugeln = 0;
    float schussAbstand = 0, reichweite = 0, trefferNah = 0, trefferFern = 0;
    int xpKill = 0;
};

struct GepanzerterWerte {
    float gesundheit = 0, helm = 0, panzerFaktor = 0, laufTempo = 0;
    float schaden = 0, feuerrate = 0;
    int feuerstoss = 0;
    float feuerstossPause = 0, trefferNah = 0, trefferFern = 0, kampfAbstand = 0;
    int xpKill = 0;
};

// --- Neue Gegner (24.11.2026, PLAN.md Abschnitt 6) ----------------------------------

// Juggernaut: extrem schwere Rüstung, langsam, laute Schritte, LMG-Dauerfeuer mit Abkühl- und Nachlade-Fenster.
struct JuggernautWerte {
    float gesundheit = 0, helm = 0;
    float panzerFaktor = 0;    // Brust und Hüfte
    float gliederFaktor = 0;   // Arme und Beine (auch gepanzert)
    float explosionFaktor = 0; // Explosionen
    float laufTempo = 0, drehTempo = 0;
    float schaden = 0, feuerrate = 0;
    int feuerstoss = 0;        // so viele Schüsse am Stück, dann kühlt der Lauf ab
    float anlauf = 0.70f;      // Sekunden: hörbarer Minigun-Anlauf vor einem Feuerstoß
    float abkuehlen = 0;       // Sekunden
    int gurt = 0;              // Schüsse im Gurtkasten, dann lädt er nach
    float nachladen = 0;       // Sekunden
    float trefferNah = 0, trefferFern = 0, reichweite = 0, kampfAbstand = 0;
    float schrittHoerweite = 0; // so weit hört man seine Schritte (Meter)
    int xpKill = 0;
};

// Infiltrator: sehr schnell und lautlos, umläuft das Sichtfeld in den Rücken, taktischer Rauch, Haken-Sprint, MP & Messer.
struct InfiltratorWerte {
    float gesundheit = 0, laufTempo = 0, rennTempo = 0;
    float schaden = 0, feuerrate = 0;
    int feuerstoss = 0;
    float feuerstossPause = 0, reichweite = 0, trefferNah = 0, trefferFern = 0;
    float flankeAbstand = 0;             // weiter Bogen seitlich/hinter den Spieler
    float flankeBis = 0;                 // erst ab dieser Nähe stößt er direkt vor
    float messerSchaden = 0;             // Stich von vorn oder Seite
    float messerRueckenSchaden = 115.0f; // starker Rückenstich aus dem toten Winkel
    float messerRueckenWinkel = 75.0f;   // halber Winkel hinter dem Rücken des Spielers (Grad)
    float messerReichweite = 0, messerAusholen = 0, messerPause = 0;
    float warnAbstand = 0;               // 0 = kein Warnsignal (lautlos)
    float rauchDauer = 7.0f;             // Sekunden: einmalige taktische Rauchwolke
    float rauchRadius = 4.2f;            // Meter: Radius der Rauchwolke
    float hakenWeite = 2.6f;             // Meter: seitliche Ausweich-Haken im Sprint
    float hakenTakt = 0.75f;             // Sekunden zwischen Zickzack-Wechseln
    int xpKill = 0;
};

// Grenadier: schießt Granaten im Bogen, auch hinter Deckung.
struct GrenadierWerte {
    float gesundheit = 0, laufTempo = 0, rennTempo = 0;
    float schaden = 0, radius = 0, tempo = 0, schwerkraft = 0;
    float anlegen = 0;         // Sekunden vom Anlegen bis zum Abschuss
    float pause = 0;           // Sekunden zwischen zwei Granaten
    float reichweiteMin = 0, reichweiteMax = 0, streuung = 0;
    float ohneSichtBis = 0;    // so lange nach dem letzten Sichtkontakt schießt er noch auf die letzte bekannte Stelle
    int xpKill = 0;
};

// Sniper: sehr hohe Reichweite, zielt erst (das Zielfernrohr blitzt), ein starker Schuss, trifft nicht immer.
struct SniperWerte {
    float gesundheit = 0, laufTempo = 0, rennTempo = 0;
    float sichtweite = 0, schaden = 0;
    float zielzeit = 0;        // Sekunden im Anschlag bis zum Schuss (so lange blitzt das Zielfernrohr)
    float eckHalt = 2.5f;      // Sekunden: hält Zielfortschritt & Anschlag auf die letzte Kante nach kurzem Sichtverlust
    float repetieren = 0;      // Sekunden zwischen zwei Schüssen
    float trefferStill = 0, trefferBewegung = 0, trefferSprint = 0;
    float fluchtAbstand = 0;   // kommt ihm der Spieler näher, weicht er zurück
    float halteAbstand = 0;    // so weit weg vom Spieler sucht er sich seine Stellung; näher geht er von selbst nie
    float stellungswechsel = 0; // Sekunden ohne Sicht, dann sucht er eine neue Stellung
    float durchschlagFaktor = 0.55f; // Schaden mal diesem Wert beim Durchschlag durch leichte Deckung (Holzkisten)
    float durchschlagDicke = 1.65f;  // maximale Dicke leichter Deckung (Meter), die sein Geschoss durchschlägt
    int xpKill = 0;
};

// Bomber (Sprengläufer): stürmt schreiend mit erhobenen Armen und Sprengstoffweste auf den Spieler zu und explodiert.
struct BomberWerte {
    float gesundheit = 85.0f, laufTempo = 3.2f, rennTempo = 6.2f;
    float schaden = 230.0f;       // in der Mitte; voller Spieler (150 HP + 180 Panzerung) überlebt mit schwerem Schaden
    float radius = 5.2f;          // Meter Explosionsradius beim Selbstzünden
    float todSchaden = 230.0f;    // Explosionsschaden, wenn der Bomber getötet wird (trifft auch nahe Gegner)
    float todRadius = 7.5f;       // größerer Radius beim Tod, damit umliegende Gegner mitsterben
    float zuendAbstand = 2.6f;    // Meter: ab hier zündet er
    float zuendZeit = 0.45f;      // Sekunden Warnsignal vor der Explosion
    float schreiAbstand = 28.0f;  // Meter: ab hier schreit er beim Ansturm
    float schreiPause = 3.2f;     // Sekunden zwischen zwei Kampfschreien
    int xpKill = 220;
};

// Schildträger (Breacher): rückt langsam hinter einem großen ballistischen Schild mit Pistole vor.
struct SchildtraegerWerte {
    float gesundheit = 160.0f;
    float fenster = 90.0f;            // Haltbarkeit des Glas-Sichtfensters im Schild
    float laufTempo = 1.65f;          // Meter pro Sekunde (langsamer als ein Soldat; rennt nie)
    float drehTempo = 115.0f;         // Grad pro Sekunde (begrenzt, damit man ihn flankieren kann)
    float schildApFaktor = 0.25f;     // reduzierter Durchschlag bei starker panzerbrechender Munition
    float explosionFaktor = 0.55f;    // Dämpfung bei Explosionen von vorn
    float taumelExplosion = 2.2f;     // Sekunden offene Deckung nach einer Explosion
    float taumelBlend = 2.6f;         // Sekunden offene Deckung nach Blendgranate
    float schaden = 10.0f;            // Pistolen-Schaden pro Schuss
    float feuerrate = 240.0f;         // Schuss pro Minute
    int feuerstoss = 4;               // Schüsse pro Feuerstoß
    float feuerstossPause = 1.35f;    // Sekunden zwischen zwei Feuerstößen
    float trefferNah = 0.52f;         // Trefferchance auf 5 m
    float trefferFern = 0.14f;        // Trefferchance an der Reichweitengrenze
    float reichweite = 26.0f;         // Meter: Pistolen-Kampfreichweite
    float kampfAbstand = 4.5f;        // Meter: so nah rückt er heran
    int xpKill = 300;
};

// --- Boss-Offensive Phase 1 (28.11.2026): Pyromane, Phantom, Techniker ---

// Pyromane: Flächenkontrolle im Hitzeschutz-Anzug mit Flammenwerfer, Brandgranaten & zerstörbarem Rückentank.
struct PyromaneWerte {
    float gesundheit = 1000.0f;
    float panzerFaktor = 0.75f;
    float explosionFaktor = 0.70f;
    float laufTempo = 1.9f;
    float rennTempo = 3.2f;
    float drehTempo = 155.0f;
    float flammeSchadenSek = 44.0f;
    float flammeReichweite = 11.5f;
    float flammeWinkel = 22.0f;
    float flammeDauer = 3.4f;
    float flammePause = 1.8f;
    float flammeFeldIntervall = 1.1f;
    float feuerfeldRadius = 2.6f;
    float feuerfeldDauer = 6.0f;
    float feuerfeldSchadenSek = 26.0f;
    float brandgranateAbstandMin = 9.0f;
    float brandgranateAbstandMax = 30.0f;
    float brandgranatePause = 6.5f;
    float brandgranateTempo = 18.0f;
    float tankHp = 160.0f;
    float tankExplosionSchaden = 380.0f;
    float tankUmgebungSchaden = 140.0f;
    float tankUmgebungRadius = 6.5f;
    float tankTaumel = 2.8f;
    float reserveSchaden = 11.0f;
    float reserveFeuerrate = 260.0f;
    int reserveFeuerstoss = 4;
    float reservePause = 1.4f;
    float reserveTrefferNah = 0.42f;
    float reserveTrefferFern = 0.12f;
    float reserveReichweite = 26.0f;
    int xpKill = 850;
};

// Phantom: Hochmobiler Ninja-Attentäter mit 3er-Shuriken-Salve, Zickzack-Ansturm & Teleport-Katana-Konter.
struct PhantomWerte {
    float gesundheit = 680.0f;
    float laufTempo = 3.4f;
    float rennTempo = 6.2f;
    float drehTempo = 420.0f;
    float hakenWeite = 3.0f;
    float hakenTakt = 0.55f;
    int shurikenAnzahl = 3;
    float shurikenSalveAbstand = 0.16f;
    float shurikenStreuung = 1.4f;
    float shurikenSchaden = 24.0f;
    float shurikenTempo = 34.0f;
    float shurikenSchwerkraft = 1.8f;
    float shurikenPause = 1.35f;
    float shurikenReichweite = 36.0f;
    float teleportAbklingzeit = 11.0f;
    float teleportHinterAbstand = 1.75f;
    float rauchDauer = 6.5f;
    float rauchRadius = 4.0f;
    float betaebungDauer = 0.50f;
    float katanaAusholen = 0.32f;
    float katanaDauer = 0.65f;
    float katanaSchaden = 135.0f;
    float katanaReichweite = 2.9f;
    float katanaPause = 1.6f;
    int xpKill = 900;
};

// Techniker / Pionier: Gadgets, bis zu 3 Sentry Guns mit rotem Ziel-Laser, Schutz-Drohne (Schutz/Regen + Aggro-Twist) & EMP.
struct TechnikerWerte {
    float gesundheit = 850.0f;
    float laufTempo = 2.1f;
    float rennTempo = 3.8f;
    float drehTempo = 240.0f;
    float kampfAbstand = 14.0f;
    float schaden = 10.0f;
    float feuerrate = 520.0f;
    int feuerstoss = 5;
    float feuerstossPause = 1.45f;
    float trefferNah = 0.36f;
    float trefferFern = 0.10f;
    float reichweite = 32.0f;
    float drohneHp = 140.0f;
    float drohneSchutzFaktor = 0.55f;
    float drohneRegenSek = 14.0f;
    float drohneExplosionSchaden = 240.0f;
    float drohneExplosionRadius = 4.0f;
    float drohneTaumel = 3.0f;
    int sentryMax = 3;
    float sentryHp = 130.0f;
    float sentryAufbauDauer = 0.85f;
    float sentryAbklingzeit = 9.0f;
    float sentrySchaden = 7.0f;
    float sentryFeuerrate = 420.0f;
    float sentryReichweite = 26.0f;
    float sentryDrehTempo = 190.0f;
    float sentryAnvisierZeit = 0.65f;
    float sentryPrioFaktor = 0.55f;
    float sentryTrefferNah = 0.44f;
    float sentryTrefferFern = 0.14f;
    float empAbklingzeit = 10.5f;
    float empReichweiteMin = 6.0f;
    float empReichweiteMax = 28.0f;
    float empRadius = 8.0f;
    float empDauer = 6.0f;
    float empZuender = 1.6f;
    float empSchaden = 25.0f;
    float empPanzerSchaden = 55.0f;
    float empSchockDauer = 1.8f;
    float empSchockTempoFaktor = 0.72f;
    float empSentryFaktor = 0.50f;
    int xpKill = 900;
};

// Phase 2 BIG BOSS: Kommandant VEX (erscheint alle 10 Wellen als eigene Endboss-Welle).
struct KommandantVexWerte {
    float gesundheit = 4500.0f;
    float panzerFaktor = 0.65f;
    float gliederFaktor = 0.80f;
    float explosionFaktor = 0.70f;
    float kopfFaktor = 1.65f;
    float phase2Schwelle = 0.66f;
    float phase3Schwelle = 0.33f;
    float laufTempo = 2.8f;
    float phase2Tempo = 4.0f;
    float phase3Tempo = 5.0f;
    float drehTempo = 180.0f;
    float sichtweite = 65.0f;
    float kampfAbstand = 16.0f;
    float landungDauer = 1.6f;
    float landungHoehe = 18.0f;
    float landungRadius = 7.0f;
    float landungSchaden = 35.0f;
    float schaden = 14.0f;
    float feuerrate = 480.0f;
    int feuerstoss = 5;
    float feuerstossPause = 1.6f;
    float trefferNah = 0.68f;
    float trefferFern = 0.32f;
    float reichweite = 55.0f;
    float laserVorlauf = 1.1f;
    float laserSchaden = 45.0f;
    float laserAbklingzeit = 9.0f;
    float laserReichweite = 60.0f;
    float moerserAbklingzeit = 11.0f;
    int moerserAnzahl = 3;
    float moerserVorlauf = 1.8f;
    float moerserRadius = 4.5f;
    float moerserSchaden = 45.0f;
    float fackelAbklingzeit = 18.0f;
    float raketeVorlauf = 1.2f;
    float raketeSchaden = 48.0f;
    float raketeRadius = 4.5f;
    float raketeAbklingzeit = 8.5f;
    int raketeAnzahl = 3;
    float schildMax = 3600.0f;
    float schildRegenSek = 0.0f;
    float ueberladungAbklingzeit = 14.0f;
    float ueberladungSchockSchaden = 35.0f;
    float ueberladungRadius = 6.0f;
    float stromausfallDauer = 15.0f;
    float stromausfallAbklingzeit = 24.0f;
    float napalmAbklingzeit = 12.0f;
    float napalmDauer = 6.5f;
    float napalmDps = 22.0f;
    float napalmLaenge = 12.0f;
    float napalmBreite = 2.4f;
    float sprungAbklingzeit = 11.0f;
    float sprungDauer = 0.9f;
    float sprungSchaden = 40.0f;
    float sprungRadius = 5.5f;
    float modulRaketenHp = 550.0f;
    float modulLinksHp = 500.0f;
    float modulRechtsHp = 500.0f;
    float modulPanzerungHp = 800.0f;
    float modulBruchBonusSchaden = 250.0f;
    float modulTaumel = 2.2f;
    float leibwaechterHpFaktor = 0.55f;
    float overdriveCooldownFaktor = 0.68f;
    int xpKill = 3500;
    int xpKopfschuss = 500;
    int teamBonusXp = 1500;
    int buffWellen = 2;
    float buffSchadenFaktor = 1.25f;
    float buffTempoFaktor = 1.20f;
    float buffFeuerrateFaktor = 1.20f;
    float buffNachladeFaktor = 0.78f;
};

// Wie Gegner dich bemerken (sehen und hören).
struct WahrnehmungWerte {
    float entdeckungNah = 0, entdeckungFern = 0;      // Sekunden bis zum Entdecken (10 m / Sichtweite)
    float entdeckungGeduckt = 0, entdeckungStill = 0; // Faktor, wenn du geduckt bist / stillstehst
    float laserFaktor = 0, laserSichtwinkel = 0;
    float hoerweiteSchuss = 0, hoerweiteSprint = 0, hoerweiteGehen = 0, hoerweiteGeduckt = 0, hoerweiteExplosion = 0;
    float suchradius = 0, kontaktNach = 0;
    float lampeReichweite = 0, lampeWinkel = 0, lampeMax = 0, lampeTrefferFaktor = 0;
};

// Wie Gegner kämpfen (Deckung, Flankieren).
struct VerhaltenWerte {
    float deckungRadius = 0, flankeChance = 0;
    float lugenMin = 0, lugenMax = 0, versteckenMin = 0, versteckenMax = 0;
    float nachKontaktSuchen = 0; // Sekunden am letzten bekannten Ort, bevor sie weitersuchen
};

struct GegnerGranatenWerte {
    float schaden = 0, radius = 0, zuender = 0, wurfMin = 0, wurfMax = 0;
    float sperre = 0, abstandGlobal = 0, versteckt = 0;
};

// Was Gegner fallen lassen.
struct BeuteWerte {
    float platteChance = 0, magazinChance = 0, liegt = 0;
    // --- Mega-Update (v9): Seltene Beute-Drops & Buffs ---
    float seltenChance = 0.06f, epischChance = 0.03f, legendaerChance = 0.012f;
    float buffDauer = 45.0f, schadenBuffFaktor = 1.25f, tempoBuffFaktor = 1.20f, nachladeBuffFaktor = 0.80f;
};

// --- Wellen-Modus (M3, werte/wellen.toml) -------------------------------------

struct WellenWerte {
    float vorbereitung = 0, pause = 0;
    int gegnerStart = 0, gegnerProWelle = 0;
    int gleichzeitig = 0, gleichzeitigSpaet = 0, spaetAbWelle = 0;
    int stuermerAbWelle = 0;
    float stuermerAnteil = 0;
    int gepanzerteAbWelle = 0, gepanzerteAlle = 0;
    // Neue Gegner (24.11.2026): ab welcher Welle, alle wie viele Wellen einer mehr, höchstens wie viele.
    int juggernautAbWelle = 0, juggernautAlle = 0, juggernautMax = 0;
    int infiltratorAbWelle = 0, infiltratorAlle = 0, infiltratorMax = 0;
    int grenadierAbWelle = 0, grenadierAlle = 0, grenadierMax = 0;
    int sniperAbWelle = 0, sniperAlle = 0, sniperMax = 0;
    int bomberAbWelle = 0, bomberAlle = 0, bomberMax = 0;
    int schildtraegerAbWelle = 0, schildtraegerAlle = 0, schildtraegerMax = 0;
    // Boss-Offensive Phase 1: Pyromane, Phantom, Techniker
    int pyromaneAbWelle = 6, pyromaneAlle = 5, pyromaneMax = 2;
    int phantomAbWelle = 7, phantomAlle = 5, phantomMax = 2;
    int technikerAbWelle = 6, technikerAlle = 5, technikerMax = 2;
    float erscheinenAbstand = 0, mindestabstand = 0;
    int zwischenzielAlle = 0, bonusXp = 0;
};

struct FassWerte {
    float gesundheit = 0, radius = 0, schaden = 0, kettenVerzoegerung = 0;
};

// Wellenrisiko („Doppelt oder Nichts“, werte/wellen.toml [wellen_risiko]).
struct WellenRisikoWerte {
    int abWelle = 2;
    int alleWellen = 1;
    int spezialistenExtra = 3;
    float spezialistenXpBonus = 0.50f;
    float aggressivTempoFaktor = 1.25f;
    float aggressivReaktionFaktor = 0.70f;
    float aggressivXpBonus = 0.35f;
    float ohneRegenSchadenFaktor = 1.15f;
    float ohneRegenXpBonus = 0.60f;
};

// Spezial-Wellen (v9, werte/wellen.toml [spezial_wellen]).
struct SpezialWellenWerte {
    int abWelle = 3;
    int alleWellen = 3;
    float stromausfallSichtFaktor = 0.72f;
    float stromausfallXpBonus = 0.25f;
    float ueberfallStuermerAnteil = 0.65f;
    float ueberfallSpawnFaktor = 0.65f;
    float ueberfallXpBonus = 0.30f;
    float juggernautXpBonus = 0.40f;
};

// Mid-Wave Mini-Aufträge (v9, werte/wellen.toml [mini_auftrag]).
struct MiniAuftragWerte {
    int abWelle = 2;
    int alleWellen = 2;
    float startNachSek = 12.0f;
    float dauer = 45.0f;
    float hvtHpFaktor = 1.50f;
    int hvtXp = 400;
    float nachschubHalteDauer = 2.5f;
    int nachschubXp = 450;
};

// Hardcore-Modus (v9+, werte/wellen.toml [hardcore]).
struct HardcoreWerte {
    float spielerHpFaktor = 0.50f;
    float spielerPanzerFaktor = 0.50f;
    float spielerSchadenFaktor = 1.60f;
    float gegnerSchadenFaktor = 1.75f;
    bool regenerationAus = true;
    float xpBonus = 2.00f;
    bool friendlyFire = true;
    float friendlyFireFaktor = 0.50f;
};

// Endboss-Wellen (Phase 2, werte/wellen.toml [boss_welle]).
struct BossWelleWerte {
    int abWelle = 10;
    int alleWellen = 10;
    float bossHpZuwachsProBoss = 0.25f;
    float koopHpFaktorProSpieler = 0.50f;
    float koopSchildModulFaktorProSpieler = 0.50f; // Schild, Module, Modul-Bruch-Bonus & Leibwächter-HP
    int koopVerstaerkungProSpieler = 1;            // VEX-Verstärkung: Gegner mehr pro zusätzlichem Spieler
    int verstaerkungProSquad = 3;
    float startVerzoegerung = 1.5f;
};

// Koop-Aufheb-Schutz & Teamplay-Belohnungen (werte/spieler.toml [koop]).
struct KoopWerte {
    float aufhebSchutzDauer = 3.0f;
    float aufhebSchutzFaktor = 0.50f;
    float assistMinSchadenAnteil = 0.25f;
    int assistXp = 40;
    float retterFenster = 4.0f;
    int retterXp = 60;
    int sanitaeterXp = 75;
};

struct SoldatWerte {
    float gesundheit = 0, laufTempo = 0, rennTempo = 0;
    float sichtweite = 0, sichtwinkel = 0, nahbereich = 0;
    float reaktionszeit = 0, vergessenNach = 0, drehTempo = 0;
    float schaden = 0, feuerrate = 0;
    int feuerstoss = 0;
    float feuerstossPause = 0;
    float trefferNah = 0, trefferFern = 0, trefferBewegung = 0;
    int anzahl = 0;
    float wiederkehrNach = 0;
    int xpKill = 0, xpKopfschuss = 0;
};

// Übungspuppen im Schießstand: stehen still und stehen nach kurzer Zeit wieder auf.
struct PuppenWerte {
    float gesundheit = 0;
    float panzerFaktor = 0;   // gepanzerte Puppe: Schaden an Kopf und Körper mal diesem Wert
    float wiederkehrNach = 0;
};

// --- Perks (M4b, werte/perks.toml) ------------------------------------------------
// Passive Fähigkeiten, die man im Loadout wählt (PLAN.md, Abschnitt 2).
// Relative Werte wie bei den Attachments (-0.25 = 25 % weniger); ganze Zahlen werden addiert.
// PERK_PLAETZE steht in kern/werte_typen.h.
// Die drei Plätze (M5d, Schritt 16.4): Jeder Perk gehört fest zu einem Platz, je Platz wählt man genau einen.
// platz: 0 = „Tempo“, 1 = „Ausrüstung“, 2 = „Überleben“.
const char* perkPlatzName(int platz);
inline constexpr std::array<int, WAFFEN_ANZAHL> keineSpezialReserveBoni() {
    std::array<int, WAFFEN_ANZAHL> a{};
    a.fill(-1);
    return a;
}

struct PerkWerte {
    std::string id, name, beschreibung;
    int abSpielerlevel = 1;
    // In welchen Platz der Perk gehört: 1 bis 3 (wie in perks.toml). 0 = passt in jeden Platz
    // (nur wenn `platz` in der Datei fehlt: so war es vor M5d).
    int platz = 0;
    float nachladezeit = 0, sprintZuSchuss = 0, platteEinsetzen = 0, schrittHoerweite = 0;
    float regenerationVerzoegerung = 0, beuteChance = 0, aufhebenDauer = 0;
    int splitterGranaten = 0, taktischeGranaten = 0, westenPlatten = 0;
    int reserveMagazine = 0, reservePatronenSchrot = 0;
    // Neue Waffen & Perk „Waffenmeister“: 3. Waffenplatz (Spezialwaffe) + Bonus-Reserve pro Spezialwaffe
    bool dritterWaffenplatz = false;
    int reserveSpezial = 0; // Standard-Bonus, falls für eine Spezialwaffe kein Einzelwert gesetzt ist
    std::array<int, WAFFEN_ANZAHL> reserveSpezialWaffe = keineSpezialReserveBoni(); // -1 = Standard-Bonus nutzen

    int reserveSpezialFuer(WaffenKlasse klasse) const {
        const std::size_t idx = static_cast<std::size_t>(klasse);
        if (idx < reserveSpezialWaffe.size() && reserveSpezialWaffe[idx] >= 0) return reserveSpezialWaffe[idx];
        return reserveSpezial;
    }
};

// Was alle gewählten Perks zusammen bewirken.
struct PerkWirkung {
    float nachladeFaktor = 1, sprintZuSchussFaktor = 1, platteFaktor = 1, schrittHoerFaktor = 1;
    float regenerationFaktor = 1, beuteFaktor = 1, aufhebenFaktor = 1;
    int splitterGranaten = 0, taktischeGranaten = 0, westenPlatten = 0;
    int reserveMagazine = 0, reservePatronenSchrot = 0;
    bool dritterWaffenplatz = false;
    int reserveSpezial = 0;
    std::array<int, WAFFEN_ANZAHL> reserveSpezialWaffe{};

    int reserveSpezialFuer(WaffenKlasse klasse) const {
        const std::size_t idx = static_cast<std::size_t>(klasse);
        return idx < reserveSpezialWaffe.size() ? reserveSpezialWaffe[idx] : reserveSpezial;
    }
};

// --- Fortschritt (M4b, werte/fortschritt.toml) ------------------------------------
// Level-Kurven, was wann frei wird, Tarnmuster-Aufgaben und der Vorrat an täglichen
// und wöchentlichen Aufgaben. Ändert nichts am Spielablauf (nicht in der Prüfsumme).
enum class AufgabenArt : std::uint8_t {
    Kills,        // Kills insgesamt (mit allem)
    KillsWaffe,   // Kills mit einer bestimmten Waffe (auch mit ihrer Unterlauf-Waffe)
    Kopfschuesse, // Kills mit Kopfschuss
    Messer,       // Kills mit dem Messer
    Granaten,     // Kills mit Handgranaten
    Faesser,      // Kills durch explodierende Fässer
    Gepanzerte,   // getötete Gepanzerte
    Stuermer,     // getötete Stürmer
    Welle,        // eine Welle erreichen (in einer Runde)
    Spezialisten, // getötete Spezialisten (Gepanzerter, Juggernaut, Infiltrator, Grenadier, Sniper)
    Infiltrator,  // getötete Infiltratoren
    Grenadier,    // getötete Grenadiere
    Sniper,       // getötete Sniper
    Juggernaut,    // getötete Juggernauts
    Serie,         // Mehrfach-Kill-Serien (ab Doppel-Kill)
    InBewegung,    // Kills in Bewegung (im Rutschen oder im Sprung)
    // --- Mega-Update (v9) ---
    Bomber,        // getötete Bomber (Sprengläufer)
    Schildtraeger, // getötete Schildträger
    HardcoreWelle, // eine Welle im Hardcore-Modus erreichen
};
const char* aufgabenKennung(AufgabenArt art);
std::optional<AufgabenArt> aufgabeAusKennung(const std::string& kennung);

// Eine Aufgabe aus dem Vorrat (täglich oder wöchentlich).
struct AufgabenVorlage {
    AufgabenArt art = AufgabenArt::Kills;
    int waffe = -1; // WaffenKlasse als Zahl, nur bei KillsWaffe
    int anzahl = 1;
    int xp = 0;     // 0 = Standard (taeglich_xp / woechentlich_xp)
};

// Tarnmuster als Herausforderung pro Waffe.
struct TarnAufgabe {
    std::string teil;     // z. B. "tarn_flecken"
    AufgabenArt art = AufgabenArt::Kills; // Kills, Kopfschuesse oder Gepanzerte (mit dieser Waffe)
    int anzahl = 0;
    std::vector<std::string> nach; // erst zählen, wenn diese Muster frei sind (Gold)
    bool goldAlle = false;         // Diamant: frei, sobald alle Waffen das Muster aus "nach" haben
};

// Trophäen-Anhänger als globale Leistung (v9).
struct TrophaeenAufgabe {
    std::string teil; // z. B. "trophaee_juggernaut_helm"
    AufgabenArt art = AufgabenArt::Kills;
    int anzahl = 1;
};

// --- Spieler-Profil (30.11.2026): Charakter-Skins, Accessoires, Profilbilder und Banner ------------------
// Der Katalog steht in fortschritt.toml als [profil.<id>]. Der Kern kennt nur die Regeln (was es gibt und
// wann es frei ist); wie ein Teil aussieht, entscheidet die Darstellung anhand der Hinweise unten.
enum class ProfilArt : std::uint8_t { Skin, Accessoire, Bild, Banner };
inline constexpr int PROFIL_ARTEN = 4;
enum class ProfilSlot : std::uint8_t { Kopf, Gesicht, Ruecken };
inline constexpr int PROFIL_SLOTS = 3;
// Woran die Freischaltung hängt. Alles außer den letzten vier zählt rückwirkend aus dem Spielstand.
enum class ProfilBedingung : std::uint8_t {
    Frei,             // von Anfang an
    Spielerlevel,     // Spielerlevel erreicht
    Kills,            // Kills insgesamt
    Kopfschuesse,     // Kopfschuss-Kills insgesamt
    BesteWelle,       // beste erreichte Welle
    Runden,           // gespielte Runden
    SpielzeitStunden, // Stunden im Wellen-Modus
    Medaille,         // so oft diese Medaille bekommen
    BossSieg,         // so oft diesen Boss besiegt (neuer Zähler)
    WellenBossSiege,  // Siege über die vier Wellen-Bosse zusammen (neuer Zähler)
    HardcoreWelle,    // beste Welle im Hardcore-Modus (neuer Zähler)
    Wiederbelebungen, // Mitspieler aufgehoben (neuer Zähler)
};
inline constexpr int PROFIL_BEDINGUNGEN = 12;
enum class ProfilRahmen : std::uint8_t { Grau, Bronze, Silber, Gold };
const char* profilArtKennung(ProfilArt art);
std::optional<ProfilArt> profilArtAusKennung(const std::string& kennung);
const char* profilSlotKennung(ProfilSlot slot);
std::optional<ProfilSlot> profilSlotAusKennung(const std::string& kennung);
const char* profilBedingungKennung(ProfilBedingung bedingung);
std::optional<ProfilBedingung> profilBedingungAusKennung(const std::string& kennung);
// Kennung eines Bosses in fortschritt.toml und im Spielstand ("juggernaut", "pyromane", "phantom", "techniker",
// "vex"); nullptr bzw. -1, wenn der Gegnertyp kein Boss ist. Der Gegnertyp reist hier als Zahl (GegnerTyp).
const char* bossKennung(int gegnerTyp);
int bossAusKennung(const std::string& kennung);

struct ProfilTeilWerte {
    std::string id;   // z. B. "kopf_baerenohren"
    int nr = 0;       // feste Nummer 1..255 je Art fürs Netz (0 = Standard); darf sich nie ändern
    ProfilArt art = ProfilArt::Bild;
    ProfilSlot slot = ProfilSlot::Kopf; // nur bei Accessoires
    std::string name;
    ProfilBedingung bedingung = ProfilBedingung::Frei;
    int anzahl = 0;    // Ziel der Bedingung (Level, Kills, Welle, Stunden ...)
    int gegner = -1;   // GegnerTyp als Zahl, nur bei BossSieg
    int medaille = -1; // Medaille als Zahl, nur bei Medaille
    // --- Hinweise für die Darstellung (der Kern rechnet damit nicht) ---
    std::string symbol;                   // Bild: Name eines Symbols aus assets/symbole
    std::string datei;                    // Bild: eigene Farb-SVG aus assets/profil (statt Symbol)
    std::string muster;                   // Banner: Tarnmuster aus attachments.toml (leer = einfarbig)
    std::uint32_t farbe = 0xE9ECEF;       // Bild: Farbe des Symbols; Banner ohne Muster: Grundfarbe; Skin: Akzent
    std::uint32_t grund = 0x1A2129;       // Bild: Hintergrund
    ProfilRahmen rahmen = ProfilRahmen::Grau;
    bool ersetztHelm = false;             // Accessoire (Kopf): der Helm wird nicht gezeichnet
    std::vector<std::uint32_t> palette;   // Skin: Farben der Körperteile (Bedeutung legt die Darstellung fest)
    std::uint32_t band = 0x52C8FF;        // Skin: Leuchtfarbe des Freund-Bands am Kopf (Standard: Cyan)
    bool weiblich = false;                // Skin: weibliche Figur (figur = "weiblich"); reines Aussehen
    std::uint32_t haar = 0x5A3A22;        // Skin (weiblich): Haarfarbe
};

struct FortschrittWerte {
    bool geladen = false;                 // false: keine Datei, alles ist frei
    std::vector<int> spielerXp;           // XP insgesamt für Level 2, 3, ... (Länge = höchstes Level - 1)
    std::vector<int> waffenXp;            // dasselbe für das Waffenlevel
    std::array<int, WAFFEN_ANZAHL> waffeAbLevel{};   // Spielerlevel, ab dem eine Waffe frei ist
    int rauchAbLevel = 1;
    std::array<int, TOEDLICH_ANZAHL> toedlichAbLevel{1, 6, 21, 31};
    std::array<int, TAKTIK_ANZAHL> taktikAbLevel{1, 11, 15};
    std::array<int, FELD_ANZAHL> feldAbLevel{1, 17, 25, 38, 48};
    // Grundgerüst 29.11.2026: Killserien werden über das Spielerlevel frei (UAV, Mörser, Overdrive von Anfang an).
    std::array<int, KILLSTREAK_ANZAHL> killstreakAbLevel{1, 1, 1, 9, 22, 34, 44, 55};
    std::array<int, PERK_PLAETZE> perkPlatzAbLevel{1, 1, 1};
    // Pro Waffe: Teil -> Waffenlevel. Teile, die hier fehlen, sind von Anfang an frei.
    std::array<std::vector<std::pair<std::string, int>>, WAFFEN_ANZAHL> teilAbLevel;
    std::vector<std::pair<std::string, int>> anhaengerAbLevel; // Teil -> Spielerlevel
    std::vector<std::pair<std::string, int>> skinAbLevel;      // Tarnmuster -> Spielerlevel
    std::vector<TarnAufgabe> tarnmuster;
    std::vector<TrophaeenAufgabe> trophaeen;
    std::vector<ProfilTeilWerte> profilTeile; // Spieler-Profil, in der Reihenfolge der Datei
    int taeglichAnzahl = 3, woechentlichAnzahl = 3;
    int taeglichXp = 0, woechentlichXp = 0;
    std::vector<AufgabenVorlage> taeglich, woechentlich;
};

struct Werte {
    SpielerWerte spieler;
    // Die Grundwaffen ohne Attachments (M4: 4, Sniper: 5, M249+M32: 7, SKS+AS VAL: 9, +6 neue: 15, +RPG-7: 16, +M2 Flammenwerfer: 17).
    WaffenWerte sturmgewehr, mp, schrotflinte, pistole, scharfschuetze, lmg, granatwerferWaffe, dmr, sturmgewehrLeise;
    WaffenWerte deagle, revolver, aa12, p90, vector, armbrust, rpg, flammenwerfer;
    const WaffenWerte& grundwaffe(WaffenKlasse klasse) const;
    WaffenWerte& grundwaffe(WaffenKlasse klasse);
    SoldatWerte soldat;
    PuppenWerte puppe;
    GewichtWerte gewicht;
    GranatwerferWerte granatwerfer;
    SchrotWerte schrot;
    // M3
    PanzerWerte panzer;
    MesserWerte messer;
    MunitionWerte munition;
    SerienWerte serien;       // M5a, aus spieler.toml
    MedaillenWerte medaillen; // M5a, aus spieler.toml
    HandgranatenWerte handgranate;
    SplitterWerte splitter;
    BlendWerte blend;
    RauchWerte rauch;
    // Mega-Update (v9)
    MolotovWerte molotov;
    C4Werte c4;
    ClaymoreWerte claymore;
    StimWerte stim;
    FeldAusruestungWerte feld;
    // Grundgerüst 29.11.2026: neue Feld-Ausrüstungen (Gruppe „feld“)
    SanitaeterWerte sanitaeter;
    SpezialMagazinWerte spezialMagazin;
    AdrenalinWerte adrenalin;
    KillstreakWerte killstreaks;
    StuermerWerte stuermer;
    GepanzerterWerte gepanzerter;
    JuggernautWerte juggernaut;
    InfiltratorWerte infiltrator;
    GrenadierWerte grenadier;
    SniperWerte sniper;
    BomberWerte bomber;
    SchildtraegerWerte schildtraeger;
    PyromaneWerte pyromane;
    PhantomWerte phantom;
    TechnikerWerte techniker;
    KommandantVexWerte kommandantVex;
    WahrnehmungWerte wahrnehmung;
    VerhaltenWerte verhalten;
    GegnerGranatenWerte gegnerGranate;
    BeuteWerte beute;
    WellenWerte wellen;
    FassWerte fass;
    WellenRisikoWerte wellenRisiko;
    SpezialWellenWerte spezialWellen;
    MiniAuftragWerte miniAuftrag;
    HardcoreWerte hardcore;
    BossWelleWerte bossWelle;
    KoopWerte koop;
    std::vector<AttachmentWerte> attachments; // in der Reihenfolge der Datei
    // M4b
    std::vector<PerkWerte> perks;             // in der Reihenfolge der Datei
    FortschrittWerte fortschritt;
    // Fasst alle Werte zu einer Zahl zusammen. Eine Aufnahme merkt sich diese
    // Zahl: Sie läuft nur mit denselben Werten exakt gleich ab.
    std::uint64_t pruefsumme = 0;
};

// Liest spieler.toml, waffen.toml, gegner.toml, attachments.toml, wellen.toml, perks.toml und
// fortschritt.toml aus dem Ordner.
// Bei einem Fehler (Datei fehlt, Tippfehler in einem Namen, Wert fehlt, Wert
// außerhalb des erlaubten Bereichs): leeres Ergebnis und eine verständliche
// Meldung in *fehler.
std::optional<Werte> ladeWerte(const std::string& ordner, std::string* fehler);

// Liest die Werte aus Texten statt aus Dateien (für Tests).
// perks.toml und fortschritt.toml dürfen fehlen (dann keine Perks und alles frei).
std::optional<Werte> ladeWerteAusText(const std::string& spielerToml, const std::string& waffenToml,
                                      const std::string& gegnerToml, const std::string& attachmentsToml,
                                      std::string* fehler, const std::string* wellenToml = nullptr,
                                      const std::string* perksToml = nullptr,
                                      const std::string* fortschrittToml = nullptr);

// Der Perk mit dieser Kennung oder nullptr.
const PerkWerte* findePerk(const Werte& werte, const std::string& id);

// Merkt sich, wann die Werte-Dateien zuletzt geändert wurden.
class WerteWaechter {
public:
    explicit WerteWaechter(std::string ordner);
    // true, wenn sich seit dem letzten Aufruf eine der Dateien geändert hat.
    bool geaendert();
    const std::string& ordner() const { return ordner_; }

private:
    std::string ordner_;
    long long stempel_[7] = {0, 0, 0, 0, 0, 0, 0};
};

} // namespace milly
