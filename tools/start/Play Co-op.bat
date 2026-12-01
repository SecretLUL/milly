@echo off
rem Launches Milly in Co-op multiplayer mode.
chcp 65001 >nul
cd /d "%~dp0..\.."
if not exist "build\release\bin\milly.exe" (
  echo Game is not built yet. Building now...
  call "tools\build.bat" release --no-linux
  if errorlevel 1 ( pause & exit /b 1 )
)
build\release\bin\milly.exe --coop --fullscreen --output output\coop
if errorlevel 2 (
  echo.
  echo Failed to start the game. See message above.
  pause
)
