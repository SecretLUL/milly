// Meldungen an den Spieler und Absturzbericht (M5d, Schritt 17.3).
//
// Es gibt zwei Programme aus denselben Quellen: `milly.exe` (mit Konsole, für Tests und Werkzeuge) und `Milly.exe`
// (ohne Konsole, die Startdatei des Spielers). Eine Fehlermeldung steht immer in der Konsole; nur `Milly.exe` zeigt
// sie zusätzlich als Fenster. So bleibt kein automatischer Test an einem Fenster hängen, das niemand wegklickt.
#pragma once

#include <string>

namespace milly {

// Von `Milly.exe` beim Start gesetzt: Meldungen erscheinen als Fenster.
void setzeFensterProgramm(bool an);
bool istFensterProgramm();

// Das Spielfenster (raylib: GetWindowHandle). Vor einer Meldung wird es verkleinert, damit die Meldung nicht hinter
// einem Vollbild-Fenster liegt. nullptr = es gibt (noch) kein Fenster.
void setzeMeldungsFenster(void* fenster);
// Stellt unter Windows sicher, dass das Fenster nicht als „immer im Vordergrund“ (WS_EX_TOPMOST) kleben bleibt,
// damit Alt+Tab im randlosen Fenster und im Fenstermodus andere Fenster sauber nach vorn lässt.
void entferneImmerImVordergrund(void* fenster);

// Fehler, nach dem das Spiel nicht weitermachen kann: Text in die Konsole, in `Milly.exe` zusätzlich als Fenster.
// Der Text ist UTF-8 und darf mehrere Zeilen haben.
void meldeFehler(const std::string& text);
// Wie meldeFehler, mit printf-Format.
void meldeFehlerF(const char* format, ...);

// Absturzbericht: Stürzt das Programm ab, schreibt es `absturz_<Datum>_<Uhrzeit>.txt` (was, wo, die letzten Zeilen
// des Protokolls) und eine `.dmp`-Datei für die Fehlersuche in diesen Ordner. `Milly.exe` zeigt danach ein Fenster
// mit dem Pfad. Unter AddressSanitizer bleibt der Bericht aus (das Werkzeug meldet Abstürze selbst).
void richteAbsturzberichtEin(const std::string& ordner);
// Eine Zeile des Protokolls für den Absturzbericht merken (die letzten etwa 48.000 Zeichen bleiben).
void absturzNotiz(const char* zeile);
// Eine Zeile, die ganz oben im Bericht steht (z. B. die Version). Höchstens 200 Zeichen.
void absturzKopfzeile(const char* zeile);
// Für den Test: absichtlich abstürzen (Schreiben an Adresse 0).
[[noreturn]] void stuerzeAbsichtlichAb();

// Hilfen für den Freeze-Wächter (darstellung/diagnose_win.cpp):
bool istAbsturzBerichtAktiv();
std::size_t kopiereAbsturzNotizen(char* ziel, std::size_t groesse);

} // namespace milly
