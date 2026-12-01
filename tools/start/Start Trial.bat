@echo off
rem Launches the minimal trial scene.
chcp 65001 >nul
cd /d "%~dp0..\.."
if not exist "build\release\bin\milly.exe" (
  echo Game is not built yet. Building now...
  call "tools\build.bat" release --no-linux
  if errorlevel 1 ( pause & exit /b 1 )
)
build\release\bin\milly.exe --scene trial --fps-limit 330 --record --output output\trial
echo.
echo Screenshots (F12), recording, and log are in: output\trial
pause
