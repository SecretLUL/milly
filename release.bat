@echo off
rem ---------------------------------------------------------------------------
rem  Builds, tests, and publishes Milly (NAS + client update package)
rem  and pushes the current state to GitHub (origin/main).
rem
rem    release.bat                        Interactive menu (FAST / SAFE public release, or BUILD ONLY)
rem    release.bat --no-menu              Quick release without menu (smoke tests + Linux server + NAS + push)
rem    release.bat "Short description"    Quick release with fixed commit message (without menu)
rem    release.bat --version v1.3.0       Also create public GitHub release (installer + Docker)
rem    release.bat --no-build             Skip Windows rebuild (e.g. config changes only)
rem    release.bat --no-push              NAS + update package only, without git push
rem    release.bat --full-tests           Run full Windows & Linux core tests before deploying
rem    release.bat --no-tests             Skip even the quick Windows smoke tests
rem    release.bat --help                 Show all options
rem ---------------------------------------------------------------------------
setlocal
cd /d "%~dp0"

if "%~1"=="" goto menu
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\release.ps1" %*
set "CODE=%ERRORLEVEL%"
goto end

:menu
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\release_menu.ps1"
set "CODE=%ERRORLEVEL%"

:end

echo %CMDCMDLINE% | find /i "/c" >nul
if not errorlevel 1 (
  if not "%MILLY_NO_PAUSE%"=="1" (
    echo.
    pause
  )
)

exit /b %CODE%
