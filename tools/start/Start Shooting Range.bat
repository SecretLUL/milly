@echo off
rem Launches the Shooting Range.
chcp 65001 >nul
cd /d "%~dp0..\.."
if not exist "build\release\bin\milly.exe" (
  echo Game is not built yet. Building now...
  call "tools\build.bat" release --no-linux
  if errorlevel 1 ( pause & exit /b 1 )
)
build\release\bin\milly.exe --scene range --fullscreen --record --output output\range
if errorlevel 2 (
  echo.
  echo Failed to start the game. See message above.
)
echo.
echo Screenshots (F12), recording, and log are in: output\range
pause
