@echo off
rem Spielt die Eingaben der letzten Probe wieder ab (wie ein Bot).
chcp 65001 >nul
cd /d "%~dp0..\.."
if not exist "output\probe\aufnahme.txt" (
  echo Es gibt noch keine Aufnahme. Starte zuerst "Start Trial.bat".
  pause
  exit /b 1
)
build\release\bin\milly.exe --abspielen output\probe\aufnahme.txt --fps-limit 330 --ausgabe output\abspielen
echo.
pause
