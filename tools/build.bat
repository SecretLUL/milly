@echo off
rem ---------------------------------------------------------------------------
rem  Builds Milly. Loads the MSVC environment automatically (cl.exe is not in PATH).
rem
rem    tools\build.bat                 Game (Release) + Linux server & NAS (0 tests; NAS only on main, with SSH + matching protocol)
rem    tools\build.bat release         same (optional --no-nas, --no-linux, or --force-nas)
rem    tools\build.bat linux           Linux build & Linux tests only (Docker, Debian 12)
rem    tools\build.bat debug           Debug build (Windows only)
rem    tools\build.bat asan            Debug build with AddressSanitizer
rem    tools\build.bat core            Game core and tests only (without graphics or audio)
rem
rem  Two executables are produced from the same sources:
rem    build\<type>\bin\milly.exe      with console, for tests and tools
rem    build\<type>\start\Milly.exe    without console, player launcher (Release is copied to Milly.exe)
rem ---------------------------------------------------------------------------
setlocal
cd /d "%~dp0.."

set "BUILD_TYPE=%~1"
set "NO_LINUX=0"
set "NO_NAS=0"
set "FORCE_NAS=0"
if /i "%BUILD_TYPE%"=="--no-linux" ( set "BUILD_TYPE=release" & set "NO_LINUX=1" & set "NO_NAS=1" )
if /i "%BUILD_TYPE%"=="--no-nas"   ( set "BUILD_TYPE=release" & set "NO_NAS=1" )
if /i "%BUILD_TYPE%"=="--force-nas" ( set "BUILD_TYPE=release" & set "FORCE_NAS=1" )
if "%BUILD_TYPE%"=="" set "BUILD_TYPE=release"
for %%A in (%2 %3 %4 %5) do (
  if /i "%%~A"=="--no-linux" ( set "NO_LINUX=1" & set "NO_NAS=1" )
  if /i "%%~A"=="--no-nas"   set "NO_NAS=1"
  if /i "%%~A"=="--force-nas" set "FORCE_NAS=1"
)

if /i "%BUILD_TYPE%"=="linux" (
  call "%~dp0linux_check.bat"
  exit /b %errorlevel%
)

set "CMAKE_TYPE=Release"
set "EXTRA_FLAGS="
if /i "%BUILD_TYPE%"=="release" goto type_ok
if /i "%BUILD_TYPE%"=="debug" ( set "CMAKE_TYPE=Debug" & goto type_ok )
if /i "%BUILD_TYPE%"=="asan"  ( set "CMAKE_TYPE=Debug" & set "EXTRA_FLAGS=-DMILLY_ASAN=ON" & goto type_ok )
if /i "%BUILD_TYPE%"=="core"  ( set "EXTRA_FLAGS=-DMILLY_CORE_ONLY=ON" & goto type_ok )
echo Unknown build type "%BUILD_TYPE%". Allowed: release, linux, debug, asan, core (optional --no-nas, --no-linux)
exit /b 2
:type_ok

rem Locate Visual Studio Build Tools and load the developer environment.
set "VCVARS="
set "PATH=%PATH%;%ProgramFiles(x86)%\Microsoft Visual Studio\Installer"
for /f "delims=" %%i in ('vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2^>nul') do set "VCVARS=%%i\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS set "VCVARS=%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if not exist "%VCVARS%" (
  echo ERROR: C++ compiler not found: "%VCVARS%"
  exit /b 1
)
call "%VCVARS%" >nul
if errorlevel 1 (
  echo ERROR: Failed to load the compiler environment.
  exit /b 1
)

set "BUILD_DIR=build\%BUILD_TYPE%"
rem If the game is running from this build directory, Windows locks the executable and blocks overwriting it.
set "GAME_RUNNING=0"
if /i not "%BUILD_TYPE%"=="core" (
  powershell -NoProfile -Command "$here = (Get-Location).Path; if (Get-Process milly -ErrorAction SilentlyContinue | Where-Object { $_.Path -like '*\build\%BUILD_TYPE%\bin\milly.exe' -or $_.Path -like '*\build\%BUILD_TYPE%\start\Milly.exe' -or ('%BUILD_TYPE%' -eq 'release' -and $_.Path -eq (Join-Path $here 'Milly.exe')) }) { exit 1 } else { exit 0 }"
  if errorlevel 1 set "GAME_RUNNING=1"
)
if "%GAME_RUNNING%"=="1" (
  echo.
  echo WARNING: The game is currently running ^(Milly.exe or milly.exe from %BUILD_DIR%^).
  echo          Windows will not allow replacing the executable: the game will NOT be rebuilt.
  echo          Please close the game and build again.
  echo.
)
cmake -S . -B "%BUILD_DIR%" -G Ninja -DCMAKE_BUILD_TYPE=%CMAKE_TYPE% %EXTRA_FLAGS%
if %errorlevel% neq 0 ( echo ERROR: CMake configure failed. & exit /b 1 )
cmake --build "%BUILD_DIR%"
if %errorlevel% neq 0 ( echo ERROR: Build failed. & exit /b 1 )

if "%GAME_RUNNING%"=="1" (
  echo.
  echo INCOMPLETE: The game was running during the build and could not be replaced.
  echo             Please close the game and build again.
  exit /b 3
)
rem Copy the player launcher to the project root for Release builds.
if /i "%BUILD_TYPE%"=="release" if exist "%BUILD_DIR%\start\Milly.exe" (
  copy /y "%BUILD_DIR%\start\Milly.exe" "Milly.exe" >nul
  if errorlevel 1 (
    echo.
    echo INCOMPLETE: Could not replace Milly.exe in the project root ^(is the game still running?^).
    exit /b 3
  )
)
echo.
echo Build complete: %BUILD_DIR%\bin
if /i "%BUILD_TYPE%"=="release" echo Launcher:       Milly.exe

rem On Release builds, also deploy Linux server to NAS if configured (only on main with SSH key + matching protocol).
if /i not "%BUILD_TYPE%"=="release" exit /b 0
if "%NO_LINUX%"=="1" exit /b 0
if "%NO_NAS%"=="1" exit /b 0

echo.
set "NAS_READY=0"
if exist "%USERPROFILE%\.ssh\id_ed25519" if exist "%~dp0nas_local.psd1" (
  set "NAS_READY=1"
)

if not "%NAS_READY%"=="1" (
  echo Note: No local NAS config ^(tools\nas_local.psd1^) / SSH key found - skipping NAS deployment.
  exit /b 0
)

set "GIT_BRANCH="
for /f "delims=" %%B in ('git branch --show-current 2^>nul') do set "GIT_BRANCH=%%B"
if defined GIT_BRANCH if /i not "%GIT_BRANCH%"=="main" if not "%FORCE_NAS%"=="1" (
  echo Note: Current Git branch is "%GIT_BRANCH%" ^(not "main"^) - skipping NAS deployment for safety.
  echo       ^(To force deployment: tools\build.bat release --force-nas^)
  exit /b 0
)

if "%FORCE_NAS%"=="1" (
  powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0nas_coop_server.ps1" -NoTests -ForceProtocolChange
) else (
  powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0nas_coop_server.ps1" -NoTests
)
set "NAS_CODE=%ERRORLEVEL%"
if "%NAS_CODE%"=="4" (
  echo.
  echo NOTE: Windows Release built successfully, but NAS deployment was blocked to protect existing clients.
  echo       Please run 'release.bat' ^(builds & signs the matching client package^)
  echo       or use 'tools\build.bat release --no-nas' for a local-only build.
  exit /b 4
)
if not "%NAS_CODE%"=="0" exit /b 1
exit /b 0
