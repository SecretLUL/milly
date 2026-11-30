// Sound über miniaudio: 3D-Ton mit Entfernung, Richtung, Hall, Dämpfung hinter Wänden,
// getrennten Lautstärke-Gruppen und Master-Begrenzer (M5c, Schritt 11 & 12).
// Echte Aufnahmen und geschichtete Klänge liegen in `assets\sounds\`.
#pragma once

#include "core/math.h"

#include <string>
#include <vector>

namespace milly {

enum class KlangGruppe {
    Effekte = 0, // Waffen, Explosionen, Schritte, Welt
    Treffer = 1, // Hitmarker, Panzerung, Kopfschuss, Kill, Kopfschuss-Kill, Serien, Medaillen
    Musik = 2,   // Musik (Menü, Werkbank, Akzente; Schritt 13)
    Menue = 3,   // Menü-Klicks, Wellen-Ansagen, Levelaufstieg, Entdeckt, Herzschlag, Pfeifen
    ANZAHL = 4,
};

enum class Klang {
    Testton,
    Schuss,         // eigene Waffe (M4A1)
    GegnerSchuss,
    Nachladen,
    LeerKlick,
    Schritt,
    Landung,
    Einschlag,      // Kugel trifft Beton/Boden
    TrefferKoerper, // dumpfer Treffer am Gegner
    Hitmarker,      // M5c: trockener, knackiger Treffer-Klick (geschichtet)
    Kopfschuss,     // M5c: scharfer Crunch + Helm-Dink
    Kill,           // M5c: satter Tief-Schlag + Bestätigung
    Schaden,        // der Spieler wird getroffen
    Tod,
    SchussGedaempft, // eigene Waffe mit Schalldämpfer (aus der Schuss-Aufnahme errechnet)
    SchrotSchuss,    // Unterlauf-Schrotflinte
    GranatAbschuss,  // Unterlauf-Granatwerfer
    Explosion,
    Umschalten,      // Feuermodus, Unterlauf-Waffe, Zweibein
    // --- M3 ---
    MesserTreffer,
    Wurf,            // Luftzug: Messer-Schwung und Granatwurf (im Code erzeugt)
    GranateStift,
    GranateAbprall,
    BlendKnall,
    Pfeifen,         // Pfeifton im Ohr nach einer Blendgranate (im Code erzeugt)
    RauchZischen,    // im Code erzeugt
    PlatteKlett,
    PlatteBruch,
    HelmTreffer,
    MetallKlang,     // wird beim Schritt auf Metall dazugemischt
    Aufheben,
    WelleStart,      // im Code erzeugt
    WelleEnde,       // im Code erzeugt
    Entdeckt,        // leises Warnsignal (im Code erzeugt)
    // --- M4 ---
    SchussMp,
    SchussSchrot,
    SchussPistole,
    SchussMpGedaempft,      // aus SchussMp errechnet
    SchussSchrotGedaempft,  // aus SchussSchrot errechnet
    SchussPistoleGedaempft, // aus SchussPistole errechnet
    PumpeZurueck,
    PumpeVor,
    Patrone,
    WaffeZiehen,
    NachladenPistole,
    // --- Sniper-Einschub ---
    SchussSniper,
    SchussSniperGedaempft, // aus SchussSniper errechnet
    // --- Neue Waffen (M249 LMG & M32 GL) ---
    SchussLmg,
    SchussLmgGedaempft,    // aus SchussLmg errechnet
    SchussGranatwerfer,    // 40mm-Revolver-Granatwerfer (satter Abschuss-Thoomp)
    // --- Neue Waffen (SKS DMR & AS VAL) ---
    SchussDmr,             // 7,62x39 mm SKS: trockener, druckvoller Gewehrknall
    SchussDmrGedaempft,    // aus SchussDmr errechnet
    SchussVal,             // 9x39 mm AS VAL: eng gedämpfter Integralschalldämpfer + Verschlussklick
    // --- Neue Waffen (6er-Paket: Deagle, Revolver, AA-12, P90, Vector, Armbrust) ---
    SchussDeagle,
    SchussDeagleGedaempft,
    SchussRevolver,
    SchussAa12,
    SchussAa12Gedaempft,
    SchussP90,
    SchussP90Gedaempft,
    SchussVector,
    SchussVectorGedaempft,
    SchussArmbrust,
    // --- M5a, Schritt 6 (in M5c geschichtet aus echten Aufnahmen) ---
    KopfschussKill,  // M5c: Crack + Sub-Drop + Metall-Ching
    Serie,           // M5c: moderner Serien-Stinger (mit jeder Stufe höher)
    Medaille,        // M5c: Münz-/Abzeichen-Akzent + Glanz
    Herzschlag,      // M5c: organischer Doppel-Brustschlag
    // --- M5c, Schritt 12: neue Kampf-, Treffer- und Menü-Klänge ---
    HitmarkerPanzer, // harter Keramik-/Stahl-Klack bei Treffer auf Panzerung/Helm
    LevelAufstieg,   // Fanfare beim Levelaufstieg
    MagazinKnapp,    // metallischer Feder-/Auswurf-Klick bei den letzten Schüssen im Magazin
    HuelseMessing,   // Messing-Hülse (Gewehr, MP, Pistole, Sniper)
    HuelseSchrot,    // Schrot-Hülse (Plastik + Messing)
    EinschlagMetall, // Kugel trifft Metall (Container, Geländer, Tanks)
    EinschlagHolz,   // Kugel trifft Holz (Kisten, Paletten)
    Querschlaeger,   // metallisches Abprall-Pfeifen
    KugelZisch,      // Überschall-Zischen knapp am Kopf vorbei
    KoerperFall,     // umfallender Körper schlägt auf
    WaffeFall,       // fallende Waffe klappert auf dem Boden
    StoffSprint,     // leises Stoff-/Ausrüstungsrascheln beim Sprinten
    Rutschen,        // Stoff + Schleifen beim Rutschen
    MenueKlick,      // sauberer UI-Klick
    MenueHover,      // sehr leises UI-Überfahren
    DurchladenZurueck,
    DurchladenVor,
    AtemEin,
    AtemAus,
    // --- M5c, Schritt 13: musikalische Akzente & Gegner-Funk/Ausrüstung ---
    AkzentWelle,       // Welle geschafft (Analog-Synth, passend zur Menü-Musik)
    AkzentEnde,        // Runde vorbei (Sub-Drop & dunkler Synth-Ausklang)
    GegnerFunkKontakt, // 3D-Taktik-Funk bei Entdecken (Ammars englische Stimme, 7 Varianten)
    GegnerFunkGranate, // 3D-Taktik-Funk bei Gegner-Granatenwurf (5 Varianten)
    GegnerFunkKampf,   // 3D-Taktik-Funk im Gefecht (10 Varianten)
    GegnerAusruestung, // dezentes Ausrüstungs-/Gurtklappern bei Gegner-Schritten
    GegnerSchmerz,     // 3D-Trefferlaut am Gegner (Ammars Stimme, 8 Varianten)
    BomberSchrei,      // Sprengläufer: „AAAAAAAA!“ (lädt optional bomber_schrei_*.wav/.ogg)
    BomberRuf,         // Sprengläufer: „FOR OUR LEADER!“ (lädt optional bomber_ruf_*.wav/.ogg)
    BomberPiep,        // Sprengläufer: schnelles Zünder-Piepen direkt vor der Explosion
    // --- Juggernaut-Spezialklänge (prozedural synthetisiert) ---
    JuggernautSchritt, // tiefer seismischer Metall-Stampfschritt mit Nachhall
    JuggernautAnlauf,  // bedrohlicher Warn-Ton + beschleunigender Rotary-Minigun-Anlauf
    JuggernautHorn,    // tiefes, furchteinflößendes Kriegshorn beim Auftauchen / Erfassen
    JuggernautSchuss,  // wuchtiger, tiefer Rotary-Minigun-Schussdruck
    // --- Taktisches Audio-Feedback (prozedural synthetisiert) ---
    PanzerungBruch,          // alle Panzerungsplatten gebrochen (scharfer Keramik-Crack + Splitter)
    WellenCountdown,         // taktischer Wellen-Countdown-Tick (Sekunden 5 und 4)
    WellenCountdownDringend, // dringender Wellen-Countdown-Tick (Sekunden 3, 2, 1)
    // --- Alt-Referenzen für die Klangprobe (Alt vs. Neu) ---
    AltSchuss,
    AltSchussMp,
    AltSchussSchrot,
    AltSchussPistole,
    AltHitmarker,
    AltKopfschuss,
    AltKill,
    AltKopfschussKill,
    AltSerie,
    AltMedaille,
    AltHerzschlag,
    // --- Mega-Update (v9): prozedural synthetisiert in ton_ausruestung / ton_events / ton_koop_ping ---
    // Track A (Ausrüstung & RPG)
    SchussRpg,
    MolotovBruch,
    FeuerKnistern,
    C4Kleben,
    C4Zuender,
    ClaymoreStellen,
    ClaymoreKlick,
    StimInjektion,
    KisteAufstellen,
    // Track B (Events & Killstreaks)
    Stromausfall,
    StromAn,
    UavStart,
    UavPuls,
    MoerserPfeifen,
    BeuteDrop,
    AuftragStart,
    AuftragErfolg,
    OverdriveAktiv,
    // Track C (Koop & Ping)
    PingSignal,
    // --- Werkbank-Übergang (Taktik-Tisch: dezentes mechanisches Einrasten / Lösen) ---
    WerkbankOeffnen,
    WerkbankSchliessen,
    // --- Boss-Offensive Phase 1 (28.11.2026: Pyromane, Phantom, Techniker/Pionier) ---
    PyroFlamme,           // Pyromane: Flammenwerfer-Fauchen/-Zischen (pyro_flamme.wav)
    PyroTankExplosion,    // Pyromane: Rückentank-Bruch + Kraftstoff-Explosion (pyro_tank_explosion.wav)
    PhantomTeleport,      // Phantom: markanter Sub-Drop + elektrischer Blink-Whoosh (phantom_teleport.wav)
    PhantomKatanaZiehen,  // Phantom: metallisches Klingen-Ziehen „Shing!“ (phantom_katana_ziehen.wav)
    PhantomKatanaHieb,    // Phantom: schneller Schwert-Hieb + harter Einschlag (phantom_katana_hieb.wav)
    SentryAufbau,         // Techniker: mechanisches Aufklappen/Einrasten einer Sentry Gun (sentry_aufbau.wav)
    SentryZiel,           // Techniker: Lock-On-Piepen bei Zielerfassung / Aggro-Wechsel (sentry_ziel.wav)
    SentrySchuss,         // Techniker: kompakter Geschütz-Schuss (sentry_schuss.wav)
    DrohneExplosion,      // Techniker: elektrischer Kurzschluss + Explosion der Schutz-Drohne (drohne_explosion.wav)
    EmpExplosion,         // Techniker: EMP-Granaten-Impuls + Knistern/Abfall (emp_explosion.wav)
    // --- Spieler-Spezialwaffe M2 Flammenwerfer ---
    SchussFlammenwerfer,  // M2 Flammenwerfer: satter Flammenstrahl-Ausstoß (nutzt pyro_flamme.wav)
    // --- Boss-Offensive Phase 2: Kommandant VEX (prozedural synthetisiert in audio_events.cpp) ---
    VexAnkuendigung,      // Endboss-Ankündigung: bedrohliches tiefes Boss-Horn
    VexDuesen,            // Raketendüsen-Abstieg-Rauschen
    VexLandung,           // Wuchtiger seismischer Aufschlag + Metall-Krachen + Sub-Bass-Stoß
    VexPhaseWechsel,      // Phase 2: Panzerungs-Abspreng-Krachen
    VexOverdrive,         // Phase 3: Overdrive-Reaktor-Hochfahren
    VexLaser,             // Hochspannungs-Laser-Aufladen + schwerer Energieschuss
    VexFackel,            // Zischen & Plopp einer roten Signalfackel
    VexRaketen,           // 3er-Lock-On-Piep + 3 gestaffelte Schulter-Raketen-Salven
    VexStromausfallHack,  // Digitaler Hack-Glitch + schwerer Blackout-Abfall
    VexSchildUeberladung, // Resonanter Energie-Schild-Aufbau
    VexSchildBruch,       // Elektrisches Splittern + Entladungs-Knall
    VexModulZerstoert,    // Metallische Modul-Explosion + Kurzschluss-Funken
    VexExoSprung,         // Hydraulischer Schubdüsen-Stoß + Schockwellen-Wumms
    VexLeibwaechterRuf,   // Taktische Alarm-Sirene / Funk-Befehl für Leibwache
    VexBesiegt,           // Kraftvolle Sieg-/Buff-Fanfare
    PhantomShurikenWurf,  // Phantom: 3fach-Shuriken-Zisch-Wurf mit hellem Stahl-Zirpen
    EmpKnistern,          // Techniker-EMP: dezentes elektrisches Störknistern während der Ausfallzeit
    // --- Grundgerüst 29.11.2026: reserviert für die Feature-Gruppen (erzeugt in deren szene-Datei, z. B.
    //     erzeugeTrackKlangFeldNeu; Lautstärke/Reichweite in audio.cpp PLAENE). Ohne Klang bleibt es still.
    SanitaeterAufstellen, // Gruppe „feld“
    SanitaeterSummen,
    SpezialMagazinLaden,
    SpezialMagazinSchuss,
    AdrenalinAufstehen,
    StoerImpulsUeberflug, // Gruppe „luftschlag“
    StoerImpulsWelle,
    NapalmAnflug,
    NapalmEinschlag,
    NapalmBrennen,
    SpielerSentryAufbau,  // Gruppe „geschuetz“
    SpielerSentrySchuss,
    SpielerSentryKaputt,
    JaegerDrohneStart,
    JaegerDrohneSurren,
    JaegerDrohneExplosion,
    AnzugAn,              // Gruppe „juggernaut“
    AnzugAus,
    AnzugSchritt,
    MinigunAnlauf,
    MinigunSchuss,
    MinigunAuslauf,
    MinigunLeer,
    // --- Eigene Boss-Stimmen (30.11.2026: 4 Mini-Bosse + Kommandant VEX, 33 WAVs) ---
    BossJuggernautSpawn,
    BossJuggernautMinigun,
    BossJuggernautKampf,
    BossJuggernautHelm,
    BossJuggernautTod,
    BossPyroSpawn,
    BossPyroFlamme,
    BossPyroGranate,
    BossPyroTank,
    BossPyroTod,
    BossPhantomSpawn,
    BossPhantomTeleport,
    BossPhantomKatana,
    BossPhantomKampf,
    BossPhantomTod,
    BossTechnikerSpawn,
    BossTechnikerSentry,
    BossTechnikerEmp,
    BossTechnikerDrohne,
    BossTechnikerTod,
    BossVexLandung,
    BossVexLaser,
    BossVexPhase2,
    BossVexRaketen,
    BossVexSchild,
    BossVexStromausfall,
    BossVexPhase3,
    BossVexLeibwaechter,
    BossVexModul,
    BossVexTod,
    ANZAHL,
};

// Tonhöhe des Serien-Tons: mit jeder Stufe einen Ganzton höher (Doppel-Kill = 1), ab der sechsten Stufe gleich.
float serienTonhoehe(int kills);

struct TonStatus {
    bool laeuft = false;
    std::string geraet;       // Name des Ausgabegeräts
    int abtastrate = 0;       // Hz
    double pufferMs = 0.0;    // Größe eines Ausgabe-Puffers = grobe Verzögerung
    int dateienGeladen = 0;
    int dateienFehlen = 0;
    std::string fehlendeDatei; // erste Datei, die nicht geladen werden konnte
    int klaengeGestartet = 0; // alle Klänge zusammen
    int toeneGestartet = 0;   // nur Testtöne
    int toeneZuEnde = 0;      // Testtöne, die wirklich bis zum Ende liefen
    bool daempfungBereit = false; // M5a/M5c: Verteiler und Tiefpass angelegt und verbunden
    int stimmenAmVerteiler = 0;   // Stimmen der Welt auf dem klaren Weg
    int stimmenDirekt = 0;        // Stimmen der Treffer-/Menü-Gruppen (bleiben klar)
    // --- M5c, Schritt 11: Hall, Begrenzer, Dämpfung hinter Wänden, gemessene Lautheit ---
    bool hallBereit = false;
    bool begrenzerBereit = false;
    int stimmenDumpf = 0;         // Stimmen auf dem dumpfen Weg (hinter Wänden / fern)
    int klaengeVerdeckt = 0;      // 3D-Klänge, die hinter einer Wand gedämpft gespielt wurden
    int klaengeFern = 0;          // 3D-Klänge über 28 m (dumpfer + mehr Hall)
    float hallAnteil = 0.0f;      // aktuell eingestellter Hall-Send (0..1)
    float hallRmsDb = -100.0f;    // gemessene aktive Lautheit des Hall-Ausgangs (dBFS)
    float spitzeVorBegrenzer = 0.0f;  // höchster Pegel vor dem Begrenzer
    float spitzeNachBegrenzer = 0.0f; // höchster Pegel am Ausgang (muss unter 1.0 bleiben)
    float aktuellerPegel = 0.0f;      // momentaner Ausgangspegel für die Klangprobe
    int begrenzerEingriffe = 0;       // wie oft der Begrenzer Übersteuern abgefangen hat
    float gruppenRmsDb[static_cast<int>(KlangGruppe::ANZAHL)] = {-100.0f, -100.0f, -100.0f, -100.0f};
    // --- M5c, Schritt 13: Umgebung (nie Stille) & Menü-/Werkbank-Musik ---
    bool umgebungBereit = false;
    bool musikBereit = false;
    float umgebungPegel[3] = {0.0f, 0.0f, 0.0f}; // Wind, Industrie, Halle (0..1)
    bool musikAktiv = false;
};

class Ton {
public:
    Ton();
    ~Ton();
    Ton(const Ton&) = delete;
    Ton& operator=(const Ton&) = delete;

    // soundOrdner: Ordner mit den Sound-Dateien (leer = nur erzeugte Töne).
    // geraetName: leer = Systemstandard, sonst exakter Name eines Ausgabegeräts (M5d, Schritt 15.4).
    bool starte(const std::string& soundOrdner, std::string* fehler, const std::string& geraetName = {});
    // Wechselt das Ausgabegerät im laufenden Betrieb (behält Lautstärken, Hall, Umgebung und Musik).
    bool wechsleGeraet(const std::string& geraetName, std::string* fehler);
    void beende();

    // Alle verfügbaren Wiedergabegeräte (Kopfhörer, Boxen ...).
    static std::vector<std::string> ausgabeGeraete();

    // Wo der Spieler ist und wohin er schaut (für Richtung und Entfernung).
    void setzeHoerer(Vec3 ort, Vec3 blick);
    // Gesamtlautstärke, 0 bis 1.
    void setzeLautstaerke(float lautstaerke);
    // Stummschalten ohne die eingestellte Lautstärke zu vergessen (z. B. Stumm im Hintergrund nach Alt-Tab).
    void setzeStumm(bool stumm);
    // Getrennte Lautstärken für die vier Klang-Gruppen (M5c, Schritt 11), je 0 bis 1.
    void setzeGruppenLautstaerken(float effekte, float treffer, float musik, float menue);
    // Gedämpfter Ton bei wenig Gesundheit (M5a, Schritt 6): 0 = klar, 1 = am dumpfsten.
    void setzeDaempfung(float anteil);
    // Raum-Hall (M5c, Schritt 11): 0 = trocken (Freifläche), ~0.24 Containerhof, ~0.50 große Halle.
    void setzeHall(float anteil);
    // Nahtlose Umgebungs-Loops (M5c, Schritt 13): Anteile 0..1 für Wind, Industrie-Brummen, Hallen-Grundton.
    void setzeUmgebung(float wind, float industrie, float halle);
    // Menü-/Werkbank-Musik (M5c, Schritt 13): aktiv = true blendet weich ein, false aus (im Gefecht immer aus).
    void setzeMusik(bool aktiv);
    // Pro Bild aufrufen: führt Ducking (wichtige Töne gehen nicht unter), Live-Pegel und Umgebung/Musik sanft nach.
    void aktualisiere(float deltaSek);
    // Setzt Spitzenpegel- und RMS-Messung zurück (für gezielte Messläufe).
    void zuruecksetzeMessung();

    // Spielt einen Klang. ort == nullptr: ohne Richtung (z. B. eigene Waffe, Treffer-Töne).
    // verdeckt == true (M5c): zwischen Hörer und Ort liegt eine Wand -> dumpfer und leiser.
    void spiele(Klang klang, const Vec3* ort = nullptr, float lautstaerke = 1.0f, float tonhoehe = 1.0f,
                float verzoegerung = 0.0f, bool verdeckt = false);

    TonStatus status();

    // Schreibt die erzeugten Anzeige-Töne als WAV-Dateien (M5a, Schritt 6; Alt-Varianten bleiben erhalten).
    static int schreibeErzeugteKlaenge(const std::string& ordner);

private:
    struct Innen;
    Innen* innen_ = nullptr;
};

} // namespace milly
