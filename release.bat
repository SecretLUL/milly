@echo off
rem ---------------------------------------------------------------------------
rem  Baut, prueft, veroeffentlicht Milly (NAS + Update-Paket fuer Freunde)
rem  und pusht den Stand auf GitHub (origin/main).
rem
rem    release.bat                        Auswahl-Menue (Optionen ankreuzen, pruefen, mit J starten)
rem    release.bat --ohne-menue           schneller Release ohne Menue (Smoke-Tests + Linux-Server-Bau + NAS + Push)
rem    release.bat "Kurze Beschreibung"   schneller Release mit fester Commit-Nachricht (ohne Menue)
rem    release.bat --version v1.1.0       zusaetzlich oeffentliches GitHub-Release (Installer + Docker)
rem    release.bat --kein-bau             ohne Windows-Neubau (z. B. nur Werte)
rem    release.bat --ohne-push            nur NAS + Update-Paket, ohne Git-Push
rem    release.bat --volle-tests          alle Windows- & Linux-Kern-Tests vor dem Deploy ausfuehren
rem    release.bat --ohne-tests           auch die schnellen Windows-Smoke-Tests ueberspringen
rem    release.bat --hilfe                alle Optionen anzeigen
rem ---------------------------------------------------------------------------
setlocal
cd /d "%~dp0"

rem Ohne Argumente: Auswahl-Menue (startet danach selbst werkzeuge\release.ps1).
rem Mit Argumenten: wie bisher direkt, damit Skripte und Agenten unveraendert funktionieren.
if "%~1"=="" goto menue
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0werkzeuge\release.ps1" %*
set "CODE=%ERRORLEVEL%"
goto ende

:menue
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0werkzeuge\release_menue.ps1"
set "CODE=%ERRORLEVEL%"

:ende

rem Bei Doppelklick im Explorer das Fenster am Ende offen halten, damit man
rem das Ergebnis lesen kann. In einem normalen Terminal nicht blockieren.
echo %CMDCMDLINE% | find /i "/c" >nul
if not errorlevel 1 (
  if not "%MILLY_KEINE_PAUSE%"=="1" (
    echo.
    pause
  )
)

exit /b %CODE%
