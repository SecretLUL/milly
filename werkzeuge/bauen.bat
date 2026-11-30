@echo off
rem ---------------------------------------------------------------------------
rem  Baut Milly. Laedt die Compiler-Umgebung selbst (cl.exe ist nicht im PATH).
rem
rem    werkzeuge\bauen.bat                 Spiel (Release) + Linux-Server & NAS (0 Tests; NAS nur auf main, mit SSH-Zugang und passendem Protokoll)
rem    werkzeuge\bauen.bat release         dasselbe (optional --ohne-nas, --ohne-linux oder --erzwinge-nas)
rem    werkzeuge\bauen.bat linux           nur Linux-Bau & Linux-Tests (Docker, Debian 12)
rem    werkzeuge\bauen.bat debug           Version zur Fehlersuche (nur Windows)
rem    werkzeuge\bauen.bat asan            Version mit Fehlerpruef-Werkzeug AddressSanitizer
rem    werkzeuge\bauen.bat kern            nur Spielkern und Tests (ohne Grafik und Sound)
rem
rem  Es entstehen zwei Programme aus denselben Quellen (M5d, Schritt 17.4):
rem    build\<art>\bin\milly.exe      mit Konsole, fuer Tests und Werkzeuge
rem    build\<art>\start\Milly.exe    ohne Konsole, die Startdatei. Die schnelle Version wird
rem                                   nach dem Bauen in den Projektordner kopiert (Milly.exe).
rem ---------------------------------------------------------------------------
setlocal
cd /d "%~dp0.."

set "ART=%~1"
set "OHNE_LINUX=0"
set "OHNE_NAS=0"
set "ERZWINGE_NAS=0"
if /i "%ART%"=="--ohne-linux" ( set "ART=release" & set "OHNE_LINUX=1" & set "OHNE_NAS=1" )
if /i "%ART%"=="--ohne-nas"   ( set "ART=release" & set "OHNE_NAS=1" )
if /i "%ART%"=="--erzwinge-nas" ( set "ART=release" & set "ERZWINGE_NAS=1" )
if "%ART%"=="" set "ART=release"
for %%A in (%2 %3 %4 %5) do (
  if /i "%%~A"=="--ohne-linux" ( set "OHNE_LINUX=1" & set "OHNE_NAS=1" )
  if /i "%%~A"=="--ohne-nas"   set "OHNE_NAS=1"
  if /i "%%~A"=="--erzwinge-nas" set "ERZWINGE_NAS=1"
)

if /i "%ART%"=="linux" (
  call "%~dp0linux_pruefen.bat"
  exit /b %errorlevel%
)

set "CMAKE_ART=Release"
set "ZUSATZ="
if /i "%ART%"=="release" goto art_ok
if /i "%ART%"=="debug" ( set "CMAKE_ART=Debug" & goto art_ok )
if /i "%ART%"=="asan"  ( set "CMAKE_ART=Debug" & set "ZUSATZ=-DMILLY_ASAN=ON" & goto art_ok )
if /i "%ART%"=="kern"  ( set "ZUSATZ=-DMILLY_NUR_KERN=ON" & goto art_ok )
echo Unbekannte Bau-Art "%ART%". Erlaubt: release, linux, debug, asan, kern (optional --ohne-nas, --ohne-linux)
exit /b 2
:art_ok

rem Visual Studio Build Tools finden und die Entwicklerumgebung laden.
set "VCVARS="
set "PATH=%PATH%;%ProgramFiles(x86)%\Microsoft Visual Studio\Installer"
for /f "delims=" %%i in ('vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2^>nul') do set "VCVARS=%%i\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS set "VCVARS=%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if not exist "%VCVARS%" (
  echo FEHLER: Der C++-Compiler wurde nicht gefunden: "%VCVARS%"
  exit /b 1
)
call "%VCVARS%" >nul
if errorlevel 1 (
  echo FEHLER: Die Compiler-Umgebung konnte nicht geladen werden.
  exit /b 1
)

set "BAU_ORDNER=build\%ART%"
rem Laeuft das Spiel aus diesem Bau-Ordner, laesst Windows die Spieldatei nicht ersetzen: Dann wird das
rem Spiel nicht neu gebaut. Das soll nicht unbemerkt bleiben (Ammar, 22.11.2026).
set "SPIEL_LAEUFT=0"
if /i not "%ART%"=="kern" (
  rem Windows unterscheidet bei Prozessnamen Gross- und Kleinschreibung nicht: "milly" findet auch Milly.exe.
  powershell -NoProfile -Command "$hier = (Get-Location).Path; if (Get-Process milly -ErrorAction SilentlyContinue | Where-Object { $_.Path -like '*\build\%ART%\bin\milly.exe' -or $_.Path -like '*\build\%ART%\start\Milly.exe' -or ('%ART%' -eq 'release' -and $_.Path -eq (Join-Path $hier 'Milly.exe')) }) { exit 1 } else { exit 0 }"
  if errorlevel 1 set "SPIEL_LAEUFT=1"
)
if "%SPIEL_LAEUFT%"=="1" (
  echo.
  echo WARNUNG: Das Spiel laeuft gerade ^(Milly.exe oder milly.exe aus %BAU_ORDNER%^).
  echo          Windows laesst die Spieldatei dann nicht ersetzen: Das Spiel wird NICHT neu gebaut.
  echo          Bitte das Spiel schliessen und noch einmal bauen.
  echo.
)
cmake -S . -B "%BAU_ORDNER%" -G Ninja -DCMAKE_BUILD_TYPE=%CMAKE_ART% %ZUSATZ%
rem Jeder Fehlercode ausser 0 ist ein Fehler. (`if errorlevel 1` sieht negative Codes nicht: So meldete das
rem Skript bis zum 22.11.2026 "Fertig gebaut", obwohl das Spiel nicht neu gebaut werden konnte.)
if %errorlevel% neq 0 ( echo FEHLER: Vorbereitung fehlgeschlagen. & exit /b 1 )
cmake --build "%BAU_ORDNER%"
if %errorlevel% neq 0 ( echo FEHLER: Bauen fehlgeschlagen. & exit /b 1 )

if "%SPIEL_LAEUFT%"=="1" (
  echo.
  echo NICHT FERTIG: Das Spiel lief waehrend des Bauens und wurde nicht neu gebaut.
  echo              Bitte das Spiel schliessen und noch einmal bauen.
  exit /b 3
)
rem Die Startdatei des Spielers: die schnelle Version in den Projektordner legen.
if /i "%ART%"=="release" if exist "%BAU_ORDNER%\start\Milly.exe" (
  copy /y "%BAU_ORDNER%\start\Milly.exe" "Milly.exe" >nul
  if errorlevel 1 (
    echo.
    echo NICHT FERTIG: Milly.exe im Projektordner konnte nicht ersetzt werden ^(laeuft das Spiel noch?^).
    exit /b 3
  )
)
echo.
echo Fertig gebaut: %BAU_ORDNER%\bin
if /i "%ART%"=="release" echo Startdatei:    Milly.exe

rem Ammar, 27.11.2026: Bei Release nur Linux-Server bauen & aufs NAS spielen (ohne Kern-Tests;
rem schnelle Release-Smoke-Tests laufen in release.bat, volle Windows- & Linux-Kern-Tests in
rem werkzeuge\pruefungen.ps1 bzw. release.bat --volle-tests).
rem Schutz fuer Mitentwickler: NAS-Aufspielen laeuft nur, wenn lokale NAS-Konfig
rem (werkzeuge\nas_lokal.psd1) UND SSH-Schluessel (id_ed25519) vorhanden sind.
if /i not "%ART%"=="release" exit /b 0
if "%OHNE_LINUX%"=="1" exit /b 0
if "%OHNE_NAS%"=="1" exit /b 0

echo.
set "NAS_BEREIT=0"
if exist "%USERPROFILE%\.ssh\id_ed25519" if exist "%~dp0nas_lokal.psd1" (
  set "NAS_BEREIT=1"
)

if not "%NAS_BEREIT%"=="1" (
  echo Hinweis: Keine lokale NAS-Konfig ^(werkzeuge\nas_lokal.psd1^) / SSH-Schluessel gefunden - NAS-Aufspielen wird uebersprungen.
  exit /b 0
)

rem Schutz: Nicht von einem Feature-Branch versehentlich live aufs NAS spielen.
set "GIT_BRANCH="
for /f "delims=" %%B in ('git branch --show-current 2^>nul') do set "GIT_BRANCH=%%B"
if defined GIT_BRANCH if /i not "%GIT_BRANCH%"=="main" if not "%ERZWINGE_NAS%"=="1" (
  echo Hinweis: Aktueller Git-Branch ist "%GIT_BRANCH%" ^(nicht "main"^) - NAS-Aufspielen wird zum Schutz uebersprungen.
  echo          ^(Fuer bewusstes Aufspielen: werkzeuge\bauen.bat release --erzwinge-nas^)
  exit /b 0
)

rem Schutz gegen Aussperren von Freunden: nas_koop_server.ps1 prueft, ob sich NETZ_PROTOKOLL_VERSION
rem gegenueber dem aktuellen NAS-Update-Paket geaendert hat, und bricht mit Code 4 ab (statt Freunde auszusperren).
if "%ERZWINGE_NAS%"=="1" (
  powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0nas_koop_server.ps1" -OhneTests -ErzwingeProtokollWechsel
) else (
  powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0nas_koop_server.ps1" -OhneTests
)
set "NAS_CODE=%ERRORLEVEL%"
if "%NAS_CODE%"=="4" (
  echo.
  echo HINWEIS: Windows-Release ist fertig gebaut, aber das NAS-Aufspielen wurde zum Schutz der Freunde blockiert.
  echo          Bitte 'release.bat' ausfuehren ^(baut ^& signiert das passende Freunde-Paket mit^)
  echo          oder 'werkzeuge\bauen.bat release --ohne-nas' fuer reinen lokalen Bau nutzen.
  exit /b 4
)
if not "%NAS_CODE%"=="0" exit /b 1
exit /b 0
