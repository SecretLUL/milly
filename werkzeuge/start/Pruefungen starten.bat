@echo off
rem Baut das Spiel und laesst alle automatischen Pruefungen laufen:
rem alle Windows- & Linux-Kern-Tests sowie der Nachweis "gleiche Aufnahme = gleicher Screenshot".
rem Das Ergebnis steht danach in ergebnisse\pruefungen\ergebnis.txt
chcp 65001 >nul
cd /d "%~dp0..\.."
call "werkzeuge\bauen.bat" release --ohne-linux --ohne-nas
if errorlevel 1 ( pause & exit /b 1 )
powershell -NoProfile -ExecutionPolicy Bypass -File "werkzeuge\pruefungen.ps1"
echo.
pause
