@echo off
rem Startet das Spiel: Wellen-Modus auf dem Industriegelaende (M3), mit der
rem zuletzt in der Werkbank gebauten Waffe. Vor Welle 1 hast du 20 Sekunden
rem Vorbereitung (dann geht auch die Werkbank, Taste B).
rem Steuerung: WASD laufen, Umschalt sprinten, Leertaste springen und klettern,
rem Strg ducken (im Sprint: rutschen), Linksklick feuern, Rechtsklick zielen,
rem R nachladen, F1 Einstellungen, F3 Debug-Anzeige, F12 Screenshot, Esc Ende.
rem B Werkbank (nur vor Welle 1 und nach der Runde; von dort geht es auch in
rem den Schiessstand und auf die Testmap), V Feuermodus (mit Feuermodus-Umbau),
rem X Unterlauf-Waffe. Neu in M3: E Panzerplatte einsetzen, F Messer,
rem G Splittergranate, Q Blend- oder Rauchgranate (halten: Zuender laeuft,
rem loslassen: werfen).
rem
rem Werte feintunen: Dateien im Ordner "werte" aendern und speichern,
rem das Spiel uebernimmt sie sofort.
rem Deine Eingaben werden mitgeschnitten (ergebnisse\spiel\aufnahme.txt).
rem M4b: Dein Fortschritt (Level, freigeschaltete Teile, Tarnmuster, Aufgaben) steht in
rem spielstand.toml und wird nach jeder Welle, am Rundenende und beim Beenden gespeichert.
chcp 65001 >nul
cd /d "%~dp0..\.."
if not exist "build\release\bin\milly.exe" (
  echo Das Spiel ist noch nicht gebaut. Es wird jetzt gebaut, das dauert ein paar Minuten ...
  call "werkzeuge\bauen.bat" release
  if errorlevel 1 ( pause & exit /b 1 )
)
build\release\bin\milly.exe --szene wellen --vollbild --aufnehmen --ausgabe ergebnisse\spiel
if errorlevel 2 (
  echo.
  echo Das Spiel konnte nicht starten. Die Meldung steht oben.
)
echo.
echo Screenshots (F12), Aufnahme und Protokoll liegen in: ergebnisse\spiel
pause
