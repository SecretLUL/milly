@echo off
rem Replays inputs from the last shooting range recording.
chcp 65001 >nul
cd /d "%~dp0..\.."
if not exist "output\range\recording.txt" (
  echo No recording found yet. Run "Start Shooting Range.bat" first.
  pause
  exit /b 1
)
build\release\bin\milly.exe --replay output\range\recording.txt --fullscreen --fps-limit 330 --output output\range_replay
echo.
pause
