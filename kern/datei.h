// Datei-Helfer für den Kern (Refactoring Phase 3, 29.11.2026).
#pragma once

#include <string>
#include <system_error>

namespace milly {

// Was beim atomaren Schreiben schiefging (Keiner = alles gut).
enum class AtomarFehler { Keiner, Anlegen, Schreiben, Ersetzen };

// Schreibt `inhalt` erst in `pfad + endung` und ersetzt dann die Zieldatei. So bleibt nie eine halb geschriebene
// Datei zurück. Unter Windows wird ein vorhandenes Ziel vorher gelöscht, falls Umbenennen allein scheitert.
// Die Fehlermeldung baut jeder Aufrufer selbst (z. B. ohne Server-Pfade für Antworten an fremde Clients);
// `ec` liefert bei AtomarFehler::Ersetzen den Grund.
AtomarFehler schreibeDateiAtomar(const std::string& pfad, const std::string& inhalt, const char* endung,
                                 std::error_code* ec = nullptr);

} // namespace milly
