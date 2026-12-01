@echo off
rem Startet die Technik-Probe: ein Wuerfel, Umsehen mit der Maus, Testton.
rem Deine Eingaben werden mitgeschnitten (output\probe\recording.txt) und
rem lassen sich danach mit "Play Last Recording.bat" wieder abspielen.
chcp 65001 >nul
cd /d "%~dp0..\.."
if not exist "build\release\bin\milly.exe" (
  echo Das Spiel ist noch nicht gebaut. Es wird jetzt gebaut, das dauert ein paar Minuten ...
  call "tools\build.bat" release
  if errorlevel 1 ( pause & exit /b 1 )
)
build\release\bin\milly.exe --scene probe --fps-limit 330 --record --output output\probe
echo.
echo Screenshots (F12), Aufnahme und Protokoll liegen in: output\probe
pause
