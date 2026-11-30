// Selbst-Updater beim Start (M5d, Schritt 17): fragt den Server des Pakets, lädt bei Bedarf, zeigt den Verlauf
// im Fenster und spielt das Update ein. Die Regeln (Signatur, Prüfsummen, Wartebereich) stehen in core/update.h.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace milly {

struct UpdateStartErgebnis {
    bool neustart = false;              // ein Update ist eingespielt: Das Programm muss jetzt neu starten
    std::vector<std::string> protokoll; // Zeilen fürs Protokoll
};

// Nur in einem Paket (paket\manifest.txt) tut das etwas; im Projektordner des Entwicklers nie.
// sichtbar: den Verlauf ins Fenster zeichnen (false bei verstecktem Fenster). fehlerSekunden: so lange bleibt eine
// Fehlermeldung stehen, bevor das Spiel mit der bisherigen Version startet.
UpdateStartErgebnis pruefeUpdateBeimStart(int schriftKandidat, int akzent, bool sichtbar, double fehlerSekunden = 5.0);

// Nach einem eingespielten Update: beiseitegelegte alte Dateien wegräumen (paket\alt).
void raeumeNachUpdateAuf();

// Text für die Versions-Zeile im Hauptmenü („Stand 24.11.2026 15:30“), leer außerhalb eines Pakets.
std::string paketVersionText();

// Startet dieses Programm noch einmal mit denselben Startoptionen plus `zusatz` (z. B. "--nach-update").
// Bei leerem `zusatz` wird ein evtl. altes "--nach-update" entfernt, damit der Selbst-Updater beim Neustart läuft.
bool starteProgrammNeu(const char* zusatz);

// --- Single-Instance-Schutz (Windows-Mutex auf normiertem Programmordner) ----------------------------
// Wartet bei einem Selbst-Neustart auf das vollständige Ende der Vorgänger-PID, bevor Mutex und Dateien angefasst werden.
void warteAufElternProzess(std::uint32_t pid, int maxWarteMs = 10000);
// Verhindert zwei gleichzeitige Milly-Instanzen aus demselben Ordner (z. B. beim Selbst-Update), ohne Tests
// in anderen Ordnern zu blockieren. Bei `warteAufVorgaenger` wird bis zu ~6 s gewartet, bis die alte Instanz beendet ist.
bool sperreSpielInstanz(bool warteAufVorgaenger);
void gibSpielInstanzFrei();
// Zeigt dem Spieler eine klare Warnmeldung (in Milly.exe als Windows-MessageBox, sonst Konsole).
void meldeHinweisFenster(const std::string& titel, const std::string& text);

// --- Hintergrund-Update-Prüfung & In-Menü-Download im laufenden Spiel --------------------------------
struct HintergrundUpdateStatus {
    bool istPaket = false;
    bool verfuegbar = false;
    bool prueftGerade = false;
    bool laedtGerade = false;
    bool bereitZumNeustart = false; // Update vollständig in paket\neu\fertig.txt -> Neustart wendet sofort an
    bool hatGeprueft = false;
    bool letztePruefungOk = false;
    std::uint64_t standLokal = 0;
    std::uint64_t standNeu = 0;
    std::string versionNeu;
    std::uint64_t geladenBytes = 0;
    std::uint64_t gesamtBytes = 0;
    std::string fehler;
    bool protokollFehler = false;
};

// Nicht-blockierende Prüfung alle ~30 s (10 s bei Fehler) per leichtgewichtiger UDP-UpdateInfoAnfrage
// (nur in einem Paket mit paket\manifest.txt, nur wenn `pruefenErlaubt` true ist — z. B. im Hauptmenü,
// in der Lobby, nach der Runde).
void aktualisiereHintergrundUpdate(bool pruefenErlaubt);
// Löst eine sofortige Hintergrund-Prüfung aus (z. B. manueller Knopf, Rückkehr ins Hauptmenü, Fokus, Koop öffnen).
// `sofort = false` respektiert eine kurze Anti-Spam-Sperre (~5 s).
void fordereUpdatePruefungAn(bool sofort = true);
// Markiert sofort ein erforderliches Update (z. B. wenn der Server wegen Protokoll-Version ablehnt)
// und fragt sofort den neuen Stand nach.
void meldeUpdateErforderlich(bool protokollFehler = true);
// Wertet Zusatz-Metadaten aus der HTTPS-Konto-API (/api/profil, /api/raeume, /api/ticket) aus.
void meldeUpdateStandVomServer(unsigned serverProtokoll, std::uint64_t serverStand, const std::string& serverVersion);
// Lädt und prüft das Update direkt aus dem laufenden Menü in paket\neu\ (mit Fortschritt) und startet danach sauber neu.
void starteInMenueUpdateDownload();
void brecheInMenueUpdateDownloadAb();
HintergrundUpdateStatus hintergrundUpdateStatus();
void fordereUpdateNeustartAn();
bool nehmeUpdateNeustartWunsch();
void beendeHintergrundUpdate();

// --- Werkzeuge zum Veröffentlichen (nur auf Ammars PC) ---------------------------------------------
// Erzeugt ein Schlüsselpaar: der geheime Teil in geheimDatei (wird nie überschrieben), der öffentliche als
// Kopfdatei für das Spiel. Rückgabe wie ein Programm (0 = gut).
int werkzeugSchluesselErzeugen(const std::string& geheimDatei, const std::string& kopfDatei);
// Macht aus einem Spielordner ein Paket: Liste schreiben (paket\manifest.txt) und unterschreiben (manifest.sig).
int werkzeugPaketUnterschreiben(const std::string& ordner, const std::string& geheimDatei, unsigned long long stand,
                                const std::string& version);

} // namespace milly
