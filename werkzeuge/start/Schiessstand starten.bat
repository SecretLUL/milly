@echo off
rem Startet den Schiessstand (M2): Attachments an der Werkbank anbauen und ausprobieren.
rem
rem Taste B oeffnet die Werkbank (das Spiel pausiert): Teile anbauen, Werte-Balken
rem vergleichen, Bauten speichern. Von dort geht es auch auf die Testmap mit Soldaten.
rem
rem Im Schiessstand, vom Start aus gesehen:
rem   rechts        Zielscheiben auf 10, 25, 50 und 100 m, ganz rechts die Wand fuer das Rueckstoss-Muster
rem   Mitte         Puppen auf 30 und 60 m (Reichweite)
rem   links         gruene Auflage fuers Zweibein, ungepanzerte (orange) und gepanzerte (blau) Puppe,
rem                 duenne und dicke Wand mit Puppe dahinter (Durchschlag), hinten die Puppengruppe (Granatwerfer)
rem   gelbe Platten Standplaetze: von dort stimmen die Entfernungen genau
rem
rem Steuerung wie im Spiel, dazu: V Feuermodus (mit Feuermodus-Umbau), X Unterlauf-Waffe.
rem Werte feintunen: werte\attachments.toml aendern und speichern, das Spiel uebernimmt sie sofort.
rem Deine Eingaben werden mitgeschnitten (ergebnisse\schiessstand\aufnahme.txt).
chcp 65001 >nul
cd /d "%~dp0..\.."
if not exist "build\release\bin\milly.exe" (
  echo Das Spiel ist noch nicht gebaut. Es wird jetzt gebaut, das dauert ein paar Minuten ...
  call "werkzeuge\bauen.bat" release
  if errorlevel 1 ( pause & exit /b 1 )
)
build\release\bin\milly.exe --szene schiessstand --vollbild --aufnehmen --ausgabe ergebnisse\schiessstand
if errorlevel 2 (
  echo.
  echo Das Spiel konnte nicht starten. Die Meldung steht oben.
)
echo.
echo Screenshots (F12), Aufnahme und Protokoll liegen in: ergebnisse\schiessstand
pause
