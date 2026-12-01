// Alles, was über das 3D-Bild gelegt wird: Fadenkreuz, Hitmarker, Munition,
// Gesundheit, XP-Popups, Schadensrichtung, Leistungs-Anzeige und Meldungen.
// Gezeichnet wird nur, was im Zustand des Spiels steht. So sieht ein
// abgespielter Lauf genauso aus wie der aufgenommene.
#pragma once

#include "client/settings.h"
#include "client/renderer.h"
#include "core/build.h"
#include "core/game_state.h"
#include "core/values.h"

#include <raylib.h>

#include <array>
#include <string>
#include <unordered_map>

namespace milly {

class Welt;

// Was die Anzeige außer dem Spielzustand braucht (M5a, Schritt 6 & M5d, Schritt 15). Es wird pro Takt aus den
// Ereignissen gerechnet (client/effekte), damit ein abgespieltes Bild genauso aussieht wie das aufgenommene.
struct AnzeigeZusatz {
    const Welt* welt = nullptr;
    const Werte* werte = nullptr;                 // Namen der Waffen für den Kill-Feed
    const Einstellungen* einstellungen = nullptr; // Anzeige-Optionen (Fadenkreuz, Größe, Hitmarker, Kill-Feed ...)
    int xpSumme = 0;                              // XP der laufenden Kette unter dem Fadenkreuz
    float xpSeit = 100.0f;                        // Sekunden seit dem letzten Eintrag der Kette
    float plattenBruchSeit = 100.0f;              // Sekunden, seit eine Platte der Weste zerbrochen ist
    // Koop-Einschub & Scoreboard
    bool koopAktiv = false;
    int pingMs = 0;
    bool allesFrei = false;
    bool zuschauerFirstPerson = true;
    int zuschauerIndex = 0;
    bool scoreboardOffen = false;
    std::string eigenerName;
    // --- M5d, Schritt 16.2 ---
    // Bedien-Hinweise im passenden Moment (statt der vier Zeilen zu Rundenbeginn); nur in den ersten Runden an.
    bool hinweise = false;
    // Die aktiven Perks (Kennungen aus perks.toml, je Platz einer) fürs Scoreboard: die eigenen und,
    // im Koop, die der Mitspieler nach ihrem Platz 0..3.
    std::array<std::string, 3> perks;
    std::array<std::array<std::string, 3>, MAX_KOOP_SPIELER> mitspielerPerks;
    // Spieler-Profil (v15): Profilbild und Banner fürs Scoreboard – das eigene und die der Mitspieler nach Platz.
    const Werte* profilWerte = nullptr; // nullptr = keine Profilbilder zeichnen
    const std::unordered_map<std::string, unsigned int>* profilTexturen = nullptr;
    Aussehen eigenesProfil;
    std::array<Aussehen, MAX_KOOP_SPIELER> mitspielerProfil;
    // Sandkasten-Modus: dezenter Hinweis auf F4 (Menü) und B (Werkbank) sowie aktive Schalter.
    bool sandkasten = false;
    bool wellenPausiert = false;
    bool unverwundbar = false;
    // --- v10: Koop-Platz & Zuschauer-Waffe (Scope/Visier im 1.-Person-Zuschauermodus) ---
    std::int8_t eigenerPlatz = 0;
    std::string raumCode;
    bool hatZuschauerWaffe = false;
    WaffenWerte zuschauerWaffe{};
    // --- Killstreaks: konfigurierte Reihenfolge (Werkbank) & Team-Hinweis im Koop ---
    std::array<KillstreakArt, KILLSTREAK_PLAETZE> killstreaks = STANDARD_KILLSTREAKS;
    std::array<KillstreakArt, KILLSTREAK_PLAETZE> zuschauerKillstreaks = STANDARD_KILLSTREAKS;
    float teamStreakSeit = 100.0f;         // Sekunden seit letztem Mitspieler-Killstreak
    int teamStreakArt = -1;                // KillstreakArt als Zahl: 0 = UAV, 1 = Mörser, 2 = Overdrive, 3..7 neu (-1 = keiner)
    std::string teamStreakName;            // Anzeigename des auslösenden Mitspielers
    // --- Hardcore Friendly Fire (Koop): Warnbanner ---
    float friendlyFireSeit = 100.0f;       // Sekunden seit letztem Friendly-Fire-Treffer
    bool friendlyFireAlsOpfer = false;     // true = selbst getroffen, false = Mitspieler getroffen
    bool friendlyFireAmBoden = false;      // true = durch Friendly Fire zu Boden gegangen
    std::string friendlyFireName;          // Name des beteiligten Mitspielers
    // Im Schießstand (aus einem Menü gestartet): minimalistischer Hinweis rechts („ESC Zurück“).
    bool schiessstandZurueck = false;
    // --- Boss-Offensive Phase 1: Schwachstellen-Feedback (Pyromane-Tank / Techniker-Drohne) ---
    float tankZerstoertSeit = 100.0f;   // Sekunden seit der letzten Pyromane-Tank-Explosion
    float drohneZerstoertSeit = 100.0f; // Sekunden seit der letzten Techniker-Drohnen-Explosion
    bool drohneSelbstZerstoert = false; // true wenn der lokale Spieler die Drohne zerstört hat
    // --- Phase 2 BIG BOSS (Kommandant VEX): Event-Timer & Callouts ---
    float vexAnkuendigungSeit = 100.0f;    // Sekunden seit VexAnkuendigung
    float vexPhaseWechselSeit = 100.0f;    // Sekunden seit VexPhaseWechsel
    int vexPhaseWechselNr = 0;             // 2 oder 3
    float vexSchildBruchSeit = 100.0f;     // Sekunden seit VexSchildBruch
    float vexModulZerstoertSeit = 100.0f;  // Sekunden seit VexModulZerstoert
    int vexModulZerstoertTeil = -1;        // TEIL_VEX_*
    float vexLeibwaechterSeit = 100.0f;    // Sekunden seit VexLeibwaechterRuf
    int vexLeibwaechterTyp = -1;           // GegnerTyp als int
    float vexBesiegtSeit = 100.0f;         // Sekunden seit VexBesiegt
    int vexBesiegtBuff = 0;                // VexBuffArt als int
    int vexUntertitelLinie = 0;            // 1..10 (aktive VEX-Voice-Line, 0 = keine)
    float vexUntertitelSeit = -1.0f;       // Sekunden seit Start der Voice-Line (< 0 = wartet auf Verzögerung)
    float vexUntertitelDauer = 0.0f;       // Gesamtdauer inkl. Ausblenden
};

// Der Name der Gegner (Entscheidung 16) steht an genau einer Stelle; Ansagen und Menüs benutzen ihn von hier.
inline constexpr const char* GEGNER_FRAKTION = "Basalt-Gruppe";

class Anzeige {
public:
    // bildHoehe: Höhe des Bildes in Pixeln (danach richtet sich die Schriftgröße).
    // schriftKandidat: welche der mitgelieferten Schriften (client/font.h; M5d, Schritt 14).
    void starte(int bildHoehe, int schriftKandidat = 0);
    // Passt den Maßstab nach einer Auflösungsänderung an (lädt die Schrift nur bei Bedarf neu).
    void aktualisiereGroesse(int bildHoehe, int schriftKandidat = 0);
    void beende();

    // Zeichnet die Anzeigen der Szenen Spiel und Schießstand.
    // waffe: die Waffe mit allen Attachments (Name, Optik, Feuermodi, Unterlauf-Waffe).
    // kamera: aktueller Blick (für Schadensrichtung, Fadenkreuz-Größe und Schadenszahlen).
    // schiessstand: zeigt den Hinweis, was wo steht.
    // andereWaffe: Name der Waffe, die gerade nicht in der Hand ist (M4; leer = keine).
    void zeichneSpiel(const SpielZustand& z, const WaffenWerte& waffe, const KameraDaten& kamera, int breite, int hoehe,
                      double spielzeit, bool schiessstand, const std::string& andereWaffe = {},
                      const AnzeigeZusatz& zusatz = {});

    // Schmale Leistungs-Anzeige oben links in der Ecke (M5d, Schritt 15.5): Aus / nur FPS / FPS + Bildzeit + Ping.
    // bildHoehe > 0 skaliert auf diese Zielhöhe (z. B. Fensterhöhe über den Menüs); xVersatz rückt sie rechts neben
    // eine linke Seitenleiste (Werkbank).
    void zeichneLeistung(int modus, double fps, double bildMs, bool koop, int pingMs, unsigned int akzentRgbHex,
                         int bildHoehe = 0, float xVersatz = 0.0f);

    // Kurze Meldung unten rechts mit Symbol (M5d, Schritt 16.2), z. B. „Screenshot gespeichert“ nach F12.
    // alter: Sekunden seit der Meldung (nach etwa 2,5 s ist sie ausgeblendet).
    void zeichneNotiz(const std::string& inhalt, const char* symbol, float alter, int breite, int hoehe, unsigned int akzentRgbHex);

    // Text mit Schatten, für Meldungen und die Testmodus-Zeilen.
    void text(const std::string& inhalt, float x, float y, float groesse, Color farbe);
    // Text ohne Schatten (z. B. innerhalb von Tastenkappen mit eigenem Rahmen).
    void textOhneSchatten(const std::string& inhalt, float x, float y, float groesse, Color farbe) const;
    // Text mit dunkler Umrandung: bleibt auch vor hellem Himmel lesbar (Welle, Serien, Medaillen).
    void textKontur(const std::string& inhalt, float x, float y, float groesse, Color farbe);
    float textBreite(const std::string& inhalt, float groesse) const;
    // Dieselbe Familie im normalen (nicht fetten) Schnitt, mit weichem Schatten – für Fließtext wie Untertitel
    // („VEX: …“: Sprecher fett über text(), der gesprochene Satz hierüber). Fehlt der Schnitt, die fette Schrift.
    void textNormal(const std::string& inhalt, float x, float y, float groesse, Color farbe);
    float textBreiteNormal(const std::string& inhalt, float groesse) const;
    // Extra-fett (fette Schrift mit feinem Doppelanschlag), z. B. für den Sprechernamen in Untertiteln.
    void textExtraFett(const std::string& inhalt, float x, float y, float groesse, Color farbe);
    float textBreiteExtraFett(const std::string& inhalt, float groesse) const;
    float zeilenhoehe() const { return klein_; }
    bool eigeneSchrift() const { return eigeneSchrift_; }
    // Bis zu welcher Höhe (Pixel von oben) zeichneSpiel oben in der Mitte etwas hingeschrieben hat
    // (Wellen-Anzeige). Meldungen kommen darunter, damit sich nichts überlagert.
    float obenBelegtBis() const { return obenBelegtBis_; }
    void belegeObenBis(float y) {
        if (y > obenBelegtBis_) obenBelegtBis_ = y;
    }
    // Bis zu welcher Höhe (Pixel von oben) die linke obere HUD-Spalte (Koop-Teamkarten) belegt ist.
    float obenLinksBis() const { return obenLinksBelegtBis_; }
    void belegeObenLinksBis(float y) {
        if (y > obenLinksBelegtBis_) obenLinksBelegtBis_ = y;
    }
    // Bis zu welcher Höhe (Pixel von oben, wachsend nach oben) die linke untere HUD-Spalte
    // bereits belegt ist (Gesundheit -> Panzerung -> Ersatzplatten -> Aufheb-Schutz -> Stim -> Buff-Chips).
    float untenLinksBis() const { return untenLinksFreiAb_; }
    void belegeUntenLinksBis(float y) {
        if (y < untenLinksFreiAb_) untenLinksFreiAb_ = y;
    }
    // Bis zu welcher Höhe (Pixel von oben, wachsend nach oben) die rechte untere HUD-Spalte
    // bereits belegt ist (Munition -> Waffen -> Granaten -> Feld-Ausrüstung).
    float untenRechtsBis() const { return untenRechtsFreiAb_; }
    void belegeUntenRechtsBis(float y) {
        if (y < untenRechtsFreiAb_) untenRechtsFreiAb_ = y;
    }

    // SDF-Antialiasing-Zeichenhilfen (auch für HUD-Erweiterungsmodule in hud_extras.h).
    void zeichneRingAA(Vector2 mitte, float rInnen, float rAussen, float startGrad, float endGrad, Color farbe,
                       float weich = 0.0f) const;
    void zeichneKreisAA(Vector2 mitte, float radius, Color farbe) const;
    void zeichneMedailleAA(Vector2 mitte, float radius, float rahmenDicke, float schattenBreite, Color fuellFarbe,
                           Color rahmenFarbe, float deckkraft) const;
    void zeichneRundRechteckAA(Rectangle r, float eckAnteil, float rahmenDicke, Color fuellFarbe, Color rahmenFarbe) const;
    void zeichneLinieAA(Vector2 von, Vector2 bis, float dicke, Color farbe, float schattenDicke = 0.0f,
                        Color schattenFarbe = Color{0, 0, 0, 0}) const;
    void zeichneOptikBlendeAA(Vector2 mitte, float radius, int breite, int hoehe, float deckkraft,
                              Vector2 parallax = Vector2{0.0f, 0.0f}) const;
    void zeichneDreieckAA(Vector2 a, Vector2 b, Vector2 c, Color farbe) const;

private:
    const Font& waehleSchrift(float groesse) const;
    const Font& waehleSchriftNormal(float groesse) const;
    void zeichneFormQuad(Rectangle ziel, int modus, const float p1[4], const float p2[4], Color farbe,
                         Color farbe2 = Color{0, 0, 0, 0}) const;

    float obenBelegtBis_ = 0.0f;
    float obenLinksBelegtBis_ = 0.0f;
    float untenLinksFreiAb_ = 0.0f;
    float untenRechtsFreiAb_ = 0.0f;
    Font schriftKlein_{}; // native Schrift für kleine/mittlere HUD-Texte (Kill-Feed, Scoreboard, Tastenkappen)
    Font schrift_{};
    Font schriftGross_{}; // hochauflösende Titel-Schrift für große Wellen-Ansagen & Countdown (kein Hochskalieren)
    Font schriftNormal_{}; // normaler (nicht fetter) Schnitt für Untertitel-Fließtext
    bool eigeneSchriftNormal_ = false;
    bool eigeneSchriftKlein_ = false;
    bool eigeneSchrift_ = false;
    bool eigeneSchriftGross_ = false;
    Shader formShader_{}; // analytisches SDF-Antialiasing für alle 2D-HUD-Formen (Ringe, Medaillen, Optik, Hitmarker)
    Texture2D weiss_{};   // 1x1 weißes Bild für saubere TexCoords im SDF-Shader
    int ortModus_ = -1;
    int ortGroesse_ = -1;
    int ortP1_ = -1;
    int ortP2_ = -1;
    int ortFarbe2_ = -1;
    int geladeneHoehe_ = 0;
    float mass_ = 1.0f;   // 1.0 bei 1080 Pixeln Höhe
    float klein_ = 20.0f; // Schriftgrößen in Pixeln
    float mittel_ = 30.0f;
    float gross_ = 56.0f;
};

} // namespace milly
