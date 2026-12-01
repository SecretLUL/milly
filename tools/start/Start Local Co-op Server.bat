@echo off
rem Startet den Milly Koop-Server lokal auf diesem PC (UDP-Port 27015).
rem Fuer den Modus "Alles frei" einfach --unlock-all als Argument uebergeben.
chcp 65001 >nul
cd /d "%~dp0..\.."
if not exist "build\release\bin\milly_server.exe" (
  echo Der Server ist noch nicht gebaut. Er wird jetzt gebaut ...
  call "tools\build.bat" release
  if errorlevel 1 ( pause & exit /b 1 )
)
build\release\bin\milly_server.exe --coop --port 27015 --config werte %*
pause
