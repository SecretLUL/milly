// Gemeinsamer Einstieg der beiden Programme (M5d, Schritt 17.4):
//   milly.exe   mit Konsole, für Tests und Werkzeuge (build\<art>\bin)
//   Milly.exe   ohne Konsole, die Startdatei des Spielers (Projektordner bzw. Paket für Freunde)
#pragma once

// Führt das Programm mit diesen Startoptionen aus und liefert den Rückgabewert (0 = gut, 2 = konnte nicht starten).
int millyHaupt(int argc, char** argv);
