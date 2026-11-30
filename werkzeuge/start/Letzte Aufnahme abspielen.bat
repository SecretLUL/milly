@echo off
rem Spielt die Eingaben der letzten Probe wieder ab (wie ein Bot).
chcp 65001 >nul
cd /d "%~dp0..\.."
if not exist "ergebnisse\probe\aufnahme.txt" (
  echo Es gibt noch keine Aufnahme. Starte zuerst "Probe starten.bat".
  pause
  exit /b 1
)
build\release\bin\milly.exe --abspielen ergebnisse\probe\aufnahme.txt --fps-limit 330 --ausgabe ergebnisse\abspielen
echo.
pause
