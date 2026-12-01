@echo off
rem Builds Milly with AddressSanitizer and runs milly_tests + a short hidden run.
setlocal
cd /d "%~dp0.."

call tools\build.bat asan
if errorlevel 1 exit /b 1

echo.
echo === Core tests (ASan) ===
build\asan\bin\milly_tests.exe --no-color
if errorlevel 1 exit /b 1

echo.
echo === Short hidden run (ASan) ===
build\asan\bin\milly.exe --hidden --fast --mute --sandbox --scene game --build primary=assault_rifle --screenshot-tick 120 --end-tick 125 --output output\asan_check
if errorlevel 1 exit /b 1

echo.
echo === ASan check passed ===
