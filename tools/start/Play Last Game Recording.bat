@echo off
rem Spielt die Eingaben der letzten Spielrunde wieder ab (wie ein Bot).
rem Hinweis: Mit geaenderten Werte-Dateien laeuft die Aufnahme anders ab.
chcp 65001 >nul
cd /d "%~dp0..\.."
if not exist "output\spiel\aufnahme.txt" (
  echo Es gibt noch keine Aufnahme. Starte zuerst "Start Game.bat".
  pause
  exit /b 1
)
build\release\bin\milly.exe --abspielen output\spiel\aufnahme.txt --vollbild --fps-limit 330 --ausgabe output\spiel_abspielen
echo.
pause
