@echo off
rem Baut den Spielkern unter Linux (im Docker-Container) und laesst dort seine Tests laufen.
rem Voraussetzung: Docker Desktop laeuft.
rem Der Quelltext wird nur lesend eingebunden; gebaut wird in einem eigenen Docker-Speicher.
setlocal
cd /d "%~dp0.."

docker info >nul 2>&1
if errorlevel 1 (
  if exist "%ProgramFiles%\Docker\Docker\Docker Desktop.exe" (
    echo Docker laeuft nicht - starte Docker Desktop und warte ...
    start "" "%ProgramFiles%\Docker\Docker\Docker Desktop.exe"
    powershell -NoProfile -Command "$ok = $false; for ($i = 0; $i -lt 45; $i++) { docker info *> $null; if ($LASTEXITCODE -eq 0) { $ok = $true; break }; Start-Sleep -Seconds 2 }; if (-not $ok) { exit 1 }"
  )
)
docker info >nul 2>&1
if errorlevel 1 (
  echo FEHLER: Docker laeuft nicht. Bitte Docker Desktop starten.
  exit /b 2
)

echo === Bau-Umgebung vorbereiten (Debian 12) ===
docker build -q -t milly-linux "%~dp0linux"
if errorlevel 1 ( echo FEHLER: Die Bau-Umgebung konnte nicht erstellt werden. & exit /b 1 )

echo === Spielkern unter Linux bauen und testen ===
docker run --rm -v "%CD%:/src:ro" -v milly-linux-build:/build milly-linux sh -c "gcc --version | head -1 && cmake -S /src -B /build -G Ninja -DCMAKE_BUILD_TYPE=Release -DMILLY_CORE_ONLY=ON >/build/cmake.log 2>&1 || { cat /build/cmake.log; exit 1; }; cmake --build /bau && /build/bin/milly_tests"
if errorlevel 1 ( echo. & echo Linux: FEHLER, siehe oben & exit /b 1 )

echo.
echo Linux: Spielkern gebaut, alle Tests bestanden
exit /b 0
