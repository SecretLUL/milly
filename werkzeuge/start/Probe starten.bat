@echo off
rem Startet die Technik-Probe: ein Wuerfel, Umsehen mit der Maus, Testton.
rem Deine Eingaben werden mitgeschnitten (ergebnisse\probe\aufnahme.txt) und
rem lassen sich danach mit "Letzte Aufnahme abspielen.bat" wieder abspielen.
chcp 65001 >nul
cd /d "%~dp0..\.."
if not exist "build\release\bin\milly.exe" (
  echo Das Spiel ist noch nicht gebaut. Es wird jetzt gebaut, das dauert ein paar Minuten ...
  call "werkzeuge\bauen.bat" release
  if errorlevel 1 ( pause & exit /b 1 )
)
build\release\bin\milly.exe --szene probe --fps-limit 330 --aufnehmen --ausgabe ergebnisse\probe
echo.
echo Screenshots (F12), Aufnahme und Protokoll liegen in: ergebnisse\probe
pause
