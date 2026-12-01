@echo off
rem Spielt die Eingaben der letzten Runde im Schiessstand wieder ab (wie ein Bot),
rem mit derselben Waffe und denselben Umbauten in der Werkbank.
rem Hinweis: Mit geaenderten Werte-Dateien laeuft die Aufnahme anders ab.
chcp 65001 >nul
cd /d "%~dp0..\.."
if not exist "output\range\recording.txt" (
  echo Es gibt noch keine Aufnahme. Starte zuerst "Start Shooting Range.bat".
  pause
  exit /b 1
)
build\release\bin\milly.exe --replay output\range\recording.txt --fullscreen --fps-limit 330 --output output\range_abspielen
echo.
pause
