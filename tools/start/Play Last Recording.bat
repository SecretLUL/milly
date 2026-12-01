@echo off
rem Replays inputs from the last trial recording.
chcp 65001 >nul
cd /d "%~dp0..\.."
if not exist "output\trial\recording.txt" (
  echo No recording found yet. Run "Start Trial.bat" first.
  pause
  exit /b 1
)
build\release\bin\milly.exe --replay output\trial\recording.txt --fps-limit 330 --output output\replay
echo.
pause
