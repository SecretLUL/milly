@echo off
rem Belastungstest nach PLAN.md, Abschnitt 11:
rem 50 Figuren aus je 15 Teilen, Schatten 2048, Kantenglaettung 4x,
rem Vollbild 2560x1440, Vsync und FPS-Limit aus, 60 Sekunden (5 davon Aufwaermen).
rem Bitte waehrenddessen nichts anderes am PC machen. Esc bricht ab.
chcp 65001 >nul
cd /d "%~dp0..\.."
if not exist "build\release\bin\milly.exe" (
  echo Das Spiel ist noch nicht gebaut. Es wird jetzt gebaut, das dauert ein paar Minuten ...
  call "tools\build.bat" release
  if errorlevel 1 ( pause & exit /b 1 )
)
echo Der Belastungstest startet jetzt und dauert etwa 60 Sekunden ...
build\release\bin\milly.exe --scene stress --fullscreen --resolution 2560x1440 --msaa 4 --shadow 2048 --duration 60 --warmup 5 --benchmark --mute --screenshot-tick 180 --output output\stressstest
echo.
echo Screenshot und Messwerte liegen in: output\stressstest
pause
