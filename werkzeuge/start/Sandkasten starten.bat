@echo off
rem Startet den Sandkasten: eine normale Wellen-Runde auf dem Industriegelaende mit ALLEN Waffen,
rem Teilen, Perks und Skins frei, zum Experimentieren und Feintunen. Hier wird nichts gespeichert:
rem kein Fortschritt (XP, Level, Aufgaben), und deine gespeicherten Loadouts in bauten.toml bleiben unberuehrt.
rem
rem Taste B oeffnet jederzeit die Werkbank. Taste F4 oeffnet das Sandkasten-Menue (Wellen einstellen,
rem Wellen stoppen, beliebige Gegner spawnen, Godmode, Munition & Platten auffuellen).
rem Werte feintunen: Dateien im Ordner "werte" aendern und speichern, das Spiel
rem uebernimmt sie sofort.
chcp 65001 >nul
cd /d "%~dp0..\.."
if not exist "build\release\bin\milly.exe" (
  echo Das Spiel ist noch nicht gebaut. Es wird jetzt gebaut, das dauert ein paar Minuten ...
  call "werkzeuge\bauen.bat" release
  if errorlevel 1 ( pause & exit /b 1 )
)
build\release\bin\milly.exe --szene wellen --sandkasten --vollbild --aufnehmen --ausgabe ergebnisse\sandkasten
if errorlevel 2 (
  echo.
  echo Das Spiel konnte nicht starten. Die Meldung steht oben.
)
echo.
echo Screenshots (F12), Aufnahme und Protokoll liegen in: ergebnisse\sandkasten
pause
