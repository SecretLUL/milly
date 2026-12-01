@echo off
rem Starts the Milly Co-op server locally on this PC (UDP port 27015).
chcp 65001 >nul
cd /d "%~dp0..\.."
if not exist "build\release\bin\milly_server.exe" (
  echo Server is not built yet. Building now...
  call "tools\build.bat" release --no-linux
  if errorlevel 1 ( pause & exit /b 1 )
)
build\release\bin\milly_server.exe --coop --port 27015 --config config %*
pause
