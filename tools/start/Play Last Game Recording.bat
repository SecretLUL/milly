@echo off
rem Replays inputs from the last game recording.
chcp 65001 >nul
cd /d "%~dp0..\.."
if not exist "output\game\recording.txt" (
  echo No recording found yet. Run "Start Game.bat" first.
  pause
  exit /b 1
)
build\release\bin\milly.exe --replay output\game\recording.txt --fullscreen --fps-limit 330 --output output\game_replay
echo.
pause
