@echo off
rem Startet Milly im Koop-Multiplayer (bis zu 4 Spieler im Wellen-Modus).
rem Oeffnet das Verbindungsfenster (Server-IP, Port 27015, dein Spielername).
chcp 65001 >nul
cd /d "%~dp0..\.."
if not exist "build\release\bin\milly.exe" (
  echo Das Spiel ist noch nicht gebaut. Es wird jetzt gebaut, das dauert ein paar Minuten ...
  call "tools\build.bat" release
  if errorlevel 1 ( pause & exit /b 1 )
)
build\release\bin\milly.exe --coop --fullscreen --output output\koop
if errorlevel 2 (
  echo.
  echo Das Spiel konnte nicht starten. Die Meldung steht oben.
  pause
)
