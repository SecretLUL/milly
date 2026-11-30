@echo off
rem Startet die graue Testmap aus M1: Bewegung, Waffe, einfache Soldaten,
rem mit der zuletzt in der Werkbank gebauten Waffe (M2). Das richtige Spiel
rem (Wellen-Modus, M3) startet "Spiel starten.bat".
rem Steuerung: WASD laufen, Umschalt sprinten, Leertaste springen und klettern,
rem Strg ducken (im Sprint: rutschen), Linksklick feuern, Rechtsklick zielen,
rem R nachladen, F1 Einstellungen, F3 Debug-Anzeige, F12 Screenshot, Esc Ende.
rem B Werkbank (Attachments; von dort geht es auch in den Schiessstand),
rem V Feuermodus (mit Feuermodus-Umbau), X Unterlauf-Waffe.
rem
rem Werte feintunen: Dateien im Ordner "werte" aendern und speichern,
rem das Spiel uebernimmt sie sofort.
rem Deine Eingaben werden mitgeschnitten (ergebnisse\testmap\aufnahme.txt).
chcp 65001 >nul
cd /d "%~dp0..\.."
if not exist "build\release\bin\milly.exe" (
  echo Das Spiel ist noch nicht gebaut. Es wird jetzt gebaut, das dauert ein paar Minuten ...
  call "werkzeuge\bauen.bat" release
  if errorlevel 1 ( pause & exit /b 1 )
)
build\release\bin\milly.exe --szene spiel --vollbild --aufnehmen --ausgabe ergebnisse\testmap
if errorlevel 2 (
  echo.
  echo Das Spiel konnte nicht starten. Die Meldung steht oben.
)
echo.
echo Screenshots (F12), Aufnahme und Protokoll liegen in: ergebnisse\testmap
pause
