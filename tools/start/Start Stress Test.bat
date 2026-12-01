@echo off
rem Runs the 60-second GPU/CPU stress test (50 figures, 2560x1440, 4x MSAA, 2048 shadows).
chcp 65001 >nul
cd /d "%~dp0..\.."
if not exist "build\release\bin\milly.exe" (
  echo Game is not built yet. Building now...
  call "tools\build.bat" release --no-linux
  if errorlevel 1 ( pause & exit /b 1 )
)
echo Starting 60-second stress test...
build\release\bin\milly.exe --scene stress --fullscreen --resolution 2560x1440 --msaa 4 --shadow 2048 --duration 60 --warmup 5 --benchmark --mute --screenshot-tick 180 --output output\stress_test
echo.
echo Screenshot and benchmark results are in: output\stress_test
pause
