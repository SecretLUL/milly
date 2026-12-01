@echo off
rem Builds Milly and runs all automated checks (Windows & Linux core tests + determinism checks).
chcp 65001 >nul
cd /d "%~dp0..\.."
call "tools\build.bat" release --no-linux --no-nas
if errorlevel 1 ( pause & exit /b 1 )
powershell -NoProfile -ExecutionPolicy Bypass -File "tools\checks.ps1"
echo.
pause
