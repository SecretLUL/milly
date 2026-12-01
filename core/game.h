// Die Spielregeln der Szenen „spiel“ (M1), „schiessstand“ (M2) und „wellen“
// (M3): Bewegung des Spielers, Waffe, Ausrüstung, Gegner, Wellen und alles,
// was daraus eingeblendet wird. Läuft ohne Grafik und rechnet pro Takt genau
// einen Schritt.
//
// Aufgeteilt auf mehrere Dateien:
//   game.cpp               Kern-Takt, Spieler, Waffen, Treffer, Testmap-Soldaten
//   game_equipment.cpp     Panzerung, Messer, Granaten, Fässer, Beute
//   game_field.cpp         Basis-Feld-Ausrüstungen & Killserien (Kisten, UAV, Mörser)
//   game_field_new.cpp     Neue Feld-Ausrüstungen (Sanitäter-Station, Spezial-Magazin, Adrenalin)
//   game_ks_airstrike.cpp  Killserie Luftschlag / Napalm
//   game_ks_turret.cpp     Killserien Geschütz & Jäger-Drohnen
//   game_ks_juggernaut.cpp Killserie Juggernaut-Anzug & Minigun
//   game_enemies.cpp       Gegner-KI im Wellen-Modus: Sehen, Hören, Deckung, Spezialisten
//   game_bosses.cpp        Phase-1-Bosse (Pyromane, Phantom, Techniker, Sentries)
//   game_vex.cpp           Endboss Kommandant VEX
//   game_waves.cpp         Ablauf der Wellen, Erscheinen, Pause, Rundenende
//   game_events.cpp        Spezialwellen & Zufalls-Events (Stromausfall, HVT, Nachschub, Auftrag)
//   game_ping.cpp          3D-Ping-System
//   game_coop.cpp          Koop-Mehrspieler-Schicht, Spieler-Kontext, Lag-Compensation
#pragma once

#include "core/build.h"
#include "core/input.h"
#include "core/event.h"
#include "core/map.h"
#include "core/navigation.h"
#include "core/physics.h"
#include "core/game_state.h"
#include "core/values.h"
#include "core/random.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace milly {

class Spiel {
public:
    // bau: welche Attachments am Sturmgewehr stecken (leer = nackte Waffe); die
    // Pistole ist dann nackt (so wie vor M4).
    Spiel(Karte karte, std::shared_ptr<const Werte> werte, std::uint64_t saat, Bau bau = {});
    // M4: Primärwaffe, Pistole, die Bauten beider Waffen und die taktische Granate.
    Spiel(Karte karte, std::shared_ptr<const Werte> werte, std::uint64_t saat, const Loadout& loadout);

    // Rechnet genau einen Takt weiter.
    void schritt(const Eingabe& eingabe);

    const SpielZustand& zustand() const { return z_; }
    const Karte& karte() const { return karte_; }
    const Werte& werte() const { return *werte_; }
    // Die Waffe in der Hand mit allen angebauten Teilen (so rechnet das Spiel).
    const WaffenWerte& waffe() const { return waffe_; }
    // Die Waffe im Platz 0 (Primärwaffe), 1 (Sekundärwaffe) oder 2 (Spezialwaffe mit Perk „Waffenmeister“).
    const WaffenWerte& waffeImPlatz(int platz) const {
        return waffen_[static_cast<std::size_t>(std::clamp(platz, 0, MAX_WAFFEN_PLAETZE - 1))];
    }
    // Bau der Waffe in der Hand.
    const Bau& bau() const;
    const Loadout& loadout() const { return loadout_; }
    // Was die gewählten Perks zusammen bewirken (M4b).
    const PerkWirkung& perks() const { return perk_; }
    // Neuer Bau der Primärwaffe (wie vor M4; die taktische Granate steht im Bau).
    void setzeBau(const Bau& bau);
    // Neues Loadout aus der Werkbank. Beide Waffen sind danach voll geladen, die
    // Primärwaffe ist in der Hand.
    void setzeLoadout(const Loadout& loadout);
    // Ereignisse des letzten Takts (für Sounds).
    const std::vector<Ereignis>& ereignisse() const { return ereignisse_; }
    // Was im letzten Takt für den Fortschritt zählt: Kills mit Quelle, Wellen, Bonus-XP (M4b).
    const std::vector<FortschrittsEreignis>& fortschrittsEreignisse() const { return fortschritt_; }

    // Neue Werte übernehmen (Werte-Dateien wurden im laufenden Spiel geändert).
    void setzeWerte(std::shared_ptr<const Werte> werte);

    // Stellt den Spieler an einen Ort (für Tests).
    void versetzeSpieler(Vec3 ort, float gier);
    // Fügt dem Spieler Schaden zu (für Tests und für Gegner-Treffer). Die
    // Panzerung fängt zuerst ab.
    void schadeSpieler(float schaden, Vec3 vonOrt);
    // Zahl der lebenden Soldaten.
    int lebendeSoldaten() const;

    // --- Wellen-Modus (M3) ---------------------------------------------------
    // Die Laufwege der Gegner (nur im Wellen-Modus, sonst nullptr).
    const Navigation* navigation() const { return karte_.wellen ? &nav_ : nullptr; }
    // Der Spieler nimmt keinen Schaden (NAS-Lasttest, Sandkasten und Tests).
    void setzeUnverwundbar(bool an) { unverwundbar_ = an; }
    bool istUnverwundbar() const { return unverwundbar_; }
    // Nur für Tests und Testbilder (M5a): Panzerung des Spielers setzen (höchstens bis zum Maximum).
    void setzePanzerung(float wert) { z_.spieler.panzerung = std::clamp(wert, 0.0f, z_.spieler.panzerungMax); }
    // Welche taktische Granate (GRANATE_BLEND oder GRANATE_RAUCH) der Spieler dabeihat.
    void setzeTaktischeGranate(int art);
    // Springt sofort zum Beginn einer Welle (Tests).
    void starteWelle(int nummer);
    // Nur für Tests und Testbilder: versetzt die Runde direkt in eine Wellenpause mit Risiko-Angebot
    // (oder bei aktiviert == true in eine aktive Risikowelle mit optionalem Aufheb-Schutz).
    void testSetzeWellenPauseMitRisiko(int welle, WellenRisiko risiko, bool aktiviert = false, float schutzRest = 0.0f);
    // --- Mega-Update (v9): Hardcore & Event-Testhelfer ---
    void setzeHardcore(bool an);
    bool istHardcore() const { return z_.wellen.hardcore; }
    void testSetzeSpezialWelle(SpezialWelle vorschau, SpezialWelle aktiv);
    void testSetzeMiniAuftrag(MiniAuftragArt art, Vec3 ort, int zielIndex, float rest);
    void testAktiviereMoerserZiel(float feldLadung = -1.0f);
    // Gibt eine ausgeliehene legendäre Leih-Waffe sauber zurück und stellt die ursprüngliche Loadout-Waffe wieder her.
    void gibLeihwaffeZurueck();
    // Keine Wellen mehr: Es erscheinen keine neuen Gegner (Tests der Gegner-KI).
    void stoppeWellen();
    // --- Sandkasten-Steuerung (deterministisch im Spielkern) -----------------
    // Hält den automatischen Wellen-Fortschritt (Countdown, Nachspawnen, Wellenwechsel) an oder setzt ihn fort.
    void setzeWellenPausiert(bool an);
    bool wellenPausiert() const { return wellenPausiert_; }
    // Räumt alle lebenden Gegner auf und startet Welle `nummer` sauber von vorn.
    void springeZuWelle(int nummer);
    // Springt sofort zur nächsten Welle (aktuelle Welle + 1).
    void ueberspringeWelle();
    // Entfernt alle lebenden Gegner sofort (inkl. Warteschlange und gegnerischer Granaten).
    void entferneAlleGegner();
    // Lässt einen einzelnen Gegner eines beliebigen Typs an einer freien Stelle vor dem Spieler (oder am Tor) erscheinen.
    // Liefert die Nummer in zustand().soldaten oder -1.
    int spawneGegnerImSandkasten(GegnerTyp typ);
    // Phase 2 Boss-Helfer: spawnt Kommandant VEX im Sandkasten (Phase 1..3, optional sofort gelandet).
    int spawneVexImSandkasten(int phase = 1, bool sofortGelandet = false);
    bool istBossWelle(int welle) const;
    // Nur für Tests (Variante A): räumt reguläre Gegner/Warteschlange einer Boss-Welle ab, ohne bossFinaleAusstehend_ zu löschen.
    void testLeereRegulaereWelle();
    // Heilt den Spieler komplett und füllt Panzerung sowie Ersatzplatten auf das Maximum auf.
    void heileUndPlattenVoll();
    // Füllt Magazine, Reserven (alle Waffenplätze + Unterlauf) und Granaten komplett auf.
    void fuelleMunitionUndGranaten();
    // Übernimmt geänderte Ausrüstungs-Perks (z. B. nach Werkbank-Umbau im Sandkasten) sofort.
    void ruesteNeuAus();
    // Beendet die laufende Runde sofort (Pause-Menü „Runde beenden“, M5d): Phase „Ende“ wie nach dem Tod.
    // Allein gespielt gilt es sofort. Im Koop-Betrieb ruft es nur der Server auf (er entscheidet, wann die Runde
    // vorbei ist; das Spiel eines Mitspielers ruft es nie auf), und zwar für das Online-Solo: Dort endet die Runde
    // im nächsten Takt, zusammen mit der Meldung „Runde vorbei“ an den Spieler.
    void beendeRundeJetzt();
    // Setzt eine fertige Rauchwolke an einen Ort (Tests und Test-Bilder).
    void setzeRauch(Vec3 ort);
    // Lässt sofort einen Gegner an diesem Ort erscheinen (Tests). Liefert seine
    // Nummer in zustand().soldaten oder -1. Er weiß nicht, wo der Spieler ist.
    int setzeGegner(GegnerTyp typ, Vec3 ort, float richtung = 0.0f);
    // Phase 1 Boss-Testhelfer: stellt direkt eine einsatzbereite Sentry Gun eines Technikers auf (für Tests & --test-bosse).
    int spawneSentryFuerTest(int technikerIndex, Vec3 ort, float gier = 0.0f);
    // Phase 1 Boss-Testhelfer: setzt EMP-/Betäubungs-/Sentry-Ziel-Status direkt am Spieler (für Tests & HUD-Prüfbilder).
    void testSetzeBossEffekte(float empRest, float betaebtRest, bool sentryZiel = false);
    // Nur für Testbilder und Prüfungen (--test-gegner): Die Gegner laufen nicht los, sie bleiben stehen, wo sie
    // hingestellt wurden (sie sehen, zielen und schießen wie sonst). So treffen fest gezielte Test-Aufnahmen
    // auch dann noch, wenn sich das Verhalten der Gegner ändert (24.11.2026).
    void setzeGegnerStehen(bool an) { gegnerStehen_ = an; }
    // Schadenszahlen auch außerhalb des Schießstands erzeugen (M5d, Entscheidung 3; im Schießstand immer an).
    void setzeSchadenszahlen(bool an) { schadenszahlenAn_ = an; }
    // Wie viele Deckungspunkte die Map hat (Tests, Debug-Anzeige).
    int deckungspunkte() const { return static_cast<int>(deckungen_.size()); }
    // Wie viele erhöhte, begehbare Sniper-Aussichtspunkte außerhalb von Gebäuden die Map hat (Tests).
    int sniperHoehenPunkte() const { return static_cast<int>(sniperHoehen_.size()); }
    // Weiß dieser Gegner, wo der Spieler ist (Kampf)? Für Tests.
    bool gegnerImKampf(int nummer) const;
    // Sitzt der Gegner gerade an einem Deckungspunkt? Für Tests.
    bool gegnerInDeckung(int nummer) const;
    // Hat der Gegner ein Laufziel und ist noch dorthin unterwegs? Für Tests (Stau messen).
    bool gegnerUnterwegs(int nummer) const;
    // Sieht der Spieler diesen Punkt (keine Wand, kein Rauch dazwischen)? Für den Bot.
    bool sichtbarVomSpieler(Vec3 punkt) const;

    // --- Koop-Modus (M6-Einschub, bis zu 10 Spieler) --------------------------
    void aktiviereKoop(bool ohneLeichenPhysik = true);
    bool istKoop() const { return koopAktiv_; }
    // Fügt einen Spieler an Platz 0..9 hinzu (alsZuschauer = true nur bei Anti-Exploit-Sperre in derselben Welle).
    bool fuegeKoopSpielerHinzu(int platz, const std::string& name, const Loadout& loadout, bool alsZuschauer = false);
    void entferneKoopSpieler(int platz);
    void setzeKoopLoadout(int platz, const Loadout& loadout);
    void setzeKoopPing(int platz, int pingMs);
    // Rechnet einen 60-Hz-Takt für alle aktiven Koop-Spieler.
    // lagTakt: optionaler Server-Takt, den der Client beim Schießen gesehen hat (Lag-Compensation).
    void schrittKoop(const std::array<Eingabe, MAX_KOOP_SPIELER>& eingaben,
                     const std::array<bool, MAX_KOOP_SPIELER>& aktiv,
                     const std::array<std::uint32_t, MAX_KOOP_SPIELER>& lagTakt = {},
                     const std::array<std::uint8_t, MAX_KOOP_SPIELER>& lagFrac = {});
    // Kompletter Zustand aus Sicht von Spieler `platz` (mit allen anderen als `mitspieler`).
    SpielZustand zustandFuerSpieler(int platz) const;
    // Nur der Spieler-Teil von zustandFuerSpieler(platz), ohne den ganzen Zustand (~100 KB) zu kopieren.
    const SpielerZustand& spielerFuerPlatz(int platz) const;
    // Leichter Lese-Blick auf alle spielerbezogenen Felder für den Snapshot (ohne 100-KB-Kopie von zustand()).
    struct SpielerSnapshotDaten {
        const SpielerZustand* spieler = nullptr;
        const WaffenZustand* waffe = nullptr;
        const WaffenZustand* ruhendeWaffe = nullptr;
        const std::array<WaffenZustand, MAX_WAFFEN_PLAETZE>* waffenPlaetze = nullptr;
        int waffenAnzahl = 2;
        int aktiveWaffe = 0;
        const AnzeigeZustand* anzeige = nullptr;
        int wiederbelebungen = 0;
        int schuesse = 0;
        int treffer = 0;
    };
    SpielerSnapshotDaten spielerSnapshotDaten(int platz) const;
    void baueMitspielerListe(int ohnePlatz, std::vector<MitspielerZustand>& aus) const;
    // Vollständige 1.-Person-Sicht eines lebenden Koop-Spielers für Zuschauer.
    ZuschauerZustand zuschauerZustandFuerPlatz(int zielPlatz) const;
    // Koop-Server: entnimmt die seit dem letzten Takt angefallenen Popup-Listen eines Spielers (genau 1x senden).
    void entnehmeKoopPopups(int platz, std::vector<KillMeldung>& killFeed, std::vector<XpMeldung>& xp,
                            std::vector<Auszeichnung>& auszeichnungen, std::vector<SchadenRichtung>& schaden,
                            std::vector<SchadenRichtung>& entdeckt, bool& trefferMarke, bool& trefferKill,
                            bool& trefferKopf, bool& trefferPanzer, float& schadenBlitz);
    int anzahlKoopSpieler() const;
    bool alleKoopSpielerBesiegt() const;
    std::uint32_t koopTakt() const { return koopTakt_; }
    // Nur für lokale Koop-Tests (--test-killserien-bereit / --test-gegner im Koop-Server; standardmäßig aus):
    void testMacheKoopFeldUndKillserienBereit(int nurPlatz = -1);
    void testSetzeKoopTestGegner();
    // Nur für Koop-Client: bewegt ausschließlich die eigene Spielfigur lokal (Vorhersage / Prediction).
    void schrittClientVorhersage(const Eingabe& eingabe);
    // Nur für Koop-Client: gleicht die aktive Waffe inkl. Waffenwerte an den autoritativen Server-Snapshot an.
    void synchronisiereClientWaffe(int aktiverPlatz, const WaffenZustand& aktivWaffe,
                                   const std::array<WaffenZustand, ZUSTAND_WAFFEN_PLAETZE>& plaetze, int anzahlPlaetze,
                                   std::uint8_t leihPlatz = 255, std::uint32_t leihSaat = 0);
    // Nur für Koop-Client: gleicht laufenden Nachladezustand & Munition direkt an den Server-Snapshot an.
    void synchronisiereClientNachladen(bool serverLaedtNach, float serverNachladeAnteil, int serverMunition);
    // Nur für Koop-Client: erzeugt eine lokale Ragdoll-Leiche für einen vom Server gemeldeten Gegner-Tod.
    void erzeugeClientLeiche(GegnerTyp typ, bool helm, Vec3 pos, float richtung, float ducken, int teil, Vec3 stoss);
    void pflegeClientLeichen();
    Physik& physik() { return physik_; }
    SpielZustand& zustandVeraenderbar() { return z_; }
    void uebernimmClientEreignisse(std::vector<Ereignis> ev, std::vector<FortschrittsEreignis> fe) {
        ereignisse_ = std::move(ev);
        fortschritt_ = std::move(fe);
    }

    std::uint64_t pruefsumme() const;

private:
    enum class Ki : std::uint8_t { Suchen, Nachsehen, Kampf };
    // Wer gerade Schaden anrichtet (M4b): bestimmt, wofür ein Kill zählt.
    struct SchadenQuelle {
        KillQuelle art = KillQuelle::Sonstiges;
        int waffe = -1;
    };
    // Setzt die Quelle für die Dauer eines Blocks und stellt danach die alte wieder her.
    struct QuellenWahl {
        SchadenQuelle& ziel;
        SchadenQuelle alt;
        QuellenWahl(SchadenQuelle& z, SchadenQuelle neu) : ziel(z), alt(z) { z = neu; }
        ~QuellenWahl() { ziel = alt; }
        QuellenWahl(const QuellenWahl&) = delete;
        QuellenWahl& operator=(const QuellenWahl&) = delete;
    };
    // Koop: wechselt für die Dauer eines Blocks sicher in den Kontext von `neuerPlatz` und stellt den
    // vorher aktiven Spieler danach wieder vollständig her (ohne Überschreiben bei `neuerPlatz == vorher`).
    struct SpielerKontextWechsel {
        Spiel& spiel;
        int vorher = -1;
        int ziel = -1;
        bool gewechselt = false;
        SpielerKontextWechsel(Spiel& s, int neuerPlatz) : spiel(s), vorher(s.aktiverSpieler_), ziel(neuerPlatz) {
            if (!spiel.koopAktiv_ || ziel < 0 || ziel >= MAX_KOOP_SPIELER ||
                !spiel.slots_[static_cast<std::size_t>(ziel)].belegt || ziel == vorher) {
                return;
            }
            if (vorher >= 0 && vorher < MAX_KOOP_SPIELER && spiel.slots_[static_cast<std::size_t>(vorher)].belegt) {
                spiel.speichereSpielerKontext(vorher);
            }
            spiel.ladeSpielerKontext(ziel);
            gewechselt = true;
        }
        ~SpielerKontextWechsel() {
            if (!gewechselt) return;
            spiel.speichereSpielerKontext(ziel);
            if (vorher >= 0 && vorher < MAX_KOOP_SPIELER && spiel.slots_[static_cast<std::size_t>(vorher)].belegt) {
                spiel.ladeSpielerKontext(vorher);
            } else {
                spiel.aktiverSpieler_ = vorher;
            }
        }
        SpielerKontextWechsel(const SpielerKontextWechsel&) = delete;
        SpielerKontextWechsel& operator=(const SpielerKontextWechsel&) = delete;
    };

    // Innerer Zustand eines Soldaten, der über das Sichtbare hinausgeht.
    struct SoldatIntern {
        int weg = 0;            // Nummer des festen Wegs
        int wegpunkt = 0;       // nächster Punkt auf dem Weg
        int wegRichtung = 1;
        float warten = 0.0f;    // Pause an einem Wegpunkt
        bool kampf = false;
        float reaktion = 0.0f;  // Rest der Reaktionszeit
        float ohneSicht = 0.0f;
        float alarm = 0.0f;     // nach einem Treffer bemerkt er den Spieler auch von hinten
        float schussUhr = 0.0f;
        int imFeuerstoss = 0;
        float pause = 0.0f;
        float wiederkehr = 0.0f; // Rest bis zum Neuerscheinen
        int leiche = 0;          // Nummer des umgefallenen Körpers (0 = keiner)
        Vec3 tempo;
        bool puppe = false;      // Übungspuppe: steht still, schießt nicht
        float brandRest = 0.0f, brandSchaden = 0.0f; // Brandmunition
        float brandSumme = 0.0f, brandUhr = 0.0f;    // für die Schadenszahl
        SchadenQuelle brandQuelle;                   // M4b: wessen Brandmunition

        // --- Wellen-Modus (M3) ---
        int laeufer = -1;        // Nummer bei den Laufwegen
        Ki ki = Ki::Suchen;
        Vec3 suchMitte;          // um diesen Ort herum sucht er
        Vec3 letzterOrt;         // hier hat er den Spieler zuletzt gesehen oder gehört
        float entdeckung = 0.0f; // 0 bis 1: wie weit er den Spieler schon bemerkt hat
        bool sieht = false;      // sieht den Spieler in diesem Takt
        float kiUhr = 0.0f;      // Zeit bis zur nächsten Entscheidung
        float nachsehenRest = 0.0f;
        bool eilig = false;      // rennt (Kampf, Schuss gehört)
        float platzSperre = 0.0f; // so lange macht er nicht noch einmal Platz (nach einem Stau)
        int deckung = -1;        // Nummer des Deckungspunkts
        bool lugt = false;       // schaut gerade aus der Deckung und schießt
        Vec3 lugOrt;             // von hier aus schießt er (neben einer hohen Deckung)
        float phaseUhr = 0.0f;   // Zeit bis zum Wechsel zwischen Lugen und Verstecken
        float ohneSchussfeld = 0.0f; // so lange konnte er aus der Deckung nicht schießen
        bool flanke = false;     // ist unterwegs, um den Spieler von der Seite zu nehmen
        float granatenSperre = 0.0f;
        float lampenZeit = 0.0f; // so lange wird er schon von der Lampe geblendet
        float helmRest = 0.0f;
        float schrittStrecke = 0.0f;
        bool frei = false;       // Platz ist nicht belegt (Wellen-Modus)
        int zielSpieler = 0;     // Koop: welchen Spieler-Platz dieser Gegner verfolgt
        // --- Neue Gegner (24.11.2026) ---
        float zielUhr = 0.0f;      // Sniper: so lange zielt er schon; Grenadier: so lange legt er schon an
        bool ausweichen = false;   // Sniper, Grenadier: weicht gerade vor dem Spieler zurück (schießt dabei nicht)
        int gurt = 0;              // Juggernaut: Schüsse im Gurtkasten
        float nachladen = 0.0f;    // Juggernaut: Rest des Nachladens
        float flankenSeite = 1.0f; // Infiltrator: läuft links (+1) oder rechts (-1) am Spieler vorbei an
        float messerUhr = -1.0f;   // Infiltrator: läuft ein Stich? (< 0 = nein)
        float messerSperre = 0.0f; // Infiltrator: Pause bis zum nächsten Stich
        bool rauchVerbraucht = false; // Infiltrator: einmalige taktische Rauchwolke bereits eingesetzt?
        float rauchFluchtRest = 0.0f; // Infiltrator: Restzeit des Gegenflanken-Rückzugs nach Rauch
        float hakenUhr = 0.0f;        // Infiltrator: Taktgeber für Zickzack-Haken im Sprint
        float hakenSeite = 1.0f;      // Infiltrator: aktuelle seitliche Haken-Richtung (+1 / -1)
        // --- Sniper bleibt draußen und auf Abstand (25.11.2026) ---
        bool hatStellung = false;      // Sniper: ist unterwegs zu `stellung`
        Vec3 stellung;                 // Sniper: dort will er stehen (draußen, auf Abstand)
        std::vector<Vec3> stellungWeg; // Sniper: der geprüfte Weg dorthin, Ecke für Ecke
        std::size_t wegStufe = 0;      // Sniper: zu dieser Ecke läuft er gerade
        float eckHaltRest = 0.0f;      // Sniper: Restzeit des Eck-Halts (Zielfortschritt bleibt nach Sichtverlust erhalten)
        float seitDirektSicht = 999.0f; // Sekunden seit dem letzten direkten Sichtkontakt (für fairen Kisten-Durchschuss)
        Vec3 letzterSichtOrt;          // genaue Stelle, an der der Spieler zuletzt direkt gesehen wurde
        // --- Sprengläufer (Bomber) ---
        float schreiUhr = 0.0f;        // Pause bis zum nächsten Kampfschrei
        float zuendUhr = -1.0f;        // >= 0: Zünder läuft bis zur Explosion
        // --- Schildträger (Breacher) ---
        float fensterRest = 0.0f;      // verbleibende Haltbarkeit des Glas-Sichtfensters im Schild
        float taumelUhr = 0.0f;        // > 0: nach Explosion/Blendgranate/Tank-/Drohnen-Explosion aus dem Tritt
        // --- Boss-Offensive Phase 1 (Pyromane, Phantom, Techniker) ---
        float tankRest = 0.0f;         // Pyromane: verbleibende HP des Kraftstofftanks auf dem Rücken
        float flammeUhr = 0.0f;        // Pyromane: Dauer des laufenden Flammenstoßes
        float flammeFeldUhr = 0.0f;    // Pyromane: Intervall-Uhr bis zum nächsten Boden-Feuerfeld
        float flammeTonUhr = 0.0f;     // Pyromane: Drosselung des Flammenwerfer-Sound-Ereignisses
        float brandGranatSperre = 0.0f;// Pyromane: Cooldown zwischen Brandgranaten
        float teleportSperre = 0.0f;   // Phantom: Cooldown bis zum nächsten Teleport-Katana-Konter
        float katanaUhr = -1.0f;       // Phantom: >= 0 laufender Katana-Angriff
        bool katanaGetroffen = false;  // Phantom: hat der laufende Hieb schon Schaden geprüft?
        float katanaSperre = 0.0f;     // Phantom: Pause bis zum nächsten regulären Katana-Hieb
        float drohneRest = 0.0f;       // Techniker: verbleibende HP der schwebenden Schutz-Drohne
        float sentrySperre = 0.0f;     // Techniker: Cooldown bis zur nächsten Sentry-Platzierung
        float empSperre = 0.0f;        // Techniker: Cooldown bis zur nächsten EMP-Granate
        int drohneZerstoerer = -1;     // Techniker: Spieler-Platz (0..3), der die Drohne zerstört hat (-1 = noch ganz)
        // --- koop-wellen-dev: Assist- & Retter-Tracking ---
        float maxGesundheit = 100.0f;
        int brandSpieler = 0;          // Koop: welcher Spieler-Platz die Brandmunition ausgelöst hat
        std::array<float, MAX_KOOP_SPIELER> schadenVonSpieler{};
        std::array<float, MAX_KOOP_SPIELER> zuletztBedroht = [] {
            std::array<float, MAX_KOOP_SPIELER> a{};
            a.fill(999.0f);
            return a;
        }();
        // --- Phase 2: Garantierte Platten-/Munitions-Drops (VEX, Verstärkung, Leibwächter) ---
        bool garantierteBeute = false;
        bool istLeibwaechter = false;
    };

    // Was eine Kugel anrichtet (Gewehr oder Schrot).
    struct KugelWerte {
        float schaden = 0.0f;
        float kopfFaktor = 1.0f, koerperFaktor = 1.0f, gliederFaktor = 1.0f;
        float reichweiteVoll = 0.0f, reichweiteMin = 0.0f, schadenMinFaktor = 1.0f;
        float durchschlag = 0.0f;  // Meter Wand
        bool munitionGilt = false; // Munitionsart der Hauptwaffe wirkt (nicht bei Schrot)
        float wurf = 1.0f;         // Stoß auf den umfallenden Körper (M5a: Schrot wirft stärker); nur fürs Aussehen
        int durchschussGegner = 0; // Sniper-Einschub: durch so viele Gegner geht die Kugel hindurch
        float durchschussFaktor = 1.0f;
        // Grundgerüst 29.11.2026 (Gruppe „feld“, Spezial-Magazin): 0..1, 1 = voller Helm- bzw. Körperpanzer-Durchschlag.
        float helmDurchschlag = 0.0f;
        float panzerDurchschlag = 0.0f;
    };
    enum class TrefferArt { Kugel, Explosion, Brand, Messer };

    // Ein Punkt neben einem Hindernis, hinter dem sich ein Gegner verstecken kann (M3).
    struct Deckung {
        Vec3 ort;          // hier steht er (auf der Lauffläche)
        Vec3 aussen;       // Richtung vom Hindernis weg (waagerecht, Länge 1)
        Vec3 entlang;      // Richtung entlang der Hindernis-Seite (Länge 1)
        bool hoch = false; // höher als ein stehender Mann (sonst: Deckung nur geduckt)
        int belegt = -1;   // Nummer des Gegners, der sie gerade benutzt
    };

    // Ein Geräusch in diesem Takt, das Gegner hören können (M3).
    struct Geraeusch {
        Vec3 ort;
        float reichweite = 0.0f;
        bool schuss = false; // verrät den Ort sofort und genau
        int spieler = 0;     // Koop: welcher Spieler-Platz es ausgelöst hat
    };

    // Koop: vollständiger Zustand eines Spieler-Platzes (0..3).
    struct SpielerSlot {
        bool belegt = false;
        std::string name;
        Loadout loadout;
        std::array<WaffenWerte, MAX_WAFFEN_PLAETZE> waffen{};
        PerkWirkung perk;
        WaffenWerte waffe;
        SpielerZustand spieler;
        WaffenZustand waffeZustand;
        WaffenZustand ruhendeWaffe;
        std::array<WaffenZustand, MAX_WAFFEN_PLAETZE> waffenPlaetze{};
        int waffenAnzahl = 2;
        int aktiveWaffe = 0;
        AnsichtZustand ansicht;
        AnzeigeZustand anzeige;
        int schuesse = 0, treffer = 0, wiederbelebungen = 0;
        int pingMs = 0;
        float schrittPhase = 0.0f;

        std::uint32_t tastenVorher = 0;
        float sprungPuffer = 0.0f, luftZeit = 0.0f, rutschPause = 0.0f;
        Vec3 rutschRichtung;
        float kletterSperre = 0.0f;
        Vec3 kletterVon, kletterNach;
        float kletterZeit = 0.0f, kletterDauer = 0.0f;
        bool kletterGeduckt = false;
        float schrittStrecke = 0.0f, ohneTreffer = 0.0f;
        bool sprintet = false;
        float gierVorher = 0.0f, neigungVorher = 0.0f;
        float schussUhr = 0.0f, nachladeRest = 0.0f;
        int schussImFeuerstoss = 0;
        float feuerRuhe = 10.0f;
        float rueckZielGier = 0.0f, rueckZielNeigung = 0.0f;
        int schussWunsch = 0;
        float nachladeDauer = 1.0f;
        bool nachladeUnterlauf = false;
        int nachladeZaehler = 0;
        float unterlaufUhr = 0.0f;
        std::array<int, MAX_WAFFEN_PLAETZE> nachladeZaehlerPlatz{};
        int wechselZiel = -1;
        float wechselZeit = 0.0f, wechselDauer = 0.0f;
        bool wechselGetauscht = false;
        int patronenGeladen = 0;
        float pumpUhr = -1.0f;
        bool pumpGemeldet = false;
        bool trefferImSchuss = false;
        float wackelZeit = 0.0f, wackelStaerke = 0.0f;
        bool nachladenMitPatrone = false;
        float messerZeit = -1.0f;
        int messerZiel = -1;
        bool messerGetroffen = false;
        Vec3 ausfallTempo;
        float ausruestungSperre = 0.0f;
        float empSchockRest = 0.0f;
        float seitKill = 1000.0f;
        int kopfSerie = 0;
        float zielZeit = 0.0f;
        float seitWaffenwechsel = 99.0f;
        float seitKlettern = 99.0f;
        float seitFeuerKill = 99.0f;
        int feuerKillSerie = 0;
        bool welleSchadenGenommen = false;
        int stromausfallKills = 0;
        // --- Grundgerüst 29.11.2026: interner Zustand je Feature-Gruppe (Felder in core/field_new.h, ks_*.h) ---
        FeldNeuSpielerIntern feldNeu;
        KsLuftschlagSpielerIntern ksLuftschlag;
        KsGeschuetzSpielerIntern ksGeschuetz;
        KsJuggernautSpielerIntern ksJuggernaut;
        // --- Mega-Update (v9) ---
        float pingSperre = 0.0f;
        float doppelGUhr = 0.0f;
        int waffeVorBoden = 0;
        bool downedErsatzPistoleAktiv = false;
        WaffenWerte gesicherteSekundaerWaffe;
        WaffenZustand gesicherterSekundaerZustand;
        bool leihwaffeAktiv = false;
        int leihwaffePlatz = 0;
        WaffenWerte gesicherteLeihWaffe;
        WaffenZustand gesicherterLeihZustand;
        WaffenKlasse gesicherteLeihKlasse = WaffenKlasse::Sturmgewehr;
        Bau gesicherterLeihBau;
        bool hatLeihZielBau = false;
        WaffenKlasse leihZielKlasse = WaffenKlasse::Sturmgewehr;
        Bau gesicherterLeihZielBau;
        float leihwaffeLeerUhr = 0.0f;
        int leihwaffeWelle = 0;
        bool ePlattenSperre = false;
        float sprintSchussPuffer = 0.0f;
        bool atemWunsch = false;
        bool messerWechselHand = false;
        float flammenFeldSperre = 0.0f;
        // --- Hardcore Friendly Fire (Koop) ---
        bool durchFriendlyFireAmBoden = false; // verhindert Sanitäter-XP-Farming nach eigenem Teambeschuss
        float ffWarnSperre = 0.0f;             // drosselt FF-Warn-Events bei Schrot / Feuerfeldern
    };

    // Koop: historischer Schnappschuss der Gegner- & Mitspieler-Positionen für Ping-Ausgleich (Lag-Compensation).
    struct GegnerVerlaufEintrag {
        std::uint32_t takt = 0;
        std::vector<Figur> figuren;
        std::vector<bool> lebt;
        std::vector<float> schildOffen;
        std::array<Figur, MAX_KOOP_SPIELER> spielerFiguren{};
        std::array<bool, MAX_KOOP_SPIELER> spielerZielbar{};
    };

    // --- game.cpp ---
    void bewegeSpieler(const Eingabe& e);
    bool versucheKlettern(const Eingabe& e);
    void bedieneWaffe(const Eingabe& e);
    bool nachladenMitPatrone_ = false; // M5a: beim Nachladen steckte noch eine Patrone im Lauf (zählt mit, +1)
    // Waffe ansehen (M5a, Taste I): nur fürs Auge, jede andere Handlung bricht es ab.
    void bedieneInspektion(const Eingabe& e);
    void wechsleWaffe(const Eingabe& e);
    // Sniper-Einschub: Wackeln im Visier und Atem anhalten (Umschalt). aufgelegt: Zweibein liegt auf.
    void bedieneWackeln(const Eingabe& e, bool handlungsfaehig, bool aufgelegt);
    // Der Helm eines Gepanzerten fliegt weg (Treffer oder Durchschuss).
    void helmFliegtWeg(std::size_t nummer, Vec3 ort, Vec3 richtung);
    void tauscheWaffe(int ziel);
    void syncWaffenZustand();
    WaffenZustand volleWaffe(int platz) const;
    void berechneWaffen();
    void schiesse(float versatz);
    void schiesseFlammenwerfer(Vec3 start, Vec3 richtung, float versatz);
    void feuereUnterlauf(float versatz);
    void fuelleWaffe();
    int unterlaufMagazin() const;
    Vec3 verfolgeKugel(Vec3 start, Vec3 richtung, const KugelWerte& kugel, float versatz);
    int findeBlock(Vec3 start, Vec3 richtung, float entfernung, float* eintritt, float* austritt) const;
    void treffeSoldat(std::size_t nummer, int teil, float entfernung, Vec3 richtung, const KugelWerte& kugel,
                      float faktor);
    // panzer: Der Treffer ging auf Panzerung (M5a: Funken statt Trefferwolke, blauer Hitmarker).
    void schadeSoldat(std::size_t nummer, float schaden, int teil, Vec3 ort, Vec3 stoss, TrefferArt art,
                      bool panzer = false);
    // Treffer-Reaktion und Ereignis „GegnerTreffer“ (M5a, nur fürs Aussehen).
    void zeigeTreffer(std::size_t nummer, int teil, Vec3 ort, Vec3 stoss, bool panzer, bool kopf, bool kill = false);
    // M5a: Serie, Kill-Feed und Medaillen, die ein einzelner Kill auslöst.
    void werteKillAus(std::size_t nummer, bool kopf, TrefferArt art);
    void vergibMedaille(Medaille medaille);
    void vergibSerie(int kills);
    void bewegeSoldaten();
    void soldatSchiesst(std::size_t nummer, float versatz);
    void stelleSoldatAuf(std::size_t nummer, bool zuBeginn);
    // Der Platz eines toten Gegners wird frei, sein Körper bleibt noch liegen (M5a).
    void lasseKoerperLiegen(std::size_t nummer);
    // Liegende Körper: älter werden, Lage aus der Physik lesen, nach 30 s weg (M5a).
    void pflegeKoerper();
    void aktualisiereAnsicht(const Eingabe& e);
    void aktualisiereAnzeige();
    void starteNeu();
    void melde(EreignisArt art, Vec3 ort, float staerke = 1.0f, float verzoegerung = 0.0f);
    // Einschlag oder Austritt einer Kugel, mit Fläche und Flugrichtung (M5, nur für die Darstellung).
    void meldeEinschlag(EreignisArt art, Vec3 ort, Vec3 normale, Vec3 richtung, float staerke, float verzoegerung);
    Vec3 auge() const;
    bool handlungsfaehig() const; // kann schießen und zielen (nicht tot, nicht beim Klettern oder Messer ...)

    // --- game_equipment.cpp ---
    void bedieneAusruestung(const Eingabe& e);
    void werfeGranate(int art, float gekocht);
    void bewegeGranaten();
    // Teilschritte von bewegeGranaten(): ein Takt je Granatenart (setzen los bzw. entferntOhneZuendung).
    // Rakete (RPG): fliegt, zündet beim ersten Treffer.
    void bewegeRakete(Granate& g, bool& los);
    // Molotov: fliegt, zerschellt beim ersten Aufprall.
    void bewegeMolotov(Granate& g, const HandgranatenWerte& h, bool& los);
    // C4: fliegt und klebt an der ersten getroffenen Fläche fest.
    void bewegeC4(Granate& g, const HandgranatenWerte& h, bool& entferntOhneZuendung);
    // Phantom-Shuriken: fliegt, trifft Spieler oder Wand.
    void bewegeShuriken(Granate& g, bool& entferntOhneZuendung);
    // Armbrust-Bolzen: fliegt oder klebt, wendet Treffer an.
    void bewegeBolzen(Granate& g, bool& los);
    // Armbrust-Bolzen trifft einen Gegner (Schild, Helm, Panzer, Trefferzonen, Brand).
    void bolzenTrifftSoldat(Granate& g, int besterSoldat, int bestesTeil, Vec3 trefferOrt, Vec3 richtung);
    // Granatwerfer-/Grenadier-Granate: fliegt, zündet beim ersten Aufprall.
    void bewegeWerferGranate(Granate& g, const GranatwerferWerte& gw, bool& los);
    // Handgranaten (Splitter, Blend, Rauch, EMP ...): fliegt, prallt ab, rollt aus, Zünder.
    void bewegeHandgranate(Granate& g, const HandgranatenWerte& h, bool& los);
    void zuendeGranate(const Granate& g);
    // Flächenschaden: voll in der Mitte, fällt bis zum Rand auf 0. Wände schützen.
    // schontGegner: Die Explosion verletzt keine Gegner (Granaten, die Gegner geworfen haben; Ammar, 24.11.2026).
    void explodiere(Vec3 ort, float radius, float schaden, float eigenschadenFaktor, bool schontGegner = false,
                    float brandSchaden = 0.0f, float brandDauer = 0.0f, float schadenGepanzert = 1.0f,
                    float schadenUngepanzert = 1.0f, bool direktTreffer = false);
    void blende(Vec3 ort);
    void stichPruefen();
    void bewegeFaesser();
    void schadeFass(std::size_t nummer, float schaden);
    void stelleFaesserAuf();
    // Trifft ein Strahl ein stehendes Fass? Liefert die Entfernung (sonst < 0) und die Nummer.
    float strahlTrifftFass(Vec3 start, Vec3 richtung, float maxEntfernung, int* nummer) const;
    void bewegeBeute();
    void lasseBeuteFallen(std::size_t nummer);
    void bewegeHelme();
    void bewegeRauch();
    bool rauchDazwischen(Vec3 a, Vec3 b) const;

    // Treffer-Infos für den Durchschuss des Snipers durch leichte Deckung (Holzkisten / dünne Trennwände).
    struct DurchschlagInfo {
        bool durchWand = false;
        Vec3 eintrittOrt;
        Vec3 eintrittNormale;
        Vec3 austrittOrt;
        float dicke = 0.0f;
    };

    // --- game_enemies.cpp ---
    void berechneDeckungen();
    void berechneSniperPunkte();
    void bewegeGegner();
    void denkeGegner(std::size_t nummer);
    void bewegeGegnerFigur(std::size_t nummer);
    bool gegnerSiehtSpieler(std::size_t nummer, float* entfernung) const;
    void hoereGeraeusche();
    void geraeusch(Vec3 ort, float reichweite, bool schuss);
    int waehleDeckung(std::size_t nummer);
    void gegnerSchiesst(std::size_t nummer, float versatz);
    bool gegnerWirftGranate(std::size_t nummer);
    void gegnerKampf(std::size_t nummer, float entfernung);
    void setzeLaufziel(std::size_t nummer, Vec3 ziel, bool eilig);
    // Liegt der Ort in einer Spawn-Schleuse? (Gegner sollen sich auf der Map verteilen, nicht dort warten.)
    bool imSpawn(Vec3 ort) const;
    // Zufälliger begehbarer Punkt auf der Map außerhalb der Spawn-Schleusen (Fallback, wenn der Spieler nicht
    // erreichbar ist, z. B. auf einem Dach ohne Treppe oder einem Container).
    std::optional<Vec3> verteileAufKarte(bool meideGebaeude = false, const Navigation* zielNav = nullptr);
    Navigation& navFuer(GegnerTyp typ);
    const Navigation& navFuer(GegnerTyp typ) const;
    Navigation& navFuerSoldat(std::size_t nummer);
    const Navigation& navFuerSoldat(std::size_t nummer) const;
    void bleibeStehen(std::size_t nummer);
    void loeseStau(std::size_t nummer, float entfernung);
    Vec3 gegnerAuge(std::size_t nummer) const;
    bool sichtFrei(Vec3 von, Vec3 nach) const; // keine Wand und kein Rauch dazwischen
    void beginneKampf(std::size_t nummer, bool gesehen);
    // Neue Gegner (24.11.2026): Entscheiden und Kämpfen je Typ.
    void denkeJuggernaut(std::size_t nummer);
    void denkeInfiltrator(std::size_t nummer);
    void denkeGrenadier(std::size_t nummer);
    void denkeSniper(std::size_t nummer);
    void denkeBomber(std::size_t nummer);
    void denkeSchildtraeger(std::size_t nummer);
    void kaempfeJuggernaut(std::size_t nummer, float entfernung);
    void kaempfeInfiltrator(std::size_t nummer, float entfernung);
    bool infiltratorWirftRauch(std::size_t nummer);
    void kaempfeGrenadier(std::size_t nummer);
    void kaempfeSniper(std::size_t nummer, float entfernung);
    void kaempfeBomber(std::size_t nummer, float entfernung);
    void kaempfeSchildtraeger(std::size_t nummer, float entfernung);
    void sprengeBomber(std::size_t nummer);
    // Sniper (25.11.2026): Er läuft dem Spieler nie hinterher und geht in kein Gebäude. Stattdessen sucht er sich
    // draußen eine Stellung (bevorzugt erreichbare Hochpunkte), mindestens halte_abstand von `um` und vom Spieler
    // entfernt, möglichst mit Sicht auf `um`.
    void sucheSniperStellung(std::size_t nummer, Vec3 um, bool erzwingeWechsel = false);
    void sniperSchautZurStelle(std::size_t nummer);     // beim Warten außerhalb des Kampfs
    void folgeSniperWeg(std::size_t nummer);            // jeden Takt: an einer Ecke des Wegs zur nächsten weiter
    bool imGebaeude(Vec3 ort) const;                    // liegt der Ort im Grundriss eines Gebäudes der Map?
    bool imGebaeudeMitRand(Vec3 ort, float rand) const; // Gebäude-Grundriss mit Sicherheitsabstand nach außen
    bool sniperPlatzTaugt(Vec3 platz, Vec3 um) const;   // draußen und weit genug weg
    int sniperSichtStufe(Vec3 platz, Vec3 um) const;    // 5: sieht `um`; 0 bis 4: sieht so viele Stellen daneben
    bool sniperStellungBelegt(std::size_t nummer, Vec3 platz) const;
    float sniperStellungWert(std::size_t nummer, Vec3 platz, Vec3 um, float wegLaenge, int* stufeAus = nullptr) const;
    bool sniperDurchschlagFrei(Vec3 von, Vec3 nach, DurchschlagInfo* info = nullptr) const;
    // Führt der Weg durch kein Gebäude und nicht näher als `nieNaeher` am Spieler vorbei? Liefert dann die Länge.
    bool sniperWegErlaubt(const std::vector<Vec3>& weg, bool ausGebaeude, float nieNaeher, float* laengeAus) const;
    // Zum vermuteten Ort des Spielers laufen. Der Sniper tut das nicht; er sucht sich gleich eine Stellung.
    void laufeZumKontakt(std::size_t nummer, Vec3 ort, bool eilig);
    // Der Grenadier schießt eine Granate im Bogen auf zielOrt. false: keine freie Flugbahn.
    bool gegnerFeuertGranate(std::size_t nummer, Vec3 zielOrt);
    // Dreht den Gegner zum Ziel. true: Er schaut jetzt etwa hin.
    bool dreheGegnerZu(std::size_t nummer, Vec3 ziel, float gradProSekunde);
    // Läuft ein Stück vom Spieler weg. false: kein Platz.
    bool weicheZurueck(std::size_t nummer, float strecke);
    float gegnerSichtweite(GegnerTyp typ) const;
    bool gegnerGeblendet(std::size_t nummer) const;

    // --- game_bosses.cpp (Phase 1 Bosse: Pyromane, Phantom, Techniker & Sentry Guns) ---
    struct SentryIntern {
        float schussUhr = 0.0f;
        float anvisierUhr = 0.0f;
        int letztesZiel = -1;
        bool zielGemeldet = false;
    };
    void denkePyromane(std::size_t nummer);
    void kaempfePyromane(std::size_t nummer, float entfernung);
    void treffePyroTank(std::size_t nummer, float schaden, Vec3 ort, Vec3 richtung);
    void sprengePyroTank(std::size_t nummer, Vec3 ort);
    bool pyromaneWirftBrandgranate(std::size_t nummer, Vec3 zielOrt);
    void erzeugeFeuerfeldMitWerten(Vec3 ort, std::int8_t besitzer, float radius, float dauer, float schadenProSek);

    void denkePhantom(std::size_t nummer);
    void kaempfePhantom(std::size_t nummer, float entfernung);
    bool phantomWirftShuriken(std::size_t nummer);
    bool loesePhantomTeleportKonterAus(std::size_t nummer, int schuetzePlatz);
    std::optional<Vec3> findePhantomTeleportPunkt(Vec3 schuetzeOrt, float schuetzeGier) const;

    void denkeTechniker(std::size_t nummer);
    void kaempfeTechniker(std::size_t nummer, float entfernung);
    void treffeTechnikerDrohne(std::size_t nummer, float schaden, Vec3 ort, Vec3 richtung);
    void sprengeTechnikerDrohne(std::size_t nummer, Vec3 ort, int zerstoererPlatz);
    bool technikerPlatziereSentry(std::size_t nummer);
    bool technikerWirftEmp(std::size_t nummer, Vec3 zielOrt);
    void zuendeEmpGranate(Vec3 ort);

    void bewegeSentries();
    void aktualisiereSentryAggroStatus();
    float strahlTrifftSentry(Vec3 start, Vec3 richtung, float maxEntfernung, int* nummer) const;
    void schadeSentry(std::size_t nummer, float schaden, Vec3 ort, Vec3 richtung);
    void entferneAlleSentries();

    // --- Phase 2: Kommandant VEX (game_vex.cpp) ---
    struct VexIntern {
        float angriffWartezeit = 0.0f;
        float landungUhr = 0.0f;
        Vec3 landungBodenOrt{};
        float laserCd = 0.0f;
        float laserVorlaufRest = 0.0f;
        float moerserCd = 0.0f;
        float fackelCd = 0.0f;
        float fackelRest = 0.0f;
        float raketeCd = 0.0f;
        float raketeVorlaufRest = 0.0f;
        float ueberladungCd = 0.0f;
        float stromausfallCd = 0.0f;
        float napalmCd = 0.0f;
        float sprungCd = 0.0f;
        float sprungUhr = 0.0f;
        Vec3 sprungStart{};
        Vec3 sprungZiel{};
        bool phase2Gewechselt = false;
        bool phase3Gewechselt = false;
        bool leibwaechterP2Gerufen = false;
        bool leibwaechterP3Gerufen = false;
        float modulRaketenHp = 0.0f;
        float modulLinksHp = 0.0f;
        float modulRechtsHp = 0.0f;
        float modulPanzerungHp = 0.0f;
        int koopSpieler = 1;     // Spielerzahl, mit der VEX gerade skaliert ist (Beitritt/Verlassen passt an)
        int moerserVersatz = 0;  // Koop: rotierender Start-Spieler der Mörser-Salven
    };
    void resetVexZustand();
    void passeVexAnSpielerzahlAn();
    void initialisiereVexZustand(int soldatIdx, int phase, bool sofortGelandet);
    std::uint8_t vexModulMaskeFuer(std::size_t nummer) const;
    void treffeVexModul(std::size_t nummer, int teil, float schaden, Vec3 ort, Vec3 richtung);
    bool verarbeiteVexSchildTreffer(std::size_t nummer, float& schaden, Vec3 ort);
    void verarbeiteVexTod(std::size_t nummer);
    void denkeVex(std::size_t nummer);
    void bewegeVex(std::size_t nummer);
    void aktualisiereVexWelt();
    void wendeVexSchockwelleAn(Vec3 ort, float radius, float schaden, float ruckStaerke, bool alleRuck = false);
    void loeseVexPhase2UebergangAus(std::size_t nummer);
    void loeseVexPhase3UebergangAus(std::size_t nummer);
    void rufeVexVerstaerkung(Vec3 fokusOrt, int anzahl, bool mitLeibwaechter, int erzwungenePhase = 0);
    int waehleVexZielSpieler(std::size_t nummer) const;
    Vec3 vexZielOrtFuer(std::size_t nummer) const;
    bool vexKoerperKollidiert(Vec3 bodenOrt, float radius, float hoehe, float minBlockHoehe = 0.0f) const;
    bool vexSprungWegFrei(Vec3 start, Vec3 ziel) const;

    // --- game_waves.cpp ---
    void bereiteWellenVor();
    void steuereWellen();
    void bedieneWellenRisiko(const Eingabe& e, int spielerPlatz);
    void aktualisiereWellenRisikoSchwelle();
    float wellenRisikoXpBonus() const;
    void beginneWelle(int nummer);
    void fuelleNachWelle();
    void ruesteAus();
    bool erscheineGegner(GegnerTyp typ);
    int belegePlatz(GegnerTyp typ, Vec3 ort, float richtung);
    void raeumeGegnerAuf();
    int gleichzeitigErlaubt() const;

    // --- game_coop.cpp ---
    void ladeSpielerKontext(int platz);
    // Lädt nur, was gegnerSiehtSpieler liest (Spieler, Waffe, aktiver Platz). Danach muss vor jedem
    // speichereSpielerKontext ein volles ladeSpielerKontext kommen.
    void ladeSpielerSicht(int platz);
    void speichereSpielerKontext(int platz);
    bool istSpielerZielbar(int platz) const;
    bool istFriendlyFireAktiv() const;
    Figur mitspielerFigur(int platz) const;
    float strahlTrifftMitspieler(Vec3 start, Vec3 richtung, float maxEntfernung, int ignorierPlatz,
                                 int* zielPlatz, int* zielTeil) const;
    void schadeMitspielerFriendlyFire(int zielPlatz, float schaden, Vec3 vonOrt, Vec3 trefferOrt,
                                      bool kopf = false, bool meldeWarnung = true);
    int waehleGegnerZielKoop(std::size_t nummer) const;
    void bewegeGegnerKoop();
    void aktualisiereKoopStatus(const std::array<Eingabe, MAX_KOOP_SPIELER>& eingaben);
    void speichereGegnerVerlauf();
    bool wendeLagAusgleichAn(std::uint32_t zielTakt, std::vector<Figur>& sicherung, std::uint8_t zielTaktFrac = 0,
                             std::vector<float>* schildSicherung = nullptr);
    void stelleGegnerWiederHer(const std::vector<Figur>& sicherung,
                               const std::vector<float>* schildSicherung = nullptr);
    Vec3 koopStartPunkt(int platz) const;
    Vec3 koopSichererStartPunkt(int platz) const;

    // --- game_field.cpp (Track A: Molotov, C4, Claymore, Stim, Feld-Kisten, RPG-7) ---
    void bedieneFeldAusruestung(const Eingabe& e);
    void bedieneStim(const Eingabe& e);
    void bewegeFeuerfelder();
    void bewegeWeltObjekte();
    void ladeFeldUmSekunden(float sekunden);
    bool versucheInteraktionE(const Eingabe& e);
    void aktualisiereInteraktionHinweis();
    void zuendeAlleC4(int spielerPlatz);
    void erzeugeFeuerfeld(Vec3 ort, std::int8_t besitzer);

    // --- game_events.cpp (Track B: Spezial-Wellen, Mini-Aufträge, Beute, Killstreaks) ---
    void waehleSpezialWelleVorschau(int naechsteWelle);
    void wendeSpezialWelleAn(int nummer);
    float spezialWelleXpBonus() const;
    void aktualisiereMiniAuftrag();
    void pruefeHvtKill(std::size_t nummer);
    void erzeugeSelteneBeute(Vec3 ort, bool garantiert);
    bool nimmBeuteItem(std::size_t index);
    void aktualisiereSpielerBuffs();
    void bucheKillstreakKill();
    void setzeKillstreakZurueck();
    void bedieneKillstreaks(const Eingabe& e);
    void aktualisiereMoerserZiel();
    void bewegeMoerser();

    // =================================================================================================================
    // Grundgerüst 29.11.2026: Andockpunkte der 4 Feature-Gruppen. Jede Gruppe füllt nur ihre eigene .cpp-Datei; die
    // Aufrufe stehen schon an den richtigen Stellen. Für eigene Hilfsfunktionen legt jede Gruppe in ihrer .cpp-Datei
    // eine Struktur an (FeldNeuLogik, KsLuftschlagLogik, KsGeschuetzLogik, KsJuggernautLogik): Sie ist friend und
    // hat vollen Zugriff, ohne dass game.h geändert werden muss.
    // Im Koop laufen „…SpielerTakt“, „…Aktiviere“ und „…Waffe“ im Kontext des jeweiligen Spielers (z_.spieler,
    // aktiverSpieler_); „…WeltTakt“ läuft einmal pro Takt mit aktiverSpieler_ = -1 (Spieler dann über slots_).
    // =================================================================================================================
    friend struct FeldNeuLogik;
    friend struct KsLuftschlagLogik;
    friend struct KsGeschuetzLogik;
    friend struct KsJuggernautLogik;

    // Gemeinsamer Verteiler (game_events.cpp): eine neue Killserie wurde per Taste ausgelöst.
    // true = der Platz ist verbraucht (Bereit-Bit wird gelöscht); false = noch nicht (z. B. Zielgerät gezogen).
    bool aktiviereNeueKillserie(KillstreakArt art, int platz);

    // --- Gruppe „feld“: core/game_field_new.cpp ---
    bool feldNeuAktiviere(FeldAusruestungArt art);     // [C] bei voller Ladung; true = benutzt (Ladung -> 0)
    void feldNeuSpielerTakt();                         // je Spieler & Takt (nach bedieneFeldAusruestung)
    void feldNeuWeltTakt();                            // einmal pro Takt: Stationen, Heilung
    void feldNeuKugel(KugelWerte& k);                  // jede eigene Kugel (Spezial-Magazin: Schaden, Durchschlag)
    bool feldNeuVorDownOderTod();                      // Spieler würde fallen/sterben; true = verhindert (Adrenalin)
    float feldNeuAufhebeDauerFaktor(int helfer, int opfer) const; // Koop-Aufheben: Dauer × Faktor (Station)
    bool feldNeuSchadenAbwehr() const; // Adrenalin: kurze Unverwundbarkeit nach dem Selbst-Aufstehen
    bool feldNeuLaedtSpezial() const;  // Spezial-Magazin: Nachlade-Animation läuft gerade
    void feldNeuVollendeSpezialMagazin(); // Spezial-Magazin: beim Abschluss der Nachlade-Animation einsetzen
    void feldNeuClientVorhersage(const Eingabe& e); // Koop-Client: Spezial-Magazin Nachlade-Animation (0 ms)

    // --- Gruppe „luftschlag“: core/game_ks_airstrike.cpp ---
    bool ksLuftschlagAktiviere(KillstreakArt art, int platz);  // Stör-Impuls / Napalm (Zielgerät ziehen)
    bool ksLuftschlagZielen(const Eingabe& e);         // true = Napalm-Zielgerät aktiv, Eingabe verbraucht
    void ksLuftschlagWeltTakt();                       // Überflug, Debuff-Zeit, Napalm-Brand
    float ksStoerImpulsTrefferFaktor(std::size_t gegner) const; // Trefferchance eines Gegners × Faktor
    float ksStoerImpulsTempoFaktor(std::size_t gegner) const;   // Lauftempo eines Gegners × Faktor
    void ksLuftschlagClientVorhersage(const Eingabe& e);         // Koop-Client: Zielgerät lokal (0 ms)

    // --- Gruppe „geschuetz“: core/game_ks_turret.cpp ---
    bool ksGeschuetzAktiviere(KillstreakArt art, int platz);   // Spieler-Sentry (Aufstell-Modus) / Jäger-Drohnen
    bool ksGeschuetzZielen(const Eingabe& e);          // true = Sentry-Aufstell-Modus aktiv, Eingabe verbraucht
    void ksGeschuetzWeltTakt();                        // Sentries zielen & schießen, Drohnen jagen & explodieren
    // Welle 2 (geschuetz): aus gegnerSchiesst (game_enemies.cpp) gerufen. true = der Gegner hat auf ein
    // Spieler-Geschütz geschossen (statt auf den Spieler).
    bool ksGeschuetzGegnerSchuss(std::size_t gegner, float versatz);
    void ksGeschuetzClientVorhersage(const Eingabe& e); // Koop-Client: Sentry-Aufstell-Modus lokal (0 ms)

    // --- Gruppe „juggernaut“: core/game_ks_juggernaut.cpp ---
    bool ksJuggernautAktiviere(KillstreakArt art, int platz);
    void ksJuggernautSpielerTakt();                    // je Spieler & Takt (Anlauf, Restzeit, Ablegen)
    bool ksJuggernautWaffe(const Eingabe& e);          // true = der Anzug führt die Waffe (wechsle/bedieneWaffe entfällt)
    float ksJuggernautSchaden(float schaden);          // eingehender Schaden -> was nach Anzug/Bonus-Panzerung übrig ist
    float ksJuggernautTempoFaktor() const;             // Lauftempo × Faktor
    bool ksJuggernautClientVorhersage(const Eingabe& e); // Koop-Client: true = Minigun lokal vorhergesagt

    // --- game_ping.cpp (Track C: Ping-System & Downed-Pistole) ---
    void bedienePing(const Eingabe& e);
    void bewegePings();
    void aktiviereBodenPistole();
    void beendeBodenPistole();
    bool istBodenHandlungsfaehig() const;

    Karte karte_;
    std::shared_ptr<const Werte> werte_;
    Loadout loadout_;
    std::array<WaffenWerte, MAX_WAFFEN_PLAETZE> waffen_; // Primär-, Sekundär- und (mit Waffenmeister) Spezialwaffe
    PerkWirkung perk_;                  // was die Perks des Loadouts bewirken (M4b)
    WaffenWerte waffe_;                 // die Waffe in der Hand (Kopie aus waffen_)
    Physik physik_;
    Zufall zufall_;
    SpielZustand z_;
    std::vector<SoldatIntern> soldaten_;
    std::vector<Ereignis> ereignisse_;
    std::vector<FortschrittsEreignis> fortschritt_; // M4b
    SchadenQuelle quelle_;                          // M4b: wer gerade Schaden anrichtet

    // Spieler
    std::uint32_t tastenVorher_ = 0;
    float sprungPuffer_ = 0.0f;   // kurz gemerkter Tastendruck
    float luftZeit_ = 0.0f;       // Zeit seit dem letzten Bodenkontakt
    float rutschPause_ = 0.0f;
    Vec3 rutschRichtung_;
    float kletterSperre_ = 0.0f;
    Vec3 kletterVon_, kletterNach_;
    float kletterZeit_ = 0.0f, kletterDauer_ = 0.0f;
    bool kletterGeduckt_ = false;
    float schrittStrecke_ = 0.0f;
    float ohneTreffer_ = 0.0f;
    bool sprintet_ = false;
    float gierVorher_ = 0.0f, neigungVorher_ = 0.0f;
    bool unverwundbar_ = false;
    bool gegnerStehen_ = false;
    bool schadenszahlenAn_ = false; // nur Tests: Gegner bleiben stehen (setzeGegnerStehen)

    // Waffe
    float schussUhr_ = 0.0f;
    float nachladeRest_ = 0.0f;
    int schussImFeuerstoss_ = 0;
    float feuerRuhe_ = 10.0f;     // Zeit seit dem letzten Schuss
    float rueckZielGier_ = 0.0f, rueckZielNeigung_ = 0.0f;
    int schussWunsch_ = 0;           // noch fällige Schüsse (Einzelfeuer, Feuerstoß)
    float nachladeDauer_ = 1.0f;     // Dauer des laufenden Nachladens
    bool nachladeUnterlauf_ = false; // das laufende Nachladen gilt der Unterlauf-Waffe
    int nachladeZaehler_ = 0;        // für das Doppelmagazin
    float unterlaufUhr_ = 0.0f;      // Wartezeit bis zum nächsten Schuss der Unterlauf-Waffe
    // M4 (erweitert auf MAX_WAFFEN_PLAETZE für 3. Waffenplatz)
    std::array<int, MAX_WAFFEN_PLAETZE> nachladeZaehlerPlatz_{}; // Doppelmagazin: Zähler pro Platz
    int wechselZiel_ = -1;           // Waffenwechsel läuft zu diesem Platz (-1 = kein Wechsel)
    float wechselZeit_ = 0.0f, wechselDauer_ = 0.0f;
    bool wechselGetauscht_ = false;  // die neue Waffe ist schon in der Hand
    int patronenGeladen_ = 0;        // Schrotflinte: so viele Patronen im laufenden Nachladen
    float pumpUhr_ = -1.0f;          // Schrotflinte: Zeit seit dem Schuss, solange gepumpt wird
    bool pumpGemeldet_ = false;
    bool trefferImSchuss_ = false;   // ein Schuss zählt in der Treffsicherheit höchstens einmal
    // Sniper-Einschub: Wackeln im Visier
    float wackelZeit_ = 0.0f;        // läuft, solange eine wackelnde Waffe in der Hand ist (feste Schwingungen)
    float wackelStaerke_ = 0.0f;     // aktuelle Stärke des Wackelns (Bogenmaß), folgt weich dem Ziel

    // Ausrüstung (M3)
    float messerZeit_ = -1.0f;       // läuft ein Stich? (< 0 = nein)
    int messerZiel_ = -1;
    bool messerGetroffen_ = false;
    Vec3 ausfallTempo_;              // Ausfallschritt zum Gegner hin
    float ausruestungSperre_ = 0.0f; // kurz nach Messer oder Wurf: Waffe noch nicht bereit
    float empSchockRest_ = 0.0f;     // Techniker-EMP: Restzeit der Sprint-/Rutsch-Sperre & Verlangsamung
    std::vector<int> fassKoerper_;   // Nummern der Fässer bei der Physik (0 = keins)

    // Gegner und Wellen (M3)
    Navigation nav_;
    Navigation navVex_; // Eigene Groß-Lauffläche für Kommandant VEX (hält Abstand zu Wänden & meidet Gebäude)
    std::vector<Deckung> deckungen_;
    std::vector<Vec3> sniperHoehen_; // begehbare erhöhte Aussichtspunkte außerhalb von Gebäuden (Container, Brücke, Rampe)
    std::vector<Geraeusch> geraeusche_;
    std::vector<GegnerTyp> warteschlange_; // Gegner dieser Welle, die noch erscheinen
    float erscheinUhr_ = 0.0f;
    float ohneKontakt_ = 0.0f;       // so lange hat kein Gegner den Spieler gesehen
    float gegnerGranatUhr_ = 0.0f;   // Zeit seit der letzten Gegnergranate
    bool wellenPausiert_ = false;    // Sandkasten: Wellen-Fortschritt angehalten

    // Serien und Medaillen (M5a + Ausbau 30.11.2026)
    float seitKill_ = 1000.0f;       // Sekunden seit dem letzten Kill (für Serien)
    int kopfSerie_ = 0;              // Kopfschuss-Kills hintereinander (Kopfjäger)
    float zielZeit_ = 0.0f;          // Sekunden im Visier (Blitzschuss)
    float seitWaffenwechsel_ = 99.0f;// Sekunden seit dem letzten Waffenwechsel (Schnellzieher)
    float seitKlettern_ = 99.0f;     // Sekunden seit dem letzten Klettern (Parkour)
    float seitFeuerKill_ = 99.0f;    // Sekunden seit dem letzten Feuer-Kill (Feuerteufel)
    int feuerKillSerie_ = 0;         // Feuer-Kills in kurzer Folge
    bool welleSchadenGenommen_ = false; // in dieser Welle Schaden an HP/Panzerung erlitten (Unantastbar)
    int stromausfallKills_ = 0;      // Kills während Stromausfall in dieser Welle (Nachtjäger)
    bool kugelDurchWand_ = false;    // die Kugel, die gerade trifft, hat eine Wand durchschlagen
    bool stichLautlos_ = false;      // der laufende Messerstich kommt von hinten, unentdeckt
    bool explosionDirekt_ = false;   // M32 GL: direkter Treffer auf einen Gegner (für Tarnmuster)
    bool trefferWarVoll_ = false;    // Ziel hatte vor diesem Treffer volle Gesundheit (Ein-Schuss-Wunder)
    bool schussUnterlauf_ = false;   // laufender Treffer stammt aus Unterlauf-Waffe (Unterlauf-Ass)

    // --- Koop-Einschub ---
    bool koopAktiv_ = false;
    bool rundeVonHandBeenden_ = false; // Koop-Betrieb: „Runde beenden“ wurde verlangt, gilt im nächsten Takt
    bool ohneLeichenPhysik_ = false; // Server spart sich Ragdoll-Physik (Clients rechnen sie lokal)
    int aktiverSpieler_ = 0;
    std::uint32_t koopTakt_ = 0;
    std::array<SpielerSlot, MAX_KOOP_SPIELER> slots_{};
    static constexpr std::size_t LAG_VERLAUF_GROESSE = 64; // ~1,06 s bei 60 Hz
    std::array<GegnerVerlaufEintrag, LAG_VERLAUF_GROESSE> gegnerVerlauf_{};
    bool lagMitspielerAktiv_ = false;
    std::array<Figur, MAX_KOOP_SPIELER> lagMitspielerFiguren_{};
    std::array<bool, MAX_KOOP_SPIELER> lagMitspielerZielbar_{};

    // --- Mega-Update (v9): per-Spieler & Welt-Hilfsvariablen ---
    float pingSperre_ = 0.0f;
    float doppelGUhr_ = 0.0f;
    int waffeVorBoden_ = 0;
    bool downedErsatzPistoleAktiv_ = false;
    WaffenWerte gesicherteSekundaerWaffe_;
    WaffenZustand gesicherterSekundaerZustand_;
    bool leihwaffeAktiv_ = false;
    int leihwaffePlatz_ = 0;
    WaffenWerte gesicherteLeihWaffe_;
    WaffenZustand gesicherterLeihZustand_;
    WaffenKlasse gesicherteLeihKlasse_ = WaffenKlasse::Sturmgewehr;
    Bau gesicherterLeihBau_;
    bool hatLeihZielBau_ = false;
    WaffenKlasse leihZielKlasse_ = WaffenKlasse::Sturmgewehr;
    Bau gesicherterLeihZielBau_;
    float leihwaffeLeerUhr_ = 0.0f;
    int leihwaffeWelle_ = 0;
    float auftragWarteUhr_ = 0.0f;
    bool auftragFuerWelleGestartet_ = false;
    SpezialWelle letzteSpezialWelle_ = SpezialWelle::Keine;
    bool ePlattenSperre_ = false;
    float sprintSchussPuffer_ = 0.0f;
    bool atemWunsch_ = false;
    bool messerWechselHand_ = false;
    float flammenFeldSperre_ = 0.0f;
    // --- Grundgerüst 29.11.2026: interner Zustand je Feature-Gruppe ---
    // je Spieler (im Koop mit dem Spieler-Kontext aus SpielerSlot geladen/gespeichert)
    FeldNeuSpielerIntern feldNeuSpieler_;
    KsLuftschlagSpielerIntern ksLuftschlagSpieler_;
    KsGeschuetzSpielerIntern ksGeschuetzSpieler_;
    KsJuggernautSpielerIntern ksJuggernautSpieler_;
    // einmal je Spiel
    FeldNeuWeltIntern feldNeuWelt_;
    KsLuftschlagWeltIntern ksLuftschlagWelt_;
    KsGeschuetzWeltIntern ksGeschuetzWelt_;
    // --- Boss-Offensive Phase 1: Sentry-Interna & stabile ID-Vergabe ---
    std::vector<SentryIntern> sentryIntern_;
    std::uint16_t naechsteSentryId_ = 1;
    // --- Phase 2: Kommandant VEX Interna ---
    int spawneVexFuerBossWelle(int nummer, Vec3 ort);
    VexIntern vexIntern_{};
    bool vexSchildUmgehen_ = false;
    bool bossFinaleAusstehend_ = false;
    bool bossAnkuendigungAktiv_ = false;
    float bossAnkuendigungRest_ = 0.0f;
    Vec3 bossLandeOrt_{};
};

} // namespace milly
