@echo off
rem Builds the game core and runs milly_tests on Linux (Debian 12 in Docker).
rem Keeps build artifacts in the Docker volume "milly-linux-build" for fast incremental rebuilds.
setlocal
cd /d "%~dp0.."

docker info >nul 2>&1
if errorlevel 1 (
  echo ERROR: Docker is not running. Please start Docker Desktop and try again.
  exit /b 1
)

docker image inspect milly-linux >nul 2>&1
if errorlevel 1 (
  echo === Building Linux container image once (Debian 12 + GCC 12) ===
  docker build -t milly-linux tools/linux
  if errorlevel 1 exit /b 1
)

echo === Building and testing game core on Linux ===
docker run --rm -v "%CD%:/src:ro" -v milly-linux-build:/build milly-linux sh -c "gcc --version | head -1 && cmake -S /src -B /build -G Ninja -DCMAKE_BUILD_TYPE=Release -DMILLY_CORE_ONLY=ON >/build/cmake.log 2>&1 || { cat /build/cmake.log; exit 1; }; cmake --build /build && /build/bin/milly_tests"
if errorlevel 1 exit /b 1

echo === Linux check passed ===
