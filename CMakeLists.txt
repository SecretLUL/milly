cmake_minimum_required(VERSION 3.24)
project(milly LANGUAGES C CXX)

# ---------------------------------------------------------------------------
# Aufbau von Milly:
#   core/    Spielkern: deterministische 60-Hz-Regeln ohne Grafik, Sound oder Fenster.
#   client/  Fenster, 3D-Darstellung, Sound, HUD, Menüs und Steuerung.
#   server/  Headless-Server (milly_server) für Koop & Lasttests.
#   tests/   Automatische doctest-Prüfungen für Spielkern & Waffenmodelle.
# ---------------------------------------------------------------------------

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

option(MILLY_NUR_KERN "Nur Spielkern und Tests bauen (ohne Grafik und Sound)" OFF)
option(MILLY_ASAN "Mit dem Fehlerprüf-Werkzeug AddressSanitizer bauen" OFF)
option(MILLY_PCH "Vorkompilierte Kopfdateien für die Tests (schnellerer Bau)" ON)

if(MSVC)
  # Windows reserviert standardmäßig nur 1 MB Stack (Linux: 8 MB). Mit JoltPhysics, OpenGL-Treiber
  # und AddressSanitizer-Redzones sorgt 4 MB für saubere Reserve.
  add_link_options(/STACK:4194304)
endif()

if(MILLY_ASAN)
  if(MSVC)
    # /RTC1 (Standard im Debug-Build) verträgt sich nicht mit AddressSanitizer.
    foreach(var CMAKE_C_FLAGS_DEBUG CMAKE_CXX_FLAGS_DEBUG)
      string(REPLACE "/RTC1" "" ${var} "${${var}}")
    endforeach()
    add_compile_options(/fsanitize=address)
  else()
    add_compile_options(-fsanitize=address -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address)
  endif()
endif()

include(FetchContent)

# Feste Versionen (PLAN.md, Abschnitt 9 „Feste Versionen“). Die Commit-Nummern
# gehören zu den Tags und wurden am 20.11.2026 mit `git ls-remote` abgefragt.
# Bibliotheken, die nur aus Kopfdateien bestehen oder die wir selbst zusammenbauen,
# werden nur heruntergeladen (SOURCE_SUBDIR zeigt absichtlich ins Leere).
FetchContent_Declare(doctest
  GIT_REPOSITORY https://github.com/doctest/doctest.git
  GIT_TAG        2d0a9359a60c51affe2a9bebb1be1dca47868151 # v2.5.3
  SOURCE_SUBDIR  nicht-bauen)
FetchContent_Declare(tomlplusplus
  GIT_REPOSITORY https://github.com/marzer/tomlplusplus.git
  GIT_TAG        30172438cee64926dc41fdd9c11fb3ba5b2ba9de # v3.4.0
  SOURCE_SUBDIR  nicht-bauen)
# Recast/Detour (ab M3): Laufwege der Gegner. Keine Releases seit 2023, deshalb
# auf den Commit vom 27.02.2026 festgelegt (am 20.11.2026 geprüft, Lizenz Zlib).
FetchContent_Declare(recastnavigation
  GIT_REPOSITORY https://github.com/recastnavigation/recastnavigation.git
  GIT_TAG        9f4ce64458dfae86e1239c525ddc219c4e9e06f1 # main, 27.02.2026
  SOURCE_SUBDIR  nicht-bauen)
# ENet (Koop-Einschub / M6, Ammar 23.11.2026): schlanke UDP-Bibliothek (MIT-Lizenz).
FetchContent_Declare(enet
  GIT_REPOSITORY https://github.com/lsalzman/enet.git
  GIT_TAG        2662c0de09e36f2a2030ccc2c528a3e4c9e8138a # v1.3.18
  SOURCE_SUBDIR  nicht-bauen)
FetchContent_Declare(JoltPhysics
  GIT_REPOSITORY https://github.com/jrouwe/JoltPhysics.git
  GIT_TAG        cf16769bb0ede9c45d57d06068ff0689e9702f5c # v5.7.0
  SOURCE_SUBDIR  Build)

# Jolt Physics: nur die Bibliothek, ohne Beispiele und Zusatzwerkzeuge.
set(DOUBLE_PRECISION OFF CACHE BOOL "" FORCE)
set(GENERATE_DEBUG_SYMBOLS OFF CACHE BOOL "" FORCE)
set(OVERRIDE_CXX_FLAGS OFF CACHE BOOL "" FORCE)             # unsere Compiler-Einstellungen behalten
set(USE_STATIC_MSVC_RUNTIME_LIBRARY OFF CACHE BOOL "" FORCE) # gleiche Laufzeit wie der Rest
set(INTERPROCEDURAL_OPTIMIZATION OFF CACHE BOOL "" FORCE)
set(ENABLE_ALL_WARNINGS OFF CACHE BOOL "" FORCE)
set(DEBUG_RENDERER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
set(PROFILER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
set(ENABLE_OBJECT_STREAM OFF CACHE BOOL "" FORCE)
set(CPP_RTTI_ENABLED ON CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(doctest tomlplusplus JoltPhysics recastnavigation enet)

# Fremde Bibliotheken als SYSTEM-Includes einbinden (Refactoring Phase 3): ihre Warnungen landen nicht
# mehr in unseren Bau-Protokollen, unsere eigenen Warnstufen (/W4, -Wall) bleiben unverändert.
function(milly_als_system_bibliothek ziel)
  get_target_property(_inc ${ziel} INTERFACE_INCLUDE_DIRECTORIES)
  if(_inc)
    set_target_properties(${ziel} PROPERTIES INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "${_inc}")
  endif()
endfunction()
milly_als_system_bibliothek(Jolt)

add_subdirectory(core)
add_subdirectory(client/weapons)
add_subdirectory(tests)
add_subdirectory(server)

if(NOT MILLY_NUR_KERN)
  FetchContent_Declare(raylib
    GIT_REPOSITORY https://github.com/raysan5/raylib.git
    GIT_TAG        02566453880e06bec97f5b8160fa6fe1e98397ca # 6.2
    GIT_SHALLOW    FALSE)
  FetchContent_Declare(miniaudio
    GIT_REPOSITORY https://github.com/mackron/miniaudio.git
    GIT_TAG        877ea4a7c2601c7b0f2a44e83dfac42e6470fea6 # 0.11.26
    SOURCE_SUBDIR  nicht-bauen)
  FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        c1aaac65e896a45f81f47a4d68f9959e0f86c859 # v1.93.0
    SOURCE_SUBDIR  nicht-bauen)
  FetchContent_Declare(rlimgui
    GIT_REPOSITORY https://github.com/raylib-extras/rlImGui.git
    GIT_TAG        5c17e70e98ae9f50ca94bdcad0e3b3536b46a203 # Stand 20.11.2026 (keine Releases)
    SOURCE_SUBDIR  nicht-bauen)

  # raylib: OpenGL 4.3, ohne Beispiele, ohne das eigene Audio-Modul
  # (Sound macht miniaudio direkt, siehe PLAN.md Anhang B).
  set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(OPENGL_VERSION "4.3" CACHE STRING "" FORCE)
  set(CUSTOMIZE_BUILD ON CACHE BOOL "" FORCE)
  set(SUPPORT_MODULE_RAUDIO OFF CACHE BOOL "" FORCE)
  set(USE_AUDIO OFF CACHE BOOL "" FORCE)

  # nanosvg (M5d, Schritt 16; Ammar, 24.11.2026): liest die eigenen Symbol-Dateien aus assets/icons (Lizenz zlib).
  # Zwei Kopfdateien, keine Releases: auf den Stand vom 24.11.2026 festgelegt (mit `git ls-remote` abgefragt).
  FetchContent_Declare(nanosvg
    GIT_REPOSITORY https://github.com/memononen/nanosvg.git
    GIT_TAG        239e102ec2c691f2902e20ace2ed36ee4a35cfe6 # master, Stand 24.11.2026
    SOURCE_SUBDIR  nicht-bauen)

  FetchContent_MakeAvailable(raylib miniaudio imgui rlimgui nanosvg)
  milly_als_system_bibliothek(raylib)
  add_subdirectory(client)
endif()
